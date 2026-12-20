#pragma once

#include <cstddef>
#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::Kinetics
{
	// Physics for everything the chain throws.
	//
	// Two halves. The solver prices a tether pull: given a mass and how far the
	// tether is stretched, it produces the impulse Havok should be handed and
	// the kinetic energy that implies. The tracker then follows the body and
	// prices what happens when it stops.
	//
	// The tracker exists because the engine gives us no actor velocity we can
	// read, and no collision callback we can subscribe to. So velocity is
	// measured the only way available -- the body's own change in position per
	// frame -- and a collision is inferred from a deceleration too sharp to be
	// anything else. A ballistic arc loses speed gradually; hitting a wall loses
	// most of it inside a single frame.

	struct Yank
	{
		float mass{ 0.0f };
		float speed{ 0.0f };
		float impulse{ 0.0f };
		float energy{ 0.0f };
		// Full energy cost. Callers charging only part of a launch scale this.
		float damage{ 0.0f };
		// Effective number of chains that pulled, after stacking efficiency.
		float stack{ 1.0f };
	};

	// Actor mass, falling back to the configured default. Plenty of actors leave
	// mass at zero, and a zero-mass body would make both the impulse and the
	// energy vanish rather than fail visibly.
	[[nodiscard]] float MassOf(RE::Actor* a_actor);

	// Solves an elastic tether pulling a body, with a_chains tethers attached:
	//
	//   per chain v1 = min(stiffness * stretch, maxSpeed)
	//   stack     n  = 1 + (chains - 1) * efficiency
	//   speed     v  = n * v1
	//   impulse   J  = m * v            (so Havok moves the body at v)
	//   energy    E  = 1/2 * m * v^2
	//
	// The speed cap is per chain because it is one chain's rated limit, so the
	// stack multiplies afterwards. Impulses superpose, which means the delivered
	// energy grows with the *square* of the chain count: two chains do four
	// times the work of one, three do nine. That is why a projectile-count
	// modifier is worth its cost on a physical spell -- it is not just another
	// copy of the same hit.
	[[nodiscard]] Yank Solve(
		float         a_mass,
		float         a_stretch,
		float         a_stiffness,
		float         a_maxSpeed,
		std::uint32_t a_chains = 1);

	// Negative health delta. Silently ignores non-positive damage.
	void ApplyDamage(RE::Actor* a_victim, float a_damage);
    void ApplyPressure(RE::Actor* a_victim, float a_damage);

	// Starts watching a body that has just been given an impulse, so that
	// whatever it hits can be charged for. Re-tracking an already-tracked body
	// refreshes its lifetime instead of adding a duplicate, which is what
	// reeling does every interval.
	//
	// a_blame is credited with the throw and is spared the transfer damage
	// unless bHurtsCaster says otherwise.
	void Track(RE::Actor* a_body, RE::Actor* a_blame);

	// Samples every tracked body. a_seconds must be a real elapsed interval;
	// the caller is responsible for skipping frames spent paused or loading.
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Last sampled speed (units/s) while this body is tracked. 0 if unknown —
	// the engine has no actor-velocity read, so this is position-delta only.
	[[nodiscard]] float SpeedOf(RE::Actor* a_actor);

	void Clear();
}
