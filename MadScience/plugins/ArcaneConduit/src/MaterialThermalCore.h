#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::MaterialThermal
{
	// Whole-body coefficients. Zero liquid capacity inherits the solid value.
	struct Profile
	{
		float capacity{ 30.f }; // J/C, whole body
		float latent{ 4000.f };  // J to completely melt the whole body
		float meltC{ 0.f };
		bool phase{ false };
		float liquidCapacity{};

		float Capacity(float fraction) const noexcept
		{
			return phase && liquidCapacity > 0.f ?
				std::lerp(capacity, liquidCapacity, std::clamp(fraction, 0.f, 1.f)) : capacity;
		}
	};

	struct State
	{
		float temperatureC{ 15.f };
		float liquidFraction{ 0.f };
	};

	inline float Enthalpy(const State& state, const Profile& profile) noexcept
	{
		return (state.temperatureC - profile.meltC) * profile.Capacity(state.liquidFraction) +
			(profile.phase ? profile.latent * state.liquidFraction : 0.f);
	}

	inline State FromEnthalpy(float energy, const Profile& profile) noexcept
	{
		if (!profile.phase || energy < 0.f)
			return { profile.meltC + energy / profile.capacity, 0.f };
		if (energy <= profile.latent)
			return { profile.meltC, energy / profile.latent };
		return { profile.meltC + (energy - profile.latent) / profile.Capacity(1.f), 1.f };
	}

	inline float DragHeatPower(float density, float radiusM, float speedMS,
		float drag = 0.8f, float retention = 0.2f) noexcept
	{
		if (!std::isfinite(density) || !std::isfinite(radiusM) || !std::isfinite(speedMS)) return 0.f;
		const float speed = std::clamp(speedMS, 0.f, 500.f);
		const float radius = std::clamp(radiusM, 0.f, 2.f);
		return 0.5f * std::max(0.f, density) * drag * 3.14159265f * radius * radius *
			speed * speed * speed * retention;
	}

	inline State Step(State state, const Profile& profile, float power, float ambientC, float dt,
		float cooling = 0.25f) noexcept
	{
		if (!(dt > 0.f) || !std::isfinite(dt)) return state;
		// Cooling can also warm a cold body. At the phase plateau this energy
		// changes fraction rather than temperature.
		const float exchange = (ambientC - state.temperatureC) * profile.Capacity(state.liquidFraction) *
			(-std::expm1(-cooling * dt));
		return FromEnthalpy(Enthalpy(state, profile) + std::max(0.f, power) * dt + exchange, profile);
	}

	inline float MixedDensity(float solid, float liquid, float fraction) noexcept
	{
		const float f = std::clamp(fraction, 0.f, 1.f);
		return 1.f / ((1.f - f) / std::max(0.05f, solid) + f / std::max(0.05f, liquid));
	}
}
