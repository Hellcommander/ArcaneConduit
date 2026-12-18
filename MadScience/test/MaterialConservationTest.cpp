#include "../plugins/ArcaneConduit/src/MaterialConservation.h"
#include <cassert>
#include <cmath>

int main()
{
	using namespace ARC::MaterialConservation;
	const auto near = [](float a, float b) { return std::abs(a - b) < 0.001f; };
	assert(near(Radius(10.f, 8.f, 1.f), 20.f));
	assert(near(Radius(10.f, 1.f, 8.f), 5.f));
	assert(Volume(0.f, 1.f) == 0.f);
	assert(near(PhaseDensity(2.f, 1.f, 100.f, 99.f), 2.f));
	assert(near(PhaseDensity(2.f, 1.f, 100.f, 100.f), 1.f));
	assert(near(PhaseDensity(2.f, 0.f, 100.f, 200.f), 2.f));
	for (unsigned children = 0; children <= 3; ++children) {
		const float share = EqualShare(5.f, children);
		assert(near(share * (children + 1), 5.f));
		assert(near(Volume(share, 2.f) * (children + 1), Volume(5.f, 2.f)));
		assert(near(share * 73.f * (children + 1), 5.f * 73.f));
	}
	const float m1 = 3.f, m2 = 7.f;
	const float volume = Volume(m1, 1.f) + Volume(m2, 2.f);
	const float density = DensityOf(m1 + m2, volume);
	assert(near(Volume(m1 + m2, density), volume));
	const float temp = Weighted(20.f, m1, 200.f, m2);
	assert(near(temp * (m1 + m2), 20.f * m1 + 200.f * m2));
	const float velocity = Weighted(12.f, m1, -4.f, m2);
	assert(near(velocity * (m1 + m2), 12.f * m1 - 4.f * m2));
	assert(near(Weighted(12.f, m1, 0.f, m2), 3.6f));
}
