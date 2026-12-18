#include "../plugins/ArcaneConduit/src/BoltThermalCore.h"
#include <cassert>
#include <cmath>
#include <limits>

int main()
{
	using namespace ARC::BoltThermal;
	const Tuning t;
	const float rho = AirDensity(1.f, 15.f);
	assert(std::abs(rho - 1.225f) < 0.001f);
	assert(AirDensity(0.f, 15.f) == 0.f);
	assert(AirDensity(0.5f, 15.f) == rho * 0.5f);
	assert(AirDensity(1.f, 100.f) < rho);
	State slow, fast, vacuum, stationary;
	const auto s = Step(slow, t, rho, 15.f, 30.f, 1.f);
	const auto f = Step(fast, t, rho, 15.f, 60.f, 1.f);
	assert(s.damage > 0.f && std::abs(f.damage / s.damage - 8.f) < 0.001f);
	assert(std::abs((f.heatC - 15.f) / (s.heatC - 15.f) - 8.f) < 0.001f);
	assert(Step(vacuum, t, 0.f, 15.f, 400.f, 1.f).damage == 0.f);
	assert(vacuum.excessC == 0.f);
	assert(Step(stationary, t, rho, 15.f, 0.f, 1.f).damage == 0.f);
	const float before = fast.excessC;
	assert(Step(fast, t, 0.f, 15.f, 60.f, 1.f).damage == 0.f);
	assert(fast.excessC < before);
	State ticked;
	float damage = 0.f;
	for (int i = 0; i < 20; ++i) damage += Step(ticked, t, rho, 15.f, 30.f, 0.05f).damage;
	assert(std::abs(ticked.excessC - slow.excessC) < 0.001f);
	assert(std::abs(damage - s.damage) < 0.001f);
	assert(Step(stationary, t, rho, 15.f, std::numeric_limits<float>::quiet_NaN(), 1.f).damage == 0.f);
	const auto extreme = Step(stationary, t, rho, 15.f, 100000.f, 1.f);
	assert(extreme.damage <= 200.f && stationary.excessC <= 3000.f);
}
