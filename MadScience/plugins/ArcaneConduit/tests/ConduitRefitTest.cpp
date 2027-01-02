#include "../src/ConduitRefit.h"
#include <cassert>
#include <cstdio>

int main()
{
	using namespace ARC::ConduitClone::Refit;
	const std::map<ID,std::vector<ID>> resources{{101,{1,2,3}},{102,{4}}};
    Bill stock{{1,3},{2,2},{3,2},{4,1}};
    auto count=[&](ID id){return stock[id];};
    Bill purchase{{1,2},{101,4},{102,1}};
    assert(!AllocateResources(purchase,resources,count));
    assert((purchase==Bill{{1,3},{2,2},{3,1},{4,1}}));
    Bill shortage{{101,4},{102,2}};
    auto beforeBill=shortage;
    assert(AllocateResources(shortage,resources,count)==102 && shortage==beforeBill);
    Bill inventory{{7, 4}, {8, 10}};
	const Bill refunds{{7, 6}, {8, 3}};
	bool original = true;
	auto consume = [&] {
		if (!original) return false;
		original = false;
		return true;
	};
	unsigned calls = 0;
	auto pay = [&](ID id, unsigned count) {
		assert(!original);
		return Credit(count, [&] { return inventory.at(id); }, [&](auto n) {
			++calls;
			inventory.at(id) += std::min(3u, n);
		});
	};
	for (int i = 0; i < 100; ++i)
		assert(Settle(refunds, [] { return false; }, pay) == Settlement::cancelled);
	assert(!calls && inventory.at(7) == 4);
	assert(Settle(refunds, consume, pay) == Settlement::complete);
	assert(Settle(refunds, consume, pay) == Settlement::cancelled);
	assert(calls == 3 && inventory.at(7) == 10 && inventory.at(8) == 13);
	original = true;
	calls = 0;
	assert(Settle(refunds, consume, [&](ID id, unsigned n) {
		if (id == 8) return pay(id, n);
		return Credit(n, [&] { return inventory.at(id); }, [&](auto) { ++calls; });
	}) == Settlement::unverified);
	assert(!original && calls == 2 && inventory.at(8) == 16);
	unsigned number = 10;
	assert(!Credit(3, [&] { return number; }, [&](auto n) { number += n + 1; }));
	assert(number == 14);
	std::puts("Refit settlement: refused removal, replay, partial, delayed and excess credits passed");
	Bill due;
	auto quote = [](ID id, Bill& part) {
		if (id == 1 || id == 2) return Add(part, 99, id * 3);
		if (id == 3) return Add(part, 99, UINT32_MAX);
		return id == 4;
	};
	for (int i = 0; i < 10; ++i) {
		assert(Purchases({}, {1,2}, quote, due) && due.at(99) == 9);
		assert(Purchases({1}, {1,2}, quote, due) && due.at(99) == 6);
		assert(Purchases({1,2}, {1,2}, quote, due) && due.empty());
	}
	assert(!Purchases({}, {1,1}, quote, due));
	assert(!Purchases({}, {1,3}, quote, due));
	assert(!Purchases({}, {1,4}, quote, due));
	assert(!Purchases({}, {1,5}, quote, due) && due.empty());
	Plan plan;
	assert(Arrange({1,2}, {}, plan) && Verified(plan, {}));
	// Child arrives before its parent. A third slot is absent.
	assert(Arrange({1}, {{40,4,{}}, {30,3,{4}}, {10,1,{3}}, {50,5,{}}}, plan));
	assert((plan.keep == std::vector<ID>{10,30,40}));
	assert((plan.refund == std::vector<ID>{50}));
	assert(Verified(plan, {40,30,10}));
	assert(!Verified(plan, {10,30}));
	assert(!Verified(plan, {10,30,40,99}));
	assert(!Verified(plan, {10,30,40,50}));
	assert(!Verified(plan, {10,10,30,40}));
	assert(Arrange({}, {{10,1,{}}, {20,2,{}}}, plan));
	assert(plan.keep.empty() && plan.refund.size() == 2);
	assert(!Arrange({1}, {{10,1,{}}, {20,1,{}}}, plan));
	assert(!Arrange({1}, {{10,1,{}}, {10,1,{}}}, plan));
	assert(!Arrange({1}, {{10,0,{}}}, plan));
	Bill bill;
	assert(Add(bill, 25, 3) && Add(bill, 25, 6) && Add(bill, 40, 2));
	assert(bill.size() == 2 && bill.at(25) == 9 && bill.at(40) == 2);
	assert(!Add(bill, 40, 0) && !Add(bill, 25, UINT32_MAX) && !Add(bill, 0, 4));
	assert(bill.at(25) == 9);
	assert(Arrange({1,2}, {{10,1,{}},{20,2,{}}}, plan));
	assert(!Rejected(plan, 10, bill, {}));
	assert(Rejected(plan, 10, bill, {{25,3},{80,2}}));
	assert(!Rejected(plan, 10, bill, {{25,3}}));
	assert(bill.at(25) == 12 && bill.at(80) == 2);
	assert(Verified(plan, {20}) && !Verified(plan, {10,20}));
	std::puts("Refit: dependent attachments, unsupported slots, verification, duplicate rejection and material aggregation passed");
}
