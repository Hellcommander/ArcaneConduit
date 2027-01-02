#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
    class NiPoint3;
}

namespace ARC::Flail
{
	// A graviton core on a quantum tether: ball-and-chain, as physics rather
	// than as a melee animation.
	//
	// The ball is a point mass the plugin integrates. The chain is an inelastic
	// string of fixed length whose other end is the caster, so:
	//
	//   * slack (|ball - caster| < L) does nothing
	//   * taut projects the ball back onto the sphere and kills the outward
	//     radial speed, which is what turns a walk into a swing -- moving the
	//     anchor while the string is tight is how a flail actually works
	//
	// Iron sights wind it. Aiming applies a tangential acceleration, so the
	// ball climbs onto the sphere and then around it; letting go of the sights
	// leaves that velocity in place and the next taut instant is the strike.
	// There is no dedicated swing key, and there does not need to be: the
	// existing reel binding already means "pull on the tether".
	//
	// Damage is kinetic energy, using the same conversion the chain does:
	//
	//   E = 1/2 * m * v^2
	//   damage = E * [Chain] fEnergyToDamage
	//
	// so a heavier core (more projectiles) and a faster swing are the same
	// physical lever, not two separate numbers. Twining is a payload tag, not
	// a third ball: exactly two cores, mass and pull split of one LastCost,
	// extra emitters fatten the braid (√n) and keep jump-count. The tether
	// is the shared centerline. Wrapped bodies are dragged with the ball and
	// handed to Kinetics, which prices whatever they hit.
	//
	// Dual-cast mutation is payload, the same as every other delivery. A fire
	// loadout fused into this one burns on impact *and* along the tether, which
	// is how a thermal conduit actually behaves. A well fused into it deepens
	// the graviton pull -- the ball becomes a moving singularity -- rather than
	// placing a second static well.
	//
	// One flail at a time. Recasting replaces it. A second core would need a
	// second caster, which this weapon does not have.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr, const RE::NiPoint3* contact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Distance the core travelled this tick, then zeroes the accumulator.
	// Same contract as Bloom::ConsumeTravel, for distance triggers on a flail.
	[[nodiscard]] float ConsumeTravel();

	// Loadout swap: leftover kinetic energy converts to a blast.
	void Collapse();
	void Clear();
}
