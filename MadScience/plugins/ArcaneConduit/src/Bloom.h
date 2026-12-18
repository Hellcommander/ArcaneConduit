#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Bloom
{
	// Emberbloom: a fireball that spends itself on the way to the target.
	//
	// The bolt is a fixed charge of burning fuel. It radiates heat the whole
	// way out, so its energy decays exponentially, and it detonates as wide as
	// whatever is left of it:
	//
	//   energy   E(t) = E0 * exp(-t / tau)
	//   radius   R(t) = R0 * (E(t) / E0)^(1/3)
	//
	// The cube root is the interesting part, and it is not a tuning choice: a
	// spherical blast's radius scales with the cube root of its energy, so the
	// radius decays three times more slowly than the punch behind it. The bolt
	// therefore stays big long after it stops being dangerous, which is the
	// whole character of the spell -- point blank it is small and lethal, at
	// range it is a wide hollow whoomph. Let it burn past fFizzleFraction of
	// its starting energy and it simply goes out.
	//
	// Nothing here is a scripted damage number. The blast damage is the energy
	// actually remaining, and bodies thrown by it are handed to Kinetics, so
	// what they hit on the way down is priced the same way the chain's victims
	// are.

	// Launches a bolt from a_caster. Aim is taken from the caster's combat
	// target if there is one, and from their facing otherwise, so the bolt
	// travels a fixed heading and can miss.
	//
	// a_projectiles is the branch's projectile count. Extra projectiles pack
	// more fuel into the same bolt rather than firing more of them: energy
	// scales linearly with the count, so damage does too, but radius only
	// grows as the cube root. Doubling the projectiles roughly doubles the
	// damage and widens the blast by about a quarter. Twining is a payload
	// tag, not extra blooms: exactly two bolts, energy split of one LastCost,
	// extra emitters fatten the braid (√n). Orbit::Capture is skipped so the
	// pair stays in this module.
	//
	// a_payloads are extra SPELs applied to everything the blast catches, which
	// is how a dual-cast mutation rides on a bolt. They are held by FormID for
	// the flight, since the detonation happens frames after the cast and a
	// pointer would not survive a cell change.
	//
	// Returns true if a bolt was launched. It says nothing about whether the
	// bolt will hit anything -- that is settled frames later, in Update.
	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	// Advances every bolt in flight. a_seconds must be a real elapsed
	// interval; the caller skips frames spent paused or loading.
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Live stored potential on every bolt still in the air.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	// Distance every bolt flew this tick, then zeroes the accumulator.
	// Distance triggers consume this so "after range" means the parent
	// actually travelled that far, not that a timer expired.
	[[nodiscard]] float ConsumeTravel();

	// Loadout swap: leftover fuel + unused essence convert to a blast.
	void Collapse();
	void Clear();
}
