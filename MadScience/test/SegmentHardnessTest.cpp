#include "../plugins/FluidProbe/src/SegmentHardness.h"

#include <cassert>
#include <cmath>
#include <limits>

int main()
{
	using namespace FLP::Seg::Hardness;
	assert(DamageMultiplier(kNeutral) == 1.0f);
	assert(DamageMultiplier(0.0f) == 1.5f);
	assert(DamageMultiplier(1.0f) == 0.5f);
	assert(DamageMultiplier(-1.0f) == 1.5f);
	assert(DamageMultiplier(2.0f) == 0.5f);
	assert(DamageMultiplier(std::numeric_limits<float>::quiet_NaN()) == 1.0f);
	assert(Normalize(std::numeric_limits<float>::infinity(), 0.8f) == 0.8f);
	assert(DebrisCount(100, kNeutral) == 100);
	assert(DebrisCount(100, 0.0f) == 150);
	assert(DebrisCount(100, 1.0f) == 50);
	assert(DebrisCount(0, 0.0f) == 0);
	assert(DebrisCount(1, 1.0f) == 1);
	const auto max = (std::numeric_limits<std::uint32_t>::max)();
	assert(DebrisCount(max, 0.0f) == max);
	assert(DebrisCount(max, kNeutral) == max);
	// Identical raw HP: resistant shell survives a blow which cracks soft.
	const float soft = 20.0f - 12.0f * DamageMultiplier(0.25f);
	const float hard = 20.0f - 12.0f * DamageMultiplier(0.8f);
	assert(soft < 10.0f && hard > 10.0f);
	return 0;
}
