#include "../plugins/ShipWeaponPowers/src/WhaleGrazing.h"
#include <cassert>
#include <cstdio>
#include <limits>

int main()
{
	using namespace SWP::WhaleGrazing;
	static_assert(MineralKind(0x230953) == 1 && MineralKind(0x1E1762) == 1);
	static_assert(MineralKind(0x18E00) == 2 && MineralKind(0x2268B0) == 2);
	static_assert(MineralKind(0x556E) == 3 && MineralKind(0x557D) == 3);
	static_assert(!MineralKind(0x55F59) && !MineralKind(0x1440AD));
	static_assert(!MineralKind(0x230952) && !MineralKind(0x0100556E));

	Scan<int> scan;
	scan.Nearest();
	scan.Add(-1, 1);
	scan.Add(std::numeric_limits<float>::quiet_NaN(), 2);
	scan.Add(90001, 3);
	scan.Add(90000, 4);
	assert(scan.candidates.size() == 1 && scan.candidates.front().ref == 4);
	for (int i = 150; i >= 0; --i) scan.Add(float(i * i), i);
	scan.Nearest();
	assert(scan.candidates.size() == 96);
	for (int i = 0; i < 96; ++i) assert(scan.candidates[i].ref == i);

	Pass p{ 1, 15.0f };
	assert(!p.Check(2, true, 7) && p.Active(1));
	assert(p.Check(1, true, -1) && p.Active(1));
	assert(p.Check(1, true, 12) && !p.Check(1, true, 12));
	assert(Pass::RewardUnits(12) == 10 && Pass::RewardUnits(3) == 3);
	assert(Pass::RewardUnits(-1) == 0 && Pass::RewardUnits(0) == 0);
	p = { 2, 15.0f };
	assert(!p.Check(2, true, 0) && !p.Active(2));
	p = { 3, 15.0f };
	assert(!p.Check(3, false, -1) && !p.Check(3, true, 4));
	p = { 4, 15.0f };
	p.Tick(14.9f);
	assert(p.Active(4));
	p.Tick(0.2f);
	assert(!p.Check(4, true, 5));
	std::puts("Whale grazing classification, range, nearest 96, token, timeout and payout tests passed.");
}
