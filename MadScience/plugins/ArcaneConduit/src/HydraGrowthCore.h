#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::HydraGrowth
{
	// Growth is conjuration, not a consuming split. The caster pays for the
	// newly created mass without spending the original projectile's mass.
	inline float HeadMass(float referenceMass, float strength) noexcept
	{
		return std::max(0.f, referenceMass) * std::clamp(strength, 0.f, 1.f);
	}

	inline float MaterialEssence(float headMass, unsigned heads, float baseMass, float essencePerBase) noexcept
	{
		return std::max(0.f, headMass) * static_cast<float>(heads) /
			std::max(0.001f, baseMass) * std::max(0.f, essencePerBase);
	}

	inline float HeadRadius(float referenceRadius, float headMass, float referenceMass,
		float referenceDensity, float headDensity) noexcept
	{
		return referenceRadius * std::cbrt(headMass / std::max(0.001f, referenceMass) *
			std::max(0.05f, referenceDensity) / std::max(0.05f, headDensity));
	}
}
