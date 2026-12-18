#include "Voltspike.h"
#include "Muzzle.h"

#include "ArcPath.h"
#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Havok.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace ARC::Voltspike
{
	namespace
	{
		constexpr std::uint32_t kPlasma = 20;

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Bolt
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			RE::NiPoint3 pos;
			RE::NiPoint3 dir;
			float        spawnZ{ 0.0f };

			float mass{ 8.0f };
			float speed{ 2800.0f };
			float radius{ 22.0f };
			float remaining{ 2.2f };

			std::uint32_t piercesLeft{ 1 };
			std::vector<Immune> immune;
		};

		std::vector<Bolt> g_bolts;
		std::vector<Bolt> g_pending;

		struct Closest
		{
			float distance{ 0.0f };
			float along{ 0.0f };
		};

		[[nodiscard]] Closest ClosestOnSegment(
			const RE::NiPoint3& a_point,
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to)
		{
			const auto  span = a_to - a_from;
			const float lenSq = span.SqrLength();
			if (lenSq <= 0.0001f) {
				return { a_point.GetDistance(a_from), 0.0f };
			}
			const float t = std::clamp((a_point - a_from).Dot(span) / lenSq, 0.0f, 1.0f);
			return { a_point.GetDistance(a_from + (span * t)), t };
		}

		[[nodiscard]] float Energy(const Bolt& a_bolt)
		{
			return 0.5f * a_bolt.mass * a_bolt.speed * a_bolt.speed;
		}

		[[nodiscard]] bool IsImmune(const Bolt& a_bolt, RE::TESFormID a_id)
		{
			return std::any_of(
				a_bolt.immune.begin(),
				a_bolt.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Bolt& a_bolt, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_bolt.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_bolt.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 80.0f;
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		void ApplyPayloads(RE::Actor* a_caster, const Bolt& a_bolt, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_bolt.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_bolt.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_bolt.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		void ChainFrom(
			RE::Actor*          a_caster,
			Bolt&               a_bolt,
			RE::Actor*          a_from,
			float               a_damage,
			std::uint32_t       a_mat,
			float               a_instability,
			std::unordered_set<RE::TESFormID>& a_lit)
		{
			const auto& cfg = Config::Get();
			if (ArcPath::BelowConductivityGate(a_mat)) {
				return;
			}
			const float hopMul = ArcPath::HopMul(a_mat);
			const float reach = PlanetContext::Range(cfg.VoltspikeHopReach()) * hopMul;
			float       hopDmg = a_damage * cfg.VoltspikeHopDamage();
			RE::NiPoint3 from = a_from->GetPosition();
			std::vector<std::uint32_t> ignore;
			ignore.reserve(a_lit.size());
			for (const auto id : a_lit) {
				ignore.push_back(id);
			}
			RE::Actor* exclude = cfg.VoltspikeHurtsCaster() ? nullptr : a_caster;
			const std::uint32_t maxHops = static_cast<std::uint32_t>(std::clamp(
				static_cast<float>(cfg.VoltspikeMaxHops()) * hopMul + 0.01f,
				0.0f,
				6.0f));
			for (std::uint32_t hop = 0; hop < maxHops; ++hop) {
				if (hopDmg <= 0.5f) {
					break;
				}
				auto* next = ArcPath::SelectTarget(a_caster, from, reach, exclude, &ignore);
				if (!next) {
					break;
				}
				const float wound = hopDmg * ArcPath::DamageMul(a_mat, a_instability);
				MaterialFx::Wound(next, wound, a_mat);
				ApplyPayloads(a_caster, a_bolt, next);
				Kinetics::Track(next, a_caster);
				ArcPath::Spec spec;
				spec.from = from;
				spec.to = next->GetPosition();
				spec.material = a_mat;
				spec.intensity = 0.75f - (static_cast<float>(hop) * 0.1f);
				spec.instability = a_instability;
				spec.seed = a_bolt.caster ^ (next->GetFormID() + hop * 97u);
				(void)ArcPath::DrawBolt(spec);
				MakeImmune(a_bolt, next->GetFormID(), cfg.VoltspikeHitCooldown());
				a_lit.insert(next->GetFormID());
				ignore.push_back(next->GetFormID());
				from = next->GetPosition();
				hopDmg *= cfg.VoltspikeHopFalloff();
				Audio::Play("lightning_arc", from, false);
			}
		}

		void Strike(Bolt& a_bolt, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			const auto& cfg = Config::Get();
			const float energy = Energy(a_bolt);
			const std::uint32_t mat = ArcPath::ActiveMaterial();
			const float instability = Overheat::Fraction();
			const float damage = std::min(
				energy * cfg.VoltspikeEnergyToDamage() * ArcPath::DamageMul(mat, instability),
				cfg.VoltspikeMaxDamage());

			MaterialFx::Wound(a_victim, damage, mat);
			ApplyPayloads(a_caster, a_bolt, a_victim);

			const float shove = std::clamp(
				energy * cfg.VoltspikeEnergyToShove() * ArcPath::ShoveMul(mat), 1.0f, 22.0f);
			(void)Havok::Shove(a_caster, a_victim, shove, true);
			Kinetics::Track(a_victim, a_caster);
			MakeImmune(a_bolt, a_victim->GetFormID(), cfg.VoltspikeHitCooldown());
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::OnHit(
					a_caster, a_victim, a_victim->GetPosition(), a_bolt.speed, nullptr);
			}

			ArcPath::Spec spec;
			spec.from = a_bolt.pos;
			spec.to = a_victim->GetPosition();
			spec.material = mat;
			spec.intensity = 1.05f;
			spec.instability = instability;
			spec.seed = a_victim->GetFormID() ^ static_cast<std::uint32_t>(energy);
			(void)ArcPath::DrawBolt(spec);
			Audio::Play("lightning_hit", a_victim->GetPosition(), false);
			Triggers::ReportImpact();

			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				std::unordered_set<RE::TESFormID> lit;
				lit.insert(a_victim->GetFormID());
				ChainFrom(a_caster, a_bolt, a_victim, damage, mat, instability, lit);
			}

			// Pierce spends a contact and bleeds speed (energy ~ v^2).
			if (a_bolt.piercesLeft > 0) {
				--a_bolt.piercesLeft;
				a_bolt.speed *= cfg.VoltspikePierceSpeedMul();
				if (a_bolt.piercesLeft == 0 || a_bolt.speed < 120.0f) {
					a_bolt.remaining = 0.0f;
				}
			} else {
				a_bolt.remaining = 0.0f;
			}
		}

		void TickBolt(Bolt& a_bolt, float a_seconds)
		{
			auto* caster = a_bolt.caster ? RE::TESForm::LookupByID<RE::Actor>(a_bolt.caster) : nullptr;
			if (!caster) {
				a_bolt.remaining = 0.0f;
				return;
			}
			const auto& cfg = Config::Get();
			for (auto& entry : a_bolt.immune) {
				entry.remaining -= a_seconds;
			}

			const float drag = cfg.VoltspikeDrag();
			if (drag > 0.0f) {
				a_bolt.speed *= std::max(0.0f, 1.0f - (drag * a_seconds));
			}
			const float step = a_bolt.speed * a_seconds;
			const auto  from = a_bolt.pos;
			a_bolt.pos = a_bolt.pos + (a_bolt.dir * step);
			a_bolt.remaining -= a_seconds;

			VisualFx::Trail(from, a_bolt.dir, kPlasma);
			VisualFx::Overlay(from, a_bolt.dir, kPlasma, 3u, 1.4f, 0.08f);

			const auto nearby = Targeting::ActorsNearPoint(
				caster,
				a_bolt.pos,
				std::max(a_bolt.radius * 4.0f, step + a_bolt.radius),
				cfg.VoltspikeHurtsCaster() ? nullptr : caster);
			for (auto* actor : nearby) {
				if (!actor || actor->IsDead() || IsImmune(a_bolt, actor->GetFormID())) {
					continue;
				}
				const auto hit = ClosestOnSegment(actor->GetPosition(), from, a_bolt.pos);
				if (hit.distance > a_bolt.radius + 40.0f) {
					continue;
				}
				Strike(a_bolt, caster, actor);
				if (a_bolt.remaining <= 0.0f) {
					return;
				}
			}

			if (a_bolt.pos.z < a_bolt.spawnZ - PlanetContext::Range(900.0f)) {
				VisualFx::OverlayBurst(a_bolt.pos, kPlasma, 0.20f);
				a_bolt.remaining = 0.0f;
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.VoltspikeEnabled()) {
			return false;
		}

		const std::uint32_t want = std::max(1u, a_projectiles);
		if (g_bolts.size() + g_pending.size() + want > cfg.VoltspikeMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Voltspike] {} bolt(s) live; cast refused.", g_bolts.size());
			}
			return false;
		}

		RE::NiPoint3 origin = a_caster->GetPosition();
		origin.z += cfg.VoltspikeLaunchHeight();
		origin = Muzzle::From(a_caster, origin);
		const auto aim = AimFrom(a_caster, origin);

		for (std::uint32_t i = 0; i < want; ++i) {
			Bolt bolt;
			bolt.caster = a_caster->GetFormID();
			bolt.spell = a_spell->GetFormID();
			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						bolt.payloads.push_back(payload->GetFormID());
					}
				}
			}
			bolt.pos = origin;
			bolt.dir = aim;
			if (want > 1) {
				const float spread = 0.06f * static_cast<float>(i) -
				                     0.03f * static_cast<float>(want - 1);
				bolt.dir.x += spread;
				bolt.dir.y -= spread * 0.5f;
				if (bolt.dir.Unitize() <= 0.0f) {
					bolt.dir = aim;
				}
			}
			bolt.spawnZ = origin.z;
			bolt.mass = cfg.VoltspikeMass();
			bolt.speed = cfg.VoltspikeSpeed();
			bolt.radius = cfg.VoltspikeRadius();
			bolt.remaining = cfg.FormLifeSeconds(a_spell);
			bolt.piercesLeft = std::max(1u, cfg.VoltspikePierces());
			g_pending.push_back(std::move(bolt));
		}

		Construct::Spawn(a_caster, cfg.FormLifeSeconds(a_spell));
		Audio::Play("lightning_spawn", origin, false);
		if (cfg.Verbose()) {
			REX::DEBUG("[Voltspike] fired {} bolt(s).", want);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		for (auto& bolt : g_pending) {
			if (g_bolts.size() >= Config::Get().VoltspikeMaxLive()) {
				break;
			}
			g_bolts.push_back(std::move(bolt));
		}
		g_pending.clear();

		for (auto it = g_bolts.begin(); it != g_bolts.end();) {
			TickBolt(*it, a_seconds);
			if (it->remaining <= 0.0f) {
				it = g_bolts.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_bolts.size() + g_pending.size();
	}

	void Clear()
	{
		g_bolts.clear();
		g_pending.clear();
	}

	void Collapse()
	{
		Clear();
	}
}
