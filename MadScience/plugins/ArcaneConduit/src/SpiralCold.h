#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::SpiralCold
{
	// Spiral of Cold: its own base spell. A rotating frost helix with
	// piercing icicles and a cryo vortex. Not Flight's Arc_Behavior_Spiral.
	// Damage = 1/2 m v^2 * Ckin. Extra emitters fatten segments and icicle
	// rate; essence splits. Frost Helix / Shard Cyclone / Glacial Anchor /
	// Spiral of Needles / Corrosive Rime are grid rescales, not extra SPELs.
	//
	// Triggers fire on hit: icicle and segment strikes call ReportImpact and
	// RememberHit, so Shard Burst / Frostbind / Cryo Overload / OnImpact
	// hanging branches spawn at the strike, not at the caster.
	//
	// Charged Frostshard: iron-sights hold ramps Chamber::Grow01; icicle
	// damage and lifetime lerp lo→hi. Chill soak on enemy hits (baseline
	// even without the rune). Not Unique Spirally.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		std::string_view                   a_flavorHint = {},
		const RE::NiPoint3*                a_origin = nullptr,
		bool                               a_frostshard = false);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float TotalPotential();
	float               DrainPotential(float a_fraction);

	[[nodiscard]] float ConsumeTravel();

	void Collapse();
	void Clear();
}
