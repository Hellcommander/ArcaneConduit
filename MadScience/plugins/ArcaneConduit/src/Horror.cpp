#include "Horror.h"
#include "HorrorDelivery.h"
#include "FrameBudget.h"
#include "MaterialCatalog.h"
#include "MaterialFx.h"
#include "Muzzle.h"

#include "Audio.h"
#include "Config.h"
#include "Construct.h"
#include "Essence.h"
#include "Hydra.h"
#include "ClusterBomb.h"
#include "Forking.h"
#include "DevouringChaos.h"
#include "GravityMatrix.h"
#include "EnergyLeach.h"
#include "Kinetics.h"
#include "Motion.h"
#include "Overheat.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "SpellForms.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include "SpellCraft.h"
#include <vector>

namespace ARC::Horror
{
	namespace
	{
		using Delivery::Kind;

		struct Arm
		{
			RE::NiPoint3  pos;
			RE::TESFormID latch{ 0 };
			float         phase{ 0.0f };
			float         remaining{ 0.0f };
			bool          flying{ false };
		};

		struct Instance
		{
			Kind                       kind{ Kind::kNone };
			bool                       impact{ false };
			float                      phaseRate{ 1.f };
			// Presets retain their original units. Impact positions are in metres.
			float Units(float value) const { return impact ? FromLegacyUnits(value) : value; }
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;
			RE::NiPoint3               pos;
			RE::NiPoint3               vel;
			float                      radius{ 0.0f };
			float                      energy{ 0.0f };
			float                      remaining{ 0.0f };
			float                      sinceTick{ 0.0f };
			float                      sinceSpawn{ 0.0f };
			float                      travelled{ 0.0f };
			float                      length{ 0.0f };
			float                      reach{ 1.0f };
			std::uint32_t              stack{ 1 };
			bool                       snapped{ false };
			bool                       pulsed{ false };
			bool                       tensioned{ false };
			std::uint32_t              loopSound{ 0 };
			float                      life0{ 0.0f };
			std::uint32_t              hydraGen{ 0 };
			bool                       hydraGrew{ false };
			std::uint32_t              clusterBombGen{ 0 };
			bool                       clusterBombGrew{ false };
			std::uint32_t              forkingGen{ 0 };
			bool                       forkingGrew{ false };
			bool                       devouringChaos{ false };
			bool                       gravityMatrix{ false };
			std::uint32_t              gravityVolley{ 0 };
			std::vector<Arm>           arms;
		};

		[[nodiscard]] RE::Actor* Hunt(const Instance& inst, RE::Actor* caster, float range)
		{
			if (!inst.impact) return Targeting::NearestHostile(caster, range);
			auto targets = Targeting::HostilesNearPoint(caster, inst.pos, range);
			return targets.empty() ? nullptr : targets.front();
		}

		void PushFrom(RE::Actor* actor, const RE::NiPoint3& origin, float speed)
		{
			auto dir = actor->GetPosition() - origin;
			if (dir.Unitize() > 0.f) (void)Motion::Push(actor, dir * speed);
		}

		std::vector<Instance> g_live;
		std::vector<Instance> g_pending;
		float                 g_tickTravel{ 0.0f };

		[[nodiscard]] Kind KindOf(RE::SpellItem* a_spell)
		{
			if (!a_spell) {
				return Kind::kNone;
			}
			if (a_spell->HasKeywordString(Targeting::kTendrilKeyword)) {
				return Kind::kTendril;
			}
			if (a_spell->HasKeywordString(Targeting::kMawKeyword)) {
				return Kind::kMaw;
			}
			if (a_spell->HasKeywordString(Targeting::kEyeKeyword)) {
				return Kind::kEye;
			}
			if (a_spell->HasKeywordString(Targeting::kMassKeyword)) {
				return Kind::kMass;
			}
			if (a_spell->HasKeywordString(Targeting::kWeaveKeyword)) {
				return Kind::kWeave;
			}
			if (a_spell->HasKeywordString(Targeting::kWraithKeyword)) {
				return Kind::kWraith;
			}
			if (a_spell->HasKeywordString(Targeting::kSeedKeyword)) {
				return Kind::kSeed;
			}
			if (a_spell->HasKeywordString(Targeting::kFleshKeyword)) {
				return Kind::kFlesh;
			}
			if (a_spell->HasKeywordString(Targeting::kRiftKeyword)) {
				return Kind::kRift;
			}
			if (a_spell->HasKeywordString(Targeting::kParasiteKeyword)) {
				return Kind::kParasite;
			}
			if (a_spell->HasKeywordString(Targeting::kFlytrapKeyword)) {
				return Kind::kFlytrap;
			}
			return Kind::kNone;
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().HorrorLaunchHeight();
				auto dir = aim - a_origin;
				if (dir.Unitize() > 0.0f) {
					return dir;
				}
			}

			const auto  angle = a_caster->GetAngle();
			const float yaw = -angle.z;
			const float pitch = -angle.x;
			const float cp = std::cos(pitch);
			RE::NiPoint3 dir;
			dir.x = std::sin(yaw) * cp;
			dir.y = std::cos(yaw) * cp;
			dir.z = std::sin(pitch);
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		[[nodiscard]] RE::NiPoint3 Placement(RE::Actor* a_caster)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				return target->GetPosition();
			}
			auto pos = a_caster->GetPosition();
			pos.z += Config::Get().HorrorLaunchHeight();
			pos = Muzzle::From(a_caster, pos);
			const auto dir = AimFrom(a_caster, pos);
			return pos + (dir * 400.0f);
		}

		void Feed(RE::Actor* a_actor, float a_amount)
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

		void Blast(RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_energy, bool a_outward, bool impact)
		{
			const auto& cfg = Config::Get();
			const float damage = std::min(a_energy * cfg.HorrorEnergyToDamage(), cfg.HorrorMaxDamage());
			if (damage < 1.0f) {
				return;
			}
			const float units = std::clamp(120.0f + damage, 80.0f, 700.0f);
			const float radius = impact ? FromLegacyUnits(units) : units;
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_pos,
				radius,
				cfg.HorrorHurtsCaster() ? nullptr : a_caster);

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
				const float shove = std::clamp(damage * share * cfg.HorrorEnergyToShove(), 1.0f, 20.0f);
				if (impact) {
					PushFrom(victim, a_pos, shove * cfg.MotionShoveSpeed());
				} else if (a_outward) {
					(void)Motion::Shove(anchor, victim, shove);
				} else {
					(void)Motion::Yank(victim, a_caster, shove * 40.0f);
				}
				Kinetics::Track(victim, a_caster);
			}
			if (impact) return;
			Triggers::ReportImpact();
			Construct::Wound(cfg.ConstructTriggerStress());
		}

		void DrainLatch(RE::Actor* a_caster, Instance& a_inst, Arm& a_arm, float a_seconds)
		{
			auto* victim = a_arm.latch ? RE::TESForm::LookupByID<RE::Actor>(a_arm.latch) : nullptr;
			if (!victim || victim->IsDead()) {
				a_arm.latch = 0;
				return;
			}

			const auto& cfg = Config::Get();
			const float taken = cfg.HorrorDrainPerSecond() * a_seconds * static_cast<float>(a_inst.stack);
			Kinetics::ApplyDamage(victim, taken);
			Feed(a_caster, taken * cfg.HorrorTransferShare());
			Essence::RefillActive(a_caster, taken * cfg.ActiveSiphonShare());
			if (!a_inst.impact) Construct::StoreEnergy(taken * 400.0f);
		}

		void Squeeze(RE::Actor* a_caster, Instance& a_inst, Arm& a_arm, RE::TESObjectREFR* a_toward)
		{
			auto* victim = a_arm.latch ? RE::TESForm::LookupByID<RE::Actor>(a_arm.latch) : nullptr;
			if (!victim || !a_toward || victim->IsDead()) {
				a_arm.latch = 0;
				return;
			}

			const auto  yank = Kinetics::Solve(
				Kinetics::MassOf(victim),
				victim->GetPosition().GetDistance(a_inst.impact ? a_inst.pos : a_toward->GetPosition()),
				0.85f,
				Config::Get().ChainMaxSpeed(),
				a_inst.stack);
			if (yank.impulse <= 0.0f) {
				return;
			}
			(void)Motion::Limp(victim);
			if (a_inst.impact) {
				PushFrom(victim, a_inst.pos, -yank.speed);
			} else {
				(void)Motion::Yank(victim, a_toward, yank.impulse);
				Triggers::SampleTension(yank.speed);
				Construct::StoreEnergy(yank.energy);
			}
			Kinetics::Track(victim, a_caster);
		}

		void Constrain(Arm& a_arm, const RE::NiPoint3& a_origin, float a_length)
		{
			auto delta = a_arm.pos - a_origin;
			const float dist = delta.Length();
			if (dist > a_length && dist > 1.0f) {
				a_arm.pos = a_origin + (delta * (a_length / dist));
			}
		}

		void WritheToward(
			Arm&                a_arm,
			const RE::NiPoint3& a_origin,
			const RE::NiPoint3& a_want,
			float               a_length,
			float               a_writhe,
			float               a_seek,
			float               a_seconds)
		{
			auto dir = a_want - a_arm.pos;
			if (dir.Unitize() <= 0.0f) {
				dir = a_want - a_origin;
				if (dir.Unitize() <= 0.0f) {
					dir = { 0.0f, 1.0f, 0.0f };
				}
			}

			a_arm.phase += a_seconds * 7.0f;
			RE::NiPoint3 perp{ -dir.y, dir.x, 0.0f };
			if (perp.Unitize() <= 0.0f) {
				perp = { 1.0f, 0.0f, 0.0f };
			}
			a_arm.pos += dir * (a_seek * a_seconds);
			a_arm.pos += perp * (std::sin(a_arm.phase) * a_writhe * a_seconds);
			a_arm.pos.z += std::cos(a_arm.phase * 0.7f) * a_writhe * 0.35f * a_seconds;
			Constrain(a_arm, a_origin, a_length);
		}

		void SpawnRing(Instance& a_inst, const RE::NiPoint3& a_origin, std::uint32_t a_count, float a_life, bool a_flying)
		{
			const float tau = std::numbers::pi_v<float> * 2.0f;
			const float count = static_cast<float>(std::max(1u, a_count));
			for (std::uint32_t i = 0; i < a_count; ++i) {
				Arm arm;
				const float ang = tau * (static_cast<float>(i) / count);
				arm.pos = a_origin;
				arm.pos.x += std::cos(ang) * a_inst.Units(80.f);
				arm.pos.y += std::sin(ang) * a_inst.Units(80.f);
				arm.pos.z += a_inst.Units(40.f);
				arm.phase = ang;
				arm.remaining = a_life;
				arm.flying = a_flying;
				a_inst.arms.push_back(arm);
			}
		}

		void TickZone(Instance& a_inst, RE::Actor* a_caster, float a_radius, bool a_pull, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.pos,
				a_radius,
				cfg.HorrorHurtsCaster() ? nullptr : a_caster);
			if (caught.empty()) {
				return;
			}

			a_inst.sinceTick += a_seconds;
			const bool pay = a_inst.sinceTick >= cfg.HorrorTickInterval();
			if (pay) {
				a_inst.sinceTick = 0.0f;
				if (!a_inst.impact) Triggers::ReportImpact();
				Audio::Play("horror_bite", a_inst.pos, false);
			}

			auto* anchor = caught.front();
			if (a_pull) {
				(void)Motion::Limp(anchor);
			}

			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				if (pay) {
					const float damage = std::min(
						a_inst.energy * cfg.HorrorEnergyToDamage() * cfg.HorrorTickInterval(),
						cfg.HorrorMaxDamage());
					Kinetics::ApplyDamage(victim, damage);
					ApplyPayloads(a_caster, a_inst, victim);
				}
				if (a_pull && (a_inst.impact || victim != anchor)) {
					(void)Motion::Limp(victim);
					const float dist = a_inst.pos.GetDistance(victim->GetPosition());
					const float falloff = a_radius > 0.0f
						? std::clamp(1.0f - (dist / a_radius), 0.0f, 1.0f)
						: 1.0f;
					const float force = cfg.HorrorMawPull() * falloff * a_seconds *
					                    static_cast<float>(a_inst.stack);
					if (force > 0.0f) {
						if (a_inst.impact) PushFrom(victim, a_inst.pos, -force * cfg.MotionShoveSpeed());
						else (void)Motion::Yank(victim, anchor, force);
						Kinetics::Track(victim, a_caster);
					}
				}
			}
		}

		void StepTips(Instance& a_inst, RE::Actor* a_caster, float a_seconds, float a_length, float a_bite)
		{
			const auto& cfg = Config::Get();
			auto*       toward = a_caster;
			// Share the spatial query across a ring of arms for this tick.
			auto* nearest = a_inst.impact && !a_inst.arms.empty() ?
				Hunt(a_inst, a_caster, a_length + a_inst.Units(cfg.HorrorTendrilLatch())) : nullptr;

			for (auto it = a_inst.arms.begin(); it != a_inst.arms.end();) {
				auto& arm = *it;
				arm.remaining -= a_seconds;
				if (arm.remaining <= 0.0f) {
					it = a_inst.arms.erase(it);
					continue;
				}

				RE::Actor* seek = nullptr;
				if (arm.latch) {
					seek = RE::TESForm::LookupByID<RE::Actor>(arm.latch);
					if (!seek || seek->IsDead()) {
						arm.latch = 0;
						seek = nullptr;
					}
				}
				if (!seek) {
					seek = a_inst.impact ? nearest : Targeting::NearestHostile(a_caster, a_length + 800.0f);
				}
				if (!seek) {
					++it;
					continue;
				}

				auto want = seek->GetPosition();
				want.z += a_inst.Units(60.f);
				if (arm.flying) {
					auto dir = want - arm.pos;
					if (const float distance = dir.Unitize(); distance > 0.f) {
						arm.pos += dir * (a_inst.impact ?
							Delivery::Advance(distance, a_inst.Units(cfg.HorrorParasiteSpeed()), a_seconds) :
							cfg.HorrorParasiteSpeed() * a_seconds);
					}
				} else {
					WritheToward(
						arm,
						a_inst.pos,
						want,
						a_length,
						a_inst.Units(cfg.HorrorTendrilWrithe()),
						a_inst.Units(cfg.HorrorTendrilSeek()),
						a_seconds);
				}

				if (arm.pos.GetDistance(seek->GetPosition()) <= a_inst.Units(cfg.HorrorTendrilLatch())) {
					arm.latch = seek->GetFormID();
					arm.flying = false;
					if (a_bite > 0.0f) {
						Kinetics::ApplyDamage(seek, a_bite * a_seconds);
					}
					Squeeze(a_caster, a_inst, arm, toward);
					DrainLatch(a_caster, a_inst, arm, a_seconds);
					a_inst.sinceTick += a_seconds;
					if (a_inst.sinceTick >= cfg.HorrorTickInterval()) {
						a_inst.sinceTick = 0.0f;
						ApplyPayloads(a_caster, a_inst, seek);
						if (!a_inst.impact) Triggers::ReportImpact();
					}
				}
				++it;
			}
		}

		void StepEye(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			auto*       target = Hunt(a_inst, a_caster, cfg.HorrorEyeBeamLength() * a_inst.reach + (a_inst.impact ? 0.f : 400.f));
			if (target) {
				auto dir = target->GetPosition() - a_inst.pos;
				const float distance = dir.Unitize();
				if (a_inst.impact) {
					// Hover at beam distance instead of overshooting a close target.
					const float approach = std::max(0.f, distance - a_inst.Units(180.f));
					a_inst.vel = dir * (Delivery::Advance(approach, a_inst.Units(cfg.HorrorEyeSpeed()), a_seconds) / a_seconds);
				} else if (distance > 0.f) {
					a_inst.vel = dir * cfg.HorrorEyeSpeed();
				}
			}
			if (a_inst.impact && !target) a_inst.vel = {};
			const auto step = a_inst.vel * a_seconds;
			a_inst.pos += step;
			a_inst.travelled += step.Length();
			g_tickTravel += step.Length();

			a_inst.sinceTick += a_seconds;
			if (a_inst.sinceTick < cfg.HorrorTickInterval() || !target) {
				return;
			}
			a_inst.sinceTick = 0.0f;

			const auto tip = a_inst.pos + ((target->GetPosition() - a_inst.pos));
			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				(a_inst.pos + target->GetPosition()) * 0.5f,
				(cfg.HorrorEyeBeamLength() * a_inst.reach) * 0.5f + a_inst.radius,
				cfg.HorrorHurtsCaster() ? nullptr : a_caster);

			const float damage = std::min(
				a_inst.energy * cfg.HorrorEnergyToDamage() * cfg.HorrorTickInterval(),
				cfg.HorrorMaxDamage());
			std::size_t lit = 0;
			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				auto span = tip - a_inst.pos;
				const float lenSq = span.SqrLength();
				auto rel = victim->GetPosition() - a_inst.pos;
				const float t = lenSq > 0.0001f ? std::clamp(rel.Dot(span) / lenSq, 0.0f, 1.0f) : 0.0f;
				const auto  closest = a_inst.pos + (span * t);
				if (closest.GetDistance(victim->GetPosition()) > a_inst.radius) {
					continue;
				}
				Kinetics::ApplyDamage(victim, damage);
				ApplyPayloads(a_caster, a_inst, victim);
				++lit;
			}
			if (lit > 0) {
				if (!a_inst.impact) Triggers::ReportImpact();
			}
		}

		void GrowSeed(Instance& a_inst)
		{
			const auto& cfg = Config::Get();
			a_inst.kind = Kind::kMaw;
			a_inst.radius = cfg.HorrorMawRadius() * a_inst.reach * std::sqrt(static_cast<float>(a_inst.stack));
			a_inst.vel = {};
			a_inst.remaining = std::max(a_inst.remaining, a_inst.life0 * 0.6f);
			SpawnRing(a_inst, a_inst.pos, cfg.HorrorSeedArms() * a_inst.stack, a_inst.remaining, false);
			a_inst.length = cfg.HorrorTendrilLength() * (a_inst.impact ? a_inst.reach : 1.f);
			if (cfg.Verbose()) {
				REX::DEBUG("[Horror] seed germinated at the impact; {} arms.", a_inst.arms.size());
			}
		}

		[[nodiscard]] RE::NiPoint3 GroundDir(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			auto dir = AimFrom(a_caster, a_origin);
			dir.z = 0.0f;
			if (dir.Unitize() <= 0.0f) {
				dir = { 0.0f, 1.0f, 0.0f };
			}
			return dir;
		}

		// Yank toward a world point. Motion::Yank needs a reference, so the
		// native integrator carries the body along the vector instead.
		void PullToward(
			RE::Actor*          a_caster,
			RE::Actor*          a_victim,
			const RE::NiPoint3& a_dest,
			float               a_stiffness,
			std::uint32_t       a_stack, bool impact)
		{
			if (!a_caster || !a_victim) {
				return;
			}
			auto dir = a_dest - a_victim->GetPosition();
			const float dist = dir.Unitize();
			if (dist <= (impact ? FromLegacyUnits(1.f) : 1.f)) {
				return;
			}
			const auto yank = Kinetics::Solve(
				Kinetics::MassOf(a_victim),
				dist,
				a_stiffness,
				Config::Get().ChainMaxSpeed(),
				a_stack);
			if (yank.impulse <= 0.0f) {
				return;
			}
			(void)Motion::Limp(a_victim);
			if (!Motion::Push(a_victim, dir * yank.speed) && !impact) {
				(void)Motion::Yank(a_victim, a_caster, yank.impulse);
			}
			if (impact) return;
			Triggers::SampleTension(yank.speed);
			Construct::StoreEnergy(yank.energy);
			Construct::Wound(yank.energy * Config::Get().ConstructTensionStress());
			Kinetics::Track(a_victim, a_caster);
		}

		void SpawnTrail(Instance& a_inst, RE::Actor* a_caster, const Impact* impact = nullptr)
		{
			const auto& cfg = Config::Get();
			auto        origin = a_caster->GetPosition();
			auto        dest = origin;
			float       trail = cfg.HorrorFlytrapTrail() * a_inst.reach;

			if (impact) {
				dest = impact->point;
				origin = Delivery::TrailStart(dest, impact->velocity, origin, trail);
			} else if (auto* target = Targeting::CombatTarget(a_caster)) {
				dest = target->GetPosition();
				dest.z = origin.z;
				auto delta = dest - origin;
				delta.z = 0.0f;
				const float dist = delta.Unitize();
				if (dist > 80.0f) {
					trail = std::min(trail, dist);
					dest = origin + (delta * trail);
				} else {
					dest = origin + (GroundDir(a_caster, origin) * trail);
				}
			} else {
				dest = origin + (GroundDir(a_caster, origin) * trail);
			}
			dest.z = origin.z;

			a_inst.pos = dest;
			a_inst.radius = cfg.HorrorMawRadius() * a_inst.reach * 0.85f *
			                std::sqrt(static_cast<float>(a_inst.stack));
			a_inst.length = trail;

			const auto count = std::clamp(
				cfg.HorrorFlytrapVines() + (a_inst.stack - 1u) * 2u,
				6u,
				24u);
			auto step = dest - origin;
			step.z = 0.0f;
			if (count > 0 && step.Unitize() <= 0.0f) {
				step = GroundDir(a_caster, origin);
			}
			for (std::uint32_t i = 1; i <= count; ++i) {
				Arm arm;
				const float t = static_cast<float>(i) / static_cast<float>(count);
				arm.pos = origin + (step * (trail * t));
				arm.pos.z = origin.z + a_inst.Units(8.f);
				arm.phase = t;
				arm.remaining = a_inst.remaining;
				arm.flying = false;
				a_inst.arms.push_back(arm);
			}
		}

		void ReseedChild(Instance& a_child, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			a_child.arms.clear();
			a_child.loopSound = 0;
			a_child.snapped = false;
			a_child.pulsed = false;
			a_child.tensioned = false;
			a_child.sinceTick = 0.0f;
			a_child.sinceSpawn = 0.0f;
			a_child.travelled = 0.0f;
			switch (a_child.kind) {
			case Kind::kTendril:
				SpawnRing(
					a_child,
					a_child.pos,
					cfg.HorrorTendrilCount() + (a_child.stack - 1u) * 2u,
					a_child.remaining,
					false);
				break;
			case Kind::kEye:
				a_child.vel = AimFrom(a_caster, a_child.pos) * cfg.HorrorEyeSpeed();
				break;
			case Kind::kSeed:
				a_child.vel = AimFrom(a_caster, a_child.pos) * cfg.HorrorSeedSpeed();
				break;
			case Kind::kWeave: {
				const auto hostiles = Targeting::HostilesInRange(a_caster, cfg.HorrorWeaveRange() * a_child.reach);
				const auto n = std::min<std::uint32_t>(
					cfg.HorrorWeaveThreads() * a_child.stack,
					static_cast<std::uint32_t>(hostiles.size()));
				for (std::uint32_t i = 0; i < n; ++i) {
					Arm arm;
					arm.pos = hostiles[i]->GetPosition();
					arm.latch = hostiles[i]->GetFormID();
					arm.remaining = a_child.remaining;
					a_child.arms.push_back(arm);
				}
				break;
			}
			case Kind::kFlesh:
				SpawnRing(a_child, a_child.pos, 1 + (a_child.stack - 1u), a_child.remaining, false);
				break;
			case Kind::kParasite:
				SpawnRing(
					a_child,
					a_child.pos,
					cfg.HorrorParasiteCount() + (a_child.stack - 1u) * 2u,
					a_child.remaining,
					true);
				break;
			case Kind::kFlytrap:
				SpawnTrail(a_child, a_caster);
				break;
			default:
				break;
			}
		}

		void EnqueueHydraHorrors(Instance& a_inst, RE::Actor* a_caster)
		{
			if (!a_caster || a_inst.hydraGrew || !Hydra::CanGrow(a_inst.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, a_inst.energy, heads, a_inst.hydraGen)) {
				return;
			}
			auto parentDir = a_inst.vel;
			if (parentDir.Unitize() <= 0.0f) {
				parentDir = { 0.0f, 0.0f, 1.0f };
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_inst.pos,
				parentDir,
				heads,
				Hydra::ResolvePattern(Hydra::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_live.size() + g_pending.size() >= cfg.HorrorMaxLive()) {
					break;
				}
				Instance child = a_inst;
				child.hydraGen = a_inst.hydraGen + 1;
				child.hydraGrew = true;
				child.stack = 1;
				child.energy = std::max(40.0f, a_inst.energy * strength);
				child.remaining = std::max(0.50f, a_inst.life0 * strength);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_inst.radius * std::sqrt(strength));
				child.length = std::max(40.0f, a_inst.length * std::sqrt(strength));
				const auto mut = Hydra::MutateHead(Construct::LastMaterial(), spawned, a_inst.hydraGen);
				child.radius = std::max(24.0f, child.radius * mut.radiusMul);
				child.energy *= mut.speedMul;
				child.pos = a_inst.pos + dir * std::max(a_inst.radius * 0.85f, 80.0f);
				child.vel = dir * std::max(
					std::sqrt(a_inst.vel.SqrLength()) * std::sqrt(strength),
					80.0f);
				ReseedChild(child, a_caster);
				if (child.kind == Kind::kWeave && child.arms.empty()) {
					continue;
				}
				if (child.kind == Kind::kEye || child.kind == Kind::kSeed) {
					const float spd = child.kind == Kind::kEye ?
						cfg.HorrorEyeSpeed() :
						cfg.HorrorSeedSpeed();
					child.vel = dir * (spd * mut.speedMul);
				}
				g_pending.push_back(std::move(child));
				Hydra::Crackle(g_pending.back().pos, dir, Construct::LastMaterial());
				++spawned;
			}
			if (spawned > 0) {
				a_inst.hydraGrew = true;
				Hydra::Announce(a_inst.pos);
			}
		}

		void EnqueueClusterBombHorrors(Instance& a_inst, RE::Actor* a_caster)
		{
			if (!a_caster || a_inst.clusterBombGrew ||
			    !ClusterBomb::CanSplit(a_inst.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			const float speedShare = 1.0f / std::sqrt(n);
			auto parentDir = a_inst.vel;
			if (parentDir.Unitize() <= 0.0f) {
				parentDir = { 0.0f, 0.0f, 1.0f };
			}
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_inst.pos,
				parentDir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Break),
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_live.size() + g_pending.size() >= cfg.HorrorMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Instance child = a_inst;
				child.clusterBombGen = a_inst.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.stack = 1;
				child.energy = std::max(40.0f, a_inst.energy * strength);
				child.remaining = std::max(0.50f, a_inst.life0 * even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_inst.radius * std::sqrt(even));
				child.length = std::max(40.0f, a_inst.length * std::sqrt(even));
				child.pos = a_inst.pos + dir * std::max(a_inst.radius * 0.85f, 80.0f);
				child.vel = dir * std::max(
					std::sqrt(a_inst.vel.SqrLength()) * speedShare,
					80.0f);
				ReseedChild(child, a_caster);
				if (child.kind == Kind::kWeave && child.arms.empty()) {
					continue;
				}
				if (child.kind == Kind::kEye || child.kind == Kind::kSeed) {
					const float spd = child.kind == Kind::kEye ?
						cfg.HorrorEyeSpeed() :
						cfg.HorrorSeedSpeed();
					child.vel = dir * (spd * speedShare);
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_inst.clusterBombGrew = true;
				ClusterBomb::Announce(a_inst.pos);
			}
		}

		void EnqueueForkingHorrors(Instance& a_inst, RE::Actor* a_caster)
		{
			if (!a_caster || a_inst.forkingGrew) {
				return;
			}
			auto parentDir = a_inst.vel;
			if (parentDir.Unitize() <= 0.0f) {
				parentDir = { 0.0f, 0.0f, 1.0f };
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster, a_inst.pos, parentDir, a_inst.forkingGen, Forking::Condition::Impact, share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_live.size() + g_pending.size() >= cfg.HorrorMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Instance child = a_inst;
				child.forkingGen = a_inst.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.stack = 1;
				child.energy = std::max(40.0f, a_inst.energy * share.strength);
				child.remaining = std::max(0.50f, a_inst.life0 * share.even);
				child.life0 = child.remaining;
				child.radius = std::max(24.0f, a_inst.radius * std::sqrt(share.even));
				child.length = std::max(40.0f, a_inst.length * std::sqrt(share.even));
				child.pos = a_inst.pos + dir * std::max(a_inst.radius * 0.85f, 80.0f);
				child.vel = dir * std::max(
					std::sqrt(a_inst.vel.SqrLength()) * share.speedShare,
					80.0f);
				ReseedChild(child, a_caster);
				if (child.kind == Kind::kWeave && child.arms.empty()) {
					continue;
				}
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_inst.forkingGrew = true;
			}
		}

		void FlushPending()
		{
			const auto cap = Config::Get().HorrorMaxLive();
			for (auto& child : g_pending) {
				if (g_live.size() >= cap) {
					break;
				}
				Audio::Play("horror_open", child.pos, false);
				child.loopSound = Audio::Play("horror_loop", child.pos, true);
				g_live.push_back(std::move(child));
			}
			g_pending.clear();
		}

		void TickVines(Instance& a_inst, RE::Actor* a_caster, float a_seconds, std::size_t a_active)
		{
			const auto& cfg = Config::Get();
			const float gas = cfg.HorrorFlytrapGasRadius() * a_inst.reach *
			                  (a_inst.energy > 500.0f ? 1.4f : 1.0f);
			const float bind = std::max(cfg.HorrorFlytrapVineRadius() * a_inst.reach, a_inst.Units(20.f));
			const float radius = std::max(gas, bind);

			a_inst.sinceTick += a_seconds;
			const bool pay = a_inst.sinceTick >= cfg.HorrorTickInterval();
			if (pay) {
				a_inst.sinceTick = 0.0f;
				if (!a_inst.impact) Triggers::ReportImpact();
			}

			const auto n = std::min(a_active, a_inst.arms.size());
			for (std::size_t i = 0; i < n; ++i) {
				auto& arm = a_inst.arms[i];
				arm.phase += a_seconds * 3.0f;
				arm.pos.z = a_inst.pos.z + a_inst.Units(8.f + std::sin(arm.phase) * 4.f);

				const auto caught = Targeting::ActorsNearPoint(
					a_caster,
					arm.pos,
					radius,
					cfg.HorrorHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : caught) {
					if (!victim) {
						continue;
					}
					(void)Motion::Limp(victim);
					PullToward(
						a_caster,
						victim,
						a_inst.pos,
						cfg.HorrorFlytrapBind(),
						a_inst.stack, a_inst.impact);
					arm.latch = victim->GetFormID();
					if (pay) {
						const float damage = std::min(
							a_inst.energy * cfg.HorrorEnergyToDamage() *
								cfg.HorrorTickInterval() * 0.45f,
							cfg.HorrorMaxDamage());
						Kinetics::ApplyDamage(victim, damage);
						ApplyPayloads(a_caster, a_inst, victim);
					}
				}
			}

			if (!a_inst.tensioned && a_inst.energy > 800.0f) {
				a_inst.tensioned = true;
				const auto caught = Targeting::ActorsNearPoint(
					a_caster,
					a_inst.pos,
					a_inst.radius,
					cfg.HorrorHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : caught) {
					if (!victim) {
						continue;
					}
					const float shove = std::clamp(
						a_inst.energy * cfg.HorrorEnergyToShove() * 0.35f,
						1.0f,
						20.0f);
					if (a_inst.impact) PushFrom(victim, a_inst.pos, shove * cfg.MotionShoveSpeed());
					else (void)Motion::Shove(a_caster, victim, shove);
				}
			}
		}

		void SnapMaw(Instance& a_inst, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			const auto  caught = Targeting::ActorsNearPoint(
				a_caster,
				a_inst.pos,
				a_inst.radius,
				cfg.HorrorHurtsCaster() ? nullptr : a_caster);
			for (auto* victim : caught) {
				if (!victim) {
					continue;
				}
				(void)Motion::Limp(victim);
				auto dir = a_inst.pos - victim->GetPosition();
				if (dir.Unitize() > 0.0f) {
					if (!Motion::Push(victim, dir * a_inst.Units(cfg.HorrorFlytrapSnap())) && !a_inst.impact) {
						(void)Motion::Yank(victim, a_caster, cfg.HorrorFlytrapSnap());
					}
				}
				Kinetics::ApplyDamage(
					victim,
					std::min(a_inst.energy * cfg.HorrorEnergyToDamage() * 0.35f, cfg.HorrorMaxDamage()));
				ApplyPayloads(a_caster, a_inst, victim);
				Kinetics::Track(victim, a_caster);
				if (!a_inst.arms.empty()) {
					a_inst.arms.back().latch = victim->GetFormID();
				}
			}
			if (!caught.empty()) {
				if (!a_inst.impact) Triggers::ReportImpact();
				if (!a_inst.impact) Construct::Wound(cfg.ConstructTriggerStress());
			}
		}

		void DigestHold(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			TickZone(a_inst, a_caster, a_inst.radius * 0.70f, true, a_seconds);

			if (a_inst.arms.empty()) {
				return;
			}
			auto& arm = a_inst.arms.back();
			if (!arm.latch) {
				if (auto* hunt = Hunt(a_inst, a_caster, a_inst.radius + a_inst.Units(200.f))) {
					if (a_inst.pos.GetDistance(hunt->GetPosition()) <= a_inst.radius) {
						arm.latch = hunt->GetFormID();
					}
				}
			}
			if (arm.latch) {
				DrainLatch(a_caster, a_inst, arm, a_seconds);
			}

			const float held = a_inst.sinceSpawn - cfg.HorrorFlytrapCharge() -
			                   cfg.HorrorFlytrapOpen();
			if (!a_inst.pulsed && held >= cfg.HorrorFlytrapDigest() && arm.latch) {
				a_inst.pulsed = true;
				const float cost = a_inst.energy * 0.35f;
				a_inst.energy = std::max(0.0f, a_inst.energy - cost);
				if (auto* victim = RE::TESForm::LookupByID<RE::Actor>(arm.latch)) {
					Kinetics::ApplyDamage(
						victim,
						std::min(cost * cfg.HorrorEnergyToDamage(), cfg.HorrorMaxDamage()));
					ApplyPayloads(a_caster, a_inst, victim);
					(void)Motion::Limp(victim);
					DrainLatch(a_caster, a_inst, arm, cfg.HorrorFlytrapDigest() / a_inst.phaseRate);
				}
				if (!a_inst.impact) Construct::Wound(cfg.ConstructTriggerStress());
				if (!a_inst.impact) Triggers::ReportImpact();
			}
		}

		void ShredSplit(RE::Actor* a_caster, Instance& a_inst)
		{
			if (!a_caster) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t n = 0;
			for (auto& arm : a_inst.arms) {
				if (n >= 3) {
					break;
				}
				const auto caught = Targeting::ActorsNearPoint(
					a_caster,
					arm.pos,
					a_inst.Units(220.f),
					cfg.HorrorHurtsCaster() ? nullptr : a_caster);
				for (auto* victim : caught) {
					if (!victim) {
						continue;
					}
					(void)Motion::Limp(victim);
					PullToward(a_caster, victim, arm.pos, 0.70f, a_inst.stack, a_inst.impact);
					Kinetics::ApplyDamage(
						victim,
						std::min(a_inst.energy * cfg.HorrorEnergyToDamage() * 0.12f, cfg.HorrorMaxDamage()));
					ApplyPayloads(a_caster, a_inst, victim);
				}
				++n;
			}
		}

		void StepFlytrap(Instance& a_inst, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			a_inst.sinceSpawn += a_seconds * a_inst.phaseRate;

			const float charge = cfg.HorrorFlytrapCharge();
			const float open = cfg.HorrorFlytrapOpen();
			const float grow = std::clamp(a_inst.sinceSpawn / std::max(0.15f, charge * 0.55f), 0.0f, 1.0f);
			const auto  active = static_cast<std::size_t>(
				std::max(1.0f, std::ceil(static_cast<float>(a_inst.arms.size()) * grow)));
			TickVines(a_inst, a_caster, a_seconds, active);

			if (a_inst.sinceSpawn < charge) {
				const float telegraph = a_inst.radius * (0.25f + 0.35f * (a_inst.sinceSpawn / charge));
				TickZone(a_inst, a_caster, telegraph, true, a_seconds * 0.35f);
				return;
			}
			if (a_inst.sinceSpawn < charge + open) {
				TickZone(a_inst, a_caster, a_inst.radius, true, a_seconds);
				return;
			}
			if (!a_inst.snapped) {
				a_inst.snapped = true;
				Audio::Play("horror_snap", a_inst.pos, false);
				SnapMaw(a_inst, a_caster);
			}
			DigestHold(a_inst, a_caster, a_seconds);
		}
	}

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads, const Impact* impact)
	{
		if (!a_caster || !a_spell) {
			return false;
		}

		const auto& cfg = Config::Get();
		if (!cfg.HorrorEnabled()) {
			return false;
		}

		const auto tuning = SpellForms::TuningFor(a_spell, 'U');
		if (tuning.projectileImpact != (impact != nullptr)) return false;
		const auto kind = impact ? Delivery::Resolve(tuning.variant) : KindOf(a_spell);
		if (kind == Kind::kNone) {
			return false;
		}

		Instance inst;
		inst.kind = kind;
		inst.caster = a_caster->GetFormID();
		inst.impact = impact != nullptr;
		inst.spell = impact ? 0 : a_spell->GetFormID();  // No carrier recasts on ticks.
		inst.stack = std::max<std::uint32_t>(1, a_projectiles);
		inst.reach = inst.Units(tuning.extent);  // Scale configured lengths once.
		inst.remaining = cfg.HorrorDuration() * tuning.secondary;
		inst.energy = 220.0f * static_cast<float>(inst.stack);
		if (impact) {
			inst.pos = impact->point;
			inst.vel = {};
		} else {
			inst.pos = a_caster->GetPosition();
			inst.pos.z += cfg.HorrorLaunchHeight();
			inst.pos = Muzzle::From(a_caster, inst.pos);
		}

		if (a_payloads) {
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					inst.payloads.push_back(payload->GetFormID());
				}
			}
		}

		const float emitters = static_cast<float>(inst.stack);

		switch (kind) {
		case Kind::kTendril:
			inst.length = cfg.HorrorTendrilLength();
			SpawnRing(inst, inst.pos, cfg.HorrorTendrilCount() + (inst.stack - 1u) * 2u, inst.remaining, false);
			break;
		case Kind::kMaw:
			if (!impact) inst.pos = Placement(a_caster);
			inst.radius = cfg.HorrorMawRadius() * std::sqrt(emitters);
			break;
		case Kind::kEye:
			if (!impact) inst.vel = AimFrom(a_caster, inst.pos) * cfg.HorrorEyeSpeed();
			inst.radius = cfg.HorrorEyeBeamRadius();
			break;
		case Kind::kMass:
			if (!impact) inst.pos = Placement(a_caster);
			inst.radius = cfg.HorrorMassRadius() * std::sqrt(emitters);
			break;
		case Kind::kWeave: {
			const float range = cfg.HorrorWeaveRange() * inst.reach;
			const auto hostiles = impact ? Targeting::HostilesNearPoint(a_caster, inst.pos, range)
			                             : Targeting::HostilesInRange(a_caster, range);
			const auto n = std::min<std::uint32_t>(
				cfg.HorrorWeaveThreads() * inst.stack,
				static_cast<std::uint32_t>(hostiles.size()));
			for (std::uint32_t i = 0; i < n; ++i) {
				Arm arm;
				arm.pos = hostiles[i]->GetPosition();
				arm.latch = hostiles[i]->GetFormID();
				arm.remaining = inst.remaining;
				inst.arms.push_back(arm);
			}
			if (inst.arms.empty()) {
				return false;
			}
			break;
		}
		case Kind::kWraith:
			inst.radius = cfg.HorrorWraithRadius();
			break;
		case Kind::kSeed:
			if (!impact) inst.vel = AimFrom(a_caster, inst.pos) * cfg.HorrorSeedSpeed();
			break;
		case Kind::kFlesh:
			inst.length = cfg.HorrorFleshLength();
			SpawnRing(inst, inst.pos, 1 + (inst.stack - 1u), inst.remaining, false);
			break;
		case Kind::kRift:
			if (!impact) inst.pos = Placement(a_caster);
			inst.radius = cfg.HorrorRiftRadius() * std::sqrt(emitters);
			inst.length = cfg.HorrorTendrilLength() * 0.55f;
			break;
		case Kind::kParasite:
			SpawnRing(
				inst,
				inst.pos,
				cfg.HorrorParasiteCount() + (inst.stack - 1u) * 2u,
				inst.remaining,
				true);
			inst.length = cfg.HorrorTendrilLength();
			break;
		case Kind::kFlytrap:
			{
				const float phases = cfg.HorrorFlytrapCharge() + cfg.HorrorFlytrapOpen() + cfg.HorrorFlytrapDigest();
				if (impact) inst.phaseRate = Delivery::PhaseRate(inst.remaining, phases);
				else inst.remaining = std::max(inst.remaining, phases + 3.f);
				SpawnTrail(inst, a_caster, impact);
			}
			break;
		default:
			return false;
		}

		if (kind != Kind::kFlytrap) {
			inst.radius *= inst.reach;
			inst.length *= inst.reach;
		}

		if (impact && kind == Kind::kSeed) GrowSeed(inst);

		// A failed Weave must not evict an existing instance.
		if (!cfg.HorrorMaxLive()) return false;
		if (g_live.size() >= cfg.HorrorMaxLive()) {
			auto& oldest = g_live.front();
			auto* caster = oldest.caster ? RE::TESForm::LookupByID<RE::Actor>(oldest.caster) : nullptr;
			if (caster) {
				Blast(caster, oldest.pos, oldest.energy, true, oldest.impact);
			} else if (!oldest.impact) {
				Construct::Dump(Essence::PlayerActor(), oldest.pos, 0.0f, oldest.energy);
			}
			Audio::Release(oldest.loopSound);
			g_live.erase(g_live.begin());
		}

		if (const auto hazard = SpellForms::ProfileHazard(a_spell); !impact && hazard) {
			auto* anchor = Targeting::CombatTarget(a_caster);
			if (anchor) {
				(void)VmBridge::PlaceHazard(hazard, anchor);
			} else {
				(void)VmBridge::PlaceHazardAt(hazard, a_caster, inst.pos);
			}
		}

		if (cfg.Verbose()) {
			REX::DEBUG(
				"[Horror] '{}' kind {} x{} for {:.1f}s, {} arm(s).",
				a_spell->GetFullName(),
				static_cast<int>(kind),
				inst.stack,
				inst.remaining,
				inst.arms.size());
		}

		g_live.push_back(std::move(inst));
		auto& live = g_live.back();
		live.life0 = live.remaining;
		if (!impact && Hydra::Active()) {
			live.hydraGen = 1;
		}
		if (!impact && ClusterBomb::Active()) {
			live.clusterBombGen = 1;
		}
		if (!impact && Forking::Active()) {
			live.forkingGen = 1;
		}
		if (!impact && DevouringChaos::Active()) {
			live.devouringChaos = true;
		}
		if (!impact && GravityMatrix::Active()) {
			live.gravityMatrix = true;
			live.gravityVolley = GravityMatrix::Volley();
		}
		Audio::Play("horror_open", live.pos, false);
		live.loopSound = Audio::Play("horror_loop", live.pos, true);
		if (!impact) {
			Construct::SpawnAt(a_caster, live.pos, live.remaining);
		} else if (!FrameBudget::SkipCosmetic()) {
			const auto material = FLP::Catalog::Lookup(SpellForms::TraitsFor(a_spell).impactMaterial);
			if (material) MaterialFx::EmitDebris(live.pos, *material, 0.75f);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		g_tickTravel = 0.0f;
		if (a_seconds <= 0.0f) {
			return;
		}

		FlushPending();
		if (g_live.empty()) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_live.begin(); it != g_live.end();) {
			auto& inst = *it;
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			if (!caster) {
				Audio::Play("horror_collapse", inst.pos, false);
				Audio::Release(inst.loopSound);
				if (!inst.impact) Construct::Dump(Essence::PlayerActor(), inst.pos, 0.0f, inst.energy);
				it = g_live.erase(it);
				continue;
			}

			const float tax = cfg.HorrorEssencePerSecond() * a_seconds *
			                  static_cast<float>(inst.stack);
			const bool starved = tax > 0.f && !Essence::Spend(caster, tax);
			if (!starved) inst.remaining -= a_seconds;
			if (starved || inst.remaining <= 0.f) {
				if (inst.kind == Kind::kFlytrap) {
					ShredSplit(caster, inst);
				}
				if (!inst.impact) {
					EnqueueHydraHorrors(inst, caster);
					EnqueueClusterBombHorrors(inst, caster);
					EnqueueForkingHorrors(inst, caster);
					if (inst.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
						(void)GravityMatrix::OpenField(
							caster,
							inst.pos,
							inst.energy,
							0.0f,
							GravityMatrix::Condition::Break,
							0,
							false,
							inst.gravityVolley);
					}
					if (EnergyLeach::Live()) {
						(void)EnergyLeach::HarvestAt(caster, inst.pos, 0.0f, inst.energy, nullptr);
					}
					if (inst.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
						(void)DevouringChaos::OpenField(
							caster,
							inst.pos,
							inst.energy,
							0.0f,
							DevouringChaos::Condition::Break,
							0,
							false);
					}
				}
				Audio::Play("horror_collapse", inst.pos, false);
				Audio::Release(inst.loopSound);
				Blast(caster, inst.pos, inst.energy, true, inst.impact);
				it = g_live.erase(it);
				continue;
			}

			switch (inst.kind) {
			case Kind::kTendril:
				if (!inst.impact) {
					inst.pos = caster->GetPosition();
					inst.pos.z += cfg.HorrorLaunchHeight();
					inst.pos = Muzzle::From(caster, inst.pos);
				}
				StepTips(inst, caster, a_seconds, inst.length, 0.0f);
				break;
			case Kind::kMaw:
				TickZone(inst, caster, inst.radius, true, a_seconds);
				StepTips(inst, caster, a_seconds, cfg.HorrorTendrilLength() * inst.reach * 0.7f, 0.0f);
				break;
			case Kind::kEye:
				StepEye(inst, caster, a_seconds);
				break;
			case Kind::kMass: {
				if (auto* hunt = Hunt(inst, caster, 2400.f * (inst.impact ? inst.reach : 1.f))) {
					auto dir = hunt->GetPosition() - inst.pos;
					if (const float distance = dir.Unitize(); distance > 0.f) {
						const auto step = dir * (inst.impact ?
							Delivery::Advance(distance, inst.Units(cfg.HorrorMassSpeed()), a_seconds) :
							cfg.HorrorMassSpeed() * a_seconds);
						inst.pos += step;
						inst.travelled += step.Length();
						g_tickTravel += step.Length();
					}
				}
				TickZone(inst, caster, inst.radius, true, a_seconds);
				break;
			}
			case Kind::kWeave:
				if (!inst.impact) inst.pos = caster->GetPosition();
				for (auto& arm : inst.arms) {
					Squeeze(caster, inst, arm, caster);
					DrainLatch(caster, inst, arm, a_seconds);
					if (auto* victim = arm.latch ? RE::TESForm::LookupByID<RE::Actor>(arm.latch) : nullptr) {
						arm.pos = victim->GetPosition();
					}
				}
				inst.sinceTick += a_seconds;
				if (inst.sinceTick >= cfg.HorrorTickInterval()) {
					inst.sinceTick = 0.0f;
					for (const auto& arm : inst.arms) {
						if (auto* victim = arm.latch ? RE::TESForm::LookupByID<RE::Actor>(arm.latch) : nullptr) {
							ApplyPayloads(caster, inst, victim);
						}
					}
					if (!inst.impact) Triggers::ReportImpact();
				}
				break;
			case Kind::kWraith:
				inst.sinceSpawn += a_seconds;
				if (inst.sinceSpawn >= cfg.HorrorWraithFlicker()) {
					inst.sinceSpawn = 0.0f;
					if (auto* hunt = Hunt(inst, caster, 2200.f * (inst.impact ? inst.reach : 1.f))) {
						auto dir = hunt->GetPosition() - inst.pos;
						if (const float distance = dir.Unitize(); distance > 0.f) {
							inst.pos += dir * (inst.impact ? std::min(distance, inst.Units(cfg.HorrorWraithHop())) : cfg.HorrorWraithHop());
							inst.pos.z += inst.Units(40.f);
						}
					}
				}
				TickZone(inst, caster, inst.radius, false, a_seconds);
				break;
			case Kind::kSeed: {
				const auto step = inst.vel * a_seconds;
				inst.pos += step;
				inst.travelled += step.Length();
				g_tickTravel += step.Length();
				const auto nearby = Targeting::ActorsNearPoint(
					caster,
					inst.pos,
					70.0f,
					cfg.HorrorHurtsCaster() ? nullptr : caster);
				if (!nearby.empty() || inst.travelled >= cfg.HorrorSeedRange() * inst.reach) {
					GrowSeed(inst);
				}
				break;
			}
			case Kind::kFlesh:
				if (!inst.impact) {
					inst.pos = caster->GetPosition();
					inst.pos.z += cfg.HorrorLaunchHeight();
					inst.pos = Muzzle::From(caster, inst.pos);
				}
				StepTips(inst, caster, a_seconds, inst.length, cfg.HorrorFleshBite());
				break;
			case Kind::kRift:
				TickZone(inst, caster, inst.radius, false, a_seconds);
				inst.sinceSpawn += a_seconds;
				if (inst.sinceSpawn >= cfg.HorrorRiftSpawnInterval()) {
					inst.sinceSpawn = 0.0f;
					SpawnRing(inst, inst.pos, 1, cfg.HorrorRiftSpawnLife(), false);
				}
				StepTips(inst, caster, a_seconds, inst.length, 0.0f);
				break;
			case Kind::kParasite:
				StepTips(inst, caster, a_seconds, inst.length, cfg.HorrorDrainPerSecond() * 0.15f);
				if (!inst.arms.empty()) {
					// Fused on purpose: unfused heat is zero by default, and
					// the drawback of a live swarm is that it cooks the array
					// for as long as it is allowed to stay in the world.
					Overheat::Add(0.4f * a_seconds * static_cast<float>(inst.stack), 1.0f, true);
				}
				break;
			case Kind::kFlytrap:
				StepFlytrap(inst, caster, a_seconds);
				break;
			default:
				break;
			}

			Audio::Move(inst.loopSound, inst.pos);
			++it;
		}

		FlushPending();
	}

	std::size_t Count()
	{
		return g_live.size();
	}

	float ConsumeTravel()
	{
		const float travelled = g_tickTravel;
		g_tickTravel = 0.0f;
		return travelled;
	}

	void Collapse()
	{
		const bool dump = Config::Get().ConstructSwapReleases();
		for (auto& inst : g_live) {
			auto* caster = inst.caster ? RE::TESForm::LookupByID<RE::Actor>(inst.caster) : nullptr;
			if (inst.kind == Kind::kFlytrap && dump) {
				ShredSplit(caster, inst);
			}
			const float energy = dump ? inst.energy : inst.energy * 0.12f;
			if (caster) {
				Blast(caster, inst.pos, energy, true, inst.impact);
			} else {
				if (!inst.impact) Construct::Dump(Essence::PlayerActor(), inst.pos, 0.0f, energy);
			}
			inst.energy = 0.0f;
			Audio::Play("horror_collapse", inst.pos, false);
			Audio::Release(inst.loopSound);
		}
		Clear();
	}

	void Clear()
	{
		for (auto& inst : g_live) {
			Audio::Release(inst.loopSound);
		}
		g_live.clear();
		g_pending.clear();
		g_tickTravel = 0.0f;
	}
}
