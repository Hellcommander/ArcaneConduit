#include "../plugins/ArcaneConduit/src/NativeSplitGate.h"
#include <atomic>
#include <cassert>
#include <thread>

int main()
{
	using ARC::NativeSplit::Ledger;
	Ledger ledger(4);
	assert(!ledger.Acquire(0));
	{
		auto cluster = ledger.Acquire(1, 100);
		assert(cluster);
		assert(!ledger.Acquire(1, 100)); // midair Forking or Splitter cannot interleave
	} // failed ClusterBomb releases its reservation
	{
		auto fork = ledger.Acquire(1, 100);
		assert(fork);
		fork.Commit();
	}
	assert(ledger.Consumed(1));
	ledger.Observe(1, 100);
	assert(!ledger.Acquire(1, 100)); // repeated impact cannot split again
	ledger.Observe(1, 100, true);
	assert(!ledger.Consumed(1)); // new engine lifetime, even at recycled address
	{
		auto stale = ledger.Acquire(1, 100);
		ledger.Observe(1, 101);
		auto current = ledger.Acquire(1, 101);
		assert(current);
		stale.Commit();
		assert(!ledger.Consumed(1));
		current.Commit();
	}
	assert(ledger.Consumed(1));
	// Concurrent callers: only one can obtain and commit a consuming birth.
	std::atomic<int> wins{0};
	auto race = [&] {
		auto r = ledger.Acquire(2, 200);
		if (r) { ++wins; r.Commit(); }
	};
	std::thread a(race), b(race);
	a.join(); b.join();
	assert(wins == 1 && ledger.Consumed(2));
	{
		auto r = ledger.Acquire(3,300);
		assert(r);
		auto s = ledger.Acquire(4,400);
		assert(s && !ledger.Acquire(5,500)); // bounded, fail closed
		ledger.Advance(121.f, [](auto){return false;});
		assert(!ledger.Acquire(3,300)); // held entry never swept
		assert(!ledger.Consumed(1) && !ledger.Consumed(2));
	}
	auto fresh = ledger.Acquire(5,500);
	assert(fresh);
	ledger.Clear();
	auto afterLoad = ledger.Acquire(5,500);
	assert(afterLoad);
	fresh.Commit();
	assert(!ledger.Consumed(5));
	afterLoad.Commit();
	assert(ledger.Consumed(5));
}
