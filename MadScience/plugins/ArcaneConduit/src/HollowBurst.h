#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::HollowBurst
{
	// Epic virtual rune (Hollow Burst). ShotPatch hollowBurstFrac (0.4).
	// First hostile hit pops a small void AoE for frac × that hit's damage.
	// Not Dimensional Rift, not Unique Collapse/Singularity, not Devouring Chaos.
	// No unique HAZD — OverlayBurst + field_burst / rift_collapse.

	void Clear();

	// Once-per-shot gate. True the first time a_id is seen; false after.
	[[nodiscard]] bool TryConsume(RE::TESFormID a_id);

	// Radial micro-burst. No-ops when a_parentDamage <= 0 or disabled.
	// a_frac < 0 falls back to [HollowBurst] fDamageFrac.
	// Does not Raise impact (parent already did).
	void Pop(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		float               a_parentDamage,
		std::uint32_t       a_material = 0,
		float               a_frac = -1.0f);
}
