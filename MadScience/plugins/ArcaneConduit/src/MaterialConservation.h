#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::MaterialConservation
{
	// Catalog density and spell mass use relative units. Reference radius is
	// the radius at unit mass and density, not an SI sphere measurement.
	inline float Volume(float mass, float density) noexcept
	{
		return std::max(0.f, mass) / std::max(0.05f, density);
	}

	inline float Radius(float reference, float mass, float density) noexcept
	{
		return reference * std::cbrt(Volume(mass, density));
	}

	inline float DensityOf(float mass, float volume) noexcept
	{
		return volume > 0.f ? mass / volume : 1.f;
	}

	inline float PhaseDensity(float solidDensity, float liquidDensity, float meltC, float temperatureC) noexcept
	{
		return liquidDensity > 0.f && temperatureC >= meltC ? liquidDensity : solidDensity;
	}

	// Sensible heat with a common specific heat: sum(m * (T + 273.15)).
	// Mass-weighted Celsius is equivalent; latent heat is not modeled here.
	template<class T>
	inline T Weighted(const T& a, float ma, const T& b, float mb)
	{
		return (a * ma + b * mb) / (ma + mb);
	}

	inline float EqualShare(float mass, unsigned actuallyCreated) noexcept
	{
		return mass / static_cast<float>(actuallyCreated + 1u);
	}

	inline float FragmentRadius(float parentRadius, unsigned count) noexcept
	{
		return count ? parentRadius / std::cbrt(static_cast<float>(count)) : 0.f;
	}

	// Equal-mass fan: subtract the mean fan velocity, then add the inherited
	// centre-of-mass velocity. Relative scatter remains an internal impulse.
	template<class V>
	inline V FanCorrection(const V& parentVelocity, const V& summedFanVelocity, unsigned count)
	{
		return count ? parentVelocity - summedFanVelocity / static_cast<float>(count) : V{};
	}

	inline float DragAreaMassRatio(float radius, float mass, float referenceRadius, float referenceMass) noexcept
	{
		const float relativeRadius = radius / std::max(0.001f, referenceRadius);
		return std::clamp(relativeRadius * relativeRadius * referenceMass / std::max(0.001f, mass), 0.1f, 10.f);
	}
}
