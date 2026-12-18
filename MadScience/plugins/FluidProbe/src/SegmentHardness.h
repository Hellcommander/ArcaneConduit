#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace FLP::Seg::Hardness
{
	inline constexpr float kNeutral = 0.5f;

	[[nodiscard]] inline float Normalize(float value, float fallback = kNeutral) noexcept
	{
		return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : fallback;
	}

	// A hardness of 0.5 reproduces the original damage. Softer surfaces lose
	// more HP; hard surfaces resist without becoming invulnerable.
	[[nodiscard]] inline float DamageMultiplier(float hardness) noexcept
	{
		return 1.5f - Normalize(hardness);
	}

	// Softer segments crumble into more particulate debris; hard segments
	// retain more of their material in the authored detached piece. This
	// changes the emission request, not the number of pre-authored NIF nodes.
	[[nodiscard]] inline std::uint32_t DebrisCount(std::uint32_t base, float hardness) noexcept
	{
		const double count = static_cast<double>(base) * DamageMultiplier(hardness);
		return static_cast<std::uint32_t>(std::min(
			std::floor(count + 0.5), static_cast<double>((std::numeric_limits<std::uint32_t>::max)())));
	}
}
