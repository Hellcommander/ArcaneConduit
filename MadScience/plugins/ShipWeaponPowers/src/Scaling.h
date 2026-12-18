#pragma once

#include "PowerTypes.h"

namespace SWP
{
	struct ScalingConfig;
}

namespace SWP::Scaling
{
	// Pure function: profile + coefficients -> concrete power parameters.
	[[nodiscard]] PowerParams Compute(const StatProfile& a_profile, const ScalingConfig& a_config, bool a_arcane = false);

	[[nodiscard]] float CooldownSeconds(
		float                a_base,
		const StatProfile&   a_profile,
		const ScalingConfig& a_config,
		bool                 a_arcane);

	[[nodiscard]] float InstabilityFailPercent(
		const StatProfile&   a_profile,
		const ScalingConfig& a_config,
		bool                 a_arcane);
}
