#include "Mortar.h"
#include "SpellForms.h"
#include "DeliveryReferences.h"

#include "Audio.h"
#include "ClusterBomb.h"
#include "Config.h"
#include "Construct.h"
#include "EnergyLeach.h"
#include "Essence.h"
#include "Hydro.h"
#include "Input.h"
#include "MaterialFx.h"
#include "Meteorite.h"
#include "PlanetContext.h"
#include "SpellGrid.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "WaveField.h"
#include "Wildmagic.h"

#include "MaterialCatalog.h"
#include "ParticleSim.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ARC::Mortar
{
	namespace
	{

		struct Shot
		{
			RE::NiPoint3 muzzle;
			RE::NiPoint3 landing;
			RE::NiPoint3 overhead;
			RE::NiPoint3 vel;
			float        gravity{ 14.0f };  // m/s^2 (legacy 980 u/s^2)
			float        time{ 1.0f };
			float        apexZ{ 0.0f };
			bool         fallback{ false };
			bool         clear{ true };
		};

		struct Round
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			Construct::Charge          charge{};

			RE::NiPoint3 pos;
			RE::NiPoint3 vel;
			RE::NiPoint3 landing;
			RE::NiPoint3 overhead;

			float gravity{ 14.0f };  // m/s^2
			float time{ 1.0f };
			float age{ 0.0f };
			float life{ 4.5f };
			float trailWait{ 0.0f };
			float radius{ 0.69f };  // metres
			float reduced{ 1.0f };
			std::uint32_t emitters{ 1 };
			std::uint32_t material{ 0 };
			bool          fallback{ false };
			bool          fractured{ false };
			bool          parasitic{ false };
			bool          chaotic{ false };
			bool          voidTouched{ false };
			std::uint32_t loopSound{ 0 };
		};

		std::vector<Round> g_rounds;
		RE::NiPoint3       g_last{};
		bool               g_haveLast{ false };
		float              g_previewWait{ 0.0f };
		float              g_compileWait{ 0.0f };
		float              g_apexBias{ 0.0f };
		bool               g_previewMortar{ false };

		void Remember(const RE::NiPoint3& a_pos)
		{
			g_last = a_pos;
			g_haveLast = true;
			Triggers::RememberHit(a_pos);
		}

		[[nodiscard]] float Gravity()
		{
			const float g = PlanetContext::GravityAccel(Config::Get().MotionGravity());
			return std::max(1.7f, g);  // m/s^2 floor
		}

		[[nodiscard]] RE::NiPoint3 AimDir(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += 1.15f;  // metres
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) };
		}

		[[nodiscard]] RE::NiPoint3 GroundAt(const RE::NiPoint3& a_guess, float a_casterZ)
		{
			auto land = a_guess;
			if (WaveField::Contains(land.x, land.y)) {
				land.z = WaveField::PlaneZ() + WaveField::HeightAt(land.x, land.y);
			} else {
				land.z = a_casterZ;
			}
			return land;
		}

		[[nodiscard]] bool SolidAt(const RE::NiPoint3& a_pos)
		{
			const auto s = FLP::Particles::At(a_pos.x, a_pos.y, a_pos.z);
			if (s.count < 4 || s.material < 0) {
				return false;
			}
			return FLP::Catalog::IsSolid(static_cast<std::uint32_t>(s.material));
		}

		[[nodiscard]] bool ActorInWay(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			float               a_radius)
		{
			const auto near = Targeting::ActorsNearPoint(a_caster, a_pos, a_radius, a_caster);
			return !near.empty();
		}

		[[nodiscard]] bool PathBlocked(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_muzzle,
			const RE::NiPoint3& a_vel,
			float               a_g,
			float               a_time,
			const RE::NiPoint3& a_overhead)
		{
			const auto& cfg = Config::Get();
			const int   samples = 12;
			const float skip = a_time * 0.82f;
			const float pad = cfg.MortarClearRadius();
			for (int i = 1; i < samples; ++i) {
				const float t = a_time * (static_cast<float>(i) / static_cast<float>(samples));
				RE::NiPoint3 p{
					a_muzzle.x + a_vel.x * t,
					a_muzzle.y + a_vel.y * t,
					a_muzzle.z + a_vel.z * t - 0.5f * a_g * t * t
				};
				if (t >= skip) {
					continue;
				}
				if (p.GetDistance(a_overhead) < pad) {
					continue;
				}
				if (SolidAt(p) || ActorInWay(a_caster, p, pad * 0.55f)) {
					return true;
				}
				if (WaveField::Contains(p.x, p.y)) {
					const float surface = WaveField::PlaneZ() + WaveField::HeightAt(p.x, p.y);
					if (p.z < surface - 0.7f) {
						return true;
					}
				}
			}
			return false;
		}

		[[nodiscard]] Shot Loft(
			const RE::NiPoint3& a_muzzle,
			const RE::NiPoint3& a_overhead,
			float               a_g,
			float               a_extraApex)
		{
			Shot s;
			s.muzzle = a_muzzle;
			s.overhead = a_overhead;
			s.gravity = a_g;
			const float floorZ = std::max(a_muzzle.z, a_overhead.z);
			s.apexZ = floorZ + std::max(1.15f, a_extraApex);  // metres
			if (s.apexZ <= a_muzzle.z + 0.57f) {
				s.apexZ = a_muzzle.z + std::max(1.7f, a_extraApex);
			}
			const float vz = std::sqrt(std::max(0.008f, 2.0f * a_g * (s.apexZ - a_muzzle.z)));
			const float tUp = vz / a_g;
			const float drop = std::max(0.11f, s.apexZ - a_overhead.z);
			const float tDown = std::sqrt(2.0f * drop / a_g);
			s.time = std::max(0.18f, tUp + tDown);
			RE::NiPoint3 flat{ a_overhead.x - a_muzzle.x, a_overhead.y - a_muzzle.y, 0.0f };
			s.vel = { flat.x / s.time, flat.y / s.time, vz };
			return s;
		}

		[[nodiscard]] Shot Solve(RE::Actor* a_caster, const RE::NiPoint3* a_forcedLanding)
		{
			const auto& cfg = Config::Get();
			Shot        out;
			auto        muzzle = a_caster->GetPosition();
			muzzle.z += 1.3f;  // metres
			out.muzzle = muzzle;
			out.gravity = Gravity();

			const auto dir = AimDir(a_caster, muzzle);
			RE::NiPoint3 land = muzzle;
			if (a_forcedLanding) {
				land = GroundAt(*a_forcedLanding, a_caster->GetPosition().z);
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				land = GroundAt(target->GetPosition(), target->GetPosition().z);
			} else {
				RE::NiPoint3 flat{ dir.x, dir.y, 0.0f };
				if (flat.Unitize() <= 0.0f) {
					const float yaw = a_caster->GetAngleZ();
					flat = { std::sin(yaw), std::cos(yaw), 0.0f };
				}
				const float lookUp = std::clamp(-dir.z, -1.0f, 1.0f);
				const float t = (lookUp + 1.0f) * 0.5f;
				const float range = cfg.MortarMinRange() +
					(cfg.MortarMaxRange() - cfg.MortarMinRange()) * t;
				land = GroundAt(muzzle + (flat * range), a_caster->GetPosition().z);
			}

			RE::NiPoint3 away{ land.x - muzzle.x, land.y - muzzle.y, 0.0f };
			const float  dist = away.Unitize() > 0.0f ? muzzle.GetDistance(RE::NiPoint3{ land.x, land.y, muzzle.z }) : 0.0f;
			if (dist < cfg.MortarMinRange() && away.x * away.x + away.y * away.y > 0.0f) {
				land.x = muzzle.x + away.x * cfg.MortarMinRange();
				land.y = muzzle.y + away.y * cfg.MortarMinRange();
				land = GroundAt(land, a_caster->GetPosition().z);
			}
			if (dist > cfg.MortarMaxRange() && away.x * away.x + away.y * away.y > 0.0f) {
				land.x = muzzle.x + away.x * cfg.MortarMaxRange();
				land.y = muzzle.y + away.y * cfg.MortarMaxRange();
				land = GroundAt(land, a_caster->GetPosition().z);
			}

			out.landing = land;
			out.overhead = land;
			out.overhead.z += cfg.MortarColumnHeight();

			const float horiz = std::sqrt(
				(land.x - muzzle.x) * (land.x - muzzle.x) +
				(land.y - muzzle.y) * (land.y - muzzle.y));
			const float cap = cfg.MortarMaxApex();
			float extra = cfg.MortarBaseApex() + cfg.MortarDistanceFactor() * horiz + g_apexBias;
			extra = std::clamp(extra, 1.15f, cap);

			Shot best = Loft(muzzle, out.overhead, out.gravity, extra);
			best.landing = land;
			best.overhead = out.overhead;
			bool clear = !PathBlocked(a_caster, muzzle, best.vel, out.gravity, best.time, out.overhead);
			if (!clear) {
				for (int n = 0; n < 5 && extra < cap; ++n) {
					extra = std::min(cap, extra + cfg.MortarObstacleStep());
					best = Loft(muzzle, out.overhead, out.gravity, extra);
					best.landing = land;
					best.overhead = out.overhead;
					clear = !PathBlocked(a_caster, muzzle, best.vel, out.gravity, best.time, out.overhead);
					if (clear) {
						break;
					}
				}
			}
			best.clear = clear;
			if (!clear) {
				best.fallback = true;
				best.vel = dir;
				if (best.vel.Unitize() <= 0.0f) {
					best.vel = { 0.0f, 1.0f, 0.4f };
					best.vel.Unitize();
				}
				best.time = 0.12f;
				best.overhead = muzzle + (best.vel * std::min(horiz, cfg.MortarMinRange() * 1.4f));
				best.landing = GroundAt(best.overhead, a_caster->GetPosition().z);
				best.overhead.z = best.landing.z + cfg.MortarColumnHeight() * 0.55f;
			}
			return best;
		}

		void Preview(RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			if (!cfg.MortarPreview() || !a_caster) {
				return;
			}
			const auto shot = Solve(a_caster, nullptr);
			const auto mat = shot.clear ? 0u : 2u;
			const int  dots = shot.fallback ? 4 : 8;
			for (int i = 1; i <= dots; ++i) {
				const float t = shot.time * (static_cast<float>(i) / static_cast<float>(dots));
				RE::NiPoint3 p{
					shot.muzzle.x + shot.vel.x * t,
					shot.muzzle.y + shot.vel.y * t,
					shot.muzzle.z + shot.vel.z * t - 0.5f * shot.gravity * t * t
				};
				if (shot.fallback) {
					p = shot.muzzle + (shot.vel * (shot.muzzle.GetDistance(shot.overhead) *
						(static_cast<float>(i) / static_cast<float>(dots))));
				}
				VisualFx::OverlayBurst(p, mat, shot.clear ? 0.35f : 0.22f);
			}
			VisualFx::OverlayBurst(shot.overhead, mat, shot.clear ? 0.85f : 0.45f);
			VisualFx::OverlayBurst(shot.landing, mat, shot.clear ? 0.70f : 0.40f);
		}

		[[nodiscard]] bool ContainsHydro(const std::vector<RE::SpellItem*>* a_payloads)
		{
			if (!a_payloads) {
				return false;
			}
			for (auto* p : *a_payloads) {
				if (Targeting::IsHydroSpell(p)) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] std::vector<RE::TESFormID> PayloadIDs(const std::vector<RE::SpellItem*>* a_payloads)
		{
			std::vector<RE::TESFormID> ids;
			if (!a_payloads) {
				return ids;
			}
			ids.reserve(a_payloads->size());
			for (auto* p : *a_payloads) {
				if (p) {
					ids.push_back(p->GetFormID());
				}
			}
			return ids;
		}

		[[nodiscard]] std::vector<RE::SpellItem*> SpellList(const std::vector<RE::TESFormID>& a_ids)
		{
			std::vector<RE::SpellItem*> out;
			out.reserve(a_ids.size());
			for (const auto id : a_ids) {
				if (auto* s = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					out.push_back(s);
				}
			}
			return out;
		}

		void DumpPayloads(
			RE::Actor*                        a_caster,
			RE::SpellItem*                    a_spell,
			const std::vector<RE::TESFormID>& a_ids,
			const RE::NiPoint3&               a_pos,
			float                             a_share)
		{
			(void)a_share;
			const auto near = Targeting::ActorsNearPoint(
				a_caster, a_pos, Config::Get().MortarSplashRadius(), a_caster);
			for (const auto id : a_ids) {
				auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id);
				if (!payload || payload == a_spell) {
					continue;
				}
				if (Targeting::IsHydroSpell(payload) || Targeting::IsMortarSpell(payload)) {
					continue;
				}
				if (Targeting::IsMeteoriteSpell(payload)) {
					(void)Meteorite::Fire(a_caster, payload, 1, nullptr, "overhead", &a_pos);
					continue;
				}
				if (near.empty()) {
					// Nobody in the blast: a self spell still reaches the caster, anything else is spent.
					if (Targeting::IsSelfSpell(payload)) {
						(void)VmBridge::CastSpell(a_caster, payload, a_caster);
					}
					continue;
				}
				for (auto* victim : near) {
					if (victim) {
						(void)VmBridge::CastSpell(a_caster, payload, victim);
					}
				}
			}
		}

		void Column(
			RE::Actor*                         a_caster,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads,
			const RE::NiPoint3&                a_overhead,
			std::uint32_t                      a_emitters,
			std::string_view                   a_hint,
			float                              a_share)
		{
			const bool hydro =
				Targeting::IsHydroSpell(a_spell) ||
				ContainsHydro(a_payloads);
			if (hydro) {
				auto* hydroSpell = a_spell;
				if (!Targeting::IsHydroSpell(hydroSpell) && a_payloads) {
					for (auto* p : *a_payloads) {
						if (Targeting::IsHydroSpell(p)) {
							hydroSpell = p;
							break;
						}
					}
				}
				const auto n = std::max(1u, static_cast<std::uint32_t>(
					std::round(static_cast<float>(a_emitters) * a_share)));
				(void)Hydro::Fire(a_caster, hydroSpell, n, a_payloads, a_hint, &a_overhead, true);
				return;
			}
			const auto mat = Construct::LastMaterial();
			MaterialFx::HitWorld(a_overhead, mat, Config::Get().MortarSplashRadius() * a_share, 40.0f * a_share);
			VisualFx::OverlayBurst(a_overhead, mat, 1.1f * a_share);
			DumpPayloads(a_caster, a_spell, PayloadIDs(a_payloads), a_overhead, a_share);
		}

		void Detonate(Round& a_round, bool a_early)
		{
			auto* caster = a_round.caster ? RE::TESForm::LookupByID<RE::Actor>(a_round.caster) : nullptr;
			auto* spell = a_round.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_round.spell) : nullptr;
			if (!caster) {
				return;
			}
			Audio::Release(a_round.loopSound);
			const float share = a_early ? a_round.reduced * 0.55f : a_round.reduced;
			auto overhead = a_round.pos;
			if (!a_early && a_round.pos.GetDistance(a_round.overhead) < a_round.radius * 3.0f) {
				overhead = a_round.overhead;
			}
			Remember(a_round.landing);
			Construct::Dump(caster, a_round.landing, a_round.charge.arcane * share, a_round.charge.potential * share);
			a_round.charge.arcane = 0.0f;
			a_round.charge.potential = 0.0f;

			const auto payloads = SpellList(a_round.payloads);
			const auto* profile = SpellForms::ProfileEditorID(spell);
			const std::string_view hint = profile ? profile : "";

			auto* payloadPtr = payloads.empty() ? nullptr : &payloads;
			Column(caster, spell, payloadPtr, overhead, a_round.emitters, hint, share);

			// DumpPayloads skips the carrier. Apply its own effects once at
			// ground level, outside the satellite loop. Hydro resolves its
			// own hits in the column and must not receive a second cast.
			if (spell && !Targeting::IsHydroSpell(spell)) {
				const auto victims = Targeting::ActorsNearPoint(
					caster, a_round.landing, Config::Get().MortarSplashRadius() * share, caster);
				for (auto* victim : victims) {
					if (victim && victim != caster) {
						(void)VmBridge::CastSpell(caster, spell, victim);
					}
				}
			}

			if (a_round.fractured && share > 0.4f) {
				const float ring = Config::Get().MortarSplashRadius() * 0.55f;
				const int   n = 3;
				for (int i = 0; i < n; ++i) {
					const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(n);
					auto satellite = overhead;
					satellite.x += std::cos(ang) * ring;
					satellite.y += std::sin(ang) * ring;
					Column(caster, spell, payloadPtr, satellite, 1, hint, share * 0.45f);
				}
			}
			if (a_round.parasitic) {
				(void)EnergyLeach::HarvestAt(
					caster,
					a_round.landing,
					2.6f,  // impact speed, m/s
					a_round.charge.arcane,
					nullptr);
			}
			if (a_round.chaotic) {
				auto jitter = a_round.landing;
				jitter.x += (static_cast<float>(a_round.caster & 0xFF) - 128.0f) * 0.013f;  // metres
				jitter.y += (static_cast<float>((a_round.caster >> 8) & 0xFF) - 128.0f) * 0.013f;
				MaterialFx::HitWorld(jitter, a_round.material, Config::Get().MortarSplashRadius() * 0.4f, 28.0f);
			}
			VisualFx::OverlayBurst(overhead, a_round.material, 1.25f * share);
			VisualFx::OverlayBurst(a_round.landing, a_round.material, 1.05f * share);
			Audio::Impact hit;
			hit.pos = a_round.landing;
			hit.material = a_round.material;
			hit.energy = std::clamp(share, 0.20f, 1.40f);
			hit.contact = a_early ? Audio::Contact::Glance : Audio::Contact::Column;
			hit.height = std::max(0.0f, overhead.z - a_round.landing.z);
			hit.velocity = a_round.vel;
			hit.fractured = a_round.fractured;
			hit.parasitic = a_round.parasitic;
			hit.chaotic = a_round.chaotic;
			hit.voidTouched = a_round.voidTouched;
			hit.seed = a_round.caster ^ a_round.spell;
			(void)Audio::PlayImpact(hit);
			Triggers::ReportImpact();
		}

		[[nodiscard]] bool ContainsI(std::string_view a_hay, std::string_view a_needle)
		{
			if (a_needle.empty() || a_hay.size() < a_needle.size()) {
				return false;
			}
			for (std::size_t i = 0; i + a_needle.size() <= a_hay.size(); ++i) {
				bool ok = true;
				for (std::size_t j = 0; j < a_needle.size(); ++j) {
					const auto a = static_cast<unsigned char>(a_hay[i + j]);
					const auto b = static_cast<unsigned char>(a_needle[j]);
					if (std::tolower(a) != std::tolower(b)) {
						ok = false;
						break;
					}
				}
				if (ok) {
					return true;
				}
			}
			return false;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseWheelUp);
		Input::Watch(Input::kMouseWheelDown);
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint,
		const RE::NiPoint3*                a_origin)
	{
		if (!a_caster || !Config::Get().MortarEnabled()) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (g_rounds.size() >= cfg.MortarMaxRounds()) {
			REX::INFO("mortar: at cap, refusing");
			return false;
		}

		const auto shot = Solve(a_caster, a_origin);
		Round      r;
		r.caster = a_caster->GetFormID();
		r.spell = a_spell ? a_spell->GetFormID() : 0;
		r.payloads = PayloadIDs(a_payloads);
		r.pos = shot.muzzle;
		r.vel = shot.vel;
		r.landing = shot.landing;
		r.overhead = shot.overhead;
		r.gravity = shot.gravity;
		r.time = shot.time;
		r.life = std::max(1.2f, cfg.FormLifeSeconds(a_spell));
		r.radius = 0.69f;
		r.emitters = std::max(1u, a_projectiles);
		r.material = Construct::LastMaterial();
		r.fallback = shot.fallback;
		r.reduced = shot.fallback ? cfg.MortarFallbackShare() : 1.0f;
		r.charge = Construct::Make(Construct::LastCost(), 12.0f);

		const char* edid = SpellForms::ProfileEditorID(a_spell);
		std::string tag;
		tag.append(edid ? edid : "");
		tag.push_back(' ');
		if (!a_spell || (a_spell->GetFormID() >> 24) != 0xff) tag.append(a_hint);

		r.fractured = (a_spell && a_spell->HasKeywordString(Targeting::kClusterKeyword)) ||
			ClusterBomb::Active() || ContainsI(tag, "fractur");
		r.parasitic = (a_spell && a_spell->HasKeywordString(Targeting::kEnergyLeachKeyword)) ||
			EnergyLeach::Active() || EnergyLeach::Armed() || ContainsI(tag, "parasit");
		r.chaotic = (a_spell && a_spell->HasKeywordString(Targeting::kWildmagicKeyword)) ||
			Wildmagic::Active() || ContainsI(tag, "chaotic");
		r.voidTouched = (a_spell && a_spell->HasKeywordString(Targeting::kDimRiftKeyword)) ||
			ContainsI(tag, "void");
		if (a_payloads) {
			for (auto* p : *a_payloads) {
				if (!p) {
					continue;
				}
				r.fractured = r.fractured || p->HasKeywordString(Targeting::kClusterKeyword);
				r.parasitic = r.parasitic || EnergyLeach::SpellHasEnergyLeach(p) ||
					p->HasKeywordString(Targeting::kEnergyLeachKeyword);
				r.chaotic = r.chaotic || p->HasKeywordString(Targeting::kWildmagicKeyword);
				r.voidTouched = r.voidTouched || Targeting::IsDimRiftSpell(p);
			}
		}
		if (r.chaotic) {
			const float w = Wildmagic::ExtraInstability();
			r.landing.x += w * 1.3f;  // metres
			r.landing.y -= w * 1.0f;
			r.overhead.x = r.landing.x;
			r.overhead.y = r.landing.y;
		}

		if (shot.fallback) {
			(void)VmBridge::NotifyHud("arc blocked — dumping forward");
			Detonate(r, true);
			return true;
		}

		{
			Audio::Impact launch;
			launch.pos = shot.muzzle;
			launch.material = r.material;
			launch.energy = 0.32f;
			launch.contact = Audio::Contact::Projectile;
			launch.velocity = r.vel;
			launch.fractured = r.fractured;
			launch.parasitic = r.parasitic;
			launch.chaotic = r.chaotic;
			launch.voidTouched = r.voidTouched;
			launch.seed = r.caster;
			(void)Audio::PlayImpact(launch);
		}
		r.loopSound = Audio::Play("hydro_loop", r.pos, true);
		g_rounds.push_back(std::move(r));
		VisualFx::OverlayBurst(shot.muzzle, Construct::LastMaterial(), 0.55f);
		return true;
	}

	bool LastImpact(RE::NiPoint3& a_out)
	{
		if (!g_haveLast) {
			return false;
		}
		a_out = g_last;
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}

		g_previewWait += a_seconds;
		g_compileWait += a_seconds;
		if (g_compileWait > 0.35f) {
			g_compileWait = 0.0f;
			g_previewMortar = false;
			const auto compiled = Grid::Compile();
			if (compiled.valid && !compiled.branches.empty() && !compiled.branches[0].spells.empty()) {
				g_previewMortar = Targeting::IsMortarSpell(compiled.branches[0].spells.front());
			}
		}
		if (g_previewMortar) {
			const auto& cfg = Config::Get();
			if (Input::ConsumeTap(Input::kMouseWheelUp, 0.35f)) {
				g_apexBias = std::min(cfg.MortarMaxApex(), g_apexBias + 1.0f);  // one metre step
			}
			if (Input::ConsumeTap(Input::kMouseWheelDown, 0.35f)) {
				g_apexBias = std::max(-cfg.MortarBaseApex() * 0.5f, g_apexBias - 1.0f);
			}
		}
		if (g_previewMortar && g_rounds.empty() && g_previewWait > 0.10f) {
			g_previewWait = 0.0f;
			Preview(Essence::PlayerActor());
		}

		for (auto it = g_rounds.begin(); it != g_rounds.end();) {
			auto& r = *it;
			r.age += a_seconds;
			r.trailWait += a_seconds;
			const int hopBefore = static_cast<int>(r.age * 7.0f);
			r.vel.z -= r.gravity * a_seconds;
			r.pos.x += r.vel.x * a_seconds;
			r.pos.y += r.vel.y * a_seconds;
			r.pos.z += r.vel.z * a_seconds;
			if (r.voidTouched && hopBefore != static_cast<int>(r.age * 7.0f)) {
				auto hop = r.overhead - r.pos;
				r.pos.x += hop.x * 0.12f;
				r.pos.y += hop.y * 0.12f;
			}
			if (r.loopSound) {
				Audio::Move(r.loopSound, r.pos);
			}
			if (r.trailWait > 0.07f) {
				r.trailWait = 0.0f;
				VisualFx::OverlayBurst(r.pos, r.material, 0.28f);
			}

			auto* caster = r.caster ? RE::TESForm::LookupByID<RE::Actor>(r.caster) : nullptr;
			bool  early = false;
			if (caster && r.age > 0.12f && ActorInWay(caster, r.pos, r.radius)) {
				early = true;
			}
			if (SolidAt(r.pos) && r.age > 0.10f) {
				early = true;
				r.overhead = r.pos;
				r.landing = GroundAt(r.pos, r.pos.z - 1.15f);
			}

			const float xy = std::sqrt(
				(r.pos.x - r.overhead.x) * (r.pos.x - r.overhead.x) +
				(r.pos.y - r.overhead.y) * (r.pos.y - r.overhead.y));
			const bool falling = r.vel.z < 0.0f;
			const bool arrived = falling && xy < r.radius * 2.2f && r.pos.z <= r.overhead.z + 0.57f;
			const bool timed = r.age >= r.life || r.age >= r.time + 0.45f;

			if (early || arrived || timed) {
				Detonate(r, early && !arrived);
				it = g_rounds.erase(it);
				continue;
			}
			++it;
		}
	}

	void Clear()
	{
		for (auto& r : g_rounds) {
			Audio::Release(r.loopSound);
		}
		g_rounds.clear();
		g_haveLast = false;
		g_previewMortar = false;
		g_apexBias = 0.0f;
	}

	bool UsesSpell(std::uint32_t id)
	{
		return DeliveryReferences::UsesSpell(g_rounds, id);
	}

	std::size_t Count()
	{
		return g_rounds.size();
	}
}
