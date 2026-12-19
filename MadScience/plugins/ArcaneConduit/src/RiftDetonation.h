#pragma once
#include <algorithm>
#include <string_view>

namespace ARC::RiftDetonation
{
	constexpr bool Recipe(std::string_view root, std::string_view trigger, std::string_view child)
	{
		return root == "Micro-Singularity Pellet" && trigger == "OnImpact" && child == "Vacuum Collapse";
	}

	// Riftcaller COLLAPSE.low = 50. Accretion can prolong a fully charged pair.
	constexpr float Power(float age, float life)
	{
		return life > 0.0f ? 0.5f + 0.5f * std::clamp(age / life, 0.0f, 1.0f) : 1.0f;
	}

	constexpr bool Owned(unsigned owner, unsigned caster, bool intake, float remaining)
	{
		return caster != 0 && owner == caster && intake && remaining > 0.0f;
	}

	constexpr float PlaneFraction(float from, float to)
	{
		if (from == to || (from > 0 && to > 0) || (from < 0 && to < 0)) return -1.0f;
		return from / (from - to);
	}
}
