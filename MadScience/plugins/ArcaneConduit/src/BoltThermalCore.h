#pragma once

#include <algorithm>
#include <cmath>

namespace ARC::BoltThermal
{
	// Earth-like gas approximation; pressure in atm, temperature in Celsius.
	inline float AirDensity(float pressure, float tempC) noexcept
	{
		if (!std::isfinite(pressure) || !std::isfinite(tempC) || pressure <= 0.f) return 0.f;
		return 1.225f * std::min(pressure, 100.f) * 288.15f / std::max(50.f, tempC + 273.15f);
	}

	struct Tuning
	{
		float drag{ 0.8f };
		float radius{ 0.10f }; // effective cross-section radius in metres
		float retention{ 0.20f };
		float capacity{ 30.f }; // joules per degree
		float cooling{ 0.25f }; // per second
		float hpPerKJ{ 10.f };
	};

	struct State
	{
		float excessC{ 0.f };
	};

	struct Sample
	{
		float speed{};
		float heatC{};
		float damage{};
	};

	inline Sample Step(State& state, const Tuning& t, float density, float ambientC, float speed, float dt) noexcept
	{
		speed = std::isfinite(speed) ? std::clamp(speed, 0.f, 5000.f) : 0.f;
		density = std::isfinite(density) ? std::max(0.f, density) : 0.f;
		dt = std::isfinite(dt) ? std::max(0.f, dt) : 0.f;
		ambientC = std::isfinite(ambientC) ? ambientC : 15.f;
		const float area = 3.14159265f * t.radius * t.radius;
		// Drag power = force * speed = 1/2 rho Cd A v^3.
		const float power = 0.5f * density * t.drag * area * speed * speed * speed * t.retention;
		const float k = t.cooling;
		const float decay = std::exp(-k * dt);
		const float integral = k > 0.f ? -std::expm1(-k * dt) / k : dt;
		state.excessC = std::clamp(state.excessC * decay + power / t.capacity * integral, 0.f, 3000.f);
		// Bound extreme damage rates without changing the cubic relation in normal flight.
		const float damage = std::min(200.f, power * t.hpPerKJ / 1000.f) * dt;
		return { speed, ambientC + state.excessC, damage };
	}
}
