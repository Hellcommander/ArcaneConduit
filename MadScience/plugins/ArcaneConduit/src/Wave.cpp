#include "Wave.h"
#include "WaveDelivery.h"
#include "WorldRay.h"
#include "FrameBudget.h"
#include "MaterialCatalog.h"
#include "MaterialFx.h"
#include "SpellCraft.h"
#include "SpellForms.h"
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
#include "Seeking.h"
#include "Input.h"
#include "MouthInput.h"
#include "Kinetics.h"
#include "Host.h"
#include "Liquid.h"
#include "Motion.h"
#include "PlanetContext.h"
#include "SurfaceFlow.h"
#include "Targeting.h"
#include "Triggers.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Wave
{
	namespace
	{
		enum class Kind : std::uint8_t
		{
			kBeam,
			kPulse
		};

		enum class Force : std::uint8_t
		{
			kNone,
			kPull,
			kPush
		};

		struct Immune
		{
			RE::TESFormID id{ 0 };
			float         remaining{ 0.0f };
		};

		struct Front
		{
			RE::TESFormID              caster{ 0 };
			RE::TESFormID              spell{ 0 };
			std::vector<RE::TESFormID> payloads;

			bool impact{ false };
			float impactLength{ 0.f };
			std::uint32_t material{ 0 };
			Kind  kind{ Kind::kBeam };
			Force force{ Force::kNone };

			RE::NiPoint3 origin;
			RE::NiPoint3 dir;

			// Beam: power, in energy per second. Pulse: the whole budget.
			float energy{ 0.0f };
			float radius{ 0.0f };
			float startRadius{ 0.0f };
			float reach{ 1.0f };
			float pulseSpeed{ 1.0f };
			float remaining{ 0.0f };
			float life0{ 0.0f };
			// Impulse per second along the ray. Extra emitters stack linearly.
			float forceRate{ 0.0f };
			// Time since the beam last paid out, so its element lands at a
			// cadence the VM can survive.
			float sinceTick{ 0.0f };
			std::uint32_t stack{ 1 };
			// Kinetic DPS from fBeamPower. Pull/push without Beam skip this;
			// collisions from the force still bill through Kinetics.
			bool burns{ true };
			// Player hold-to-channel. Essence is the running cost; leftover
			// on release is zero because the power was already delivered as DPS.
			bool  channel{ false };
			float elapsed{ 0.0f };
			float sinceFire{ 0.0f };
			std::uint32_t hydraGen{ 0 };
			bool          hydraGrew{ false };
			std::uint32_t clusterBombGen{ 0 };
			bool          clusterBombGrew{ false };
			std::uint32_t forkingGen{ 0 };
			bool          forkingGrew{ false };
			bool          devouringChaos{ false };
			bool          gravityMatrix{ false };
			std::uint32_t gravityVolley{ 0 };
			bool          seeking{ false };
			Seeking::Guidance seek{};

			std::vector<Immune> immune;
		};

		std::vector<Front> g_fronts;
		std::vector<Front> g_pending;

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

		[[nodiscard]] bool IsImmune(const Front& a_front, RE::TESFormID a_id)
		{
			return std::any_of(
				a_front.immune.begin(),
				a_front.immune.end(),
				[a_id](const Immune& a_entry) {
					return a_entry.id == a_id && a_entry.remaining > 0.0f;
				});
		}

		void MakeImmune(Front& a_front, RE::TESFormID a_id, float a_seconds)
		{
			for (auto& entry : a_front.immune) {
				if (entry.id == a_id) {
					entry.remaining = std::max(entry.remaining, a_seconds);
					return;
				}
			}
			a_front.immune.push_back({ a_id, a_seconds });
		}

		[[nodiscard]] float Leftover(const Front& a_front)
		{
			if (a_front.kind == Kind::kBeam) {
				if (a_front.channel) {
					return 0.0f;
				}
				return a_front.energy * std::max(a_front.remaining, 0.0f);
			}
			if (a_front.life0 <= 0.0f) {
				return a_front.energy;
			}
			return a_front.energy * std::clamp(a_front.remaining / a_front.life0, 0.0f, 1.0f);
		}

		void ConvertLeftover(Front& a_front, RE::Actor* a_caster);

		void EnqueueHydraFronts(Front& a_front, RE::Actor* a_caster)
		{
			if (!a_caster || a_front.hydraGrew || a_front.kind != Kind::kPulse) {
				return;
			}
			if (!Hydra::CanGrow(a_front.hydraGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  heads = Hydra::HeadCount();
			if (!Hydra::PayGrow(a_caster, Leftover(a_front), heads, a_front.hydraGen)) {
				return;
			}
			const float strength = Hydra::HeadStrength();
			std::vector<RE::NiPoint3> dirs;
			Hydra::FillHeadDirs(
				a_caster,
				a_front.origin,
				a_front.dir,
				heads,
				Hydra::Pattern::Radial,
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_fronts.size() + g_pending.size() >= cfg.WaveMaxLive()) {
					break;
				}
				Front child = a_front;
				child.hydraGen = a_front.hydraGen + 1;
				child.hydraGrew = true;
				child.immune.clear();
				child.channel = false;
				child.energy *= strength;
				child.startRadius = std::max(8.0f, a_front.startRadius * strength);
				child.radius = child.startRadius;
				child.remaining = std::max(0.12f, a_front.life0 * strength);
				child.life0 = child.remaining;
				const auto mut = Hydra::MutateHead(Construct::LastMaterial(), spawned, a_front.hydraGen);
				child.energy *= mut.speedMul;
				child.radius *= mut.radiusMul;
				child.startRadius = child.radius;
				child.origin = a_front.origin + dir * std::max(a_front.radius, 40.0f);
				child.dir = dir;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_front.hydraGrew = true;
				Hydra::Announce(a_front.origin);
			}
		}

		void EnqueueClusterBombFronts(Front& a_front, RE::Actor* a_caster)
		{
			if (!a_caster || a_front.clusterBombGrew || a_front.kind != Kind::kPulse) {
				return;
			}
			if (!ClusterBomb::CanSplit(a_front.clusterBombGen)) {
				return;
			}
			const auto& cfg = Config::Get();
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / n;
			const float strength = std::min(even, ClusterBomb::SubStrength());
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				a_front.origin,
				a_front.dir,
				subs,
				ClusterBomb::Pattern::Radial,
				dirs);
			std::uint32_t spawned = 0;
			for (const auto& dir : dirs) {
				if (g_fronts.size() + g_pending.size() >= cfg.WaveMaxLive()) {
					break;
				}
				if (spawned >= ClusterBomb::MaxLiveSubs()) {
					break;
				}
				Front child = a_front;
				child.clusterBombGen = a_front.clusterBombGen + 1;
				child.clusterBombGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.immune.clear();
				child.channel = false;
				child.energy *= strength;
				child.startRadius = std::max(8.0f, a_front.startRadius * even);
				child.radius = child.startRadius;
				child.remaining = std::max(0.12f, a_front.life0 * even);
				child.life0 = child.remaining;
				child.origin = a_front.origin + dir * std::max(a_front.radius, 40.0f);
				child.dir = dir;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_front.clusterBombGrew = true;
				ClusterBomb::Announce(a_front.origin);
			}
		}

		void EnqueueForkingFronts(Front& a_front, RE::Actor* a_caster)
		{
			if (!a_caster || a_front.forkingGrew || a_front.kind != Kind::kPulse) {
				return;
			}
			Forking::NativeShare share;
			if (!Forking::PrepareNativeSplit(
					a_caster,
					a_front.origin,
					a_front.dir,
					a_front.forkingGen,
					Forking::Condition::Impact,
					share)) {
				return;
			}
			const auto& cfg = Config::Get();
			std::uint32_t spawned = 0;
			for (const auto& dir : share.dirs) {
				if (g_fronts.size() + g_pending.size() >= cfg.WaveMaxLive()) {
					break;
				}
				if (spawned >= Forking::MaxLiveHeads()) {
					break;
				}
				Front child = a_front;
				child.forkingGen = a_front.forkingGen + 1;
				child.forkingGrew = false;
				child.hydraGen = 0;
				child.hydraGrew = true;
				child.clusterBombGen = 0;
				child.clusterBombGrew = true;
				child.immune.clear();
				child.channel = false;
				child.energy *= share.strength;
				child.startRadius = std::max(8.0f, a_front.startRadius * share.even);
				child.radius = child.startRadius;
				child.remaining = std::max(0.12f, a_front.life0 * share.even);
				child.life0 = child.remaining;
				child.origin = a_front.origin + dir * std::max(a_front.radius, 40.0f);
				child.dir = dir;
				g_pending.push_back(std::move(child));
				++spawned;
			}
			if (spawned > 0) {
				a_front.forkingGrew = true;
			}
		}

		void ConvertLeftover(Front& a_front, RE::Actor* a_caster)
		{
			// The impact has already paid for its effect and has no live cast scope.
			if (a_front.impact) return;
			EnqueueHydraFronts(a_front, a_caster);
			EnqueueClusterBombFronts(a_front, a_caster);
			EnqueueForkingFronts(a_front, a_caster);
			if (a_front.gravityMatrix || GravityMatrix::Active() || GravityMatrix::Armed()) {
				(void)GravityMatrix::OpenField(
					a_caster,
					a_front.origin,
					0.0f,
					Leftover(a_front),
					GravityMatrix::Condition::Break,
					0,
					false,
					a_front.gravityVolley);
			}
			if (EnergyLeach::Live()) {
				(void)EnergyLeach::HarvestAt(
					a_caster, a_front.origin, 0.0f, Leftover(a_front), nullptr);
			}
			if (a_front.devouringChaos || DevouringChaos::Active() || DevouringChaos::Armed()) {
				(void)DevouringChaos::OpenField(
					a_caster,
					a_front.origin,
					0.0f,
					Leftover(a_front),
					DevouringChaos::Condition::Break,
					0,
					false);
			}
			Construct::Dump(a_caster, a_front.origin, 0.0f, Leftover(a_front));
		}

		[[nodiscard]] RE::NiPoint3 AimFrom(RE::Actor* a_caster, const RE::NiPoint3& a_origin)
		{
			if (auto* target = Targeting::CombatTarget(a_caster)) {
				auto aim = target->GetPosition();
				aim.z += Config::Get().WaveLaunchHeight();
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

		void ApplyPayloads(RE::Actor* a_caster, const Front& a_front, RE::Actor* a_victim)
		{
			if (a_front.impact || !a_caster || !a_victim->IsHostileToActor(a_caster)) {
				return;
			}
			if (auto* spell = a_front.spell ?
					RE::TESForm::LookupByID<RE::SpellItem>(a_front.spell) :
					nullptr) {
				(void)VmBridge::CastSpell(a_caster, spell, a_victim);
			}
			for (const auto id : a_front.payloads) {
				if (auto* payload = RE::TESForm::LookupByID<RE::SpellItem>(id)) {
					(void)VmBridge::CastSpell(a_caster, payload, a_victim);
				}
			}
		}

		// A collision can be at chest height while the actor reference is at
		// the feet. Test both points and the head for the narrow impact lines.
		[[nodiscard]] Closest BeamContact(const Front& front, RE::NiPoint3 pos, const RE::NiPoint3& tip)
		{
			auto best = ClosestOnSegment(pos, front.origin, tip);
			if (front.impact) {
				for (int i = 0; i < 2; ++i) {
					pos.z += .8f;
					const auto test = ClosestOnSegment(pos, front.origin, tip);
					if (test.distance < best.distance) best = test;
				}
			}
			return best;
		}

		void AimBeam(Front& a_front, RE::Actor* a_caster)
		{
			const auto& cfg = Config::Get();
			auto        muzzle = a_caster->GetPosition();
			muzzle.z += cfg.WaveLaunchHeight();
			muzzle = Muzzle::From(a_caster, muzzle);
			a_front.origin = muzzle;
			a_front.dir = AimFrom(a_caster, muzzle);
		}

		// Force along the ray, every frame. Same units as a well's pull:
		// impulse per second, scaled by dt so a faster machine is not a
		// stronger beam. Bodies on the line are limp'd so animation does not
		// eat the shove. Pull stops short of the muzzle so the caster is not
		// a blender.
		void BeamForce(Front& a_front, RE::Actor* a_caster, float a_seconds)
		{
			if (a_front.force == Force::kNone || a_front.forceRate <= 0.0f) {
				return;
			}

			const auto& cfg = Config::Get();
			const float hitch = std::min(a_seconds, 0.05f);
			const float impulse = a_front.forceRate * hitch;
			if (impulse <= 0.0f) {
				return;
			}

			const float length = a_front.impact ? a_front.impactLength : PlanetContext::Range(cfg.WaveBeamLength()) * a_front.reach;
			const auto  muzzle = a_front.origin;
			const auto  tip = muzzle + (a_front.dir * length);
			const auto  midpoint = muzzle + (a_front.dir * (length * 0.5f));
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				midpoint,
				(length * 0.5f) + a_front.radius + (a_front.impact ? 1.6f : 0.f),
				cfg.WaveHurtsCaster() ? nullptr : a_caster);

			const float stop = a_front.impact ? FromLegacyUnits(cfg.WaveBeamStopRange()) : cfg.WaveBeamStopRange();
			const float thick = std::max(a_front.radius, a_front.impact ? .001f : 1.f);

			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				const auto hit = BeamContact(a_front, victim->GetPosition(), tip);
				if (hit.distance > a_front.radius) {
					continue;
				}
				if (a_front.force == Force::kPull && (hit.along * length) < stop) {
					continue;
				}

				const float centering =
					1.0f - std::clamp(hit.distance / thick, 0.0f, 1.0f);
				const float paid = impulse * centering;
				if (paid <= 0.0f) {
					continue;
				}

				(void)Motion::Limp(victim);
				const float mass = std::max(Kinetics::MassOf(victim), 1.0f);
				const float speed = paid / mass;
				const auto  vel = a_front.dir * (a_front.force == Force::kPull ? -speed : speed);
				if (!Motion::Push(victim, vel) && !a_front.impact) {
					if (a_front.force == Force::kPull) {
						(void)Motion::Yank(victim, a_caster, paid);
					} else {
						(void)Motion::Shove(
							a_caster,
							victim,
							std::clamp(centering * 8.0f, 1.0f, 20.0f));
					}
				}
				Kinetics::Track(victim, a_caster);
				if (!a_front.impact) Triggers::SampleSpeed(speed);
			}
		}

		// One beam payout. The damage is the accumulated power since the last
		// tick, so the total delivered over a second is the same whether the
		// game ran at 30fps or 144. Pull/push without Beam skip the kinetic
		// DPS; they still land the SPEL and any fused payload.
		void BeamTick(Front& a_front, RE::Actor* a_caster, float a_elapsed)
		{
			const auto& cfg = Config::Get();
			const auto  muzzle = a_front.origin;
			const float length = a_front.impact ? a_front.impactLength : PlanetContext::Range(cfg.WaveBeamLength()) * a_front.reach;
			const auto  tip = muzzle + (a_front.dir * length);
			const auto  midpoint = muzzle + (a_front.dir * (length * 0.5f));
			const auto  nearby = Targeting::ActorsNearPoint(
				a_caster,
				midpoint,
				(length * 0.5f) + a_front.radius + (a_front.impact ? 1.6f : 0.f),
				cfg.WaveHurtsCaster() ? nullptr : a_caster);

			const float damage = a_front.burns ?
				std::min(
					a_front.energy * cfg.WaveEnergyToDamage() * a_elapsed,
					cfg.WaveMaxDamage()) :
				0.0f;

			std::size_t lit = 0;
			for (auto* victim : nearby) {
				if (!victim) {
					continue;
				}
				const auto hit = BeamContact(a_front, victim->GetPosition(), tip);
				if (hit.distance > a_front.radius) {
					continue;
				}

				if (damage > 0.0f) {
					Kinetics::ApplyDamage(victim, damage);
				}
				ApplyPayloads(a_caster, a_front, victim);
				++lit;
			}

			if (lit > 0 && cfg.Verbose()) {
				REX::DEBUG(
					"[Wave] beam paid {:.1f} to {} target(s) over {:.2f}s.",
					damage,
					lit,
					a_elapsed);
			}
			if (lit > 0) {
				if (!a_front.impact) Triggers::ReportImpact();
			}
		}

		// Advances a pulse shell and hits whatever the shell crossed this
		// frame. Damage dilutes as the surface grows, which is the inverse
		// square law rather than a tuning curve.
		void PulseStep(Front& a_front, RE::Actor* a_caster, float a_seconds)
		{
			const auto& cfg = Config::Get();
			const float was = a_front.radius;
			const float speed = cfg.WavePulseSpeed() * a_front.pulseSpeed;
			const float limit = PlanetContext::Radius(cfg.WavePulseMaxRadius()) * a_front.reach;
			a_front.radius = a_front.impact ?
				Delivery::Sweep(was, a_front.startRadius, speed, a_seconds, limit) :
				std::min(was + speed * a_seconds, limit);

			{
				auto radial = a_front.dir;
				if (radial.Unitize() <= 0.0f) {
					radial = { 0.0f, 0.0f, 1.0f };
				}
				const RE::NiPoint3 wind = radial * (speed * 0.35f);
				Liquid::Stir(a_front.origin, a_front.radius, wind, a_front.energy * 0.08f);
				SurfaceFlow::Stir(a_front.origin, a_front.radius, wind, a_front.energy * 0.08f);
				Host::Stir(a_front.origin, a_front.radius, wind, a_front.energy * 0.08f);
			}

			const auto nearby = Targeting::ActorsNearPoint(
				a_caster,
				a_front.origin,
				a_front.radius,
				cfg.WaveHurtsCaster() ? nullptr : a_caster);

			const float ref = std::max(a_front.startRadius, 1.0f);

			for (auto* victim : nearby) {
				if (!victim || IsImmune(a_front, victim->GetFormID())) {
					continue;
				}

				// Only bodies the shell actually swept past this frame, so a
				// body already inside the expanding sphere is not hit again.
				const float distance = a_front.origin.GetDistance(victim->GetPosition());
				if (distance < was || distance > a_front.radius) {
					continue;
				}

				const float dilution = (ref / std::max(distance, ref)) *
				                       (ref / std::max(distance, ref));
				const float damage = std::min(
					a_front.energy * cfg.WaveEnergyToDamage() * dilution,
					cfg.WaveMaxDamage());

				Kinetics::ApplyDamage(victim, damage);
				ApplyPayloads(a_caster, a_front, victim);

				const float shove = std::clamp(
					a_front.energy * cfg.WaveEnergyToShove() * dilution,
					1.0f,
					20.0f);
				if (a_front.impact) {
					const auto radial = Delivery::Direction(victim->GetPosition() - a_front.origin, a_front.dir);
					(void)Motion::Push(victim, radial * (shove * cfg.MotionShoveSpeed()));
				} else {
					(void)Motion::Shove(a_caster, victim, shove);
				}
				Kinetics::Track(victim, a_caster);

				// Once per shell. The front only passes through a body once.
				MakeImmune(a_front, victim->GetFormID(), 3600.0f);
				if (!a_front.impact) Triggers::ReportImpact();

				if (cfg.Verbose()) {
					REX::DEBUG(
						"[Wave] pulse front at {:.0f}u caught '{}' -> {:.1f} damage "
						"({:.0f}% of centre).",
						distance,
						victim->GetDisplayFullName(),
						damage,
						dilution * 100.0f);
				}
			}
		}

		[[nodiscard]] bool AttackHeld()
		{
			if (!Input::Live()) {
				return false;
			}
			return Input::Held(Input::kMouseLeft) || Input::Held(Input::kGamepadRT);
		}

		[[nodiscard]] bool ChannelStillHeld(const Front& a_front)
		{
			if (AttackHeld()) {
				return true;
			}
			return a_front.sinceFire < Config::Get().WaveBeamReleaseGrace();
		}

		void CopyPayloads(
			Front&                             a_front,
			RE::SpellItem*                     a_spell,
			const std::vector<RE::SpellItem*>* a_payloads)
		{
			a_front.payloads.clear();
			if (!a_payloads) {
				return;
			}
			for (auto* payload : *a_payloads) {
				if (payload && payload != a_spell) {
					a_front.payloads.push_back(payload->GetFormID());
				}
			}
		}

		void TuneBeam(
			Front&        a_front,
			std::uint32_t a_projectiles,
			bool          a_pull,
			bool          a_push,
			bool          a_beamKw)
		{
			const auto& cfg = Config::Get();
			a_front.stack = std::max<std::uint32_t>(1, a_projectiles);
			const float stack = static_cast<float>(a_front.stack);
			a_front.energy = cfg.WaveBeamPower() * stack;
			a_front.radius = cfg.WaveBeamRadius();
			a_front.force = Force::kNone;
			a_front.burns = true;
			a_front.forceRate = 0.0f;
			if (a_pull) {
				a_front.force = Force::kPull;
				a_front.burns = a_beamKw;
				a_front.forceRate = PlanetContext::Impulse(cfg.WaveBeamPull() * stack);
			} else if (a_push) {
				a_front.force = Force::kPush;
				a_front.burns = a_beamKw;
				a_front.forceRate = PlanetContext::Impulse(cfg.WaveBeamPush() * stack);
			}
		}

		[[nodiscard]] Front* FindChannel(RE::TESFormID a_caster)
		{
			for (auto& front : g_fronts) {
				if (front.caster == a_caster && front.kind == Kind::kBeam && front.channel) {
					return &front;
				}
			}
			return nullptr;
		}
	}

	void Init()
	{
		Input::Watch(Input::kMouseLeft);
		Input::Watch(Input::kGamepadRT);
	}

	bool ImpactAt(RE::Actor* caster, const SpellCraft::Traits& traits,
		const RE::NiPoint3& point, const RE::NiPoint3& velocity)
	{
		const auto& cfg = Config::Get();
		const auto& tuning = traits.tuning;
		const auto mode = Delivery::Resolve(tuning.variant);
		if (!caster || !cfg.WaveEnabled() || !tuning.projectileImpact ||
			mode == Delivery::Kind::None || g_fronts.size() >= cfg.WaveMaxLive()) return false;

		// No SPEL, channel, retargeting, or child modifiers from a later cast.
		Front front;
		front.impact = true;
		front.caster = caster->GetFormID();
		front.origin = point;
		const auto offset = point - caster->GetPosition();
		front.dir = Delivery::Direction(velocity, offset);
		front.material = FLP::Catalog::Lookup(traits.impactMaterial).value_or(0u);
		if (mode == Delivery::Kind::Pulse) {
			front.kind = Kind::kPulse;
			front.energy = cfg.WavePulseEnergy();
			front.reach = FromLegacyUnits(tuning.extent);
			front.startRadius = FromLegacyUnits(cfg.WavePulseStartRadius());
			front.pulseSpeed = FromLegacyUnits(tuning.secondary);
			const float limit = PlanetContext::Radius(cfg.WavePulseMaxRadius()) * front.reach;
			front.remaining = 1.f + limit / std::max(.001f, cfg.WavePulseSpeed() * front.pulseSpeed);
		} else {
			const bool pull = mode == Delivery::Kind::Pull;
			TuneBeam(front, 1, pull, mode == Delivery::Kind::Push, mode == Delivery::Kind::Beam);
			front.radius = FromLegacyUnits(front.radius) * tuning.secondary;
			front.remaining = cfg.WaveBeamDuration() > 0.f ? cfg.WaveBeamDuration() :
				std::max(cfg.WaveBeamMinDuration(), cfg.WaveBeamTickInterval());
			const float reach = FromLegacyUnits(PlanetContext::Range(cfg.WaveBeamLength())) * tuning.extent;
			float length = Delivery::Reach(mode, reach, offset.Length());
			const auto ray = front.dir * (pull ? -1.f : 1.f);
			if (WorldRay::Ready() && length > .01f) {
				const auto block = WorldRay::CastFor(caster, point, point + ray * length);
				if (block.hit) length = std::clamp(block.distance, 0.f, length);
			}
			front.impactLength = length;
			if (pull) front.origin = point + ray * length;
		}
		front.life0 = front.remaining;
		if (!FrameBudget::SkipCosmetic()) MaterialFx::EmitDebris(point, front.material, .55f);
		g_fronts.push_back(std::move(front));
		return true;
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
		if (!cfg.WaveEnabled()) {
			return false;
		}

		const bool pulse = a_spell->HasKeywordString(Targeting::kPulseKeyword);
		const bool pull = a_spell->HasKeywordString(Targeting::kPullKeyword);
		const bool push = a_spell->HasKeywordString(Targeting::kPushKeyword);
		const bool beamKw = a_spell->HasKeywordString(Targeting::kBeamKeyword);
		const bool channel = cfg.WaveHoldToChannel() && !pulse && (a_caster->IsPlayerRef() || Mouth::Ship(a_caster));
		const auto tuning = SpellForms::TuningFor(a_spell, pulse ? 'p' : 'b');

		if (channel) {
			if (auto* live = FindChannel(a_caster->GetFormID())) {
				live->spell = a_spell->GetFormID();
				live->sinceFire = 0.0f;
				TuneBeam(*live, a_projectiles, pull, push, beamKw);
				live->reach = tuning.extent;
				live->radius *= tuning.secondary;
				CopyPayloads(*live, a_spell, a_payloads);
				return true;
			}
		}

		if (g_fronts.size() >= cfg.WaveMaxLive()) {
			if (cfg.Verbose()) {
				REX::DEBUG("[Wave] {} front(s) already live; cast refused.", g_fronts.size());
			}
			return false;
		}

		Front front;
		front.caster = a_caster->GetFormID();
		front.spell = a_spell->GetFormID();
		front.kind = pulse ? Kind::kPulse : Kind::kBeam;
		front.channel = channel;
		front.reach = tuning.extent;
		front.origin = a_caster->GetPosition();
		front.origin.z += cfg.WaveLaunchHeight();
		front.origin = Muzzle::From(a_caster, front.origin);
		front.dir = AimFrom(a_caster, front.origin);

		if (pulse) {
			const float stack = static_cast<float>(std::max<std::uint32_t>(1, a_projectiles));
			front.stack = std::max<std::uint32_t>(1, a_projectiles);
			front.energy = cfg.WavePulseEnergy() * stack;
			front.startRadius = cfg.WavePulseStartRadius();
			front.radius = front.startRadius;
			// The shell dies when it reaches its maximum radius; the lifetime
			// is only a backstop for a pulse that somehow never gets there.
			front.pulseSpeed = tuning.secondary;
			front.remaining = PlanetContext::Radius(cfg.WavePulseMaxRadius()) * front.reach /
				std::max(cfg.WavePulseSpeed() * front.pulseSpeed, 1.0f) + 1.0f;
			front.life0 = front.remaining;
		} else {
			TuneBeam(front, a_projectiles, pull, push, beamKw);
			front.radius *= tuning.secondary;
			front.remaining = cfg.WaveBeamDuration();
			front.life0 = front.remaining;
		}

		CopyPayloads(front, a_spell, a_payloads);
		if (Hydra::Active()) {
			front.hydraGen = 1;
		}
		if (ClusterBomb::Active()) {
			front.clusterBombGen = 1;
		}
		if (Forking::Active()) {
			front.forkingGen = 1;
		}
		if (DevouringChaos::Active()) {
			front.devouringChaos = true;
		}
		if (GravityMatrix::Active()) {
			front.gravityMatrix = true;
			front.gravityVolley = GravityMatrix::Volley();
		}
		if (Seeking::Wanted()) {
			front.seeking = true;
			front.seek.turnMul = Seeking::TurnMulNow();
		}

		if (cfg.Verbose()) {
			const char* shape = "beam";
			if (pulse) {
				shape = "pulse";
			} else if (front.force == Force::kPull) {
				shape = "pull";
			} else if (front.force == Force::kPush) {
				shape = "push";
			}
			REX::DEBUG(
				"[Wave] {} up: E {:.0f}{}, x{} emitter(s){}{}{}.",
				shape,
				front.energy,
				pulse ? "" : "/s",
				front.stack,
				front.forceRate > 0.0f ? " F" : "",
				front.burns ? "" : " (force only)",
				channel ? " hold" : "");
		}

		if (!pulse && front.hydraGen && Hydra::CanGrow(1)) {
			const auto heads = Hydra::HeadCount();
			if (Hydra::PayGrow(a_caster, Construct::LastCost(), heads, 1)) {
				std::vector<RE::NiPoint3> dirs;
				Hydra::FillHeadDirs(
					a_caster,
					front.origin,
					front.dir,
					heads,
					Hydra::Pattern::Fork,
					dirs);
				std::uint32_t spawned = 0;
				for (const auto& dir : dirs) {
					if (g_fronts.size() + 1 >= cfg.WaveMaxLive()) {
						break;
					}
					Front extra = front;
					extra.dir = dir;
					extra.hydraGen = 2;
					extra.hydraGrew = true;
					extra.energy *= Hydra::HeadStrength();
					const auto mut = Hydra::MutateHead(
						Construct::LastMaterial(), spawned, 1);
					extra.energy *= mut.speedMul;
					extra.radius *= mut.radiusMul;
					g_fronts.push_back(std::move(extra));
					++spawned;
				}
				if (spawned > 0) {
					Hydra::Announce(front.origin);
				}
			}
		}

		if (!pulse && ClusterBomb::CanSplit(front.clusterBombGen)) {
			const auto  subs = ClusterBomb::SubCount();
			const float n = static_cast<float>(std::max(subs, 1u));
			const float even = 1.0f / (n + 1.0f);
			const float strength = std::min(even, ClusterBomb::SubStrength());
			std::vector<RE::NiPoint3> dirs;
			ClusterBomb::FillSubDirs(
				a_caster,
				front.origin,
				front.dir,
				subs,
				ClusterBomb::ResolvePattern(ClusterBomb::Condition::Impact),
				dirs);
			if (!dirs.empty()) {
				front.energy *= strength;
				front.radius = std::max(4.0f, front.radius * std::sqrt(even));
				front.clusterBombGrew = true;
				std::uint32_t spawned = 0;
				for (const auto& dir : dirs) {
					if (g_fronts.size() + 1 >= cfg.WaveMaxLive()) {
						break;
					}
					if (spawned >= ClusterBomb::MaxLiveSubs()) {
						break;
					}
					Front extra = front;
					extra.dir = dir;
					extra.clusterBombGen = front.clusterBombGen + 1;
					extra.clusterBombGrew = true;
					extra.hydraGen = 0;
					extra.hydraGrew = true;
					g_fronts.push_back(std::move(extra));
					++spawned;
				}
				if (spawned > 0) {
					ClusterBomb::Announce(front.origin);
				}
			}
		}

		if (!pulse && Forking::CanSplit(front.forkingGen)) {
			Forking::NativeShare share;
			if (Forking::PrepareNativeSplit(
					a_caster,
					front.origin,
					front.dir,
					front.forkingGen,
					Forking::Condition::Impact,
					share)) {
				front.energy *= share.strength;
				front.radius = std::max(4.0f, front.radius * std::sqrt(share.even));
				front.forkingGrew = true;
				std::uint32_t spawned = 0;
				for (const auto& dir : share.dirs) {
					if (g_fronts.size() + 1 >= cfg.WaveMaxLive()) {
						break;
					}
					if (spawned >= Forking::MaxLiveHeads()) {
						break;
					}
					Front extra = front;
					extra.dir = dir;
					extra.forkingGen = front.forkingGen + 1;
					extra.forkingGrew = true;
					extra.hydraGen = 0;
					extra.hydraGrew = true;
					extra.clusterBombGen = 0;
					extra.clusterBombGrew = true;
					g_fronts.push_back(std::move(extra));
					++spawned;
				}
			}
		}

		g_fronts.push_back(std::move(front));
		if (!channel) {
			Construct::Spawn(a_caster, g_fronts.back().life0);
		}
		return true;
	}

	void Update(float a_seconds)
	{
		if (a_seconds <= 0.0f) {
			return;
		}
		const auto cap = Config::Get().WaveMaxLive();
		for (auto& child : g_pending) {
			if (g_fronts.size() >= cap) {
				break;
			}
			g_fronts.push_back(std::move(child));
		}
		g_pending.clear();
		if (g_fronts.empty()) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_fronts.begin(); it != g_fronts.end();) {
			auto& front = *it;

			if (front.channel) {
				front.elapsed += a_seconds;
				front.sinceFire += a_seconds;
				const float maxLife = cfg.WaveBeamDuration();
				const bool  held = Mouth::Held(front.caster,ChannelStillHeld(front));
				if ((!held && front.elapsed >= cfg.WaveBeamMinDuration()) ||
				    (maxLife > 0.0f && front.elapsed >= maxLife)) {
					auto* caster = front.caster ? RE::TESForm::LookupByID<RE::Actor>(front.caster) : nullptr;
					ConvertLeftover(front, caster);
					it = g_fronts.erase(it);
					continue;
				}
			} else {
				front.remaining -= a_seconds;
				if (front.remaining <= 0.0f) {
					auto* caster = front.caster ? RE::TESForm::LookupByID<RE::Actor>(front.caster) : nullptr;
					ConvertLeftover(front, caster);
					it = g_fronts.erase(it);
					continue;
				}
			}

			auto* caster = RE::TESForm::LookupByID<RE::Actor>(front.caster);
			if (!caster) {
				ConvertLeftover(front, nullptr);
				it = g_fronts.erase(it);
				continue;
			}

			for (auto& entry : front.immune) {
				entry.remaining -= a_seconds;
			}

			if (front.kind == Kind::kPulse) {
				PulseStep(front, caster, a_seconds);
				if (front.radius >= PlanetContext::Radius(cfg.WavePulseMaxRadius()) * front.reach) {
					ConvertLeftover(front, caster);
					it = g_fronts.erase(it);
					continue;
				}
			} else {
				const float tax = cfg.WaveBeamEssencePerSecond() * a_seconds;
				if (tax > 0.0f && !Essence::SpendSpell(caster, tax)) {
					if (cfg.Verbose()) {
						REX::DEBUG("[Wave] beam starved; collapsing.");
					}
					if (!front.impact) Construct::Wound(cfg.ConstructTriggerStress());
					it = g_fronts.erase(it);
					continue;
				}
				front.sinceTick += a_seconds;
				if (!front.impact) AimBeam(front, caster);
				if (front.seeking && !front.channel) {
					(void)Seeking::Tick(
						caster,
						front.origin,
						front.dir,
						cfg.WaveBeamLength() * front.reach,
						a_seconds,
						front.seek,
						nullptr);
				}
				BeamForce(front, caster, a_seconds);
				if (front.sinceTick >= cfg.WaveBeamTickInterval()) {
					BeamTick(front, caster, front.sinceTick);
					front.sinceTick = 0.0f;
				}
			}

			++it;
		}
	}

	std::size_t Count()
	{
		return g_fronts.size();
	}

	void Clear()
	{
		g_fronts.clear();
		g_pending.clear();
	}

	void Collapse()
	{
		for (auto& front : g_fronts) {
			auto* caster = front.caster ? RE::TESForm::LookupByID<RE::Actor>(front.caster) : nullptr;
			ConvertLeftover(front, caster);
		}
		g_fronts.clear();
	}
}
