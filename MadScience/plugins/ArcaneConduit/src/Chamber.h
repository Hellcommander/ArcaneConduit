#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

// Barrel chamber packing: multi / wide shots spawn compressed inside the bore
// (no mutual overlap, clear of the wall), then grow to full size as they leave.

namespace ARC::Chamber
{
	struct Plan
	{
		bool  active{ false };
		float boreRadius{ 28.0f };
		float packedRadius{ 12.0f };
		float fullRadius{ 45.0f };
		float packRing{ 0.0f };      // lateral ring for multi centers
		float growDistance{ 220.0f }; // travel to finish grow
		float startScale{ 0.28f };
		float fullScale{ 1.0f };
	};

	// count > 1 (multi) or sizeMult noticeably above 1 (Wide Chamber, etc.).
	[[nodiscard]] bool Needed(std::uint32_t a_count, float a_sizeMult) noexcept;

	// baseRadius is the unscaled contact/visual radius (Flight fRadius or gun proxy).
	[[nodiscard]] Plan Make(std::uint32_t a_count, float a_sizeMult, float a_baseRadius) noexcept;

	// Perpendicular offset in the U/V aim frame so packed centers do not overlap.
	[[nodiscard]] RE::NiPoint3 PackOffset(
		std::uint32_t     a_index,
		std::uint32_t     a_count,
		float             a_packRing,
		const RE::NiPoint3& a_axisU,
		const RE::NiPoint3& a_axisV) noexcept;

	[[nodiscard]] float Grow01(float a_travelled, float a_growDistance) noexcept;

	[[nodiscard]] float Lerp(float a_a, float a_b, float a_t) noexcept;

	// Unit U/V perpendicular to a_dir (right, then up) for pack rings.
	void Axes(const RE::NiPoint3& a_dir, RE::NiPoint3& a_u, RE::NiPoint3& a_v) noexcept;
}
