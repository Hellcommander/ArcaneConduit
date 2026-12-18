#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::FlameLance
{
	// Flame Lance — charge → throw solidified flame spear.
	//
	// Hold condenses FLP heat into a spear at the muzzle. Release throws a
	// plugin-flown point-mass (½mv² impact). MaterialID reshapes charge color,
	// trail, and impact combustion. Corruption mutates via VisualFx tone.
	// Groundburst only when the spear dropped below throw height
	// (fGroundDrop). Max-range in air dumps leftover, it is not dirt.
	// HAZD linger is residue only — the spear body is FLP, not a mesh beam.
	// Distinct from Dragon Breath (cone stream) and Magma Orb (slow vessel).

	void Init();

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
