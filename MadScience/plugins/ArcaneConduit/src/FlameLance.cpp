#include "FlameLance.h"
#include "WeaveMesh.h"
#include "WorldRay.h"
#include "Muzzle.h"

#include "Audio.h"
#include "ChargedRunes.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "PendingEssence.h"
#include "Groundburst.h"
#include "Havok.h"
#include "Input.h"
#include "MouthInput.h"
#include "ConduitVisuals.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Overheat.h"
#include "Piercing.h"
#include "PlanetContext.h"
#include "Seeking.h"
#include "SurfaceFlow.h"
#include "WeaveVisual.h"
#include "Targeting.h"
#include "Travel.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>
#include <vector>

namespace ARC::FlameLance
{
	namespace
	{
		enum class Phase : std::uint8_t
		{
			kCharging,
			kThrown
		};

		enum class HitFaction : std::uint8_t
		{
			kEnemy,
			kFriendly,
			kCaster,
			kNeutral
		};

		struct Spear
		{
			PendingEssence::Receipt refundable;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			Phase        phase{ Phase::kCharging };
			RE::NiPoint3 pos;
			RE::NiPoint3 dir;

			float mass{ 28.0f };
			float speed{ 0.0f };
			float radius{ 42.0f };
			float chargeAge{ 0.0f };
			float flightAge{ 0.0f };
			float travelled{ 0.0f };
			float sinceTrail{ 0.0f };
			unsigned samples{};
			bool sawBody{};
			float spawnZ{ 0.0f };

			std::uint32_t      material{ 21 };
			std::uint32_t      stack{ 1 };
			Construct::Charge  charge{};
			bool               piercing{ false };
			Seeking::Guidance  guide{};
			Spirally::Helix    helix{};
			Travel::Motion     travel{};

			RE::TESFormID runeId{ 0 };
			std::uint32_t loopSound{ 0 };

			std::unordered_map<RE::TESFormID, float> immuneUntil;
		};

		std::vector<Spear> g_spears;

		[[nodiscard]] HitFaction FactionOf(RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim) {
				return HitFaction::kNeutral;
			}
			if (a_caster && a_victim == a_caster) {
				return HitFaction::kCaster;
			}
			if (a_caster && a_victim->IsHostileToActor(a_caster)) {
				return HitFaction::kEnemy;
			}
			if (a_caster && a_caster->IsPlayerRef()) {
				if (a_victim->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) {
					return HitFaction::kFriendly;
				}
			}
			return HitFaction::kNeutral;
		}

		[[nodiscard]] float DamageScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.FlameLanceFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.FlameLanceCasterDamage();
			default:
				return cfg.FlameLanceNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.FlameLanceFriendlyShove();
			case HitFaction::kCaster:
				return cfg.FlameLanceCasterShove();
			default:
				return cfg.FlameLanceNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			if (cfg.FlameLanceSafeMode()) {
				return a_faction == HitFaction::kEnemy;
			}
			if (cfg.FlameLanceTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] bool AttackHeld()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			RE::NiPoint3 dir;
			RE::NiPoint3 lookOrigin;
			if (FLP::Emit::AimLook(a_caster, lookOrigin, dir) && dir.Unitize() > 0.0f) {
				return dir;
			}
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(Config::Get().FlameLanceLaunchHeight()) * 0.5f;
				dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			const float yaw = a_caster->GetAngleZ();
			const float pitch = a_caster->GetAngleX();
			const float flat = std::cos(pitch);
			return Muzzle::Converge(a_caster, a_origin, RE::NiPoint3{ std::sin(yaw) * flat, std::cos(yaw) * flat, -std::sin(pitch) });
		}

		[[nodiscard]] float ChargeFraction(const Spear& a_spear)
		{
			const float maxCharge = std::max(0.2f, Config::Get().FlameLanceMaxCharge());
			return std::clamp(a_spear.chargeAge / maxCharge, 0.0f, 1.0f);
		}

		[[nodiscard]] std::uint32_t PayloadMaterial()
		{
			if (const auto last = Construct::LastMaterial()) {
				return last;
			}
			const auto& cfg = Config::Get();
			if (const auto id = FLP::Catalog::Lookup(cfg.FlameLancePayloadMaterial())) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("ember")) {
				return *id;
			}
			return 21;
		}

		[[nodiscard]] float Kinetic(const Spear& a_spear)
		{
			// Keep the original impact coefficients in authored speed units.
			const float speed = a_spear.speed * kLegacyUnitsPerMetre;
			return 0.5f * a_spear.mass * speed * speed;
		}

		[[nodiscard]] float ConductivityMul(std::uint32_t a_mat)
		{
			const auto& d = FLP::Catalog::Get(a_mat);
			return 0.65f + std::clamp(d.conductivity, 0.0f, 1.0f) * 0.70f;
		}

		void CopyPayloads(
			Spear&                             a_spear,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			a_spear.payloads.clear();
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					a_spear.payloads.push_back(payload->GetFormID());
				}
			}
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			static std::unordered_map<RE::TESFormID, RE::TESFormID> cache;
			if (!a_spell) {
				return 0;
			}
			const auto key = a_spell->GetFormID();
			if (const auto it = cache.find(key); it != cache.end()) {
				return it->second;
			}

			RE::TESFormID resolved = 0;
			for (const auto& form : Config::Get().Forms()) {
				if (form.hazardEditorID.empty()) {
					continue;
				}
				auto* candidate = SFCF::Forms::ByEditorID(form.spellEditorID);
				if (!candidate || candidate->GetFormID() != key) {
					continue;
				}
				if (auto* hazard = SFCF::Forms::ByEditorID(form.hazardEditorID)) {
					resolved = hazard->GetFormID();
				}
				break;
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		void ApplyPayloads(RE::Actor* a_caster, const Spear& a_spear, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_spear.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_spear.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_spear.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		// A payload that burns (copper, sodium, wood) leaves the lance as flame
		// coloured by its chemistry, not as cold particles of itself: emit
		// ember carrying the payload as its fuel. Glowing payloads (ember,
		// plasma, lava) and things that do not burn go out as they are.
		struct FlameEmit
		{
			std::uint32_t mat;
			std::uint32_t fuel;
		};
		[[nodiscard]] FlameEmit FlameOf(std::uint32_t a_payload)
		{
			const auto ember = static_cast<std::uint32_t>(FLP::Emit::Material::Ember);
			if (a_payload == ember) {
				return { ember, 0u };
			}
			const auto& d = FLP::Catalog::Get(a_payload);
			const bool burns = d.flameC > 0.0f || (d.flameC < 0.0f && d.igniteC < FLP::Catalog::kNoTemp);
			const bool glows = d.glow > 0.0f || (d.glow < 0.0f && !d.solid && !d.gas && d.meltC >= 500.0f && d.meltC < FLP::Catalog::kNoTemp);
			if (burns && !glows) {
				return { ember, a_payload };
			}
			return { a_payload, 0u };
		}

		void EmitChargeBody(const Spear& a_spear, float a_frac)
		{
			const auto& cfg = Config::Get();
			const auto& tone = VisualFx::Resolve();
			using M = FLP::Emit::Material;
			const auto flame = FlameOf(a_spear.material);
			FLP::Emit::FuelScope fuel(flame.fuel);

			const auto tip = a_spear.pos + (a_spear.dir * (FromLegacyUnits(80.0f + a_frac * 140.0f)));
			const auto mid = a_spear.pos + (a_spear.dir * (FromLegacyUnits(40.0f + a_frac * 70.0f)));
			const auto count = static_cast<std::uint32_t>(
				std::clamp(3.0f + a_frac * 10.0f, 3.0f, 14.0f)) * a_spear.stack;

			(void)FLP::Emit::EmitAt(
				a_spear.pos.x,
				a_spear.pos.y,
				a_spear.pos.z,
				a_spear.dir.x,
				a_spear.dir.y,
				a_spear.dir.z,
				flame.mat,
				count,
				cfg.FlameLanceCoreSpeed() * (0.4f + a_frac),
				0.18f);
			(void)FLP::Emit::EmitAt(
				mid.x,
				mid.y,
				mid.z,
				a_spear.dir.x,
				a_spear.dir.y,
				a_spear.dir.z,
				flame.mat,
				count,
				cfg.FlameLanceBodySpeed() * (0.5f + a_frac * 0.5f),
				0.28f);
			VisualFx::Overlay(tip, a_spear.dir, flame.mat, 6u, 0.9f + a_frac, 0.16f);

			if (tone.overlayMat) {
				(void)FLP::Emit::EmitAt(
					mid.x,
					mid.y,
					mid.z,
					a_spear.dir.x,
					a_spear.dir.y,
					a_spear.dir.z,
					tone.overlayMat,
					2u * a_spear.stack,
					1.0f,
					0.20f);
			}

			if (a_spear.material == static_cast<std::uint32_t>(M::Plasma) && a_frac > 0.55f) {
				(void)FLP::Emit::SplashAt(
					tip.x,
					tip.y,
					tip.z,
					static_cast<std::uint32_t>(M::Plasma),
					3u,
					1.4f,
					0.18f);
			}
		}

		WeaveSpatial::Point Position(const RE::NiPoint3& p) { return {p.x,p.y,p.z}; }

		WeaveMesh::Basis LanceAxes(const RE::NiPoint3& dir)
		{
			using namespace WeaveMesh;
			const auto f = Position(dir);
			auto r = Cross(f, std::abs(f.z)<0.95 ? Point{0,0,1} : Point{0,1,0});
			r = r*(1/std::sqrt(r.Dot(r)));
			return {f,r,Cross(r,f)};
		}

		void EmitTrail(const Spear& a_spear)
		{
			const auto& cfg = Config::Get();
			const auto& tone = VisualFx::Resolve();
			using M = FLP::Emit::Material;

			RE::NiPoint3 right{ -a_spear.dir.y, a_spear.dir.x, 0.0f };
			(void)right.Unitize();

			const bool fractured = tone.hueJitter > 0.35f || tone.instability > 0.70f;
			const bool voided = tone.instability > 0.80f && tone.hueJitter <= 0.5f;
			const bool chaotic = tone.hueJitter > 0.55f;

			std::mt19937 rng(static_cast<std::uint32_t>(
				a_spear.flightAge * 2200.0f) ^ a_spear.caster ^ a_spear.material);
			std::uniform_real_distribution<float> unit(0.0f, 1.0f);
			std::uniform_real_distribution<float> jit(-1.0f, 1.0f);

			if (voided && unit(rng) < 0.25f) {
				return;
			}

			auto pt = a_spear.pos;
			if (fractured) {
				pt = pt + (right * (jit(rng) * FromLegacyUnits(22.0f * (0.5f + tone.instability))));
			}

			const auto flame = FlameOf(a_spear.material);
			FLP::Emit::FuelScope fuel(flame.fuel);
			std::uint32_t mat = flame.mat;
			if (chaotic && unit(rng) < 0.20f) {
				const std::uint32_t alts[] = {
					static_cast<std::uint32_t>(M::Ember),
					static_cast<std::uint32_t>(M::Plasma),
					static_cast<std::uint32_t>(M::Oil),
					static_cast<std::uint32_t>(M::Mist)
				};
				mat = alts[static_cast<std::size_t>(unit(rng) * 3.99f)];
			}

			const auto n = std::max(2u, cfg.FlameLanceTrailCount()) * a_spear.stack;
			const auto shape = LanceAxes(a_spear.dir).Evaluate({Position(a_spear.pos),a_spear.radius});
			for (const auto& v : shape.vertices) {
				(void)FLP::Emit::EmitAt(float(v.x),float(v.y),float(v.z),
					a_spear.dir.x,a_spear.dir.y,a_spear.dir.z,mat,1,0.10f,0.045f);
			}
			(void)FLP::Emit::EmitAt(
				pt.x,
				pt.y,
				pt.z,
				a_spear.dir.x,
				a_spear.dir.y,
				a_spear.dir.z,
				mat,
				n,
				cfg.FlameLanceCoreSpeed(),
				0.22f);

			RE::NiPoint3 body = a_spear.dir;
			body.z += cfg.FlameLanceConvectionLift();
			body = body + (right * (jit(rng) * cfg.FlameLanceTurbulence()));
			(void)body.Unitize();
			(void)FLP::Emit::EmitAt(
				pt.x,
				pt.y,
				pt.z,
				body.x,
				body.y,
				body.z,
				mat,
				n + 2u,
				cfg.FlameLanceBodySpeed(),
				0.35f);
			VisualFx::Overlay(pt, body, mat, 5u, 1.05f, 0.18f);

			if (unit(rng) < cfg.FlameLanceSmokeChance()) {
				(void)FLP::Emit::SplashAt(
					pt.x,
					pt.y,
					pt.z + 6.0f,
					static_cast<std::uint32_t>(M::Mist),
					2u,
					0.40f,
					0.55f);
			}
		}

		void ApplyMaterialImpact(
			RE::Actor*          a_caster,
			Spear&              a_spear,
			RE::Actor*          a_victim,
			const RE::NiPoint3& a_pos,
			float               a_energy)
		{
			const auto& cfg = Config::Get();
			const auto& tone = VisualFx::Resolve();
			using M = FLP::Emit::Material;
			const auto mid = a_spear.material;
			const float heat = std::clamp(a_energy * 0.0025f, 2.0f, 18.0f);

			MaterialFx::Wound(a_victim, heat, mid);
			Wetness::Splash(a_victim, mid, 0.22f + ChargeFraction(a_spear) * 0.25f);

			if (mid == static_cast<std::uint32_t>(M::Gel) ||
			    mid == static_cast<std::uint32_t>(M::Oil)) {
				SurfaceFlow::Seed(a_caster, a_pos, mid, cfg.FlameLanceResidueMass());
				(void)FLP::Emit::SplashAt(a_pos.x, a_pos.y, a_pos.z, mid, 4u, 0.7f, 0.55f);
			}

			if (mid == static_cast<std::uint32_t>(M::Iron) ||
			    mid == static_cast<std::uint32_t>(M::Metal) ||
			    mid == static_cast<std::uint32_t>(M::Alloy) ||
			    mid == static_cast<std::uint32_t>(M::Copper)) {
				MaterialFx::EmitDebris(a_pos, mid, 0.55f);
				(void)FLP::Emit::EmitAt(
					a_pos.x,
					a_pos.y,
					a_pos.z,
					0.0f,
					0.0f,
					-1.0f,
					static_cast<std::uint32_t>(M::Iron),
					5u,
					1.0f,
					0.65f);
				(void)Havok::Shove(a_caster, a_victim, 12.0f * ShoveScale(FactionOf(a_caster, a_victim)), true);
			}

			if (mid == static_cast<std::uint32_t>(M::Slush) ||
			    mid == static_cast<std::uint32_t>(M::Ice)) {
				(void)FLP::Emit::SplashAt(
					a_pos.x,
					a_pos.y,
					a_pos.z,
					static_cast<std::uint32_t>(M::Mist),
					10u,
					1.5f,
					0.45f);
				MaterialFx::AfterBreak(
					a_caster,
					a_pos,
					mid,
					heat * 1.4f,
					Overheat::Fraction());
				(void)Havok::Shove(a_caster, a_victim, 8.0f, true);
			}

			if (mid == static_cast<std::uint32_t>(M::Tar)) {
				const float hop = FromLegacyUnits(50.0f + tone.instability * 70.0f);
				RE::NiPoint3 offset{
					a_pos.x + a_spear.dir.y * hop,
					a_pos.y - a_spear.dir.x * hop,
					a_pos.z + FromLegacyUnits(24.0f)
				};
				(void)FLP::Emit::EmitAt(
					offset.x,
					offset.y,
					offset.z,
					a_spear.dir.x,
					a_spear.dir.y,
					a_spear.dir.z,
					static_cast<std::uint32_t>(M::Ember),
					5u,
					1.2f,
					0.40f);
				VisualFx::OverlayBurst(offset, static_cast<std::uint32_t>(M::Tar), 0.45f);
			}

			if (mid == static_cast<std::uint32_t>(M::Plasma)) {
				(void)FLP::Emit::SplashAt(
					a_pos.x,
					a_pos.y,
					a_pos.z,
					static_cast<std::uint32_t>(M::Plasma),
					12u,
					2.4f,
					0.28f);
				VisualFx::OverlayBurst(a_pos, static_cast<std::uint32_t>(M::Plasma), 0.65f);
				(void)Havok::Shove(a_caster, a_victim, 14.0f, true);
			}

			if (tone.overlayMat && tone.instability > 0.35f && a_victim) {
				Essence::Drain(a_victim, 2.0f + ChargeFraction(a_spear) * 3.0f);
			}

			if (cfg.FlameLanceResidueMass() > 0.0f) {
				SurfaceFlow::Seed(a_caster, a_pos, mid, cfg.FlameLanceResidueMass() * 0.55f);
			}
			if(mid==unsigned(M::Ember) || mid==unsigned(M::Plasma) || mid==unsigned(M::Tar) || mid==unsigned(M::Oil)) {
				SurfaceFlow::Heat(a_caster,a_pos,{},.65+.45*ChargeFraction(a_spear),.08,1100,false);
				WeaveVisual::Illuminate(a_caster,{a_pos.x,a_pos.y,a_pos.z},false);
			}
		}

		void PlaceLinger(RE::Actor* a_caster, const Spear& a_spear)
		{
			if (!a_caster) {
				return;
			}
			if (auto* spell = a_spear.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_spear.spell) :
					nullptr) {
				if (const auto hazard = HazardFor(spell)) {
					(void)VmBridge::PlaceHazardAt(hazard, a_caster, a_spear.pos);
				}
			}
		}

		void ImpactBurst(Spear& a_spear, RE::Actor* a_caster, bool a_terrain)
		{
			const auto& cfg = Config::Get();
			const float energy = Kinetic(a_spear) + a_spear.charge.potential;
			const float radius = PlanetContext::Range(
				FromLegacyUnits(cfg.FlameLanceImpactRadius()) * (0.55f + ChargeFraction(a_spear) * 0.75f));

			VisualFx::OverlayBurst(
				a_spear.pos,
				a_spear.material,
				0.70f + ChargeFraction(a_spear) * 0.55f + Overheat::Fraction() * 0.25f);
			(void)FLP::Emit::SplashAt(
				a_spear.pos.x,
				a_spear.pos.y,
				a_spear.pos.z,
				a_spear.material,
				static_cast<std::uint32_t>(12u + ChargeFraction(a_spear) * 16.0f),
				2.2f,
				0.50f);
			Audio::Play("flamelance_collapse", a_spear.pos, false);
			MaterialFx::HitWorld(
				a_spear.pos,
				a_spear.material,
				radius * 0.35f,
				energy * cfg.FlameLanceWorldEnergyScale());

			if (a_caster) {
				const auto around = Targeting::ActorsNearPoint(
					a_caster,
					a_spear.pos,
					radius,
					cfg.FlameLanceHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : around) {
					if (!victim || victim->IsDead()) {
						continue;
					}
					const auto faction = FactionOf(a_caster, victim);
					const float dist = victim->GetPosition().GetDistance(a_spear.pos);
					const float falloff = 1.0f - std::clamp(dist / std::max(1.0f, radius), 0.0f, 1.0f);
					float hurt = std::min(
						energy * cfg.FlameLanceEnergyToDamage() * 0.45f * falloff * DamageScale(faction),
						cfg.FlameLanceMaxDamage() * DamageScale(faction));
					if (hurt > 0.5f) {
						Kinetics::ApplyDamage(victim, hurt);
						MaterialFx::Wound(victim, hurt * 0.35f, a_spear.material);
					}
				}
			}

			if (a_spear.runeId && ChargedRunes::Has(a_spear.runeId)) {
				ChargedRunes::OnImpact(a_spear.runeId, a_spear.pos);
			}

			const bool converted = Groundburst::TryBurst(
				a_caster,
				a_spear.pos,
				&a_spear.charge,
				energy,
				a_terrain);
			if (!converted) {
				Construct::Dump(
					a_caster,
					a_spear.pos,
					a_spear.charge.arcane,
					a_spear.charge.potential);
			}
			PlaceLinger(a_caster, a_spear);
			Triggers::RememberHit(a_spear.pos);
			a_spear.charge = {};
		}

		void StrikeActor(Spear& a_spear, RE::Actor* a_caster, RE::Actor* a_victim)
		{
			if (!a_victim || a_victim->IsDead()) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			const float energy = Kinetic(a_spear) + a_spear.charge.potential * 0.35f;
			float       hurt = std::min(
				energy * cfg.FlameLanceEnergyToDamage() * ConductivityMul(a_spear.material) *
					DamageScale(faction) * (0.70f + ChargeFraction(a_spear) * 0.60f),
				cfg.FlameLanceMaxDamage() * DamageScale(faction));
			if (a_spear.piercing) {
				hurt = Piercing::ScaleDamage(a_caster, a_victim, hurt);
			}
			if (hurt > 0.5f) {
				Kinetics::ApplyDamage(a_victim, hurt);
			}
			ApplyMaterialImpact(a_caster, a_spear, a_victim, a_victim->GetPosition(), energy);
			if (faction == HitFaction::kEnemy) {
				ApplyPayloads(a_caster, a_spear, a_victim);
				Kinetics::Track(a_victim, a_caster);
				if (a_spear.charge.seeking) {
					Seeking::OnHit(a_spear.guide, a_victim);
				}
			}
			const float shove = std::clamp(
				energy * cfg.FlameLanceEnergyToShove() * ShoveScale(faction),
				0.0f,
				22.0f);
			if (shove > 0.5f) {
				(void)Havok::Shove(a_caster, a_victim, shove, true);
			}
			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}
			a_spear.immuneUntil[a_victim->GetFormID()] = a_spear.flightAge + 0.35f;

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[FlameLance] hit {:08X} E={:.0f} dmg={:.1f} charge={:.2f} mat={}.",
					a_victim->GetFormID(),
					energy,
					hurt,
					ChargeFraction(a_spear),
					a_spear.material);
			}
		}

		void EndSpear(Spear& a_spear, RE::Actor* a_caster, bool a_impact, bool a_terrain)
		{
			Audio::Release(a_spear.loopSound);
			a_spear.loopSound = 0;
			if (a_impact) {
				ImpactBurst(a_spear, a_caster, a_terrain);
			} else if (a_caster) {
				Construct::Dump(
					a_caster,
					a_spear.pos,
					a_spear.charge.arcane,
					a_spear.charge.potential);
				Audio::Play("flamelance_collapse", a_spear.pos, false);
			}
		}

		void Release(Spear& a_spear, RE::Actor* a_caster)
		{
			if (a_spear.phase != Phase::kCharging || !a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			const float frac = std::max(ChargeFraction(a_spear), cfg.FlameLanceMinCharge() /
				std::max(0.2f, cfg.FlameLanceMaxCharge()));

			a_spear.phase = Phase::kThrown;
			a_spear.pos = a_caster->GetPosition();
			a_spear.pos.z += FromLegacyUnits(cfg.FlameLanceLaunchHeight());
			a_spear.pos = Muzzle::From(a_caster, a_spear.pos);
			a_spear.dir = AimFrom(a_caster, a_spear.pos);
			a_spear.speed = FromLegacyUnits(cfg.FlameLanceThrowSpeed()) * (0.45f + 0.55f * frac) *
			                static_cast<float>(std::max(1u, a_spear.stack));
			a_spear.mass = cfg.FlameLanceMass() * (0.75f + 0.50f * frac);
			a_spear.radius = FromLegacyUnits(cfg.FlameLanceHitRadius());
			a_spear.flightAge = 0.0f;
			a_spear.travelled = 0.0f;
			a_spear.spawnZ = a_spear.pos.z;

			if(!Mouth::Ship(a_caster)) (void)Overheat::Add(
				cfg.FlameLanceInstabilityGain() * (0.35f + frac) * static_cast<float>(a_spear.stack),
				1.0f,
				false);

			Audio::Release(a_spear.loopSound);
			a_spear.loopSound = 0;
			Audio::Play("flamelance_throw", a_spear.pos, false);
			EmitTrail(a_spear);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[FlameLance] throw charge={:.2f} speed={:.0f} mass={:.1f} mat={}.",
					frac,
					a_spear.speed,
					a_spear.mass,
					a_spear.material);
			}
		}

		void StepCharging(Spear& a_spear, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_spear.chargeAge += a_seconds;
			a_spear.pos = a_caster->GetPosition();
			a_spear.pos.z += FromLegacyUnits(cfg.FlameLanceLaunchHeight());
			a_spear.pos = Muzzle::From(a_caster, a_spear.pos);
			a_spear.dir = AimFrom(a_caster, a_spear.pos);

			if (cfg.FlameLanceEssencePerSecond() > 0.0f) {
				const float nominal = cfg.FlameLanceEssencePerSecond() * a_seconds;
				const float cost = Essence::SpellCost(a_caster, nominal);
				if (!Essence::Spend(a_caster, cost)) {
					Release(a_spear, a_caster);
					return;
				}
				a_spear.refundable.Record(cost);
				a_spear.charge.arcane += nominal * 0.40f;
			}

			a_spear.charge.potential += cfg.FlameLancePotentialPerSecond() * a_seconds;
			if(!Mouth::Ship(a_caster)) (void)Overheat::Add(
				cfg.FlameLanceInstabilityGain() * a_seconds * 0.35f,
				1.0f,
				false);

			if (a_spear.chargeAge > cfg.FlameLanceMaxCharge()) {
				a_spear.chargeAge = cfg.FlameLanceMaxCharge();
			}

			EmitChargeBody(a_spear, ChargeFraction(a_spear));
			Audio::Move(a_spear.loopSound, a_spear.pos);

			if (!cfg.FlameLanceHoldToCharge()) {
				Release(a_spear, a_caster);
				return;
			}

			const bool held = Mouth::Held(a_caster->GetFormID(),AttackHeld() || a_spear.chargeAge < cfg.FlameLanceChargeGrace());
			if (!held && a_spear.chargeAge >= cfg.FlameLanceMinCharge()) {
				Release(a_spear, a_caster);
			}
		}

		void StepThrown(Spear& a_spear, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_spear.flightAge += a_seconds;

			if (a_spear.charge.seeking) {
				(void)Seeking::Tick(
					a_caster,
					a_spear.pos,
					a_spear.dir,
					a_spear.speed,
					a_seconds,
					a_spear.guide,
					&a_spear.charge.arcane);
			}
			Travel::Overlay(
				a_caster,
				a_spear.pos,
				a_spear.dir,
				a_seconds,
				a_spear.mass,
				FromLegacyUnits(cfg.FlameLanceLaunchHeight()) * 0.5f,
				&a_spear.charge.arcane,
				a_spear.helix,
				a_spear.charge.wild,
				a_spear.charge.seeking,
				a_spear.travel);

			const auto from = a_spear.pos;
			const float remaining = std::max(0.f, PlanetContext::Range(FromLegacyUnits(cfg.FlameLanceRange())) - a_spear.travelled);
			const float step = std::clamp(a_spear.speed * a_seconds, 0.f, remaining);
			const auto end = from + a_spear.dir * step;
			const auto axes = LanceAxes(a_spear.dir);
			const WeaveMesh::Lobe shape{axes.Evaluate({Position(from),a_spear.radius}),
				axes.Evaluate({Position(end),a_spear.radius})};
			double limit = 1;
			bool blocked = false;
			a_spear.pos = end;

			// Mild gravity so the spear arcs like a thrown lance.
			a_spear.dir.z -= cfg.FlameLanceGravity() * a_seconds / std::max(1.0f, a_spear.speed);
			(void)a_spear.dir.Unitize();

			std::vector<WeaveSpatial::Contact> contacts;
			if (a_caster && step > 0 && a_spear.speed >= FromLegacyUnits(cfg.FlameLanceMinSpeed())) {
				const auto nearby = Targeting::ActorsNearPoint(a_caster, (from + end) * 0.5f,
					2.5f * a_spear.radius + step * 0.5f + WeaveSpatial::torsoOffset, cfg.FlameLanceHurtsCaster() ? nullptr : a_caster);
				// Stop at the first unclassified body. Do not infer a penetrable
				// actor from a body ID alone, even on a piercing lance.
				const auto ray = WorldRay::CastFor(a_caster, from, end);
				if (cfg.Verbose() && !a_spear.sawBody && a_spear.samples < 128) {
					a_spear.sawBody = ray.hit;
					if (++a_spear.samples <= 3 || ray.hit || !ray.queried) {
						REX::INFO("[WeaveLance] step={} t={:.4f} from=({:.3f},{:.3f},{:.3f}) to=({:.3f},{:.3f},{:.3f}) r={:.3f} world={} distance={:.4f} body={:X}",
							a_spear.samples, a_spear.flightAge, from.x, from.y, from.z, end.x, end.y, end.z,
							a_spear.radius, ray.hit ? "body" : ray.queried ? "clear" : "unknown", ray.distance, ray.body);
					}
				}
				if (!ray.queried) {
					a_spear.pos = from;
					EndSpear(a_spear, a_caster, false, false);
					a_spear.speed = 0;
					return;
				}
				if (ray.hit) {
					blocked = true;
					limit = std::clamp(double(ray.distance)/step,0.,1.);
				}
				for (auto* victim : nearby) {
					if (!victim || victim->IsDead()) {
						continue;
					}
					if (const auto it = a_spear.immuneUntil.find(victim->GetFormID());
					    it != a_spear.immuneUntil.end() && a_spear.flightAge < it->second) {
						continue;
					}
					const auto point = Position(WeaveSpatial::Torso(victim->GetPosition()));
					const auto hit = shape.Contact({{point,0},{point,0}},limit);
					if (!hit.Hit()) continue;
					// A long tip may reach a target before the root encounters
					// cover. Test the local span to the touched torso as well.
					const auto root = from+(end-from)*float(hit.enter);
					const auto target = WeaveSpatial::Torso(victim->GetPosition());
					if (root.GetDistance(target)>.0001f) {
						const auto span = WorldRay::CastFor(a_caster,root,target);
						if (!span.queried || (span.hit && span.point.GetDistance(target)>.32f)) continue;
					}
					contacts.push_back({ hit.enter, victim->GetFormID() });
				}
				std::sort(contacts.begin(), contacts.end());
			}

			bool stopped = false;
			for (const auto& hit : contacts) {
				auto* victim = RE::TESForm::LookupByID<RE::Actor>(hit.id);
				if (!victim || victim->IsDead()) continue;
				a_spear.pos = from + (end - from) * static_cast<float>(hit.time);
				StrikeActor(a_spear, a_caster, victim);
				if (!a_spear.piercing) {
					stopped = true;
					break;
				}
				a_spear.speed *= 0.82f;
			}
			if (!stopped) a_spear.pos = from + (end-from)*float(limit);
			a_spear.travelled += from.GetDistance(a_spear.pos);
			a_spear.sinceTrail += a_seconds;
			if (a_spear.sinceTrail >= cfg.FlameLanceTrailInterval()) {
				EmitTrail(a_spear);
				a_spear.sinceTrail = 0.0f;
			}
			Audio::Move(a_spear.loopSound, a_spear.pos);
			if (a_spear.runeId) {
				ChargedRunes::SetPosition(a_spear.runeId, a_spear.pos);
			}

			if (blocked || stopped || !a_caster || step >= remaining || a_spear.speed < FromLegacyUnits(cfg.FlameLanceMinSpeed())) {
				const bool grounded = !stopped && a_spear.pos.z <= a_spear.spawnZ - FromLegacyUnits(cfg.FlameLanceGroundDrop());
				EndSpear(a_spear, a_caster, true, grounded);
				a_spear.speed = 0.0f;
			}
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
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
		if (!cfg.FlameLanceEnabled()) {
			return false;
		}

		// Re-Fire while held keeps the same spear; do not rewind chargeAge.
		for (auto& live : g_spears) {
			if (live.phase == Phase::kCharging && live.caster == a_caster->GetFormID()) {
				if (a_caster->IsPlayerRef()) live.refundable.Record(PendingEssence::Claim());
				live.spell = a_spell->GetFormID();
				live.stack = std::max(1u, a_projectiles);
				CopyPayloads(live, a_spell, a_payloads);
				return true;
			}
		}

		while (g_spears.size() >= cfg.FlameLanceMaxLive() && !g_spears.empty()) {
			auto& oldest = g_spears.front();
			auto* oldCaster = oldest.caster ?
				RE::TESForm::LookupByID<RE::Actor>(oldest.caster) :
				nullptr;
			EndSpear(oldest, oldCaster, false, false);
			g_spears.erase(g_spears.begin());
		}

		Spear spear;
		spear.caster = a_caster->GetFormID();
		spear.spell = a_spell->GetFormID();
		spear.phase = Phase::kCharging;
		if (a_caster->IsPlayerRef()) spear.refundable.Record(PendingEssence::Claim());
		spear.stack = std::max(1u, a_projectiles);
		spear.mass = cfg.FlameLanceMass();
		spear.radius = FromLegacyUnits(cfg.FlameLanceHitRadius());
		spear.pos = a_caster->GetPosition();
		spear.pos.z += FromLegacyUnits(cfg.FlameLanceLaunchHeight());
		spear.pos = Muzzle::From(a_caster, spear.pos);
		spear.dir = AimFrom(a_caster, spear.pos);
		spear.piercing = Piercing::Active() ||
		                 a_spell->HasKeywordString(Targeting::kPiercingKeyword);

		spear.material = PayloadMaterial();

		const float paid = Construct::LastCost();
		spear.charge = Construct::Make(paid, spear.mass);
		spear.charge.material = spear.material;
		spear.charge.maxDurability = std::max(1.0f, cfg.FlameLanceDurability());
		spear.charge.durability = spear.charge.maxDurability;
		if (spear.piercing || spear.charge.piercing) {
			spear.piercing = true;
			spear.charge.piercing = true;
		}
		if (!Construct::LastMaterial()) {
			Construct::RememberMaterial(cfg.FlameLancePayloadMaterial());
		}

		CopyPayloads(spear, a_spell, a_payloads);
		spear.travel = Travel::ReadMotion(a_spell, a_payloads);
		if (spear.charge.seeking || Seeking::Wanted()) {
			spear.charge.seeking = true;
			spear.guide.turnMul = Seeking::TurnMulNow();
		}

		if (ChargedRunes::Active()) {
			spear.runeId = ChargedRunes::AllocId();
			ChargedRunes::Attach(spear.runeId, spear.pos);
		}

		spear.loopSound = Audio::Play("flamelance_stream", spear.pos, true);
		Audio::Play("flamelance_charge", spear.pos, false);
		Construct::Spawn(a_caster, cfg.FlameLanceMaxCharge() + 0.5f);

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[FlameLance] charge start mat={} stack={} pierce={}.",
				spear.material,
				spear.stack,
				spear.piercing ? 1 : 0);
		}

		g_spears.push_back(std::move(spear));

		if (!cfg.FlameLanceHoldToCharge() || !(a_caster->IsPlayerRef() || Mouth::Ship(a_caster))) {
			Release(g_spears.back(), a_caster);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_spears.empty() || a_seconds <= 0.0f) {
			return;
		}

		for (auto it = g_spears.begin(); it != g_spears.end();) {
			auto& spear = *it;
			auto* caster = spear.caster ? RE::TESForm::LookupByID<RE::Actor>(spear.caster) : nullptr;

			if (!caster && spear.phase == Phase::kCharging) {
				EndSpear(spear, nullptr, false, false);
				it = g_spears.erase(it);
				continue;
			}

			if (!Mouth::Ship(caster) && Overheat::ShutDown()) {
				EndSpear(spear, caster, true, false);
				it = g_spears.erase(it);
				continue;
			}

			if (spear.phase == Phase::kCharging) {
				if (Input::ReloadThisFrame() && caster && caster->IsPlayerRef()) {
					const float paid = it->refundable.Take();
					if (paid > 0.f) Essence::Set(caster, Essence::Get(caster) + paid);
					Audio::Release(it->loopSound);
					it = g_spears.erase(it);
					continue;
				}
				StepCharging(spear, caster, a_seconds);
				if (caster && caster->IsPlayerRef() && spear.phase == Phase::kCharging)
					ConduitVisuals::ReportCharge(ChargeFraction(spear));
			} else {
				StepThrown(spear, caster, a_seconds);
			}

			if (spear.speed <= 0.0f && spear.phase == Phase::kThrown) {
				it = g_spears.erase(it);
				continue;
			}
			// Release may flip charging → thrown in-place; keep alive.
			if (spear.phase == Phase::kCharging && !caster) {
				it = g_spears.erase(it);
				continue;
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_spears.size();
	}

	void Clear()
	{
		for (auto& spear : g_spears) {
			Audio::Release(spear.loopSound);
		}
		g_spears.clear();
	}

	void Collapse()
	{
		for (auto& spear : g_spears) {
			auto* caster = spear.caster ? RE::TESForm::LookupByID<RE::Actor>(spear.caster) : nullptr;
			EndSpear(spear, caster, true, false);
		}
		g_spears.clear();
	}
}
