#pragma once

namespace ARC::FieldDelivery { struct Impact; }

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::SlowTime
{
	// TES SlowTimeEffect leftover, rewritten without touching world timescale.
	//
	// Starfield still has SlowTimeEffect / ImageSpaceModifier in the exe. That
	// pipeline writes the calendar clock and an IMAD. Havok, ships, and the
	// camera all drink from that clock, so wrapping it is a fake pause button
	// that would desync the sim. This module is the honest analogue: a bubble
	// that rides the caster and scales *plugin* dt -- Flight rounds, Motion
	// carries -- plus the walk displacement of hostiles inside the radius.
	// The caster keeps their own proper time (TES Slow Time's one true rule).
	//
	// Distinct from Chronofield (a thrown Field that ticks a slow MGEF) and
	// DimRift (a warp mouth that remaps gravity). One bubble; recast replaces.
	// Extra emitters widen as sqrt and deepen the dilation as scale^sqrt(N).
	// Iron sights hold it open by paying essence -- leftover TES concentration.
	// An empty reservoir snaps it. Dual-cast payloads ride whoever is inside.

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const FieldDelivery::Impact* impact = nullptr);

	// 1 outside the bubble or when nothing is live. Flight and Motion multiply
	// their step by this so a round that enters mid-flight actually crawls.
	[[nodiscard]] float ScaleAt(const RE::NiPoint3& a_pos);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
