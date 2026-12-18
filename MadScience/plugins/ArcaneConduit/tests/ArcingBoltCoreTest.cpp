#include "../src/ArcingBoltCore.h"

#include <cassert>
#include <cmath>
#include <limits>

int main()
{
	using namespace ARC::ArcingBolt::Core;
	const auto near = [](float a, float b) { return std::abs(a - b) < 1.0e-5f; };
	assert(near(Debited(10, 4, 6), 6));
	assert(near(Debited(2, 0, 6), 2));
	assert(near(Debited(10, 10, 6), 0));
	assert(near(Debited(10, 11, 6), 0));
	assert(near(Debited(10, 0, 6), 6));
	assert(near(Debited(10, std::numeric_limits<float>::quiet_NaN(), 6), 0));
	assert(near(SapCharge(6, .25f), 1.5f));
	assert(near(SapCharge(6, 2), 6));
	assert(near(SapCharge(6, -1), 0));
	assert(near(NerveChance(20, 40), .275f));
	assert(near(NerveChance(40, 40), .5f));
	assert(near(NerveChance(80, 40), .5f));
	assert(near(NerveChance(0, 40), 0));
	assert(near(NerveChance(20, 0), 0));
	return 0;
}
