#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class NiPoint3;
	class Actor;
	class SpellItem;
}

namespace ARC::Air
{
	// Cell-wide Havok NP air density. Not a new archetype and not a
	// Planet.GetPressure stand-in â€” that layer already scales blast/beam.
	//
	// hknpWorld writer slot 1 is found by a unique byte pattern so a game
	// update that only shifts the function still binds. There is no Papyrus
	// setter. World pointer: ExtraHavok +0x18 = bhkWorld*, +0x50 = hknpWorld*.
	// If the code itself changes, Init skips the bind and the verb no-ops.
	// Magnitude is absolute density (0 = vacuum). Duration restores the saved
	// cache. Recast replaces. Dual-cast payloads are ignored: this is a cell
	// verb, not a hit.

	// Simulation thread only. Positions and radii in Flight units, flow in m/s.
	void Draft(const RE::NiPoint3& pos, float radius, float temperature);
	void Gust(const RE::NiPoint3& pos, float radius, bool inward);
	[[nodiscard]] RE::NiPoint3 Flow(const RE::NiPoint3& pos);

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
