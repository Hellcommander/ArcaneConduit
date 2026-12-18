#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Cloak
{
	// TES CloakEffect leftover, rewritten for guns.
	//
	// Starfield still has CombatMagicCasterCloak / CloakEffect in the exe, but
	// that pipeline applies *spell* magnitude to actors who enter an aura. Combat
	// here is projectiles, so wrapping CloakEffect would cook nobody. This module
	// is the honest analogue: a shroud that rides the caster, ticks hostiles in
	// a radius, and pays kinetic DPS plus dual-cast payloads on an interval the
	// VM can survive.
	//
	// Distinct from Field (a place you throw) and Ward (a parry plate). One
	// shroud per caster; recast replaces. Iron sights hold it open by paying
	// essence -- that is the leftover TES concentration cloak, not a second
	// module. An empty reservoir snaps the line the same way a beam does.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
