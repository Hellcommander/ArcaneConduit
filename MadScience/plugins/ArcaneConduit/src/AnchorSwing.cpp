#include "SpellArt.h"
#include "AnchorSwing.h"

#include "ChargeMode.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "MaterialCatalog.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "Muzzle.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "Util/Ini.h"
#include "Util/MainThread.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

namespace ARC::AnchorSwing
{
	namespace
	{
		struct Settings
		{
			float       mass{ 8.0f };        // kg
			float       chain{ 1.8f };       // m
			float       arcDeg{ 200.0f };
			float       swingSeconds{ 0.35f };
			float       slamPitchDeg{ 25.0f };
			float       hitRadius{ 0.8f };   // m
			float       energyToDamage{ 0.03f };
			float       maxDamage{ 150.0f };
			float       shove{ 6.0f };
			float       slamRadius{ 2.5f };  // m
			float       idleSeconds{ 20.0f };
			float       heatPerKJ{ 1.5f };
			std::string material{ "iron" };
		};

		struct Anchor
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              carrier{ 0 };
			std::vector<RE::TESFormID> payloads;
			std::vector<RE::TESFormID> hit;  // bodies struck this swing
			RE::NiPoint3               pos{};
			RE::NiPoint3               last{};
			float                      mass{ 8.0f };
			float                      power{ 1.0f };
			float                      side{ 1.0f };   // mirrored arcs for a twin
			float                      t{ -1.0f };     // swing clock; < 0 = held at rest
			float                      idle{ 0.0f };
			float                      speed{ 0.0f };
			float                      travel{ 0.0f };
			bool                       slam{ false };
			SpellArt::Ticket visualTicket{};
		};

		Settings            g_cfg;
		bool                g_loaded{ false };
		std::vector<Anchor> g_live;
		float               g_travel{ 0.0f };
		std::uint32_t       g_logged{ 0 };

		const Settings& Cfg()
		{
			if (!g_loaded) {
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				Settings   s;
				const auto get = [&](const char* key, float& v, float lo, float hi) {
					v = std::clamp(ini.GetFloat("AnchorSwing", key, v), lo, hi);
				};
				get("fMass", s.mass, 0.5f, 200.0f);
				get("fChain", s.chain, 0.5f, 6.0f);
				get("fArc", s.arcDeg, 30.0f, 340.0f);
				get("fSwingSeconds", s.swingSeconds, 0.1f, 2.0f);
				get("fSlamPitch", s.slamPitchDeg, 5.0f, 80.0f);
				get("fHitRadius", s.hitRadius, 0.2f, 3.0f);
				get("fEnergyToDamage", s.energyToDamage, 0.0f, 1.0f);
				get("fMaxDamage", s.maxDamage, 1.0f, 2000.0f);
				get("fShove", s.shove, 0.0f, 50.0f);
				get("fSlamRadius", s.slamRadius, 0.5f, 10.0f);
				get("fIdleSeconds", s.idleSeconds, 2.0f, 120.0f);
				get("fHeatPerKJ", s.heatPerKJ, 0.0f, 20.0f);
				s.material = ini.GetString("AnchorSwing", "sMaterial", s.material);
				g_cfg = std::move(s);
				g_loaded = true;
			}
			return g_cfg;
		}

		[[nodiscard]] RE::NiPoint3 Facing(RE::Actor* a_caster, float& a_pitch)
		{
			const float yaw = a_caster->GetAngleZ();
			a_pitch = a_caster->GetAngleX();
			RE::NiPoint3 flat{ std::sin(yaw), std::cos(yaw), 0.0f };
			if (flat.Unitize() <= 0.0f) {
				flat = { 0.0f, 1.0f, 0.0f };
			}
			return flat;
		}

		[[nodiscard]] RE::NiPoint3 Pivot(RE::Actor* a_caster)
		{
			auto p = a_caster->GetPosition();
			p.z += 1.1f;
			return p;
		}

		[[nodiscard]] std::uint32_t MaterialId()
		{
			const auto id = FLP::Catalog::Lookup(Cfg().material);
			return id ? *id : 0u;
		}

		// Where the anchor is at swing time a_u (0..1), or at rest when a_u < 0.
		[[nodiscard]] RE::NiPoint3 PoseAt(RE::Actor* a_caster, const Anchor& a_a, float a_u)
		{
			const auto& cfg = Cfg();
			float       pitch = 0.0f;
			const auto  fwd = Facing(a_caster, pitch);
			const RE::NiPoint3 right{ fwd.y, -fwd.x, 0.0f };
			const RE::NiPoint3 up{ 0.0f, 0.0f, 1.0f };
			const auto  pivot = Pivot(a_caster);
			const float reach = cfg.chain + 0.5f;
			if (a_u < 0.0f) {
				// Hanging from the hand: below and a little ahead of the muzzle.
				auto hand = Muzzle::From(a_caster, pivot + fwd * 0.4f);
				return hand + up * (-0.6f * cfg.chain) + fwd * 0.3f + right * (0.25f * a_a.side);
			}
			if (a_a.slam) {
				// Overhead to the ground ahead: +80 deg down to -15 deg.
				const float phi = (80.0f - 95.0f * a_u) * std::numbers::pi_v<float> / 180.0f;
				return pivot + fwd * (std::cos(phi) * reach) + up * (std::sin(phi) * reach);
			}
			// Horizontal arc across the front, mirrored for a twin.
			const float half = 0.5f * cfg.arcDeg * std::numbers::pi_v<float> / 180.0f;
			const float th = a_a.side * (half - 2.0f * half * a_u);
			const auto  dir = fwd * std::cos(th) + right * std::sin(th);
			return pivot + dir * reach + up * (-0.15f);
		}

		void Strike(RE::Actor* a_caster, Anchor& a_a, RE::Actor* a_victim, float a_damage, const RE::NiPoint3& a_from)
		{
			Kinetics::ApplyDamage(a_victim, a_damage);
			if (auto* carrier = a_a.carrier ? RE::TESForm::LookupByID<RE::SpellItem>(a_a.carrier) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, carrier, a_victim);
			}
			for (const auto id : a_a.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
			auto away = a_victim->GetPosition() - a_from;
			away.z = 0.25f;
			if (away.Unitize() > 0.0f) {
				const float force = std::clamp(Cfg().shove * (a_damage / 40.0f), 1.0f, 25.0f);
				(void)Motion::Push(a_victim, away * force);
			}
			Kinetics::Track(a_victim, a_caster);
			Triggers::RememberHit(a_victim->GetPosition());
			Triggers::ReportImpact();
		}

		[[nodiscard]] float Damage(const Anchor& a_a, float a_speed)
		{
			const auto& cfg = Cfg();
			const float joules = 0.5f * a_a.mass * a_a.power * a_speed * a_speed;
			return std::min(joules * cfg.energyToDamage, cfg.maxDamage);
		}

		void EndSwing(RE::Actor* a_caster, Anchor& a_a)
		{
			const auto& cfg = Cfg();
			if (a_a.slam) {
				// The anchor lands: a radial shock where it struck the ground.
				const float damage = Damage(a_a, std::max(a_a.speed, 8.0f)) * 0.6f;
				for (auto* victim : Targeting::ActorsNearPoint(a_caster, a_a.pos, cfg.slamRadius, a_caster)) {
					if (!victim || victim->IsDead() || !victim->IsHostileToActor(a_caster) ||
						std::ranges::find(a_a.hit, victim->GetFormID()) != a_a.hit.end()) {
						continue;
					}
					const float share = 1.0f - std::clamp(a_a.pos.GetDistance(victim->GetPosition()) / cfg.slamRadius, 0.0f, 0.8f);
					Strike(a_caster, a_a, victim, damage * share, a_a.pos);
				}
				if (const auto mat = MaterialId()) {
					MaterialFx::EmitDebris(a_a.pos, mat, 0.9f);
				}
			}
			a_a.t = -1.0f;
			a_a.slam = false;
			a_a.hit.clear();
			a_a.idle = 0.0f;
			a_a.power = 1.0f;
		}
	}

	void Init()
	{
		(void)Cfg();
		static bool ticking = false;
		if (ticking) {
			return;
		}
		ticking = true;
		SFCF::MainThread::PostPermanent([] {
			using Clock = std::chrono::steady_clock;
			static auto last = Clock::now();
			const auto  now = Clock::now();
			const float dt = std::chrono::duration<float>(now - last).count();
			last = now;
			if (dt > 0.0f && dt < 0.25f) {
				Update(dt);
			}
		}, "AnchorSwing");
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster) {
			return false;
		}
		const auto& cfg = Cfg();
		const auto  casterId = a_caster->GetFormID();
		const bool  held = std::ranges::any_of(g_live, [&](const Anchor& a) { return a.caster == casterId; });

		if (!held) {
			// First pull: manifest the anchor (two lighter ones when doubled).
			const std::uint32_t count = a_projectiles >= 2 ? 2u : 1u;
			for (std::uint32_t i = 0; i < count; ++i) {
				Anchor a;
				a.caster = casterId;
				a.carrier = a_spell ? a_spell->GetFormID() : 0;
				if (a_payloads) {
					for (auto* p : *a_payloads) {
						if (p && p != a_spell) {
							a.payloads.push_back(p->GetFormID());
						}
					}
				}
				a.mass = cfg.mass / static_cast<float>(count) * std::sqrt(static_cast<float>(std::max(1u, a_projectiles)));
				a.side = (i == 0) ? 1.0f : -1.0f;
				a.pos = PoseAt(a_caster, a, -1.0f);
				a.last = a.pos;
				g_live.push_back(std::move(a));
			}
			Construct::Spawn(a_caster, cfg.idleSeconds);
			REX::INFO("[AnchorSwing] {:08X} manifests {} anchor(s), {:.1f} kg on a {:.1f} m chain.", casterId, count,
				cfg.mass / static_cast<float>(count), cfg.chain);
			return true;
		}

		// Later pulls: swing (or slam when aiming down), charged by the hold.
		float pitch = 0.0f;
		(void)Facing(a_caster, pitch);
		const bool  slam = pitch > cfg.slamPitchDeg * std::numbers::pi_v<float> / 180.0f;
		const float power = std::clamp(ChargeMode::CastPower(), 0.5f, 2.0f);
		for (auto& a : g_live) {
			if (a.caster != casterId || a.t >= 0.0f) {
				continue;
			}
			a.t = 0.0f;
			a.slam = slam;
			a.power = power;
			a.hit.clear();
			a.idle = 0.0f;
		}
		return true;
	}

	void Update(float a_seconds)
	{
		g_travel = 0.0f;
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}
		const auto& cfg = Cfg();
		const auto  mat = MaterialId();
		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& a = *it;
			auto* caster = a.caster ? RE::TESForm::LookupByID<RE::Actor>(a.caster) : nullptr;
			if (!caster || caster->IsDead()) {
				it = g_live.erase(it);
				continue;
			}
			a.last = a.pos;
			if (a.t >= 0.0f) {
				a.t += a_seconds;
				const float u = std::clamp(a.t / cfg.swingSeconds, 0.0f, 1.0f);
				a.pos = PoseAt(caster, a, u);
				a.speed = a.pos.GetDistance(a.last) / a_seconds;
				a.travel += a.pos.GetDistance(a.last);
				g_travel += a.pos.GetDistance(a.last);
				Triggers::SampleSpeed(a.speed);

				// Bodies the anchor passes through, once each per swing.
				const float radius = cfg.hitRadius * std::cbrt(std::max(0.25f, a.mass / 8.0f));
				for (auto* victim : Targeting::ActorsNearPoint(caster, a.pos, radius, caster)) {
					if (!victim || victim->IsDead() || !victim->IsHostileToActor(caster) ||
						std::ranges::find(a.hit, victim->GetFormID()) != a.hit.end()) {
						continue;
					}
					a.hit.push_back(victim->GetFormID());
					const float damage = Damage(a, a.speed);
					Strike(caster, a, victim, damage, a.pos);
					if (g_logged++ < 8) {
						REX::INFO("[AnchorSwing] {} hit {:08X} at {:.1f} m/s for {:.1f}.", a.slam ? "slam" : "swing",
							victim->GetFormID(), a.speed, damage);
					}
				}
				if (mat && static_cast<int>(a.t * 30.0f) % 3 == 0) {
					MaterialFx::EmitDebris(a.pos, mat, 0.25f);
				}
				if (u >= 1.0f) {
					const float kj = 0.5f * a.mass * a.power * a.speed * a.speed / 1000.0f;
					if (cfg.heatPerKJ > 0.0f) {
						(void)Overheat::AddHeat(kj * cfg.heatPerKJ);
					}
					Construct::StoreEnergy(kj * 10.0f);
					EndSwing(caster, a);
				}
			} else {
				a.pos = PoseAt(caster, a, -1.0f);
				a.idle += a_seconds;
				if (a.idle >= cfg.idleSeconds) {
					it = g_live.erase(it);  // the anchor fades unused
					continue;
				}
			}
			SpellArt::Show(a.visualTicket, SpellArt::Kind::Anchor, a.caster, a.pos, a.pos - a.last, a.t < 0.0f ? RE::NiPoint3{0,0,1} : Pivot(caster) - a.pos);
			++it;
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float ConsumeTravel()
	{
		const float t = g_travel;
		g_travel = 0.0f;
		return t;
	}

	void Collapse()
	{
		for (const auto& a : g_live) {
			if (const auto mat = MaterialId()) {
				MaterialFx::EmitDebris(a.pos, mat, 0.6f);
			}
		}
		g_live.clear();
	}

	void Clear()
	{
		g_live.clear();
		g_travel = 0.0f;
	}
}
