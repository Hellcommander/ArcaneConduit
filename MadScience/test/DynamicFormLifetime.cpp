#include "../src/DynamicFormLifetime.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <string>

int main()
{
	using namespace SFCF::DynamicForms::Lifetime;
	float away = -1;
	using enum ConduitAction;
	assert(Conduit(away, 0, 90, true, true, false, false) == keep);
	assert(Conduit(away, 1, 90, false, false, false, false) == retire);
	assert(Conduit(away, 2, 90, false, true, false, false) == keep);
	assert(Conduit(away, 91, 90, false, true, false, false) == keep);
	assert(Conduit(away, 92, 90, false, true, true, false) == keep);
	assert(Conduit(away, 93, 90, false, true, false, false) == revert);
	assert(Conduit(away, 94, 90, false, true, false, true) == keep);
	assert(Conduit(away, 95, 90, false, false, false, true) == retire);
	assert(Conduit(away, 96, 90, true, true, false, false) == keep && away == -1);
	assert(Conduit(away, 500, 90, false, true, false, false) == keep && away == 500);
	assert(Conduit(away, 7, 90, false, true, false, false) == keep && away == 7);
	assert(Conduit(away, -1, 90, false, true, false, false) == keep);
	std::puts("Conduit: disposal, storage, recovery, equipped hold and expiry passed");
	Dependencies graph;
	graph.edges = {{1, {3}}, {2, {3, 6}}, {3, {4}}, {4, {5}}, {5, {3}},
	               {6, {7}}, {7, {6}}, {8, {8}}};
	Dependencies::Set live{1};
	graph.Protect(live);
	assert((live == Dependencies::Set{1, 3, 4, 5}));
	live.insert(2);
	graph.Protect(live);
	assert((live == Dependencies::Set{1, 2, 3, 4, 5, 6, 7}));
	live.clear();
	graph.Protect(live);
	assert(live.empty());
	for (unsigned i = 10; i < 10010; ++i) graph.edges[i].push_back(i + 1);
	live.insert(10);
	graph.Protect(live);
	assert(live.size() == 10001 && live.contains(10010));
	std::puts("Dependencies: shared effects, independent cycles and long chains passed");
	float last = -1;
	std::uint32_t misses = 0;
	auto sweep = [&](float now, bool held = false) { return Observe(last, misses, now, 90, held); };
	assert(!sweep(3) && !sweep(92) && sweep(93));
	assert(!sweep(94, true) && !sweep(190) && sweep(191));
	assert(!sweep(1) && !sweep(-1) && !sweep(300));
	assert(!sweep(std::numeric_limits<float>::quiet_NaN()) && !sweep(600));
	assert(!Observe(last, misses, 600, 0, false));
	assert(Observe(last, misses, 600, 0, false));
	// Loading protects restored effects until they expire without
	// extending the 90-day clock. A real cast resets that clock.
	last = 10;
	misses = 4;
	assert(!Observe(last, misses, 110, 90, false, true) && last == 10);
	assert(Observe(last, misses, 111, 90, false));
	assert(!Observe(last, misses, 112, 90, true, true) && last == 112 && misses == 0);
	assert(!Observe(last, misses, 113, 90, false));
	struct Record {
		std::string owner, key, baseEdid, data;
		int formType, baseID;
		bool factory;
	};
	Record a{"ArcSpells", "recipe", "", "fire", 1, 0, true};
	auto b = a;
	assert(Compatible(a,b));
	b.key = "other"; assert(!Compatible(a,b));
	b = a; b.data = "cold"; assert(!Compatible(a,b));
	b = a; b.owner = "Brewing"; assert(!Compatible(a,b));
	b = a; b.factory = false; assert(!Compatible(a,b));
	a = b; b.baseID = 23; assert(!Compatible(a,b));
	a = b; b.formType = 7; assert(!Compatible(a,b));
	a = b; b.baseEdid = "Other"; assert(!Compatible(a,b));
	a = b; assert(Compatible(a,b));
	std::puts("DynamicFormLifetime: age, holds, clock resets, identity and reuse passed");
}
