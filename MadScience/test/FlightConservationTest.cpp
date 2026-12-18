#include "../plugins/ArcaneConduit/src/MaterialConservation.h"
#include <cassert>
#include <cmath>
#include <array>

struct Vec
{
	float x{}, y{}, z{};
	Vec operator+(const Vec& v) const { return {x+v.x,y+v.y,z+v.z}; }
	Vec operator-(const Vec& v) const { return {x-v.x,y-v.y,z-v.z}; }
	Vec operator*(float f) const { return {x*f,y*f,z*f}; }
	Vec operator/(float f) const { return *this * (1.f/f); }
};

int main()
{
	using namespace ARC::MaterialConservation;
	const auto near = [](float a, float b) { return std::abs(a-b) < 0.001f; };
	const Vec parent{ 30.f, -10.f, 4.f };
	const std::array<Vec, 3> fan{{{ 4.f, 2.f, 1.f }, {-7.f, 15.f, 3.f}, { 0.f, -2.f, 8.f }}};
	const float mass = 40.f, radius = 4.f;
	for (unsigned count=1; count<=fan.size(); ++count) {
		Vec sum{}, momentum{};
		for (unsigned i=0; i<count; ++i) sum = sum + fan[i];
		const auto correction = FanCorrection(parent, sum, count);
		const float each = mass/count;
		for (unsigned i=0; i<count; ++i) {
			const auto v = fan[i]+correction;
			momentum = momentum + v*each;
			if (i) assert(near((v-(fan[0]+correction)).y, (fan[i]-fan[0]).y));
		}
		assert(near(momentum.x, parent.x*mass));
		assert(near(momentum.y, parent.y*mass));
		assert(near(momentum.z, parent.z*mass));
		const float r = FragmentRadius(radius, count);
		assert(near(r*r*r*count, radius*radius*radius));
		assert(near(each*count, mass));
		assert(near(each*count*(600.f+273.15f), mass*(600.f+273.15f)));
		assert(near(DragAreaMassRatio(r,each,radius,mass), std::cbrt(static_cast<float>(count))));
	}
	assert(FragmentRadius(radius,0)==0);
	assert(near(DragAreaMassRatio(radius,mass,radius,mass),1.f));
}
