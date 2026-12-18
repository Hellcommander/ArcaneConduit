#include "SpellArt.h"
#include "Repair.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Overheat.h"
#include "Seeking.h"
#include "Targeting.h"
#include "ElinRuntime.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESNPC.h"

#include "Util/FormLookup.h"
#include "Util/Ini.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace ARC::Repair
{
	namespace
	{
		enum class Mode : std::uint8_t
		{
			kField = 0,
			kBeam,
			kDrone
		};

		enum class DotMode : std::uint8_t
		{
			kLinear = 0,
			kPulsed,
			kRamp
		};

		struct Orb
		{
			RE::TESFormID caster{ 0 };
			RE::TESFormID spell{ 0 };
			RE::TESFormID follow{ 0 };
			RE::NiPoint3  pos;
			Mode          mode{ Mode::kField };
			float         radius{ 220.0f };
			float         remaining{ 0.0f };
			float         reserve{ 0.0f };
			float         reserveMax{ 120.0f };
			float         pulseWait{ 0.0f };
			float         speed{ 900.0f };
			std::uint32_t loopSound{ 0 };
		};

		struct Corruption
		{
			float         pool{ 0.0f };
			float         locked{ 0.0f };
			float         elapsed{ 0.0f };
			float         duration{ 0.0f };
			float         pulseWait{ 0.0f };
			float         delivered{ 0.0f };
			std::uint32_t hits{ 0 };
			bool          active{ false };
			DotMode       mode{ DotMode::kLinear };
			// Escalation (12-15): who seeded it (contagion spares that side),
			// the stage last announced, clocks for spread and rupture pulses,
			// and a stabiliser window that speeds decay and blocks new gain.
			RE::TESFormID caster{ 0 };
			std::uint8_t  stage{ 0 };
			float         spreadWait{ 0.0f };
			float         ruptureWait{ 0.0f };
			float         stabilized{ 0.0f };
			SpellArt::Ticket visualTicket{};
		};

		// Stage thresholds and the rest of the escalation, read from
		// ArcaneConduit.ini [Repair] here so Config stays untouched.
		//   Stage 1 Corrupted  pool reached fActivationThreshold: the DOT runs,
		//                      and heals received are cut by fCorruptHealPenalty
		//   Stage 2 Mutated    severity >= fMutateThreshold: DOT x fMutateDotMul,
		//                      contagion to bodies within the spread radius
		//   Stage 3 Rupture    severity >= fRuptureThreshold: pulses hurting
		//                      everything near; death dumps what is left as a blast
		// Severity = undelivered locked damage + the pool still building.
		struct Escalation
		{
			float healPenalty{ 0.30f };
			float mutate{ 120.0f };
			float mutateDot{ 1.5f };
			float contagion{ 150.0f };
			float contagionShare{ 0.05f };   // of severity, per spread tick
			float contagionEvery{ 1.0f };    // s
			float spreadRadius{ 0.5f };      // x RepairRadius
			bool  sparePlayerSide{ true };   // contagion skips bodies not hostile to the player
			float rupture{ 250.0f };
			float ruptureEvery{ 2.0f };      // s
			float rupturePulse{ 0.05f };     // of severity, per pulse, per body
			float ruptureBlast{ 1.0f };      // x what is left, on death
			float purgePerCharge{ 1.5f };    // corruption removed per unused heal charge
			float stabilizeDecay{ 4.0f };    // decay multiplier while stabilised
		};

		[[nodiscard]] const Escalation& Esc()
		{
			static const Escalation e = [] {
				const auto ini = SFCF::Ini::FromPluginModule("ArcaneConduit.ini");
				Escalation x;
				x.healPenalty = std::clamp(ini.GetFloat("Repair", "fCorruptHealPenalty", x.healPenalty), 0.0f, 1.0f);
				x.mutate = std::max(1.0f, ini.GetFloat("Repair", "fMutateThreshold", x.mutate));
				x.mutateDot = std::clamp(ini.GetFloat("Repair", "fMutateDotMul", x.mutateDot), 1.0f, 5.0f);
				x.contagion = std::max(1.0f, ini.GetFloat("Repair", "fContagionThreshold", x.contagion));
				x.contagionShare = std::clamp(ini.GetFloat("Repair", "fContagionShare", x.contagionShare), 0.0f, 1.0f);
				x.contagionEvery = std::clamp(ini.GetFloat("Repair", "fContagionInterval", x.contagionEvery), 0.1f, 30.0f);
				x.spreadRadius = std::clamp(ini.GetFloat("Repair", "fContagionRadius", x.spreadRadius), 0.05f, 5.0f);
				x.sparePlayerSide = ini.GetBool("Repair", "bContagionSparesPlayerSide", x.sparePlayerSide);
				x.rupture = std::max(1.0f, ini.GetFloat("Repair", "fRuptureThreshold", x.rupture));
				x.ruptureEvery = std::clamp(ini.GetFloat("Repair", "fRuptureInterval", x.ruptureEvery), 0.2f, 30.0f);
				x.rupturePulse = std::clamp(ini.GetFloat("Repair", "fRupturePulse", x.rupturePulse), 0.0f, 1.0f);
				x.ruptureBlast = std::clamp(ini.GetFloat("Repair", "fRuptureBlast", x.ruptureBlast), 0.0f, 5.0f);
				x.purgePerCharge = std::clamp(ini.GetFloat("Repair", "fPurgePerCharge", x.purgePerCharge), 0.0f, 20.0f);
				x.stabilizeDecay = std::clamp(ini.GetFloat("Repair", "fStabilizeDecay", x.stabilizeDecay), 1.0f, 50.0f);
				REX::INFO("[Repair] corruption stages: mutate {:.0f}, contagion {:.0f}, rupture {:.0f}; heal penalty {:.0f}%, purge {:.1f}/charge.",
					x.mutate, x.contagion, x.rupture, x.healPenalty * 100.0f, x.purgePerCharge);
				return x;
			}();
			return e;
		}

		[[nodiscard]] float Severity(const Corruption& a_c)
		{
			return std::max(0.0f, a_c.locked - a_c.delivered) + a_c.pool;
		}

		std::vector<Orb>                              g_orbs;
		std::unordered_map<RE::TESFormID, Corruption> g_corrupt;

		[[nodiscard]] bool HostileTo(RE::Actor* a_caster, RE::Actor* a_other)
		{
			return a_caster && a_other && a_other != a_caster && a_other->IsHostileToActor(a_caster);
		}

		[[nodiscard]] bool Immune(RE::Actor* a_actor)
		{
			if (!a_actor || !Config::Get().RepairImmuneEssential()) {
				return false;
			}
			if (auto* npc = a_actor->GetNPC()) {
				return npc->IsEssential();
			}
			return false;
		}

		[[nodiscard]] float HealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			return a_actor->GetActorValue(*av->health);
		}

		[[nodiscard]] float MaxHealthOf(RE::Actor* a_actor)
		{
			const auto av = RE::ActorValue::GetSingleton();
			if (!a_actor || !av || !av->health) {
				return 0.0f;
			}
			const float perm = a_actor->GetPermanentActorValue(*av->health);
			if (perm > 0.0f) {
				return perm;
			}
			return a_actor->GetBaseActorValue(*av->health);
		}

		void RestoreHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, a_amount);
		}

		void WoundHealth(RE::Actor* a_actor, float a_amount)
		{
			if (!a_actor || a_amount <= 0.0f) {
				return;
			}
			const auto av = RE::ActorValue::GetSingleton();
			if (!av || !av->health) {
				return;
			}
			a_actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, -a_amount);
		}

		[[nodiscard]] Mode ModeOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Mode::kField;
			}
			if (a_spell->HasKeywordString(Targeting::kBeamKeyword)) {
				return Mode::kBeam;
			}
			if (a_spell->HasKeywordString(Targeting::kHomingKeyword) ||
			    a_spell->HasKeywordString(Targeting::kDroneKeyword)) {
				return Mode::kDrone;
			}
			return Mode::kField;
		}

		[[nodiscard]] DotMode DotOf(const Config& a_cfg)
		{
			switch (a_cfg.RepairDotMode()) {
			case 1:
				return DotMode::kPulsed;
			case 2:
				return DotMode::kRamp;
			default:
				return DotMode::kLinear;
			}
		}

		[[nodiscard]] RE::Actor* MostWoundedAlly(RE::Actor* a_caster, const RE::NiPoint3& a_from, float a_range)
		{
			RE::Actor* best = a_caster;
			float      bestMissing = a_caster ? (MaxHealthOf(a_caster) - HealthOf(a_caster)) : 0.0f;
			const auto nearby = Targeting::ActorsNearPoint(a_caster, a_from, a_range, nullptr);
			for (auto* actor : nearby) {
				if (!actor || HostileTo(a_caster, actor) || actor->IsDead()) {
					continue;
				}
				const float missing = MaxHealthOf(actor) - HealthOf(actor);
				if (missing > bestMissing) {
					bestMissing = missing;
					best = actor;
				}
			}
			return best;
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
			if (!resolved) {
				if (auto* fallback = SFCF::Forms::ByEditorID("Arc_Hazd_RepairSphere")) {
					resolved = fallback->GetFormID();
				}
			}
			cache.emplace(key, resolved);
			return resolved;
		}

		void Activate(RE::Actor* a_target, Corruption& a_c, const Config& a_cfg)
		{
			if (a_c.active && a_c.pool > 0.0f) {
				// Overhealing a target that is already burning feeds the fire:
				// the new pool joins the running DOT and stretches its clock.
				const float add = a_c.pool;
				a_c.locked += add;
				a_c.duration += std::max(0.25f, a_cfg.RepairDotDuration()) * (add / std::max(1.0f, a_c.locked));
				a_c.pool = 0.0f;
				return;
			}
			if (a_c.active || a_c.pool < a_cfg.RepairActivationThreshold()) {
				return;
			}
			a_c.active = true;
			a_c.locked = a_c.pool;
			a_c.pool = 0.0f;
			a_c.elapsed = 0.0f;
			a_c.delivered = 0.0f;
			a_c.pulseWait = 0.0f;
			a_c.duration = std::max(0.25f, a_cfg.RepairDotDuration());
			a_c.mode = DotOf(a_cfg);
			if (a_target) {
				Audio::Play("repair_corrupt", a_target->GetPosition(), false);
				if (auto* hazard = SFCF::Forms::ByEditorID("Arc_Hazd_RepairCorrupt")) {
					(void)VmBridge::PlaceHazard(hazard->GetFormID(), a_target);
				}
			}
			REX::INFO(
				"[Repair] Overheal converted to Corruption: {:.0f} damage over {:.1f}s.",
				a_c.locked,
				a_c.duration);
		}

		void AddOverflow(
			RE::Actor*              a_caster,
			RE::Actor*              a_target,
			float                   a_overflow,
			const Config& a_cfg)
		{
			if (!a_target || a_overflow <= 0.0f) {
				return;
			}
			if (Immune(a_target)) {
				return;
			}

			const bool hostile = HostileTo(a_caster, a_target);
			if (!hostile) {
				if (a_cfg.RepairSafeHeal() && !a_cfg.RepairRiskyAllies()) {
					return;
				}
				if (!a_cfg.RepairRiskyAllies()) {
					return;
				}
			} else if (!a_cfg.RepairWeaponizeHostiles()) {
				return;
			}

			auto& slot = g_corrupt[a_target->GetFormID()];
			if (slot.stabilized > 0.0f) {
				return;  // a stabiliser holds the pattern: no new corruption takes
			}
			if (!slot.caster && a_caster) {
				slot.caster = a_caster->GetFormID();
			}
			slot.hits += 1;
			const float dim = std::pow(
				std::clamp(a_cfg.RepairRepeatDecay(), 0.10f, 1.0f),
				static_cast<float>(slot.hits - 1u));
			const float resist = Immune(a_target) ? 1.0f : 0.0f;
			const float added =
				a_overflow * a_cfg.RepairConversion() * (1.0f - resist) * dim;
			if (added <= 0.0f) {
				return;
			}

			slot.pool = std::min(a_cfg.RepairMaxPool(), slot.pool + added);
			Audio::Play("repair_overflow", a_target->GetPosition(), false);

			const float tax = a_overflow * a_cfg.RepairOverflowEssence();
			if (tax > 0.0f && a_caster) {
				(void)Essence::Spend(a_caster, tax);
			}
			if (a_cfg.RepairOverflowHeat() > 0.0f) {
				(void)Overheat::Add(a_overflow * a_cfg.RepairOverflowHeat(), 1.0f, false);
			}

			Activate(a_target, slot, a_cfg);

			if ((GravityMatrix::Armed() || GravityMatrix::Active()) && a_caster) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_target->GetPosition(),
					a_overflow,
					a_overflow * a_cfg.RepairConversion(),
					GravityMatrix::Condition::Overcharge,
					Construct::LastMaterial(),
					false);
			}

			if ((EnergyLeach::Armed() || EnergyLeach::Live()) && a_caster) {
				(void)EnergyLeach::HarvestAt(
					a_caster,
					a_target->GetPosition(),
					0.0f,
					a_overflow,
					nullptr);
			}

			if ((DevouringChaos::Armed() || DevouringChaos::Active()) && a_caster) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_target->GetPosition(),
					a_overflow,
					a_overflow * a_cfg.RepairConversion(),
					DevouringChaos::Condition::Overcharge,
					Construct::LastMaterial(),
					false);
			}

			if (Hydra::Armed() && a_caster) {
				auto dir = a_target->GetPosition() - a_caster->GetPosition();
				if (dir.Unitize() <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
				}
				(void)Hydra::GrowFlight(
					a_caster,
					Hydra::LastSpell(),
					Hydra::LastPayloads(),
					a_target->GetPosition(),
					dir,
					a_overflow * Hydra::HeadStrength(),
					0.0f,
					0.0f,
					Construct::LastMaterial(),
					a_cfg.FlightMass() * Hydra::HeadStrength(),
					a_cfg.FlightSpeed() * std::sqrt(Hydra::HeadStrength()),
					a_cfg.FlightRadius(),
					a_cfg.FlightLifetime() * Hydra::HeadStrength(),
					1,
					Hydra::Condition::Kill,
					Seeking::Armed());
			}
			if (ClusterBomb::Armed() && a_caster) {
				auto dir = a_target->GetPosition() - a_caster->GetPosition();
				if (dir.Unitize() <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
				}
				(void)ClusterBomb::SplitFlight(
					a_caster,
					ClusterBomb::LastSpell(),
					ClusterBomb::LastPayloads(),
					a_target->GetPosition(),
					dir,
					a_overflow,
					0.0f,
					0.0f,
					Construct::LastMaterial(),
					a_cfg.FlightMass(),
					a_cfg.FlightSpeed(),
					a_cfg.FlightRadius(),
					a_cfg.FlightLifetime(),
					1,
					ClusterBomb::Condition::Kill,
					Seeking::Armed());
			}
		}

		float ApplyHeal(
			RE::Actor*              a_caster,
			RE::Actor*              a_target,
			float                   a_charge,
			const Config& a_cfg)
		{
			if (!a_target || a_charge <= 0.0f) {
				return 0.0f;
			}

			const float hp = HealthOf(a_target);
			const float maxHp = std::max(hp, MaxHealthOf(a_target));
			const float missing = std::max(0.0f, maxHp - hp);
			float       heal = a_charge * a_cfg.RepairHealEfficiency();
			// Stage 1+: corrupted flesh takes repair badly.
			const auto corrupt = g_corrupt.find(a_target->GetFormID());
			if (corrupt != g_corrupt.end() && corrupt->second.active) {
				heal *= 1.0f - Esc().healPenalty;
			}

			const bool hostile = HostileTo(a_caster, a_target);
			const bool clampAlly =
				!hostile && a_cfg.RepairSafeHeal() && !a_cfg.RepairRiskyAllies();

			float applied = heal;
			if (clampAlly) {
				applied = std::min(heal, missing);
			}

			const float intoHp = std::min(applied, missing);
			RestoreHealth(a_target, intoHp);

			const float structQ = a_charge * a_cfg.RepairStructureEfficiency();
			if (structQ > 0.0f) {
				Construct::MendAt(a_target->GetPosition(), a_cfg.RepairRadius() * 0.5f, structQ);
			}

			float overflow = applied - intoHp;
			if (hostile && missing <= 0.0f) {
				overflow = heal;
			}

			// Cure: a safe heal on a corrupted ally spends the charge it could not
			// put into HP on purging the corruption instead of wasting it.
			if (clampAlly && corrupt != g_corrupt.end() && Esc().purgePerCharge > 0.0f) {
				const float spare = std::max(0.0f, heal - intoHp) / std::max(0.01f, a_cfg.RepairHealEfficiency());
				if (spare > 0.0f) {
					(void)Purge(a_target, spare * Esc().purgePerCharge);
				}
			}
			AddOverflow(a_caster, a_target, std::max(0.0f, overflow), a_cfg);
			return a_charge;
		}

		void TickDot(RE::Actor* a_target, Corruption& a_c, float a_dt, const Config& a_cfg)
		{
			if (!a_target || !a_c.active || a_c.locked <= 0.0f || a_dt <= 0.0f) {
				return;
			}

			const float T = std::max(0.25f, a_c.duration);
			float       hit = 0.0f;

			if (a_c.mode == DotMode::kPulsed) {
				const auto n = std::max(1u, a_cfg.RepairPulseCount());
				const float interval = T / static_cast<float>(n);
				a_c.pulseWait += a_dt;
				const float per = a_c.locked / static_cast<float>(n);
				while (a_c.pulseWait >= interval && a_c.delivered + 0.01f < a_c.locked) {
					a_c.pulseWait -= interval;
					hit += per;
					a_c.delivered += per;
				}
			} else if (a_c.mode == DotMode::kRamp) {
				const float p = std::max(0.0f, a_cfg.RepairRampPower());
				const float k = a_c.locked * (p + 1.0f) / std::pow(T, p + 1.0f);
				const float t0 = a_c.elapsed;
				const float t1 = std::min(T, a_c.elapsed + a_dt);
				const auto  F = [&](float t) {
					return k * std::pow(std::max(0.0f, t), p + 1.0f) / (p + 1.0f);
				};
				hit = std::max(0.0f, F(t1) - F(t0));
				a_c.delivered += hit;
			} else {
				hit = (a_c.locked / T) * a_dt;
				a_c.delivered += hit;
			}

			a_c.elapsed += a_dt;
			if (hit > 0.0f) {
				WoundHealth(a_target, a_c.stage >= 2 ? hit * Esc().mutateDot : hit);
			}
			if (a_c.elapsed >= T || a_c.delivered >= a_c.locked - 0.01f) {
				a_c.active = false;
				a_c.locked = 0.0f;
				a_c.delivered = 0.0f;
				a_c.elapsed = 0.0f;
			}
		}

		// Damage every body near a_at except a_except, falling off with distance.
		void HurtAround(RE::Actor* a_anchor, const RE::NiPoint3& a_at, float a_radius, float a_damage, RE::Actor* a_except)
		{
			if (a_damage <= 0.0f || !a_anchor) {
				return;
			}
			for (auto* body : Targeting::ActorsNearPoint(a_anchor, a_at, a_radius, a_except)) {
				if (!body || body->IsDead() || Immune(body)) {
					continue;
				}
				const float share = 1.0f - std::clamp(a_at.GetDistance(body->GetPosition()) / a_radius, 0.0f, 0.9f);
				WoundHealth(body, a_damage * share);
			}
		}

		void Escalate(RE::Actor* a_actor, Corruption& a_c, float a_dt, const Config& a_cfg)
		{
			const auto& esc = Esc();
			const float severity = Severity(a_c);
			const std::uint8_t stage = !a_c.active ? 0 : severity >= esc.rupture ? 3 : severity >= esc.mutate ? 2 : 1;
			if (stage > a_c.stage) {
				static constexpr const char* kNames[] = { "safe", "corrupted", "mutated", "rupturing" };
				REX::INFO("[Repair] {:08X} corruption {} ({:.0f} severity).", a_actor->GetFormID(), kNames[stage], severity);
				if (stage == 3) {
					Audio::Play("repair_corrupt", a_actor->GetPosition(), false);
				}
			}
			a_c.stage = stage;
			if (stage) {
				const auto art = stage == 1 ? SpellArt::Kind::Corrupt :
				                 stage == 2 ? SpellArt::Kind::Mutate : SpellArt::Kind::Rupture;
				auto at = a_actor->GetPosition();
				at.z += 1.05f;
				SpellArt::Show(a_c.visualTicket, art, a_actor->GetFormID(), at);
			} else {
				SpellArt::Hide(a_c.visualTicket);
			}
			const float radius = a_cfg.RepairRadius() * esc.spreadRadius;
			auto*       player = Essence::PlayerActor();

			// Contagion: a share of the severity seeds the pools of bodies near.
			if (stage >= 2 && severity >= esc.contagion && esc.contagionShare > 0.0f) {
				a_c.spreadWait += a_dt;
				if (a_c.spreadWait >= esc.contagionEvery) {
					a_c.spreadWait = 0.0f;
					const float seed = severity * esc.contagionShare;
					for (auto* body : Targeting::ActorsNearPoint(a_actor, a_actor->GetPosition(), radius, a_actor)) {
						if (!body || body->IsDead() || Immune(body) || body == player) {
							continue;
						}
						if (esc.sparePlayerSide && player && !body->IsHostileToActor(player)) {
							continue;
						}
						auto& other = g_corrupt[body->GetFormID()];
						if (other.stabilized > 0.0f) {
							continue;
						}
						other.caster = other.caster ? other.caster : a_c.caster;
						other.pool = std::min(a_cfg.RepairMaxPool(), other.pool + seed);
						Activate(body, other, a_cfg);
					}
				}
			}

			// Rupture pulses: the body leaks what it holds onto everything near.
			if (stage >= 3 && esc.rupturePulse > 0.0f) {
				a_c.ruptureWait += a_dt;
				if (a_c.ruptureWait >= esc.ruptureEvery) {
					a_c.ruptureWait = 0.0f;
					HurtAround(a_actor, a_actor->GetPosition(), radius, severity * esc.rupturePulse, a_actor);
					if (auto* hazard = SFCF::Forms::ByEditorID("Arc_Hazd_RepairCorrupt")) {
						(void)VmBridge::PlaceHazard(hazard->GetFormID(), a_actor);
					}
				}
			}
		}

		void TickCorruption(float a_dt, const Config& a_cfg)
		{
			for (auto it = g_corrupt.begin(); it != g_corrupt.end();) {
				auto* actor = RE::TESForm::LookupByID<RE::Actor>(it->first);
				if (!actor) {
					it = g_corrupt.erase(it);
					continue;
				}
				if (actor->IsDead()) {
					// Matter is not destroyed: a rupturing corpse dumps what it held.
					const auto& c = it->second;
					const float left = Severity(c) * Esc().ruptureBlast;
					if (c.stage >= 3 && left > 1.0f) {
						HurtAround(actor, actor->GetPosition(), a_cfg.RepairRadius() * Esc().spreadRadius * 1.5f, left, actor);
						Audio::Play("repair_dump", actor->GetPosition(), false);
						REX::INFO("[Repair] {:08X} ruptured on death: {:.0f} corruption released.", actor->GetFormID(), left);
					}
					it = g_corrupt.erase(it);
					continue;
				}
				auto& slot = it->second;
				if (slot.stabilized > 0.0f) {
					slot.stabilized = std::max(0.0f, slot.stabilized - a_dt);
				}
				if (slot.active) {
					TickDot(actor, slot, a_dt, a_cfg);
					Escalate(actor, slot, a_dt, a_cfg);
				} else if (slot.pool > 0.0f) {
					const float mul = slot.stabilized > 0.0f ? Esc().stabilizeDecay : 1.0f;
					slot.pool = std::max(0.0f, slot.pool - a_cfg.RepairDecayRate() * mul * a_dt);
				}
				if (!slot.active && slot.pool <= 0.05f && slot.stabilized <= 0.0f) {
					it = g_corrupt.erase(it);
					continue;
				}
				++it;
			}
		}

		void PulseOrb(Orb& a_orb, RE::Actor* a_caster, const Config& a_cfg)
		{
			if (!a_caster || a_orb.reserve <= 0.0f) {
				return;
			}

			std::vector<RE::Actor*> targets;
			if (a_orb.mode == Mode::kBeam || a_orb.mode == Mode::kDrone) {
				RE::Actor* follow = a_orb.follow ? RE::TESForm::LookupByID<RE::Actor>(a_orb.follow) : nullptr;
				if (!follow || follow->IsDead()) {
					follow = MostWoundedAlly(a_caster, a_orb.pos, a_orb.radius * 3.0f);
					a_orb.follow = follow ? follow->GetFormID() : 0;
				}
				if (follow) {
					targets.push_back(follow);
				}
				if (a_cfg.RepairWeaponizeHostiles()) {
					if (auto* hostile = Targeting::CombatTarget(a_caster)) {
						if (HostileTo(a_caster, hostile) &&
						    a_orb.pos.GetSquaredDistance(hostile->GetPosition()) <=
						        a_orb.radius * a_orb.radius) {
							targets.push_back(hostile);
						}
					}
				}
			} else {
				const auto nearby = Targeting::ActorsNearPoint(a_caster, a_orb.pos, a_orb.radius, nullptr);
				for (auto* actor : nearby) {
					if (!actor || actor->IsDead()) {
						continue;
					}
					const bool hostile = HostileTo(a_caster, actor);
					if (hostile && !a_cfg.RepairWeaponizeHostiles()) {
						continue;
					}
					targets.push_back(actor);
				}
				if (a_caster->GetPosition().GetSquaredDistance(a_orb.pos) <= a_orb.radius * a_orb.radius) {
					targets.push_back(a_caster);
				}
			}

			if (targets.empty()) {
				return;
			}

			std::sort(targets.begin(), targets.end());
			targets.erase(std::unique(targets.begin(), targets.end()), targets.end());

			const float budget = std::min(
				a_orb.reserve,
				a_cfg.RepairPulseRate() * std::max(0.05f, a_cfg.RepairPulseInterval()));
			if (budget <= 0.0f) {
				return;
			}

			const float share = budget / static_cast<float>(targets.size());
			float       spent = 0.0f;
			for (auto* target : targets) {
				spent += ApplyHeal(a_caster, target, share, a_cfg);
			}
			a_orb.reserve = std::max(0.0f, a_orb.reserve - spent);
			Audio::Play("repair_pulse", a_orb.pos, false);
			Triggers::ReportImpact();
		}

		void DumpOrb(Orb& a_orb)
		{
			Audio::Play("repair_dump", a_orb.pos, false);
			Audio::Release(a_orb.loopSound);
			auto* caster = a_orb.caster ? RE::TESForm::LookupByID<RE::Actor>(a_orb.caster) : nullptr;
			Construct::Dump(caster, a_orb.pos, 0.0f, a_orb.reserve);
			a_orb.reserve = 0.0f;
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>*)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.RepairEnabled()) {
			return false;
		}

		const std::uint32_t seeds = std::clamp(
			a_projectiles,
			1u,
			static_cast<std::uint32_t>(std::max<std::size_t>(1, cfg.RepairMaxOrbs())));
		while (g_orbs.size() + seeds > cfg.RepairMaxOrbs() && !g_orbs.empty()) {
			DumpOrb(g_orbs.front());
			g_orbs.erase(g_orbs.begin());
		}

		const auto mode = ModeOf(a_spell);
		RE::NiPoint3 origin = a_caster->GetPosition();
		if (Targeting::IsElinSpell(a_spell) && std::string_view(ElinRuntime::ModeName(a_spell)) == "repair") {
			if (auto* ally = MostWoundedAlly(a_caster, origin, cfg.RepairSeekRange())) origin = ally->GetPosition();
		} else if (mode == Mode::kField) {
			if (auto* aim = Targeting::CombatTarget(a_caster)) {
				origin = aim->GetPosition();
			}
		} else if (auto* aim = Targeting::CombatTarget(a_caster)) {
			origin = aim->GetPosition();
		}

		const float life = cfg.RepairDuration();
		for (std::uint32_t i = 0; i < seeds; ++i) {
			Orb orb;
			orb.caster = a_caster->GetFormID();
			orb.spell = a_spell->GetFormID();
			orb.mode = mode;
			orb.pos = origin;
			if (seeds > 1 && mode == Mode::kField) {
				const float ang = (6.2831853f * static_cast<float>(i)) / static_cast<float>(seeds);
				const float ring = cfg.RepairRadius() * 0.45f;
				orb.pos.x += std::cos(ang) * ring;
				orb.pos.y += std::sin(ang) * ring;
			}
			orb.radius = cfg.RepairRadius() / std::sqrt(static_cast<float>(seeds));
			orb.remaining = life;
			orb.reserveMax = cfg.RepairReserveMax() / static_cast<float>(seeds);
			orb.reserve = 0.0f;
			orb.pulseWait = 0.0f;
			orb.speed = cfg.RepairDroneSpeed();
			if (mode == Mode::kDrone || mode == Mode::kBeam) {
				if (auto* follow = MostWoundedAlly(a_caster, orb.pos, cfg.RepairSeekRange())) {
					orb.follow = follow->GetFormID();
					if (mode == Mode::kBeam) {
						orb.pos = follow->GetPosition();
					}
				}
			}

			const char* open = "repair_open";
			if (mode == Mode::kBeam) {
				open = "repair_beam";
			} else if (mode == Mode::kDrone) {
				open = "repair_drone";
			}
			Audio::Play(open, orb.pos, false);
			orb.loopSound = Audio::Play("repair_loop", orb.pos, true);
			if (const auto hazard = HazardFor(a_spell)) {
				auto* anchor = Targeting::CombatTarget(a_caster);
				if (mode != Mode::kField) {
					if (auto* follow = orb.follow ? RE::TESForm::LookupByID<RE::Actor>(orb.follow) : nullptr) {
						anchor = follow;
					}
				}
				if (anchor) {
					(void)VmBridge::PlaceHazard(hazard, anchor);
				} else {
					(void)VmBridge::PlaceHazardAt(hazard, a_caster, orb.pos);
				}
			}
			Construct::SpawnAt(a_caster, orb.pos, life);
			g_orbs.push_back(std::move(orb));
		}

		REX::INFO(
			"[Repair] spawned {} '{}' seed(s), sustain {:.0f}/s, conversion {:.1f}x overflow.",
			seeds,
			a_spell->GetFullName(),
			cfg.RepairSustain(),
			cfg.RepairConversion());
		return true;
	}

	void Update(float a_seconds)
	{
		const auto& cfg = Config::Get();
		TickCorruption(a_seconds, cfg);
		if (g_orbs.empty() || a_seconds <= 0.0f) {
			return;
		}

		auto* player = Essence::PlayerActor();
		const float interval = std::max(0.05f, cfg.RepairPulseInterval());

		for (auto it = g_orbs.begin(); it != g_orbs.end();) {
			auto& orb = *it;
			orb.remaining -= a_seconds;
			if (orb.remaining <= 0.0f) {
				DumpOrb(orb);
				it = g_orbs.erase(it);
				continue;
			}

			auto* caster = orb.caster ? RE::TESForm::LookupByID<RE::Actor>(orb.caster) : player;
			if (!caster) {
				DumpOrb(orb);
				it = g_orbs.erase(it);
				continue;
			}

			const float drain = cfg.RepairSustain() * a_seconds;
			if (drain > 0.0f && !Essence::Spend(caster, drain)) {
				DumpOrb(orb);
				it = g_orbs.erase(it);
				continue;
			}

			const float gained = drain * cfg.RepairConvertEta();
			orb.reserve = std::min(orb.reserveMax, orb.reserve + gained);

			if (orb.mode == Mode::kDrone) {
				auto* follow = orb.follow ? RE::TESForm::LookupByID<RE::Actor>(orb.follow) : nullptr;
				if (!follow || follow->IsDead()) {
					follow = MostWoundedAlly(caster, orb.pos, cfg.RepairSeekRange());
					orb.follow = follow ? follow->GetFormID() : 0;
				}
				if (follow) {
					const auto dest = follow->GetPosition();
					auto       delta = dest - orb.pos;
					const float dist = delta.Length();
					if (dist > 8.0f) {
						delta *= (std::min(dist, orb.speed * a_seconds) / dist);
						orb.pos += delta;
					}
				}
			}

			orb.pulseWait += a_seconds;
			if (orb.pulseWait >= interval) {
				orb.pulseWait = 0.0f;
				PulseOrb(orb, caster, cfg);
			}
			++it;
		}
	}

	std::size_t Count()
	{
		return g_orbs.size();
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& orb : g_orbs) {
			total += orb.reserve;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		const float frac = std::clamp(a_fraction, 0.0f, 1.0f);
		float       taken = 0.0f;
		for (auto& orb : g_orbs) {
			const float slice = orb.reserve * frac;
			orb.reserve -= slice;
			taken += slice;
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& orb : g_orbs) {
			DumpOrb(orb);
		}
		g_orbs.clear();
	}

	float Purge(RE::Actor* a_target, float a_units)
	{
		if (!a_target || a_units <= 0.0f) {
			return 0.0f;
		}
		const auto it = g_corrupt.find(a_target->GetFormID());
		if (it == g_corrupt.end()) {
			return 0.0f;
		}
		auto& c = it->second;
		float left = a_units;
		const float fromPool = std::min(c.pool, left);
		c.pool -= fromPool;
		left -= fromPool;
		const float pending = std::max(0.0f, c.locked - c.delivered);
		const float fromDot = std::min(pending, left);
		c.locked -= fromDot;
		left -= fromDot;
		const float removed = a_units - left;
		if (c.active && c.locked - c.delivered <= 0.01f) {
			c.active = false;
			c.locked = c.delivered = c.elapsed = 0.0f;
			c.stage = 0;
		}
		static std::uint32_t logged = 0;
		if (removed > 0.0f && logged++ < 8) {
			REX::INFO("[Repair] purged {:.0f} corruption from {:08X} ({:.0f} left).", removed, a_target->GetFormID(), Severity(c));
		}
		return removed;
	}

	void Stabilize(RE::Actor* a_target, float a_seconds)
	{
		if (!a_target || a_seconds <= 0.0f) {
			return;
		}
		auto& c = g_corrupt[a_target->GetFormID()];
		c.stabilized = std::max(c.stabilized, a_seconds);
	}

	float CorruptionOf(RE::Actor* a_target, int* a_stage)
	{
		const auto it = a_target ? g_corrupt.find(a_target->GetFormID()) : g_corrupt.end();
		if (it == g_corrupt.end()) {
			if (a_stage) {
				*a_stage = 0;
			}
			return 0.0f;
		}
		if (a_stage) {
			*a_stage = it->second.stage;
		}
		return Severity(it->second);
	}

	void Clear()
	{
		for (auto& orb : g_orbs) {
			Audio::Release(orb.loopSound);
		}
		g_orbs.clear();
		g_corrupt.clear();
	}
}
