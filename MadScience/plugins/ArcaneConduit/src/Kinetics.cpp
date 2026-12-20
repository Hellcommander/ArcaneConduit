#include "Kinetics.h"

#include "Config.h"
#include "Motion.h"
#include "NonLethal.h"
#include "Apotheosis.h"
#include "PhantomStrike.h"
#include "Rad.h"
#include "PlanetContext.h"
#include "Targeting.h"
#include "Triggers.h"

#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Kinetics
{
	namespace
	{
		// A body in flight.
		//
		// Identified by FormID rather than by pointer: tracking outlives a cell
		// change or a save load, and a stale Actor* would be a dangling read
		// where a stale FormID is merely a failed lookup.
		struct Body
		{
			RE::TESFormID id{ 0 };
			RE::TESFormID blame{ 0 };
			RE::NiPoint3  lastPos;
			float         lastSpeed{ 0.0f };
			float         peakSpeed{ 0.0f };
			float         mass{ 0.0f };
			float         remaining{ 0.0f };
			// Position needs two samples before it says anything about speed.
			std::uint32_t samples{ 0 };
		};

		std::vector<Body> g_bodies;

		[[nodiscard]] Body* Find(RE::TESFormID a_id)
		{
			const auto it = std::ranges::find_if(g_bodies, [&](const Body& a_body) {
				return a_body.id == a_id;
			});
			return it == g_bodies.end() ? nullptr : &*it;
		}

		// Knockback force in PushActorAway's units: a small designer-facing
		// number rather than an impulse. Mapping a speed onto it is empirical;
		// the clamp keeps a physics glitch from launching a bystander into
		// orbit. Motion reads the mapping backwards through [Motion] fShoveSpeed
		// to recover the speed that was meant, so the two stay in step.
		[[nodiscard]] float ShoveForce(float a_speed)
		{
			return std::clamp(a_speed / 100.0f, 1.0f, 20.0f);
		}

		// Splits an impact between the body and whatever it ran into.
		//
		// Momentum decides the share. A thrown body meeting something much
		// heavier transfers little and keeps most of the damage itself; meeting
		// something lighter it passes most of the energy on. That ratio is why
		// reeling a heavy target through a crowd is worth the essence.
		void Transfer(
			RE::Actor* a_body,
			float      a_bodyMass,
			float      a_absorbedSpeed,
			float      a_energyDamage,
			RE::Actor* a_blame)
		{
			const auto& cfg = Config::Get();

			const auto nearby = Targeting::ActorsInRange(a_body, cfg.ImpactRadius());
			if (nearby.empty()) {
				return;
			}

			auto* struck = nearby.front();
			if (struck == a_blame && !cfg.ImpactHurtsCaster()) {
				// The chain is anchored on the caster, so a body reeled all the
				// way in ends up next to them every time. Charging them for it
				// by default would make reeling self-defeating.
				if (nearby.size() < 2) {
					return;
				}
				struck = nearby[1];
			}
			if (Apotheosis::Ignores(struck)) {
				return;
			}

			const float struckMass = MassOf(struck);
			// Elastic-ish share: m_body / (m_body + m_struck).
			const float ratio = a_bodyMass / (a_bodyMass + struckMass);
			float damage = std::min(
				a_energyDamage * cfg.ImpactTransferShare() * ratio,
				cfg.ImpactMaxDamage());
			damage *= PhantomStrike::CrashDealtMul(a_blame);

			ApplyDamage(struck, damage);
			(void)Motion::Shove(a_body, struck, ShoveForce(a_absorbedSpeed * ratio));
			if (!struck->IsDead()) {
				PhantomStrike::OnCrash(a_blame, struck, damage);
			}

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Impact] '{}' struck '{}': mass {:.0f} vs {:.0f}, share {:.2f} -> {:.1f} damage.",
					a_body->GetDisplayFullName(),
					struck->GetDisplayFullName(),
					a_bodyMass,
					struckMass,
					ratio,
					damage);
			}
		}

		// Charges a body for the speed it just lost.
		void Resolve(RE::Actor* a_actor, Body& a_body, float a_absorbedSpeed, const RE::NiPoint3& a_travel)
		{
			const auto& cfg = Config::Get();

			const float energy = 0.5f * a_body.mass * a_absorbedSpeed * a_absorbedSpeed;
			float       damage = energy * cfg.ChainEnergyToDamage();

			// A body that was mostly falling has hit the ground, and the engine
			// already charges for falling. Scaling that case down keeps the two
			// systems from billing the same drop twice.
			const float drop = -a_travel.z;
			const float horizontal = std::sqrt((a_travel.x * a_travel.x) + (a_travel.y * a_travel.y));
			const bool  grounded = drop > horizontal;
			if (grounded) {
				damage *= cfg.ImpactFallShare();
			}

			damage = std::min(damage, cfg.ImpactMaxDamage());

			auto* blame = a_body.blame ? RE::TESForm::LookupByID<RE::Actor>(a_body.blame) : nullptr;

			if (!a_actor->IsDead()) {
				ApplyDamage(a_actor, damage);
			}
			Transfer(a_actor, a_body.mass, a_absorbedSpeed, energy * cfg.ChainEnergyToDamage(), blame);

			if (cfg.Verbose()) {
				REX::DEBUG(
					"[Impact] '{}' {} at {:.0f}u/s (peak {:.0f}), mass {:.0f}, "
					"E {:.0f} -> {:.1f} damage.",
					a_actor->GetDisplayFullName(),
					grounded ? "landed" : "slammed",
					a_absorbedSpeed,
					a_body.peakSpeed,
					a_body.mass,
					energy,
					damage);
			}
		}
	}

	float MassOf(RE::Actor* a_actor)
	{
		const float fallback = Config::Get().ChainDefaultMass();
		if (!a_actor) {
			return fallback;
		}
		const auto av = RE::ActorValue::GetSingleton();
		if (!av || !av->mass) {
			return fallback;
		}
		const float mass = a_actor->GetActorValue(*av->mass);
		return mass > 0.01f ? mass : fallback;
	}

	Yank Solve(
		float         a_mass,
		float         a_stretch,
		float         a_stiffness,
		float         a_maxSpeed,
		std::uint32_t a_chains)
	{
		Yank out;
		out.mass = a_mass;
		if (a_mass <= 0.0f || a_stretch <= 0.0f) {
			return out;
		}

		// Each chain is rated for a_maxSpeed on its own, so the cap applies per
		// chain and the stack multiplies what gets through afterwards.
		const float perChain = std::min(a_stiffness * a_stretch, a_maxSpeed);
		const float chains = static_cast<float>(std::max<std::uint32_t>(1, a_chains));
		out.stack = 1.0f + ((chains - 1.0f) * Config::Get().ChainStackEfficiency());

		out.speed = perChain * out.stack;
		if (out.speed <= 0.0f) {
			return out;
		}
		out.impulse = a_mass * out.speed;
		// Quadratic in the stack, because the speed it produces is linear in it.
		out.energy = 0.5f * a_mass * out.speed * out.speed;
		out.damage = out.energy * Config::Get().ChainEnergyToDamage();
		return out;
	}

	static void Hit(RE::Actor* a_victim, float a_damage, bool physicalOnly)
	{
		if (!a_victim || a_damage <= 0.0f) {
			return;
		}
		if (Apotheosis::Ignores(a_victim)) {
			return;
		}
		if (NonLethal::Active()) {
			NonLethal::Stun(a_victim, PlanetContext::Damage(a_damage));
			return;
		}
		if (!physicalOnly && Rad::Active()) {
			Rad::Irradiate(a_victim, PlanetContext::Damage(a_damage));
			return;
		}
		float billed = a_damage;
		if (auto* ship = a_victim->GetSpaceship()) {
			billed *= 1.0f - PhantomStrike::CrashResist(ship);
		} else {
			billed *= 1.0f - PhantomStrike::CrashResist(a_victim);
		}
		const auto av = RE::ActorValue::GetSingleton();
		if (!av || !av->health) {
			return;
		}
		// kDamage is the incoming-damage modifier; a negative delta wounds.
		a_victim->ModActorValue(
			RE::ACTOR_VALUE_MODIFIER::kDamage,
			*av->health,
			-PlanetContext::Damage(billed));
	}

	void ApplyDamage(RE::Actor* victim, float damage) { Hit(victim,damage,false); }

    void ApplyPressure(RE::Actor* victim, float damage) { Hit(victim,damage,true); }

    void Track(RE::Actor* a_body, RE::Actor* a_blame)
	{
		if (!a_body || !Config::Get().ImpactEnabled()) {
			return;
		}

		const float life = Config::Get().ImpactTrackSeconds();

		if (auto* existing = Find(a_body->GetFormID())) {
			// Reeling re-tracks the same body every interval. Refreshing the
			// lifetime keeps it watched for the whole pull, and leaving the
			// samples alone means a mid-flight collision is still detected.
			existing->remaining = life;
			existing->mass = MassOf(a_body);
			if (a_blame) {
				existing->blame = a_blame->GetFormID();
			}
			return;
		}

		Body body;
		body.id = a_body->GetFormID();
		body.blame = a_blame ? a_blame->GetFormID() : 0;
		body.lastPos = a_body->GetPosition();
		body.mass = MassOf(a_body);
		body.remaining = life;
		body.samples = 1;
		g_bodies.push_back(body);
	}

	void Update(float a_seconds)
	{
		if (g_bodies.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_bodies.begin(); it != g_bodies.end();) {
			auto& body = *it;

			body.remaining -= a_seconds;
			auto* actor = RE::TESForm::LookupByID<RE::Actor>(body.id);
			if (!actor || body.remaining <= 0.0f) {
				it = g_bodies.erase(it);
				continue;
			}

			const auto  pos = actor->GetPosition();
			const auto  travel = pos - body.lastPos;
			const float distance = travel.Length();

			// A jump this large is a cell change, a fast travel or a MoveTo, not
			// motion. Reseeding rather than measuring keeps a teleport from
			// reading as a several-thousand-unit-per-second impact.
			if (distance > cfg.ImpactTeleportDistance()) {
				body.lastPos = pos;
				body.lastSpeed = 0.0f;
				body.samples = 1;
				++it;
				continue;
			}

			const float speed = distance / a_seconds;
			body.lastPos = pos;
			body.peakSpeed = std::max(body.peakSpeed, speed);
			Triggers::SampleSpeed(speed);

			if (body.samples < 2) {
				++body.samples;
				body.lastSpeed = speed;
				++it;
				continue;
			}

			// The collision test compares against the previous frame rather than
			// the historical peak, because only a sudden loss is a collision. A
			// ballistic arc passing through its apex loses speed gradually and
			// would trip a peak-based test in mid-air.
			const bool fastEnough = body.lastSpeed >= cfg.ImpactMinSpeed();
			const bool decelerated = speed <= body.lastSpeed * cfg.ImpactDecelFraction();

			if (fastEnough && decelerated) {
				Resolve(actor, body, body.lastSpeed - speed, travel);
				it = g_bodies.erase(it);
				continue;
			}

			body.lastSpeed = speed;
			++it;
		}
	}

	std::size_t Count()
	{
		return g_bodies.size();
	}

	float SpeedOf(RE::Actor* a_actor)
	{
		if (!a_actor) {
			return 0.0f;
		}
		if (const auto* body = Find(a_actor->GetFormID())) {
			return body->lastSpeed;
		}
		return 0.0f;
	}

	void Clear()
	{
		g_bodies.clear();
	}
}
