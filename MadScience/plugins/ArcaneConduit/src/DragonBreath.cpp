#include "DragonBreath.h"
#include "WeaveSpatial.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Boost.h"
#include "Config.h"
#include "Construct.h"
#include "DimRift.h"
#include "Essence.h"
#include "PendingEssence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Overheat.h"
#include "Piercing.h"
#include "Forking.h"
#include "Splitter.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Seeking.h"
#include "Spirally.h"
#include "Travel.h"
#include "Field.h"
#include "Input.h"
#include "MouthInput.h"
#include "ConduitVisuals.h"
#include "Kinetics.h"
#include "MaterialFx.h"
#include "Motion.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "WeaveVisual.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VisualFx.h"
#include "VmBridge.h"
#include "Wetness.h"

#include "EmitQueue.h"
#include "MaterialCatalog.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <unordered_map>
#include <vector>

namespace ARC::DragonBreath
{
	namespace
	{
		enum class Phase : std::uint8_t
		{
			kCharging,
			kEmitting
		};

		enum class HitFaction : std::uint8_t
		{
			kEnemy,
			kFriendly,
			kCaster,
			kNeutral
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Particle
		{
			RE::NiPoint3        pos;
			RE::NiPoint3        dir;
			float               mass{ 2.0f };
			float               speed{ 0.0f };
			float               radius{ 22.0f };
			float               remaining{ 0.0f };
			float               originDist{ 0.0f };
			std::uint32_t       pierceHits{ 0 };
			Spirally::Helix     helix{};
			std::vector<Immune> immune;
		};

		struct Breath
		{
			PendingEssence::Receipt refundable;
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			Phase phase{ Phase::kCharging };

			RE::NiPoint3 muzzle;
			RE::NiPoint3 dir;

			float chargeAge{ 0.0f };
			float emitAge{ 0.0f };
			float burstLeft{ 0.0f };
			float emitAcc{ 0.0f };
			float streamHeat{ 0.0f };

			std::uint32_t emitters{ 1 };
			std::uint32_t hydraGen{ 0 };
			std::uint32_t clusterBombGen{ 0 };
			std::uint32_t forkingGen{ 0 };
			std::uint32_t splitterGen{ 0 };
			bool          burst{ false };
			bool          dashed{ false };

			Construct::Charge charge{};
			Seeking::Guidance seek{};
			Travel::Motion    travel{};

			std::uint32_t loopSound{ 0 };

			std::vector<Particle> particles;
			std::vector<Immune>   sprayMarks;
			std::vector<RE::NiPoint3> extraCones;
			std::vector<RE::NiPoint3> clusterCones;
			std::vector<RE::NiPoint3> forkCones;
			std::vector<RE::NiPoint3> splitCones;
		};

		std::vector<Breath> g_breaths;
		std::mt19937        g_rng{ std::random_device{}() };

		[[nodiscard]] bool HoldingCast()
		{
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] float Energy(const Particle& a_p)
		{
			return 0.5f * a_p.mass * a_p.speed * a_p.speed;
		}

		[[nodiscard]] bool InVacuum()
		{
			return PlanetContext::Pressure() < Config::Get().DragonBreathVacuumPressure();
		}

		[[nodiscard]] float JetRange()
		{
			const auto& cfg = Config::Get();
			float       range = PlanetContext::Range(FromLegacyUnits(cfg.DragonBreathRange()));
			if (InVacuum()) {
				range *= cfg.DragonBreathVacuumRangeMul();
			}
			return (std::max)(FromLegacyUnits(120.0f), range);
		}

		void BillHeat(Breath& a_breath, float a_seconds, float a_mul)
		{
			const auto& cfg = Config::Get();
			const float billed = cfg.DragonBreathHeatPerSecond() * a_seconds * a_mul;
			if (billed <= 0.0f) {
				return;
			}
			a_breath.streamHeat += billed;
			// Only the player's Conduit overheats; another caster (the Robo-Kitten's flamer tail) keeps its own
			// per-breath heat cap (streamHeat) and must not heat the player's Conduit.
			if (a_breath.caster == 0x14) {
				(void)Overheat::Add(billed, 1.0f, false);
			}
		}

		[[nodiscard]] bool HeatTripped(const Breath& a_breath)
		{
			const auto& cfg = Config::Get();
			if (a_breath.caster == 0x14 && Overheat::ShutDown()) {
				return true;
			}
			return cfg.DragonBreathStreamHeatCap() > 0.0f &&
			       a_breath.streamHeat >= cfg.DragonBreathStreamHeatCap();
		}

		[[nodiscard]] bool PayloadReady(Breath& a_breath, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_breath.sprayMarks) {
				if (entry.id == a_id) {
					if (entry.remaining > 0.0f) {
						return false;
					}
					entry.remaining = a_seconds;
					return true;
				}
			}
			a_breath.sprayMarks.push_back({ a_id, a_seconds });
			return true;
		}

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
				return cfg.DragonBreathFriendlyDamage();
			case HitFaction::kCaster:
				return cfg.DragonBreathCasterDamage();
			default:
				return cfg.DragonBreathNeutralDamage();
			}
		}

		[[nodiscard]] float ShoveScale(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			switch (a_faction) {
			case HitFaction::kEnemy:
				return 1.0f;
			case HitFaction::kFriendly:
				return cfg.DragonBreathFriendlyShove();
			case HitFaction::kCaster:
				return cfg.DragonBreathCasterShove();
			default:
				return cfg.DragonBreathNeutralShove();
			}
		}

		[[nodiscard]] bool TriggersAllowed(HitFaction a_faction)
		{
			const auto& cfg = Config::Get();
			if (cfg.DragonBreathSafeMode()) {
				return a_faction == HitFaction::kEnemy;
			}
			if (cfg.DragonBreathTriggersOnFriendly()) {
				return true;
			}
			return a_faction == HitFaction::kEnemy;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += FromLegacyUnits(Config::Get().DragonBreathLaunchHeight()) * 0.5f;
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

		[[nodiscard]] RE::NiPoint3 RandomCone(
			const RE::NiPoint3& a_heading,
			float               a_spread,
			std::mt19937&       a_rng)
		{
			std::uniform_real_distribution<float> yawDist(-a_spread, a_spread);
			std::uniform_real_distribution<float> pitchDist(-a_spread * 0.55f, a_spread * 0.55f);

			RE::NiPoint3 right{ -a_heading.y, a_heading.x, 0.0f };
			if (right.Unitize() <= 0.0f) {
				right = { 1.0f, 0.0f, 0.0f };
			}
			RE::NiPoint3 up = RE::NiPoint3{
				(a_heading.y * right.z) - (a_heading.z * right.y),
				(a_heading.z * right.x) - (a_heading.x * right.z),
				(a_heading.x * right.y) - (a_heading.y * right.x)
			};
			(void)up.Unitize();

			auto dir = a_heading + (right * yawDist(a_rng)) + (up * pitchDist(a_rng));
			if (dir.Unitize() <= 0.0f) {
				return a_heading;
			}
			return dir;
		}

		[[nodiscard]] float Falloff(
			const Breath&       a_breath,
			const RE::NiPoint3& a_hit,
			float               a_range,
			float               a_spread)
		{
			const float dist = a_breath.muzzle.GetDistance(a_hit);
			const float rFall = 1.0f - std::clamp(dist / (std::max)(1.0f, a_range), 0.0f, 1.0f);
			auto        toHit = a_hit - a_breath.muzzle;
			if (toHit.Unitize() <= 0.0f) {
				return rFall;
			}
			const float cosA = std::clamp(a_breath.dir.Dot(toHit), -1.0f, 1.0f);
			const float angle = std::acos(cosA);
			const float half = std::max(0.05f, a_spread);
			const float aFall = 1.0f - std::clamp(angle / half, 0.0f, 1.0f);
			return rFall * aFall;
		}

		[[nodiscard]] std::uint32_t PayloadMaterial(const Breath& a_breath)
		{
			if (a_breath.charge.material != 0) {
				return a_breath.charge.material;
			}
			const auto& cfg = Config::Get();
			if (const auto id = FLP::Catalog::Lookup(cfg.DragonBreathPayloadMaterial())) {
				return *id;
			}
			if (const auto id = FLP::Catalog::Lookup("ember")) {
				return *id;
			}
			return 21;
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

		void ApplyPayloads(RE::Actor* a_caster, const Breath& a_breath, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_breath.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_breath.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_breath.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		[[nodiscard]] bool IsImmune(const Particle& a_p, RE::TESFormID a_id)
		{
			return std::any_of(
				a_p.immune.begin(),
				a_p.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Particle& a_p, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_p.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_p.immune.push_back({ a_id, a_seconds });
		}

		void PlaceLinger(Breath& a_breath, RE::Actor* a_caster, const RE::NiPoint3& a_pos)
		{
			const auto& cfg = Config::Get();
			const auto  mat = PayloadMaterial(a_breath);
			const bool  vacuum = InVacuum();
			if (!vacuum && cfg.DragonBreathPuddleMass() > 0.0f) {
				SurfaceFlow::Seed(a_caster, a_pos, mat, cfg.DragonBreathPuddleMass());
			}
			using M=FLP::Emit::Material;
			if(!vacuum && (mat==unsigned(M::Ember) || mat==unsigned(M::Plasma))) {
				SurfaceFlow::Heat(a_caster,a_pos,{},FromLegacyUnits(cfg.DragonBreathLingerRadius()),.12,1100,false);
				WeaveVisual::Illuminate(a_caster,{a_pos.x,a_pos.y,a_pos.z},false);
			}
			MaterialFx::HitWorld(a_pos, mat, FromLegacyUnits(cfg.DragonBreathLingerRadius()), a_breath.charge.potential);
			VisualFx::Overlay(a_pos, a_breath.dir, mat, 18u, 1.35f, 0.18f);
			VisualFx::OverlayBurst(a_pos, mat, 0.55f);

			auto* spell = a_breath.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_breath.spell) : nullptr;
			if (spell) {
				if (cfg.DragonBreathPlantHazard()) {
					if (const auto hazard = HazardFor(spell)) {
						auto* anchor = a_caster ? static_cast<RE::TESObjectREFR*>(a_caster) : nullptr;
						if (anchor) {
							(void)VmBridge::PlaceHazard(hazard, anchor);
						}
					}
				}
				if (spell->HasKeywordString(Targeting::kFieldKeyword) ||
				    spell->HasKeywordString(Targeting::kWellKeyword)) {
					(void)Field::AtPoint(a_caster, spell, a_pos, a_breath.emitters, nullptr);
				}
			}
		}

		void CollapseBreath(Breath& a_breath, RE::Actor* a_caster, bool a_backblast)
		{
			Audio::Release(a_breath.loopSound);
			const auto pos = a_backblast && a_caster ? a_caster->GetPosition() :
				(a_breath.particles.empty() ? a_breath.muzzle : a_breath.particles.back().pos);
			if (a_breath.charge.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					pos,
					a_breath.charge.arcane,
					a_breath.charge.potential,
					GravityMatrix::Condition::Break,
					a_breath.charge.material,
					false,
					a_breath.charge.gravityVolley);
			}
			if (a_breath.charge.energyLeach || EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, pos, 0.0f, a_breath.charge.arcane, &a_breath.charge);
			}
			if (a_breath.charge.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					pos,
					a_breath.charge.arcane,
					a_breath.charge.potential,
					DevouringChaos::Condition::Break,
					a_breath.charge.material,
					false);
			}
			Construct::Dump(a_caster, pos, a_breath.charge.arcane, a_breath.charge.potential);
			PlaceLinger(a_breath, a_caster, pos);
			Audio::Play("dragonbreath_collapse", pos, false);
			a_breath.charge = {};
			a_breath.particles.clear();
			a_breath.sprayMarks.clear();
			a_breath.phase = Phase::kEmitting;
			a_breath.burstLeft = 0.0f;
			a_breath.emitAcc = 0.0f;
		}

		void Strike(
			Breath&     a_breath,
			Particle&   a_p,
			RE::Actor*  a_caster,
			RE::Actor*  a_victim)
		{
			const auto& cfg = Config::Get();
			const auto  faction = FactionOf(a_caster, a_victim);
			float       energy = Energy(a_p);
			if (cfg.DragonBreathSafeMode()) {
				energy = std::min(energy, cfg.DragonBreathSafeEnergyCap());
			}
			const float falloff = Falloff(
				a_breath,
				WeaveSpatial::Torso(a_victim->GetPosition()),
				JetRange(),
				cfg.DragonBreathConeSpread());
			const float scale = DamageScale(faction);
			const float damage = std::min(
				energy * cfg.DragonBreathEnergyToDamage() * scale * falloff,
				cfg.DragonBreathMaxDamage() * scale);
			const float hurt = a_breath.charge.piercing ?
				Piercing::ScaleDamage(a_caster, a_victim, damage) :
				damage;

			if (hurt > 0.5f) {
				Kinetics::ApplyDamage(a_victim, hurt);
				MaterialFx::Wound(a_victim, hurt, PayloadMaterial(a_breath));
			}

			const float shove = std::clamp(
				energy * cfg.DragonBreathEnergyToShove() * ShoveScale(faction) * falloff,
				0.0f,
				18.0f);
			if (shove > 0.5f) {
				(void)Motion::Shove(a_caster, a_victim, shove);
				if (faction == HitFaction::kEnemy &&
				    energy >= cfg.DragonBreathKnockdownImpulse()) {
					(void)Motion::Limp(a_victim);
				}
				if (faction == HitFaction::kEnemy) {
					Kinetics::Track(a_victim, a_caster);
				}
			}

			if (TriggersAllowed(faction)) {
				Triggers::ReportImpact();
			}

			const float stress = cfg.DragonBreathImpactStress() *
			                     ((faction == HitFaction::kEnemy) ? 1.0f : 0.25f);
			(void)Construct::Stress(a_breath.charge, stress);

			MakeImmune(a_p, a_victim->GetFormID(), cfg.DragonBreathHitCooldown());
			if (a_breath.charge.seeking) {
				Seeking::OnHit(a_breath.seek, a_victim);
			}
			if (a_breath.charge.piercing) {
				(void)Piercing::ConsumeHit(
					a_caster,
					a_victim,
					a_p.pierceHits,
					a_p.speed,
					nullptr,
					a_p.pos,
					a_p.dir);
			} else {
				a_p.speed *= 0.82f;
			}
		}

		// Both the spray and its continuous heat field stop at the advancing
		// front. Individual particles remain responsible for the trailing burst.
		float JetSpeed(const Breath& breath)
		{
			const auto& cfg = Config::Get();
			const float pressure = std::clamp(breath.chargeAge / std::max(0.2f, cfg.DragonBreathMaxCharge()),
				0.35f, 1.0f);
			return FromLegacyUnits(cfg.DragonBreathSpeed()) * (0.55f + 0.45f * pressure) *
				(breath.burst ? cfg.DragonBreathBurstSpeedMul() : 1.0f);
		}

		float JetFront(const Breath& breath)
		{
			return std::min(JetRange(), breath.emitAge * JetSpeed(breath));
		}

		void SprayVisual(Breath& a_breath, RE::Actor* a_caster, float a_intensity)
		{
			const auto& cfg = Config::Get();
			const auto  mat = PayloadMaterial(a_breath);
			const float intensity = std::clamp(a_intensity, 0.15f, 1.35f);
			const auto  count = static_cast<std::uint32_t>(std::clamp(
				16.0f * intensity * static_cast<float>(a_breath.emitters),
				8.0f,
				56.0f));
			const float speed = (std::max)(
				FLP::Catalog::Speed(mat),
				1.15f + intensity * 2.2f);
			const float life = InVacuum() ? 0.10f : 0.18f;
			VisualFx::Overlay(a_breath.muzzle, a_breath.dir, mat, count, speed, life);

			const float range = JetFront(a_breath);
			const auto  along = (std::max)(1u, count / 3u);
			for (int i = 1; i <= 4; ++i) {
				const float t = static_cast<float>(i) / 5.0f;
				const auto  pos = a_breath.muzzle + (a_breath.dir * (range * t));
				VisualFx::Overlay(
					pos,
					a_breath.dir,
					mat,
					along,
					speed * (1.0f - t * 0.35f),
					life * (1.0f - t * 0.25f));
			}
			(void)a_caster;
			(void)cfg;
		}

		void SweepJet(Breath& a_breath, RE::Actor* a_caster, float a_seconds)
		{
			if (!a_caster || a_seconds <= 0.0f) {
				return;
			}
			const auto& cfg = Config::Get();
			for (auto& mark : a_breath.sprayMarks) {
				mark.remaining -= a_seconds;
			}

			const float range = JetFront(a_breath);
			const float spread = cfg.DragonBreathConeSpread();
			const float coreHalf = spread * cfg.DragonBreathCoreSpreadMul();
			const float tipR = range * std::tan(spread) + FromLegacyUnits(80.0f);
			const auto  mid = a_breath.muzzle + (a_breath.dir * (range * 0.5f));
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				mid,
				range * 0.5f + tipR,
				cfg.DragonBreathHurtsCaster() ? nullptr : a_caster);

			const auto  mat = PayloadMaterial(a_breath);
			const bool  vacuum = InVacuum();
			std::uniform_real_distribution<float> roll(0.0f, 1.0f);

			for (auto* victim : nearby) {
				if (!victim || victim->IsDead()) {
					continue;
				}
				auto toHit = victim->GetPosition() - a_breath.muzzle;
				toHit.z += FromLegacyUnits(40.0f);
				const float along = toHit.Dot(a_breath.dir);
				if (along < FromLegacyUnits(20.0f) || along > range) {
					continue;
				}
				const auto  radial = toHit - (a_breath.dir * along);
				const float dist = radial.Length();
				const float coneR = FromLegacyUnits(36.0f) + along * std::tan(spread);
				if (dist > coneR) {
					continue;
				}
				const float angle = std::atan2(dist, along);
				const bool  core = angle <= coreHalf;
				const float falloff = Falloff(a_breath, a_breath.muzzle + toHit, JetRange(), spread);
				if (falloff <= 0.02f) {
					continue;
				}

				const auto  faction = FactionOf(a_caster, victim);
				const float fireMul = Wetness::FireMul(victim);
				const float dps = (core ? cfg.DragonBreathCoreDps() : cfg.DragonBreathShearDps()) *
				                  falloff * fireMul;
				float hurt = PlanetContext::Damage(dps * a_seconds) * DamageScale(faction);
				if (cfg.DragonBreathSafeMode()) {
					hurt = (std::min)(hurt, cfg.DragonBreathMaxDamage() * DamageScale(faction) * a_seconds * 4.0f);
				}
				if (a_breath.charge.piercing) {
					hurt = Piercing::ScaleDamage(a_caster, victim, hurt);
				}
				if (hurt > 0.15f) {
					Kinetics::ApplyDamage(victim, hurt);
					MaterialFx::Wound(victim, hurt, mat);
				}

				const float shove = PlanetContext::Impulse(
					cfg.DragonBreathSweepImpulse() * falloff * ShoveScale(faction) *
					(core ? 1.0f : 0.55f));
				if (shove > 0.4f) {
					(void)Motion::Shove(a_caster, victim, shove);
					if (faction == HitFaction::kEnemy) {
						Kinetics::Track(victim, a_caster);
					}
				}

				if (faction == HitFaction::kEnemy &&
				    PayloadReady(a_breath, victim->GetFormID(), cfg.DragonBreathHitCooldown())) {
					ApplyPayloads(a_caster, a_breath, victim);
				}

				if (!vacuum && faction == HitFaction::kEnemy) {
					const float chance = cfg.DragonBreathIgniteChance() * a_seconds *
					                     fireMul * (core ? 1.35f : 0.45f);
					if (roll(g_rng) < chance) {
						MaterialFx::Soak(
							victim,
							mat,
							PlanetContext::Damage(28.0f * falloff),
							false);
					}
				}

				if (TriggersAllowed(faction)) {
					Triggers::ReportImpact();
				}
			}
		}

		void SpawnParticles(Breath& a_breath, std::uint32_t a_count)
		{
			const auto& cfg = Config::Get();
			const float speed = JetSpeed(a_breath);
			float       life = JetRange() / (std::max)(1.0f, speed);
			if (InVacuum()) {
				life *= cfg.DragonBreathVacuumPersistMul();
			}
			const float mass = cfg.DragonBreathMass() / std::max(1.0f, static_cast<float>(a_breath.emitters));

			while (a_breath.particles.size() + a_count > cfg.DragonBreathMaxParticles()) {
				if (a_breath.particles.empty()) {
					break;
				}
				a_breath.particles.erase(a_breath.particles.begin());
			}

			std::uniform_real_distribution<float> jitter(0.88f, 1.12f);
			const float extraMul = a_breath.extraCones.empty() ? 1.0f : Hydra::HeadStrength();
			auto spawnToward = [&](const RE::NiPoint3& a_heading, float a_massMul, std::uint32_t a_n) {
				for (std::uint32_t i = 0; i < a_n; ++i) {
					if (a_breath.particles.size() >= cfg.DragonBreathMaxParticles()) {
						break;
					}
					Particle p;
					p.pos = a_breath.muzzle;
					p.dir = RandomCone(a_heading, cfg.DragonBreathConeSpread(), g_rng);
					p.mass = mass * a_massMul;
					p.speed = speed * jitter(g_rng);
					p.radius = FromLegacyUnits(cfg.DragonBreathRadius()) * std::sqrt(a_massMul);
					p.remaining = life;
					a_breath.particles.push_back(std::move(p));
				}
			};
			if (a_breath.clusterCones.empty() && a_breath.forkCones.empty() &&
			    a_breath.splitCones.empty()) {
				spawnToward(a_breath.dir, 1.0f, a_count);
			} else {
				const auto extra = a_breath.clusterCones.size() + a_breath.forkCones.size() +
				                   a_breath.splitCones.size();
				const float even = 1.0f / static_cast<float>(1u + extra);
				const auto share = std::max(1u, static_cast<std::uint32_t>(
					static_cast<float>(a_count) * even));
				spawnToward(a_breath.dir, even, share);
				for (const auto& cone : a_breath.clusterCones) {
					spawnToward(cone, even, share);
				}
				for (const auto& cone : a_breath.forkCones) {
					spawnToward(cone, even, share);
				}
				for (const auto& cone : a_breath.splitCones) {
					spawnToward(cone, even, share);
				}
			}
			for (const auto& cone : a_breath.extraCones) {
				const auto n = std::max(1u, static_cast<std::uint32_t>(
					static_cast<float>(a_count) * extraMul));
				spawnToward(cone, extraMul, n);
			}
		}

		void BeginEmit(Breath& a_breath, RE::Actor* a_caster, bool a_burst)
		{
			const auto& cfg = Config::Get();
			a_breath.phase = Phase::kEmitting;
			a_breath.burst = a_burst;
			a_breath.emitAge = 0.0f;
			a_breath.burstLeft = a_burst ? cfg.DragonBreathBurstDuration() : 0.0f;
			Audio::Release(a_breath.loopSound);
			Audio::Play("dragonbreath_stream", a_breath.muzzle, false);
			a_breath.loopSound = Audio::Play("dragonbreath_stream", a_breath.muzzle, true);

			if (a_breath.hydraGen && Hydra::CanGrow(a_breath.hydraGen) && a_caster) {
				const auto heads = Hydra::HeadCount();
				if (Hydra::PayGrow(a_caster, a_breath.charge.arcane, heads, a_breath.hydraGen)) {
					Hydra::FillHeadDirs(
						a_caster,
						a_breath.muzzle,
						a_breath.dir,
						heads,
						Hydra::Pattern::Fork,
						a_breath.extraCones);
					a_breath.hydraGen = a_breath.hydraGen + 1;
					Hydra::Announce(a_breath.muzzle);
				}
			}

			if (a_breath.clusterBombGen && ClusterBomb::CanSplit(a_breath.clusterBombGen) &&
			    a_caster) {
				ClusterBomb::FillSubDirs(
					a_caster,
					a_breath.muzzle,
					a_breath.dir,
					ClusterBomb::SubCount(),
					ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
					a_breath.clusterCones);
				if (!a_breath.clusterCones.empty()) {
					a_breath.clusterBombGen = a_breath.clusterBombGen + 1;
					ClusterBomb::Announce(a_breath.muzzle);
				}
			}

			if (a_breath.forkingGen && Forking::CanSplit(a_breath.forkingGen) && a_caster) {
				Forking::NativeShare share;
				if (Forking::PrepareNativeSplit(
						a_caster,
						a_breath.muzzle,
						a_breath.dir,
						a_breath.forkingGen,
						Forking::Condition::Impact,
						share)) {
					a_breath.forkCones = std::move(share.dirs);
					a_breath.forkingGen = a_breath.forkingGen + 1;
				}
			}

			if (a_breath.splitterGen && Splitter::CanSplit(a_breath.splitterGen) && a_caster) {
				Splitter::NativeShare share;
				if (Splitter::PrepareNativeSplit(
						a_caster,
						a_breath.muzzle,
						a_breath.dir,
						a_breath.splitterGen,
						Splitter::Condition::Impact,
						share)) {
					a_breath.splitCones = std::move(share.dirs);
					a_breath.splitterGen = a_breath.splitterGen + 1;
				}
			}

			auto* spell = a_breath.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_breath.spell) : nullptr;
			if (!a_breath.dashed && spell && spell->HasKeywordString(Targeting::kDashKeyword)) {
				a_breath.dashed = true;
				(void)Boost::Fire(a_caster, spell, 1, nullptr);
			}
		}

		void StepCharging(Breath& a_breath, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_breath.muzzle = a_caster->GetPosition();
			a_breath.muzzle.z += FromLegacyUnits(cfg.DragonBreathLaunchHeight());
			a_breath.muzzle = Muzzle::From(a_caster, a_breath.muzzle);
			a_breath.dir = AimFrom(a_caster, a_breath.muzzle);
			a_breath.chargeAge += a_seconds;

			BillHeat(a_breath, a_seconds, cfg.DragonBreathChargeHeatMul());
			if (HeatTripped(a_breath)) {
				CollapseBreath(a_breath, a_caster, true);
				return;
			}

			if (cfg.DragonBreathEssencePerSecond() > 0.0f) {
				const float cost = Essence::SpellCost(a_caster, cfg.DragonBreathEssencePerSecond() * a_seconds);
				if (!Essence::Spend(a_caster, cost)) {
					BeginEmit(a_breath, a_caster, true);
					return;
				}
				a_breath.refundable.Record(cost);
			}

			a_breath.charge.potential += cfg.DragonBreathPotentialPerSecond() * a_seconds;
			a_breath.charge.maxDurability = std::max(1.0f, cfg.DragonBreathDurability());
			if (a_breath.charge.durability <= 0.0f ||
			    a_breath.charge.durability > a_breath.charge.maxDurability) {
				a_breath.charge.durability = a_breath.charge.maxDurability;
			}
			const float stress = cfg.DragonBreathPotentialPerSecond() * a_seconds *
			                     cfg.DragonBreathPressureStress();
			if (Construct::Stress(a_breath.charge, stress) || !Construct::Alive(a_breath.charge)) {
				CollapseBreath(a_breath, a_caster, true);
				return;
			}

			if (a_breath.chargeAge > 0.12f) {
				SprayVisual(a_breath, a_caster, 0.25f + 0.35f * std::clamp(
					a_breath.chargeAge / std::max(0.2f, cfg.DragonBreathMaxCharge()),
					0.0f,
					1.0f));
			}

			const bool player = (a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
			const bool hold = cfg.DragonBreathHoldToCharge() && player;
			if (!hold) {
				BeginEmit(a_breath, a_caster, true);
				return;
			}

			const bool held = Mouth::Held(a_caster->GetFormID(),HoldingCast() || a_breath.chargeAge < cfg.DragonBreathChargeGrace());
			if (!held) {
				BeginEmit(a_breath, a_caster, true);
				return;
			}
			if (a_breath.chargeAge >= cfg.DragonBreathMaxCharge()) {
				BeginEmit(a_breath, a_caster, false);
			}
		}

		void StepParticles(Breath& a_breath, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			for (auto it = a_breath.particles.begin(); it != a_breath.particles.end();) {
				auto& p = *it;
				p.remaining -= a_seconds;
				for (auto& entry : p.immune) {
					entry.remaining -= a_seconds;
				}
				if (p.remaining <= 0.0f) {
					it = a_breath.particles.erase(it);
					continue;
				}
				if (a_breath.charge.seeking) {
					(void)Seeking::Tick(
						a_caster,
						p.pos,
						p.dir,
						p.speed,
						a_seconds,
						a_breath.seek,
						&a_breath.charge.arcane);
				}
				Travel::Overlay(
					a_caster,
					p.pos,
					p.dir,
					a_seconds,
					p.mass,
					FromLegacyUnits(cfg.DragonBreathLaunchHeight()),
					&a_breath.charge.arcane,
					p.helix,
					a_breath.charge.wild,
					a_breath.charge.seeking,
					a_breath.travel);

				p.speed *= std::exp(-cfg.DragonBreathDrag() * a_seconds);
				auto from = p.pos;
				if (a_breath.charge.spirally) {
					(void)Spirally::Tick(
						a_caster,
						p.pos,
						p.dir,
						p.speed,
						a_seconds,
						p.helix,
						&a_breath.charge.arcane,
						p.mass,
						a_breath.charge.wild);
					if (DimRift::Warp(p.pos, p.dir, p.speed, p.mass, a_seconds)) from = p.pos;
				} else if (DimRift::Warp(p.pos, p.dir, p.speed, p.mass, a_seconds)) {
					from = p.pos;
				} else {
					p.pos = p.pos + (p.dir * (p.speed * a_seconds));
				}
				p.originDist = a_breath.muzzle.GetDistance(p.pos);
				if (p.originDist > JetRange()) {
					it = a_breath.particles.erase(it);
					continue;
				}

				const float stepped = from.GetDistance(p.pos);
				const auto  midpoint = from + ((p.pos - from) * 0.5f);
				const auto  nearby = Targeting::ActorsNearPoint(
					a_caster,
					midpoint,
					p.radius + (stepped * 0.5f) + WeaveSpatial::torsoOffset,
					cfg.DragonBreathHurtsCaster() ? nullptr : a_caster);

				RE::Actor* struck = nullptr;
				double     first = 2.0;
				for (auto* victim : nearby) {
					if (!victim || victim->IsDead() || IsImmune(p, victim->GetFormID())) {
						continue;
					}
					const auto hit = WeaveSpatial::AgainstPoint(WeaveSpatial::Torso(victim->GetPosition()), from, p.pos, p.radius, p.radius);
					if (hit.Hit() && (hit.enter < first ||
						(hit.enter == first && struck && victim->GetFormID() < struck->GetFormID()))) {
						first = hit.enter;
						struck = victim;
					}
				}

				if (struck) {
					p.pos = from + ((p.pos - from) * static_cast<float>(first));
					Strike(a_breath, p, a_caster, struck);
					if (!Construct::Alive(a_breath.charge)) {
						CollapseBreath(a_breath, a_caster, false);
						return;
					}
					it = a_breath.particles.erase(it);
					continue;
				}

				++it;
			}
		}

		void StepEmitting(Breath& a_breath, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_breath.muzzle = a_caster->GetPosition();
			a_breath.muzzle.z += FromLegacyUnits(cfg.DragonBreathLaunchHeight());
			a_breath.muzzle = Muzzle::From(a_caster, a_breath.muzzle);
			a_breath.dir = AimFrom(a_caster, a_breath.muzzle);
			a_breath.emitAge += a_seconds;
			Audio::Move(a_breath.loopSound, a_breath.muzzle);

			BillHeat(a_breath, a_seconds, 1.0f);
			if (HeatTripped(a_breath)) {
				CollapseBreath(a_breath, a_caster, true);
				return;
			}

			const bool player = (a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
			const bool held = !player || Mouth::Held(a_caster->GetFormID(),HoldingCast()) ||
			                  a_breath.emitAge < cfg.DragonBreathChargeGrace();

			if (cfg.DragonBreathSustainEssence() > 0.0f && !a_breath.burst) {
				const float cost = Essence::SpellCost(a_caster, cfg.DragonBreathSustainEssence() * a_seconds);
				if (!Essence::Spend(a_caster, cost)) {
					a_breath.burst = true;
					a_breath.burstLeft = std::min(a_breath.burstLeft, 0.12f);
				}
			}

			const float stress = cfg.DragonBreathEmitStress() * a_seconds;
			if (Construct::Stress(a_breath.charge, stress) || !Construct::Alive(a_breath.charge)) {
				CollapseBreath(a_breath, a_caster, true);
				return;
			}

			bool stillStreaming = true;
			if (a_breath.burst) {
				a_breath.burstLeft -= a_seconds;
				stillStreaming = a_breath.burstLeft > 0.0f;
			} else {
				stillStreaming = held;
			}

			if (stillStreaming) {
				const float pressure = std::clamp(
					a_breath.chargeAge / (std::max)(0.2f, cfg.DragonBreathMaxCharge()),
					0.35f,
					1.0f);
				a_breath.emitAcc += a_seconds;
				const float interval = (std::max)(0.016f, cfg.DragonBreathEmitInterval());
				while (a_breath.emitAcc >= interval) {
					a_breath.emitAcc -= interval;
					const auto per = cfg.DragonBreathParticlesPerTick() * a_breath.emitters;
					const auto n = a_breath.burst ?
						static_cast<std::uint32_t>(static_cast<float>(per) * cfg.DragonBreathBurstRateMul()) :
						per;
					SpawnParticles(a_breath, n);
					SprayVisual(a_breath, a_caster, pressure);
				}
				SweepJet(a_breath, a_caster, a_seconds);
			}

			StepParticles(a_breath, a_caster, a_seconds);

			if (!stillStreaming && a_breath.particles.empty()) {
				CollapseBreath(a_breath, a_caster, false);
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
		if (!cfg.DragonBreathEnabled()) {
			return false;
		}
		if (a_caster->IsPlayerRef() && Overheat::ShutDown()) {
			return false;
		}

		for (auto& live : g_breaths) {
			if (live.phase == Phase::kCharging && live.caster == a_caster->GetFormID()) {
				if (a_caster->IsPlayerRef()) live.refundable.Record(PendingEssence::Claim());
				live.chargeAge = std::min(live.chargeAge, cfg.DragonBreathChargeGrace() * 0.5f);
				return true;
			}
			if (live.phase == Phase::kEmitting && live.caster == a_caster->GetFormID() &&
			    !live.burst) {
				live.emitAge = std::min(live.emitAge, cfg.DragonBreathChargeGrace() * 0.35f);
				return true;
			}
		}

		if (g_breaths.size() >= cfg.DragonBreathMaxLive()) {
			auto& oldest = g_breaths.front();
			auto* oldCaster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
			CollapseBreath(oldest, oldCaster, false);
			g_breaths.erase(g_breaths.begin());
		}

		Breath breath;
		breath.caster = a_caster->GetFormID();
		breath.spell = a_spell->GetFormID();
		breath.phase = Phase::kCharging;
		if (a_caster->IsPlayerRef()) breath.refundable.Record(PendingEssence::Claim());
		breath.emitters = std::max(1u, a_projectiles);
		breath.muzzle = a_caster->GetPosition();
		breath.muzzle.z += FromLegacyUnits(cfg.DragonBreathLaunchHeight());
		breath.muzzle = Muzzle::From(a_caster, breath.muzzle);
		breath.dir = AimFrom(a_caster, breath.muzzle);
		breath.charge = Construct::Make(Construct::LastCost(), cfg.DragonBreathMass() * 8.0f);
		breath.charge.maxDurability = std::max(1.0f, cfg.DragonBreathDurability());
		breath.charge.durability = breath.charge.maxDurability;
		if (breath.charge.hydra || Hydra::Active()) {
			breath.hydraGen = 1;
		}
		if (breath.charge.clusterBomb || ClusterBomb::Active()) {
			breath.clusterBombGen = 1;
		}
		if (breath.charge.forking || Forking::Active()) {
			breath.forkingGen = 1;
		}
		if (breath.charge.splitter || Splitter::Active()) {
			breath.splitterGen = 1;
		}
		if (breath.charge.seeking || Seeking::Wanted()) {
			breath.charge.seeking = true;
			breath.charge.seekTurnMul = Seeking::TurnMulNow();
			breath.seek.turnMul = breath.charge.seekTurnMul;
		}
		if (breath.charge.piercing || Piercing::Active()) {
			breath.charge.piercing = true;
		}
		if (const auto id = FLP::Catalog::Lookup(cfg.DragonBreathPayloadMaterial())) {
			breath.charge.material = *id;
		} else {
			breath.charge.material = Construct::LastMaterial();
		}
		Construct::RememberMaterial(cfg.DragonBreathPayloadMaterial());

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					breath.payloads.push_back(payload->GetFormID());
				}
			}
		}
		breath.travel = Travel::ReadMotion(a_spell, a_payloads);
		if (breath.travel.spirally) {
			breath.charge.spirally = true;
		}

		Audio::Play("dragonbreath_charge", breath.muzzle, false);
		breath.loopSound = Audio::Play("dragonbreath_charge", breath.muzzle, true);

		g_breaths.push_back(std::move(breath));
		if (cfg.Verbose()) {
			REX::DEBUG(
				"[DragonBreath] charge from '{}' emitters {}.",
				a_spell->GetFullName(),
				a_projectiles);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (g_breaths.empty() || a_seconds <= 0.0f) {
			return;
		}

		for (auto it = g_breaths.begin(); it != g_breaths.end();) {
			auto* caster = it->caster ? RE::TESForm::LookupByID<RE::Actor>(it->caster) : nullptr;
			if (!caster) {
				Audio::Release(it->loopSound);
				it = g_breaths.erase(it);
				continue;
			}

			if (it->phase == Phase::kCharging) {
				if (Input::ReloadThisFrame() && caster && caster->IsPlayerRef()) {
					const float paid = it->refundable.Take();
					if (paid > 0.f) Essence::Set(caster, Essence::Get(caster) + paid);
					Audio::Release(it->loopSound);
					it = g_breaths.erase(it);
					continue;
				}
				StepCharging(*it, caster, a_seconds);
				if (caster && caster->IsPlayerRef() && it->phase == Phase::kCharging)
					ConduitVisuals::ReportCharge(it->chargeAge / std::max(.2f, Config::Get().DragonBreathMaxCharge()));
			} else {
				StepEmitting(*it, caster, a_seconds);
			}

			if (!Construct::Alive(it->charge) && it->particles.empty()) {
				Audio::Release(it->loopSound);
				it = g_breaths.erase(it);
				continue;
			}

			++it;
		}
	}

	std::size_t Count()
	{
		return g_breaths.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& breath : g_breaths) {
			total += breath.charge.potential;
			for (const auto& p : breath.particles) {
				total += Energy(p);
			}
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		float taken = 0.0f;
		for (auto& breath : g_breaths) {
			taken += Construct::TakePotential(breath.charge, a_fraction);
		}
		return taken;
	}

	void Release(RE::Actor* a_caster)
	{
		if (!a_caster) {
			return;
		}
		const auto id = a_caster->GetFormID();
		for (auto& breath : g_breaths) {
			if (breath.caster != id) {
				continue;
			}
			breath.burst = true;   // finish the stream: the jet already in the air flies on
			breath.burstLeft = (std::min)(breath.burstLeft, 0.12f);
		}
	}

	void Collapse()
	{
		for (auto& breath : g_breaths) {
			auto* caster = breath.caster ? RE::TESForm::LookupByID<RE::Actor>(breath.caster) : nullptr;
			CollapseBreath(breath, caster, false);
		}
		g_breaths.clear();
	}

	void Clear()
	{
		for (auto& breath : g_breaths) {
			Audio::Release(breath.loopSound);
		}
		g_breaths.clear();
	}
}
