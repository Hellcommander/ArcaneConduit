#pragma once

#include "RE/N/NiPoint.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Portal
{
	// Weaponized spatial rupture. Not a teleport.
	//
	// One keyword, five recipe flavors with legacy Editor ID fallback. The instance is
	// a point, a clock, stored tension, a durability budget, and a DEST
	// construct -- the same triple-resource seam as field and horror:
	//
	//   Arcane       Essence spent to open and keep the hole
	//   Potential    spatial tension / gravitational shear on the instance
	//   Durability   portal stability; triggers chew it; zero collapses
	//
	// Collapse converts leftover arcane plus potential through Construct
	// (BlastDamage = λ·Arcane + μ·Potential). No Havok NP wrap, no portal
	// actor, no engine projectile eat: pull and eject are Push/Yank the
	// plugin already owns. Void Maw "eating shots" is extra void flux, not
	// a projectile hook. Temporal after-images are a delayed payload tick.
	//
	//   Arc_Spell_ChaoticRift       gravitational shear, debris eject
	//   Arc_Spell_VoidMaw           exotic flux, unstable, late scream
	//   Arc_Spell_TemporalFracture  slow linger, delayed echo tick
	//   Arc_Spell_PlasmaBreach      thermal arcs
	//   Arc_Spell_NaniteGate        swarm heat + corrosive cloud
	//
	// Extra emitters open a short chain of ruptures along aim rather than
	// one oversized hole. Dual-cast payloads ride every tick and eject.
	// Ground rupture is the combat-target placement; an empty sky becomes
	// an air tear at launch height.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
        const RE::NiPoint3* a_impact = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();
	[[nodiscard]] bool UsesSpell(std::uint32_t id);

	void Collapse();

	// The triple-resource seam: stored field energy across live portals, and
	// draining a fraction of it (trigger consumePercent), like every other
	// construct module. Construct sums these.
	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);
	void Clear();
}
