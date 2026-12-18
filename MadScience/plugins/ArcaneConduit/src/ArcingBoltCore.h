#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::ArcingBolt::Core
{
	// Only credit a measured debit, never a target's theoretical maximum.
	[[nodiscard]] inline float Debited(float before, float after, float requested)
	{
		if (!std::isfinite(before) || !std::isfinite(after) ||
		    !std::isfinite(requested) || requested <= 0.0f) {
			return 0.0f;
		}
		return std::clamp(before - after, 0.0f, requested);
	}

	[[nodiscard]] inline float SapCharge(float debited, float conversion)
	{
		return std::max(0.0f, debited) * std::clamp(conversion, 0.0f, 1.0f);
	}

	[[nodiscard]] inline float NerveChance(float q, float capacity)
	{
		if (!std::isfinite(q) || !std::isfinite(capacity) || q <= 0.0f || capacity <= 0.0f) {
			return 0.0f;
		}
		return 0.05f + 0.45f * std::clamp(q / capacity, 0.0f, 1.0f);
	}
}
