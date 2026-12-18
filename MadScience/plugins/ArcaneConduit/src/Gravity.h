#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Gravity
{
	// Cell-wide gravity scale. Not a new archetype and not a simulated well.
	//
	// TESObjectCELL::SetGravityScale is found by a unique byte pattern so a
	// game update that only shifts the function still binds. If the code itself
	// changes, Init skips the native setter and Papyrus Cell.SetGravityScale
	// in arc_conduitcast is used instead. Exteriors no-op — engine rule.
	//
	//   Arc_Behavior_CellG   magnitude is the scale (0 = zero-g, 1 = normal,
	//                        negative = invert). Duration restores the saved
	//                        scale. Recast replaces. Dual-cast payloads are
	//                        ignored: this is a cell verb, not a hit.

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
