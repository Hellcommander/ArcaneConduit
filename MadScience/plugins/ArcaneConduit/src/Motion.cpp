#include "Motion.h"

#include "Apotheosis.h"
#include "Config.h"
#include "Essence.h"
#include "Kinetics.h"
#include "PlanetContext.h"
#include "SlowTime.h"
#include "VmBridge.h"

#include "RE/A/Actor.h"
#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ARC::Motion
{
	namespace
	{
		// A body the plugin is currently carrying.
		//
		// Identified by FormID for the same reason Kinetics does it: a carry
		// outlives a cell change, and a stale Actor* would be a dangling read
		// where a stale FormID is only a failed lookup.
		struct Carry
		{
			RE::TESFormID id{ 0 };
			RE::NiPoint3  velocity;
			// Where the last frame asked the body to be. Comparing this against
			// where it actually is now is the collision test.
			RE::NiPoint3 wanted;
			float        remaining{ 0.0f };
			bool         placed{ false };
		};

		std::vector<Carry> g_carried;
		bool               g_warnedFull{ false };

		[[nodiscard]] Carry* Find(RE::TESFormID a_id)
		{
			const auto it = std::ranges::find_if(g_carried, [&](const Carry& a_carry) {
				return a_carry.id == a_id;
			});
			return it == g_carried.end() ? nullptr : &*it;
		}

		// Whether this body may be carried at all.
		//
		// The player is excluded by default: SetPosition every frame on the
		// actor the camera is attached to fights both the camera and the
		// controls, and the script path already handles that case acceptably.
		[[nodiscard]] bool Carryable(RE::Actor* a_actor)
		{
			const auto& cfg = Config::Get();
			if (!cfg.MotionNative() || !a_actor) {
				return false;
			}
			if (!cfg.MotionAffectsPlayer() && a_actor == Essence::PlayerActor()) {
				return false;
			}
			return true;
		}

		// Adds a velocity to a body, starting a carry if it is not already
		// being carried. Impulses superpose, so velocities add -- which is
		// exactly the stacking Kinetics::Solve already prices.
		bool Add(RE::Actor* a_actor, const RE::NiPoint3& a_velocity)
		{
			const auto& cfg = Config::Get();

			if (auto* carry = Find(a_actor->GetFormID())) {
				carry->velocity += a_velocity;
				carry->remaining = cfg.MotionMaxSeconds();
				return true;
			}

			if (g_carried.size() >= cfg.MotionMaxBodies()) {
				// A held trigger must not be able to fill the list. Refusing
				// here rather than dropping an existing carry keeps the bodies
				// already in the air moving.
				if (!g_warnedFull && cfg.Verbose()) {
					REX::DEBUG(
						"[Motion] carrying {} bodies; further pushes fall back to "
						"the script path this frame.",
						g_carried.size());
					g_warnedFull = true;
				}
				return false;
			}

			Carry carry;
			carry.id = a_actor->GetFormID();
			carry.velocity = a_velocity;
			carry.remaining = cfg.MotionMaxSeconds();
			g_carried.push_back(carry);
			return true;
		}

		// Direction from a_from to a_to, or nullopt when the two are on top of
		// each other and there is no direction to speak of.
		[[nodiscard]] bool Direction(
			const RE::NiPoint3& a_from,
			const RE::NiPoint3& a_to,
			RE::NiPoint3&       a_out)
		{
			a_out = a_to - a_from;
			const float length = a_out.Length();
			if (length < 0.015f) {  // metres
				return false;
			}
			a_out /= length;
			return true;
		}

		// Applies drag and gravity, and caps the result.
		void Integrate(Carry& a_carry, float a_seconds)
		{
			const auto& cfg = Config::Get();

			auto* body = RE::TESForm::LookupByID<RE::Actor>(a_carry.id);
			float gMul = 1.0f;
			if (PlanetContext::Enabled()) {
				const float g = PlanetContext::LocalGravityOf(body);
				const float ref = std::max(cfg.PlanetGravityRef(), 0.01f);
				gMul = g / ref;
			}
			a_carry.velocity.z -= cfg.MotionGravity() * gMul * a_seconds;

			// Exponential drag, evaluated per frame so the result does not
			// depend on the frame rate. Vacuum worlds keep a throw in the air.
			const float keep = std::exp(-PlanetContext::Drag(cfg.MotionDrag()) * a_seconds);
			a_carry.velocity *= keep;

			const float speed = a_carry.velocity.Length();
			const float cap = cfg.MotionMaxSpeed();
			if (speed > cap && speed > 0.0f) {
				a_carry.velocity *= cap / speed;
			}
		}
	}

	void Init()
	{
		Clear();
		if (Config::Get().MotionNative()) {
			REX::INFO(
				"ArcaneConduit delivering pushes natively "
				"(drag {:.1f}/s, gravity {:.1f} m/s^2, up to {} bodies).",
				Config::Get().MotionDrag(),
				Config::Get().MotionGravity(),
				Config::Get().MotionMaxBodies());
		} else {
			REX::INFO("ArcaneConduit native motion disabled; pushes use the script path.");
		}
	}

	bool Yank(RE::Actor* a_victim, RE::TESObjectREFR* a_toward, float a_impulse)
	{
		if (!a_victim || !a_toward || a_impulse <= 0.0f) {
			return false;
		}

		if (Carryable(a_victim)) {
			RE::NiPoint3 dir;
			if (Direction(a_victim->GetPosition(), a_toward->GetPosition(), dir)) {
				// J = m v, so the velocity a given impulse buys falls off with
				// mass. This is the whole reason a heavy target reels in slowly.
				const float mass = Kinetics::MassOf(a_victim);
				if (mass > 0.0f && Add(a_victim, dir * (a_impulse / mass))) {
					return true;
				}
			}
		}

		return VmBridge::YankVictim(a_victim, a_toward, a_impulse);
	}

	bool Push(RE::Actor* a_victim, const RE::NiPoint3& a_velocity)
	{
		if (!a_victim || a_velocity.Length() <= 0.0f) {
			return false;
		}
		if (Apotheosis::Ignores(a_victim)) {
			return false;
		}
		return Carryable(a_victim) && Add(a_victim, a_velocity);
	}

	bool Shove(RE::TESObjectREFR* a_from, RE::Actor* a_actor, float a_force)
	{
		if (!a_from || !a_actor || a_force <= 0.0f) {
			return false;
		}
		if (Apotheosis::Ignores(a_actor)) {
			return false;
		}

		if (Carryable(a_actor)) {
			RE::NiPoint3 dir;
			if (Direction(a_from->GetPosition(), a_actor->GetPosition(), dir)) {
				// Callers hand us PushActorAway's small designer number because
				// that is what the script path wanted. fShoveSpeed is the
				// inverse of the mapping Kinetics used to produce it, so the
				// speed that was meant is the speed that lands.
				const float speed = a_force * Config::Get().MotionShoveSpeed();
				if (Add(a_actor, dir * speed)) {
					return true;
				}
			}
		}

		return VmBridge::ShoveVictim(a_from, a_actor, a_force);
	}

	bool Limp(RE::Actor* a_victim)
	{
		return VmBridge::RagdollVictim(a_victim);
	}

	void Update(float a_seconds)
	{
		g_warnedFull = false;

		if (g_carried.empty() || a_seconds <= 0.0f) {
			return;
		}

		const auto& cfg = Config::Get();

		for (auto it = g_carried.begin(); it != g_carried.end();) {
			auto& carry = *it;

			auto* actor = RE::TESForm::LookupByID<RE::Actor>(carry.id);
			if (!actor) {
				it = g_carried.erase(it);
				continue;
			}

			const auto  pos = actor->GetPosition();
			const float dt = a_seconds * SlowTime::ScaleAt(pos);
			carry.remaining -= dt;
			if (carry.remaining <= 0.0f) {
				it = g_carried.erase(it);
				continue;
			}

			if (carry.placed) {
				const float missed = pos.GetDistance(carry.wanted);

				// A gap this large is a cell change, a fast travel or somebody
				// else's MoveTo, not a collision. Dropping the carry hands the
				// body back rather than dragging it toward a stale target.
				if (missed > cfg.ImpactTeleportDistance()) {
					it = g_carried.erase(it);
					continue;
				}

				// The body did not arrive where it was sent, so something is in
				// the way -- a wall, a ledge, another actor. Stop carrying it
				// and let Kinetics price the collision: it samples position the
				// same way and is already watching this body, so the sudden
				// loss of speed reads as the impact it is.
				const float step = carry.velocity.Length() * dt;
				const float slack = std::max(cfg.MotionStopTolerance(), step * cfg.MotionStopFraction());
				if (missed > slack) {
					if (cfg.Verbose()) {
						REX::DEBUG(
							"[Motion] '{}' stopped {:.0f}u short of where it was sent; "
							"handing the impact to Kinetics.",
							actor->GetDisplayFullName(),
							missed);
					}
					it = g_carried.erase(it);
					continue;
				}
			}

			Integrate(carry, dt);

			// Below the floor the push has spent itself. Handing the body back
			// to the engine here is what keeps a shoved actor from sliding for
			// the rest of the carry window.
			if (carry.velocity.Length() < cfg.MotionMinSpeed()) {
				it = g_carried.erase(it);
				continue;
			}

			auto step = carry.velocity * dt;

			// One frame must never move a body further than this, whatever the
			// velocity says. A dropped frame or a bad delta is otherwise enough
			// to fling somebody through the level.
			const float length = step.Length();
			if (length > cfg.MotionMaxStep()) {
				step *= cfg.MotionMaxStep() / length;
			}

			carry.wanted = pos + step;
			carry.placed = true;
			actor->SetPosition(carry.wanted, true);

			++it;
		}
	}

	std::size_t Count()
	{
		return g_carried.size();
	}

	bool Carrying(RE::TESFormID a_id)
	{
		return Find(a_id) != nullptr;
	}

	void Clear()
	{
		g_carried.clear();
		g_warnedFull = false;
	}
}
