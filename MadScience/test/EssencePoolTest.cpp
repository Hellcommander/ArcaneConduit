#include "EssencePool.h"
#include <cstdio>
#include <limits>

using namespace ARC::Essence::Pool;
int main()
{
    int failures = 0;
    auto check = [&](bool ok, const char* label) {
        if (!ok) { ++failures; std::printf("FAIL: %s\n", label); }
    };
    const float max = Ceiling(100.f, 10.f, 3u, 0.f, true);
    check(max == 120.f, "rank 3 character ceiling");
    float mana = Bound(70.f, max);
    float npcMana = Bound(50.f, Ceiling(100.f, 10.f, 1u, 0.f, true));
    float next = 0.f;
    check(TryDebit(mana, 40.f, next), "right gun spends 40");
    mana = next;
    check(mana == 30.f, "left gun reads same 30");
    check(!TryDebit(mana, 40.f, next), "left gun cannot spend the original balance again");
    check(TryDebit(mana, 20.f, next), "left gun spends 20 from remaining pool");
    mana = next;
    check(mana == 10.f && npcMana == 50.f, "actor isolation");
    check(Bound(mana, max) == 10.f, "switching weapons leaves balance unchanged");
    check(Bound(160.f, max) == 120.f, "legacy equipment-buffed save clamps surplus");
    check(Ceiling(100.f, 10.f, 3u, 25.f, true) == 145.f, "character dynamic capacity bonus");
    check(Bound(mana, 145.f) == 10.f, "increased ceiling does not grant current mana");
    check(Ceiling(100.f, 10.f, 3u, 25.f, false) == 125.f, "reactor bonus without rank scaling");
    check(!TryDebit(mana, std::numeric_limits<float>::quiet_NaN(), next), "reject malformed cost");
    check(Bound(-2.f, max) == 0.f, "lower clamp");
    // Gear bonuses alter the character ceiling or recovery, never current essence.
    check(GearBonus(250.f, kGearCapacityMax) == 100.f, "worn capacity cap");
    check(GearBonus(-5.f, kGearCapacityMax) == 0.f, "negative gear ignored");
    check(GearBonus(std::numeric_limits<float>::quiet_NaN(), kGearCapacityMax) == 0.f, "invalid gear ignored");
    check(Ceiling(100.f, 10.f, 1u, GearBonus(25.f, kGearCapacityMax), true) == 125.f, "worn armor capacity");
    check(Bound(40.f, 125.f) == 40.f, "equipping armor grants no current essence");
    check(Bound(120.f, 100.f) == 100.f, "removing armor clamps surplus");
    check(GearRegen(1.f, 5.f) == 2.f, "worn regeneration cap");
    check(GearRegen(0.f, 1.f) == 0.f, "gear cannot bypass disabled personal regen");
    check(GearBonus(2.f, kGearDelayMax) == .5f, "worn delay reduction cap");
    check(SpellCost(20.f, 0.f) == 20.f, "no worn efficiency");
    check(std::abs(SpellCost(20.f, .3f) - 14.f) < 0.0001f, "30 percent efficiency");
    check(SpellCost(20.f, .9f) == 10.f, "cost reduction capped at 50 percent");
    check(SpellCost(20.f, -.3f) == 20.f, "negative efficiency ignored");
    check(SpellCost(20.f, std::numeric_limits<float>::quiet_NaN()) == 20.f, "invalid efficiency ignored");
    check(!TryDebit(40.f, SpellCost(std::numeric_limits<float>::quiet_NaN(), .3f), next), "invalid price still refused");
    check(TryDebit(40.f, SpellCost(40.f, .5f), next) && next == 20.f, "right hand discounted debit");
    check(TryDebit(next, SpellCost(40.f, .5f), next) && next == 0.f, "left hand debits same pool");
    check(!TryDebit(next, SpellCost(40.f, .5f), next), "no extra weapon reserve");
    check(TryDebit(40.f, 20.f, next) && next == 20.f, "generic drain remains undiscounted");
    if (!failures) std::puts("PASS: shared character reserve, sequential debit, migration clamp and dynamic capacity.");
    return failures ? 1 : 0;
}
