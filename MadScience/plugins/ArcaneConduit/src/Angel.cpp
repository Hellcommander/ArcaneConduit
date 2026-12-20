#include "Angel.h"
#include "AngelDelivery.h"
#include "FieldImpact.h"
#include "VisualFx.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "Util/FormLookup.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <unordered_map>
#include <vector>

namespace ARC::Angel
{
	namespace
	{
		using Delivery::Kind;

		struct Wheel
		{
			RE::NiPoint3  pos;
			RE::NiPoint3  offset{};
			float         phase{ 0.0f };
			float         orbit{ 0.0f };
			RE::TESFormID latch{ 0 };
		};

		struct Instance
		{
			bool                       impact{};
			RE::NiPoint3               anchor{};
			float                      extent{ 1.f };
			float                      seekDelay{};
			float                      visualDelay{};

			float Distance(float value) const { return impact ? FromLegacyUnits(value) : value; }
			float Range(float value) const { return Distance(value) * extent; }

			Kind                       kind{ Kind::kSeraph };
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               vel;
			RE::NiPoint3               dir;
			Construct::Charge          charge{};
			float                      remaining{ 0.0f };
			float                      mass{ 36.0f };
			std::uint32_t              stack{ 1 };
			float                      radius{ 0.0f };
			float                      orbitAngle{ 0.0f };
			float                      sinceTick{ 0.0f };
			float                      sinceDive{ 0.0f };
			float                      sanctifyLeft{ 0.0f };
			RE::NiPoint3               sanctifyPos;
			RE::TESFormID              lock{ 0 };
			std::vector<Wheel>         wheels;
			std::vector<RE::TESFormID> chains;
			bool                       wrath{ false };
			std::uint32_t              loopSound{ 0 };
			float                      travelled{ 0.0f };
		};

		std::vector<Instance> g_live;
		float                 g_tickTravel{ 0.0f };

		[[nodiscard]] Kind KindOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Kind::kSeraph;
			}
			if (a_spell->HasKeywordString(Targeting::kAngelCherubKeyword)) {
				return Kind::kCherub;
			}
			if (a_spell->HasKeywordString(Targeting::kAngelOphanimKeyword)) {
				return Kind::kOphanim;
			}
			return Kind::kSeraph;
		}

		[[nodiscard]] RE::TESFormID HazardFor(RE::SpellItem* a_spell)
		{
			return SpellForms::ProfileHazard(a_spell);
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().AngelLaunchHeight();
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			if (auto* hunt = Targeting::NearestHostile(a_caster, Config::Get().AngelSeekRange())) {
				auto dir = hunt->GetPosition() - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}
			return { 0.0f, 1.0f, 0.0f };
		}

		// Native pushes use velocity in metres per second. An impact point
		// has no actor reference for the caster-relative Papyrus impulses.
		void PushFrom(RE::Actor* victim, const RE::NiPoint3& center, float speed)
		{
			auto dir = victim->GetPosition() - center;
			if (dir.Unitize() > 0.f) (void)Motion::Push(victim, dir * speed);
		}

		void ApplyPayloads(RE::Actor* a_caster, const Instance& a_inst, RE::Actor* a_victim)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			if (auto* spell = a_inst.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_inst.spell) : nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_inst.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		[[nodiscard]] float SoftCap(float a_value, float a_cap)
		{
			const float x = std::max(0.0f, a_value);
			if (a_cap <= 0.0f) {
				return x;
			}
			return (x * a_cap) / (x + a_cap);
		}

		void RadiantBlast(
			RE::Actor*          a_caster,
			const RE::NiPoint3& a_pos,
			Construct::Charge&  a_charge,
			bool                a_outward,
			const char*         a_sound,
			const Instance&     inst)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			const float arcane = a_charge.arcane;
			const float potential = a_charge.potential;
			const float raw = arcane * cfg.ConstructArcaneToDamage() +
			                  potential * cfg.ConstructPotentialToDamage();
			const float damage = SoftCap(
				raw,
				cfg.AngelMaxDamage());
			if (damage < 1.0f) {
				return;
			}
			const float radius = inst.Range(std::clamp(cfg.AngelBlastRadius() + damage * 0.35f, 120.0f, 900.0f));
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_pos,
				radius,
				cfg.AngelHurtsCaster() ? nullptr : a_caster);
			RE::TESObjectREFR* anchor = caught.empty()
				? static_cast<RE::TESObjectREFR*>(a_caster)
				: caught.front();
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				const float share = 1.0f - std::clamp(a_pos.GetDistance(victim->GetPosition()) / radius, 0.0f, 1.0f);
				if (share <= 0.0f) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage * share);
				const float shove = std::clamp(damage * share * cfg.AngelEnergyToShove(), 1.0f, 24.0f);
				if (inst.impact) {
					PushFrom(victim, a_pos, a_outward ? shove : -shove);
				} else if (a_outward) {
					(void)Motion::Shove(anchor, victim, shove);
				} else {
					(void)Motion::Yank(victim, a_caster, shove * 45.0f);
				}
				Kinetics::Track(victim, a_caster);
			}
			Triggers::ReportImpact();
			if (!inst.impact) Construct::Wound(cfg.ConstructTriggerStress());
			if (a_sound) {
				Audio::Play(a_sound, a_pos, false);
			}
			a_charge.arcane = 0.0f;
			a_charge.potential = 0.0f;
		}

		void CollapseInstance(RE::Actor* a_caster, Instance& a_inst, bool a_wrath)
		{
			Audio::Release(a_inst.loopSound);
			if (a_wrath && !a_inst.wrath) {
				a_inst.wrath = true;
				const float bonus = Essence::Get(a_caster) * Config::Get().AngelWrathEssenceShare();
				if (bonus > 0.0f) {
					Essence::Drain(a_caster, bonus);
					a_inst.charge.arcane += bonus;
				}
				RadiantBlast(a_caster, a_inst.pos, a_inst.charge, false, "angel_wrath", a_inst);
				return;
			}
			if (a_inst.impact) {
				VisualFx::OverlayBurst(a_inst.pos, a_inst.charge.material, 0.5f);
			} else Construct::Dump(a_caster, a_inst.pos, a_inst.charge.arcane, a_inst.charge.potential);
			Audio::Play("angel_break", a_inst.pos, false);
		}

		void SpawnWheels(Instance& a_inst, const RE::NiPoint3& a_origin, std::uint32_t a_count)
		{
			const float tau = std::numbers::pi_v<float> * 2.0f;
			const float n = static_cast<float>(std::max(1u, a_count));
			for (std::uint32_t i = 0; i < a_count; ++i) {
				Wheel wheel;
				wheel.orbit = tau * (static_cast<float>(i) / n);
				wheel.phase = wheel.orbit;
				wheel.pos = a_origin;
				wheel.pos.x += std::cos(wheel.orbit) * a_inst.Range(Config::Get().AngelWheelOrbit());
				wheel.pos.y += std::sin(wheel.orbit) * a_inst.Range(Config::Get().AngelWheelOrbit());
				wheel.pos.z += a_inst.Distance(60.f);
				a_inst.wheels.push_back(wheel);
			}
		}

		void TickBeam(Instance& a_inst, RE::Actor* a_caster, RE::Actor* a_target)
		{
			if (!a_caster || !a_target) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  tip = a_target->GetPosition();
			const float width = a_inst.impact ? a_inst.radius : cfg.AngelBeamRadius();
			const float reach = a_inst.Range(cfg.AngelBeamLength());
			if (a_inst.impact && tip.GetDistance(a_inst.pos) > reach) return;
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				(a_inst.pos + tip) * 0.5f,
				reach * 0.5f + width,
				cfg.AngelHurtsCaster() ? nullptr : a_caster);
			const float spend = Construct::TakePotential(a_inst.charge, cfg.AngelBeamPotentialShare());
			const float damage = std::min(
				spend * cfg.AngelEnergyToDamage() + cfg.AngelBeamBaseDamage(),
				cfg.AngelMaxDamage());
			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				auto span = tip - a_inst.pos;
				const float lenSq = span.SqrLength();
				auto        rel = victim->GetPosition() - a_inst.pos;
				const float t = lenSq > 0.0001f ? std::clamp(rel.Dot(span) / lenSq, 0.0f, 1.0f) : 0.0f;
				const auto  closest = a_inst.pos + (span * t);
				if (closest.GetDistance(victim->GetPosition()) > width) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage);
				ApplyPayloads(a_caster, a_inst, victim);
				Kinetics::Track(victim, a_caster);
			}
			Triggers::ReportImpact();
			Audio::Play("angel_beam", a_inst.pos, false);
		}

		void JudgementDive(Instance& a_inst, RE::Actor* a_caster, RE::Actor* a_target)
		{
			if (!a_caster || !a_target) {
				return;
			}
			const auto& cfg = Config::Get();
			const float spend = Construct::TakePotential(a_inst.charge, cfg.AngelDivePotentialShare());
			auto        dir = a_target->GetPosition() - a_inst.pos;
			if (!a_inst.impact && dir.Unitize() <= 0.0f) {
				return;
			}
			if (a_inst.impact) a_inst.pos = a_target->GetPosition();
			else a_inst.pos += dir * cfg.AngelDiveSpeed();
			Audio::Play("angel_dive", a_inst.pos, false);
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.pos,
				a_inst.Range(cfg.AngelDiveRadius()),
				cfg.AngelHurtsCaster() ? nullptr : a_caster);
			const float damage = std::min(spend * cfg.AngelEnergyToDamage(), cfg.AngelMaxDamage());
			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage);
				ApplyPayloads(a_caster, a_inst, victim);
				if (a_inst.impact) PushFrom(victim, a_inst.pos, cfg.AngelDiveShove());
				else (void)Motion::Shove(static_cast<RE::TESObjectREFR*>(a_caster), victim, cfg.AngelDiveShove());
				Kinetics::Track(victim, a_caster);
			}
			if (!a_inst.impact) {
				Construct::StoreEnergy(spend * 0.35f);
				Construct::Wound(cfg.AngelDiveDurabilityDrain());
			}
			(void)Construct::Stress(a_inst.charge, cfg.AngelDiveDurabilityDrain());
			Triggers::ReportImpact();
			a_inst.sinceDive = 0.0f;
		}

		void PurgeShards(Instance& a_inst, RE::Actor* a_caster, RE::Actor* a_origin)
		{
			if (!a_caster || !a_origin) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  hostiles = a_inst.impact ?
				Targeting::HostilesNearPoint(a_caster, a_inst.pos, a_inst.Range(cfg.AngelShardRange())) :
				Targeting::HostilesInRange(a_caster, cfg.AngelShardRange());
			const float inherit = Construct::TakePotential(a_inst.charge, cfg.AngelShardPotentialShare());
			std::size_t n = 0;
			for (auto* victim : hostiles) {
				if (!victim || victim == a_origin) {
					continue;
				}
				const float share = inherit / static_cast<float>(std::max<std::size_t>(1, hostiles.size()));
				Kinetics::ApplyDamage(victim, share * cfg.AngelEnergyToDamage());
				ApplyPayloads(a_caster, a_inst, victim);
				Kinetics::Track(victim, a_caster);
				if (++n >= cfg.AngelShardCount()) {
					break;
				}
			}
		}

		void BindingChains(Instance& a_inst, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto origin = a_inst.impact ? a_inst.anchor : a_caster->GetPosition();
			const auto hostiles = a_inst.impact ?
				Targeting::HostilesNearPoint(a_caster, origin, a_inst.Range(cfg.AngelChainRange())) :
				Targeting::HostilesInRange(a_caster, cfg.AngelChainRange());
			a_inst.chains.clear();
			const auto maxChains = cfg.AngelChainCount() * a_inst.stack;
			for (auto* victim : hostiles) {
				if (!victim) {
					continue;
				}
				a_inst.chains.push_back(victim->GetFormID());
				const auto yank = Kinetics::Solve(
					Kinetics::MassOf(victim),
					victim->GetPosition().GetDistance(origin),
					0.82f,
					Config::Get().ChainMaxSpeed(),
					a_inst.stack);
				if (yank.impulse > 0.0f) {
					(void)Motion::Limp(victim);
					if (a_inst.impact) PushFrom(victim, origin, -yank.speed * cfg.AngelChainTension());
					else (void)Motion::Yank(victim, a_caster, yank.impulse * cfg.AngelChainTension());
					Construct::AddPotential(a_inst.charge, yank.energy * cfg.AngelChainPotentialGain());
					Triggers::SampleTension(yank.speed);
				}
				if (a_inst.chains.size() >= maxChains) {
					break;
				}
			}
			if (!a_inst.chains.empty()) {
				Audio::Play("angel_chain", origin, false);
			}
		}

		void SanctifyField(Instance& a_inst, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			a_inst.sanctifyPos = a_inst.impact ? a_inst.anchor : a_caster->GetPosition();
			a_inst.sanctifyLeft = cfg.AngelSanctifyDuration();
			if (const auto hazard = a_inst.impact ? 0u : HazardFor(a_inst.spell ? RE::TESForm::LookupByID<RE::SpellItem>(a_inst.spell) : nullptr)) {
				(void)VmBridge::PlaceHazard(hazard, a_caster);
			}
			Audio::Play("angel_sanctify", a_inst.sanctifyPos, false);
		}

		void TickSanctify(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			if (a_inst.sanctifyLeft <= 0.0f) {
				return;
			}
			a_inst.sanctifyLeft -= a_seconds;
			const auto& cfg = Config::Get();
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.sanctifyPos,
				a_inst.impact ? a_inst.radius : cfg.AngelSanctifyRadius(),
				nullptr);
			const float tick = cfg.AngelSanctifyTick() * a_seconds / std::max(0.05f, cfg.AngelTickInterval());
			for (auto* actor : caught) {
				if (!actor) {
					continue;
				}
				if (actor->IsHostileToActor(a_caster)) {
					Kinetics::ApplyDamage(actor, cfg.AngelSanctifyDamage() * tick);
				} else if (actor != a_caster) {
					const auto av = RE::ActorValue::GetSingleton();
					const float heal = cfg.AngelSanctifyHeal() * tick;
					if (av && av->health && heal > 0.f)
						actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage, *av->health, heal);
				}
			}
			if (!a_inst.impact) Construct::Wound(cfg.AngelSanctifyDurabilityDrain() * a_seconds);
			(void)Construct::Stress(a_inst.charge, cfg.AngelSanctifyDurabilityDrain() * a_seconds);
		}

		void UpdateSeraph(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			auto*       target = a_inst.lock
			                       ? RE::TESForm::LookupByID<RE::Actor>(a_inst.lock)
			                       : nullptr;
			if (a_inst.impact) {
				a_inst.seekDelay -= a_seconds;
				if (target && (target->IsDead() || !target->IsHostileToActor(a_caster) ||
					target->GetPosition().GetDistance(a_inst.anchor) > a_inst.Range(cfg.AngelSeekRange()))) {
					target = nullptr;
					a_inst.lock = 0;
				}
				if (!target && a_inst.seekDelay <= 0.f) {
					const auto candidates = Targeting::HostilesNearPoint(a_caster, a_inst.anchor, a_inst.Range(cfg.AngelSeekRange()));
					target = candidates.empty() ? nullptr : candidates.front();
					a_inst.lock = target ? target->GetFormID() : 0;
					a_inst.seekDelay = cfg.AngelTickInterval();
				}
				if (!target) return;
			} else if (!target || target->IsDead()) {
				target = Targeting::NearestHostile(a_caster, cfg.AngelSeekRange());
				a_inst.lock = target ? target->GetFormID() : 0;
			}
			if (target) {
				auto want = target->GetPosition() - a_inst.pos;
				if (want.Unitize() > 0.0f) {
					a_inst.dir += (want - a_inst.dir) * std::clamp(cfg.AngelTurnRate() * a_seconds, 0.0f, 1.0f);
					if (a_inst.dir.Unitize() <= 0.0f) {
						a_inst.dir = want;
					}
				}
			}
			float distance = a_inst.Distance(cfg.AngelSeraphSpeed()) * a_seconds;
			if (a_inst.impact) {
				// Stand off before diving so the beam retains a nonzero span.
				const float gap = a_inst.pos.GetDistance(target->GetPosition());
				distance = std::min(distance, std::max(0.f, gap - a_inst.Range(cfg.AngelDiveRange()) * .5f));
			}
			const auto step = a_inst.dir * distance;
			a_inst.pos += step;
			a_inst.travelled += step.Length();
			g_tickTravel += step.Length();
			Audio::Move(a_inst.loopSound, a_inst.pos);

			a_inst.sinceDive += a_seconds;
			a_inst.sinceTick += a_seconds;
			if (target && a_inst.sinceDive >= cfg.AngelDiveCooldown() &&
			    a_inst.pos.GetDistance(target->GetPosition()) <= a_inst.Range(cfg.AngelDiveRange())) {
				JudgementDive(a_inst, a_caster, target);
				PurgeShards(a_inst, a_caster, target);
				if (a_inst.impact) a_inst.pos.z += a_inst.Distance(cfg.AngelLaunchHeight());
			} else if (a_inst.sinceTick >= cfg.AngelTickInterval() && target) {
				a_inst.sinceTick = 0.0f;
				TickBeam(a_inst, a_caster, target);
			}
		}

		void UpdateCherub(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_inst.orbitAngle += cfg.AngelCherubOrbitRate() * a_seconds;
			const float r = a_inst.Range(cfg.AngelCherubOrbit());
			a_inst.pos = a_inst.impact ? a_inst.anchor : a_caster->GetPosition();
			a_inst.pos.x += std::cos(a_inst.orbitAngle) * r;
			a_inst.pos.y += std::sin(a_inst.orbitAngle) * r;
			a_inst.pos.z += a_inst.Distance(cfg.AngelLaunchHeight()) * 0.6f;
			Audio::Move(a_inst.loopSound, a_inst.pos);

			a_inst.sinceTick += a_seconds;
			if (a_inst.sinceTick >= cfg.AngelTickInterval()) {
				a_inst.sinceTick = 0.0f;
				if (a_inst.impact) {
					std::erase_if(a_inst.chains, [&](auto id) {
						auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
						return !actor || actor->IsDead() || !actor->IsHostileToActor(a_caster) ||
							actor->GetPosition().GetDistance(a_inst.anchor) > a_inst.Range(cfg.AngelChainRange());
					});
				}
				if (a_inst.chains.empty()) {
					BindingChains(a_inst, a_caster);
				}
				for (const auto id : a_inst.chains) {
					if (auto* victim = id ? RE::TESForm::LookupByID<RE::Actor>(id) : nullptr) {
						if (!victim->IsDead()) {
							ApplyPayloads(a_caster, a_inst, victim);
							Kinetics::ApplyDamage(victim, cfg.AngelChainDamage() * cfg.AngelTickInterval());
						}
					}
				}
				if (a_inst.sanctifyLeft <= 0.0f) {
					SanctifyField(a_inst, a_caster);
				}
			}
			TickSanctify(a_inst, a_caster, a_seconds);
		}

		void UpdateOphanim(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_inst.orbitAngle += cfg.AngelWheelOrbitRate() * a_seconds;
			auto center = a_inst.impact ? a_inst.anchor : a_caster->GetPosition();
			center.z += a_inst.Distance(cfg.AngelLaunchHeight()) * 0.5f;
			a_inst.pos = center;

			// Refresh the wheel targets once per tick, not once per wheel per frame.
			if (a_inst.impact && (a_inst.seekDelay -= a_seconds) <= 0.f) {
				const auto targets = Targeting::HostilesNearPoint(a_caster, center, a_inst.Range(cfg.AngelWheelSeek()));
				std::size_t i = 0;
				for (auto& wheel : a_inst.wheels)
					wheel.latch = targets.empty() ? 0 : targets[i++ % targets.size()]->GetFormID();
				a_inst.seekDelay = cfg.AngelTickInterval();
			}
			for (auto& wheel : a_inst.wheels) {
				wheel.orbit += cfg.AngelWheelOrbitRate() * a_seconds;
				wheel.pos = center;
				wheel.pos.x += std::cos(wheel.orbit) * a_inst.Range(cfg.AngelWheelOrbit());
				wheel.pos.y += std::sin(wheel.orbit) * a_inst.Range(cfg.AngelWheelOrbit());
				wheel.pos.z += std::sin(wheel.orbit * 2.0f) * a_inst.Distance(30.f);
				auto* hunt = a_inst.impact ? (wheel.latch ? RE::TESForm::LookupByID<RE::Actor>(wheel.latch) : nullptr) :
					Targeting::NearestHostile(a_caster, cfg.AngelWheelSeek());
				if (a_inst.impact) {
					if (hunt && (hunt->IsDead() || !hunt->IsHostileToActor(a_caster) ||
						hunt->GetPosition().GetDistance(center) > a_inst.Range(cfg.AngelWheelSeek()))) hunt = nullptr;
					const auto goal = hunt ? hunt->GetPosition() - wheel.pos : RE::NiPoint3{0.f,0.f,0.f};
					auto delta = goal - wheel.offset;
					const auto length = delta.Unitize();
					if (length > 0.f) wheel.offset += delta * std::min(length, a_inst.Distance(cfg.AngelWheelSeekSpeed()) * a_seconds);
					wheel.pos += wheel.offset;
				}
				if (hunt) {
					auto dir = hunt->GetPosition() - wheel.pos;
					if (!a_inst.impact && dir.Unitize() > 0.0f) {
						wheel.pos += dir * (cfg.AngelWheelSeekSpeed() * a_seconds);
					}
					if (wheel.pos.GetDistance(hunt->GetPosition()) < a_inst.Range(cfg.AngelWheelCrushRadius())) {
						Kinetics::ApplyDamage(hunt, cfg.AngelWheelDamage() * a_seconds);
						ApplyPayloads(a_caster, a_inst, hunt);
						Construct::AddPotential(a_inst.charge, cfg.AngelWheelPotentialGain() * a_seconds);
					}
				}
			}
			Audio::Move(a_inst.loopSound, center);

			a_inst.sinceTick += a_seconds;
			if (a_inst.sinceTick >= cfg.AngelTickInterval()) {
				a_inst.sinceTick = 0.0f;
				const auto caught = Targeting::ActorsNearPoint(
					a_caster,
					center,
					a_inst.impact ? a_inst.radius : cfg.AngelWheelShieldRadius(),
					nullptr);
				for (auto* actor : caught) {
					if (actor && actor->IsHostileToActor(a_caster)) {
						if (a_inst.impact) PushFrom(actor, center, cfg.AngelWheelShieldPush());
						else (void)Motion::Shove(static_cast<RE::TESObjectREFR*>(a_caster), actor, cfg.AngelWheelShieldPush());
					}
				}
			}
		}

		void MaybeWrath(RE::Actor* a_caster, Instance& a_inst)
		{
			if (a_inst.wrath || a_inst.charge.maxDurability <= 0.0f) {
				return;
			}
			const float frac = a_inst.charge.durability / a_inst.charge.maxDurability;
			if (frac <= Config::Get().AngelWrathThreshold()) {
				CollapseInstance(a_caster, a_inst, true);
			}
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		const FieldDelivery::Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}
		const auto& cfg = Config::Get();
		if (!cfg.AngelEnabled()) {
			return false;
		}

		const auto kind = impact ? Delivery::Resolve(impact->traits.tuning.variant) : KindOf(a_spell);
		if (kind == Kind::kNone || !cfg.AngelMaxLive()) return false;
		const auto tune = impact ? impact->traits.tuning : SpellForms::TuningFor(a_spell, 'Z');
		const std::uint32_t stack = std::max<std::uint32_t>(1, a_projectiles);
		const float         emitters = static_cast<float>(stack);

		while (g_live.size() >= cfg.AngelMaxLive()) {
			auto& oldest = g_live.front();
			auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
			CollapseInstance(caster ? caster : a_caster, oldest, false);
			g_live.erase(g_live.begin());
		}

		const float share = (impact ? impact->traits.impactCost : Construct::LastCost()) / emitters;
		const auto  spawnCount = (kind == Kind::kSeraph) ? stack : 1u;

		for (std::uint32_t i = 0; i < spawnCount; ++i) {
			Instance inst;
			inst.kind = kind;
			inst.caster = a_caster->GetFormID();
			// Never recast the aimed carrier on beam, chain or wheel ticks.
			inst.spell = impact ? 0u : a_spell->GetFormID();
			inst.stack = stack;
			inst.remaining = cfg.AngelDuration() * tune.secondary;
			inst.mass = cfg.AngelMass();
			if (impact) {
				inst.impact = true;
				inst.anchor = inst.pos = impact->point;
				inst.extent = tune.extent;
				inst.charge = FieldDelivery::Charge(share, inst.mass, impact->material);
				// Reserve part of the original budget for dives and shards.
				if (kind == Kind::kSeraph) {
					inst.charge.potential = share * .5f;
					inst.charge.arcane -= inst.charge.potential;
					inst.pos.z += inst.Distance(cfg.AngelLaunchHeight());
				}
				inst.dir = {0.f, 0.f, 0.f};
			} else {
				inst.charge = Construct::Make(share, inst.mass);
				inst.pos = a_caster->GetPosition();
				inst.pos.z += cfg.AngelLaunchHeight();
				inst.pos = Muzzle::From(a_caster, inst.pos);
				inst.dir = AimFrom(a_caster, inst.pos);
			}

			if (a_payloads) {
				for (auto* payload : *a_payloads) {
					if (payload && payload != a_spell) {
						inst.payloads.push_back(payload->GetFormID());
					}
				}
			}

			switch (kind) {
			case Kind::kSeraph:
				inst.radius = cfg.AngelBeamRadius();
				break;
			case Kind::kCherub:
				inst.charge.maxDurability *= cfg.AngelCherubDurabilityMult();
				inst.charge.durability = inst.charge.maxDurability;
				inst.radius = cfg.AngelSanctifyRadius();
				break;
			case Kind::kOphanim:
				inst.charge.maxDurability *= cfg.AngelOphanimDurabilityMult();
				inst.charge.durability = inst.charge.maxDurability;
				SpawnWheels(inst, inst.pos, cfg.AngelWheelCount() + (stack - 1u) * 2u);
				inst.radius = cfg.AngelWheelShieldRadius();
				break;
			}

			inst.radius = inst.Distance(inst.radius) * tune.extent;
			g_live.push_back(std::move(inst));
			auto& live = g_live.back();
			Audio::Play("angel_summon", live.pos, false);
			live.loopSound = Audio::Play("angel_loop", live.pos, true);
		}

		if (const auto hazard = impact ? 0u : HazardFor(a_spell)) {
			auto* anchor = Targeting::CombatTarget(a_caster);
			if (anchor) {
				(void)VmBridge::PlaceHazard(hazard, anchor);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, g_live.empty() ? a_caster->GetPosition() : g_live.back().pos);
			}
		}

		if (impact) VisualFx::OverlayBurst(impact->point, impact->material, 0.8f);
		else Construct::Spawn(a_caster, cfg.AngelDuration());

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Angel] '{}' kind {} x{} for {:.1f}s.",
				a_spell->GetFullName(),
				static_cast<int>(kind),
				spawnCount,
				cfg.AngelDuration());
		}
		return true;
	}

	void Update(float a_seconds)
	{
		g_tickTravel = 0.0f;
		if (g_live.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& inst = *it;
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			if (!caster) {
				Audio::Release(inst.loopSound);
				if (!inst.impact) Construct::Dump(Essence::PlayerActor(), inst.pos, inst.charge.arcane, inst.charge.potential);
				it = g_live.erase(it);
				continue;
			}

			const float tax = cfg.AngelEssencePerSecond() * a_seconds * static_cast<float>(inst.stack);
			if (tax > 0.0f && !Essence::Spend(caster, tax)) {
				CollapseInstance(caster, inst, false);
				it = g_live.erase(it);
				continue;
			}

			inst.remaining -= a_seconds;
			Construct::TickLife(inst.charge, a_seconds, std::max(inst.remaining, 0.0f));
			MaybeWrath(caster, inst);
			if (inst.wrath) {
				it = g_live.erase(it);
				continue;
			}

			if (inst.remaining <= 0.0f || !Construct::Alive(inst.charge)) {
				CollapseInstance(caster, inst, false);
				it = g_live.erase(it);
				continue;
			}

			if (inst.impact && (inst.visualDelay -= a_seconds) <= 0.f) {
				inst.visualDelay = cfg.AngelTickInterval();
				VisualFx::OverlayBurst(inst.pos, inst.charge.material, 0.25f);
				for (const auto& wheel : inst.wheels)
					VisualFx::OverlayBurst(wheel.pos, inst.charge.material, 0.12f);
			}
			switch (inst.kind) {
			case Kind::kSeraph:
				UpdateSeraph(inst, caster, a_seconds);
				break;
			case Kind::kCherub:
				UpdateCherub(inst, caster, a_seconds);
				break;
			case Kind::kOphanim:
				UpdateOphanim(inst, caster, a_seconds);
				break;
			}

			if (inst.wrath) {
				it = g_live.erase(it);
			} else {
				++it;
			}
		}
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float ConsumeTravel()
	{
		const float v = g_tickTravel;
		g_tickTravel = 0.0f;
		return v;
	}

	float TotalPotential()
	{
		float total = 0.0f;
		for (const auto& inst : g_live) {
			total += inst.charge.potential;
		}
		return total;
	}

	float DrainPotential(float a_fraction)
	{
		if (a_fraction <= 0.0f || g_live.empty()) {
			return 0.0f;
		}
		float taken = 0.0f;
		const float share = a_fraction / static_cast<float>(g_live.size());
		for (auto& inst : g_live) {
			taken += Construct::TakePotential(inst.charge, share);
		}
		return taken;
	}

	void Collapse()
	{
		for (auto& inst : g_live) {
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			CollapseInstance(caster ? caster : Essence::PlayerActor(), inst, false);
		}
		g_live.clear();
	}

	void Clear()
	{
		for (auto& inst : g_live) {
			Audio::Release(inst.loopSound);
		}
		g_live.clear();
	}
}
