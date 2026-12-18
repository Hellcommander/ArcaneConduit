#pragma once

#include "SpellGrid.h"

#include <cstddef>
#include <cstdint>

namespace RE
{
	class Actor;
	class NiPoint3;
}

namespace ARC::Nova
{
	// Blast Nova: INI hanging trigger, not a SPEL.
	//
	// When the trigger condition fires, leftover potential (or the hanging
	// branch cost) detonates as a 360° expanding shell at the strike — Pulse
	// geometry with authored falloff, shape, and friendly scale. The hanging
	// form/element is the payload on bodies the ring sweeps, not a second
	// projectile from the caster. No unique wav / HAZD; art is OverlayBurst
	// of the parent MaterialID plus SurfaceFlow/Liquid stir.
	//
	// Shell hits do not Raise impact (that would loop the same trigger).
	// Cascade / multi-ring spawn is capped by uMaxChain.

	void Init();
	void Update(float a_seconds);
	void Clear();

	[[nodiscard]] std::size_t Count();

	// Origin is LastHit for impact/kill/broken, else the caster. a_energy is
	// the consumed potential slice (0 falls back to branch.cost).
	bool Detonate(
		RE::Actor*           a_caster,
		const RE::NiPoint3&  a_origin,
		const RE::NiPoint3&  a_aim,
		const Grid::Branch&  a_branch,
		float                a_energy,
		std::uint32_t        a_generation = 0);

	[[nodiscard]] float ExtraInstabilityFor(const Grid::CompiledSpell& a_spell);
}
