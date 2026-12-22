#include "../src/VenomCalling.h"
#include <cassert>
#include <limits>

using namespace ARC::VenomCalling;

int main()
{
    static_assert(Count(Brood::Larva,1)==2 && Count(Brood::Larva,25)==7);
    static_assert(Count(Brood::Toad,18)==4 && Count(Brood::Swarm,6)==2);
    static_assert(Count(Brood::Serpent,16)==3 && Count(Brood::Hulk,40)==1);
    static_assert(Resistance(0)==0 && Resistance(1)==13 && Resistance(30)==75);
    static_assert(Shorten(5)==20 && Shorten(20)==75 && Pierce(16)==30);
    assert(std::abs(PoisonFactor(0,false,75)-.25f)<.001f);
    assert(std::abs(PoisonFactor(5,false,20)-1.26f)<.001f);
    assert(AcidFactor(100,0,false)==0.f && AcidFactor(0,0,false)==1.f);
    assert(AcidFactor(100,10,false)>0 && AcidFactor(100,10,true)>.69f);
    assert(PoisonFactor(0,false,100)==0 && AcidFactor(0,10,false)>1.f);
    assert(std::abs(Mastery(1,true)-1.20f)<.001f);
    static_assert(PlantLimit(0) == 0 && PlantLimit(4) == 1 && PlantLimit(5) == 2);
    static_assert(PlantLimit(19) == 4 && PlantLimit(20) == 5 && PlantLimit(60) == 5);
    static_assert(Charges(Plant::Witherbloom, 2) == 4 && Charges(Plant::Witherbloom, 3) == 5);
    static_assert(Charges(Plant::GasSpore, 3) == 3 && Charges(Plant::GasSpore, 4) == 4);

    Sentries plants;
    const Candidate invalid[] = {
        {0, 0, true, true}, {1, 0, true, true}, {10, 0, true, true},
        {2, 1, false, true}, {3, 1, true, false}, {4, 6, true, true},
        {5, std::numeric_limits<float>::quiet_NaN(), true, true}, {6, -1, true, true}
    };
    const Candidate crowd[] = {{9, 5, true, true}, {8, 4, true, true}, {7, 4, true, true}};
    auto never = [](Attack) { assert(false); return false; };
    auto accept = [](Attack) { return true; };

    assert(!plants.Place(0, 1, Plant::GasSpore, 4));
    assert(!plants.Place(10, 0, Plant::GasSpore, 4));
    assert(!plants.Place(10, 1, Plant::GasSpore, 0));
    struct Case { Plant kind; int level, shots, clouds; };
    for (auto [kind, level, shots, clouds] : {
        Case{Plant::ThornBloom, 1, 9, 0}, Case{Plant::Witherbloom, 20, 10, 0},
        Case{Plant::GasSpore, 4, 4, 4}, Case{Plant::GasSpore, 32, 11, 10}
    }) {
        assert(plants.Place(10, 1, kind, level));
        assert(plants.TryFire(10, 5, invalid, never) == Result::Idle);
        assert(plants.TryFire(10, 3, crowd, never) == Result::Idle);
        assert(plants.TryFire(10, 4, crowd, [](Attack) { return false; }) == Result::Rejected);
        int calls{};
        for (int i = 1; i <= shots; ++i) {
            auto result = plants.TryFire(10, 4, crowd, [&](Attack a) {
                assert(a.owner == 1 && a.source == 10 && a.trigger == 7);
                assert(a.kind == kind && a.level == level && a.clouds == clouds);
                assert(plants.TryFire(10, 4, crowd, never) == Result::Idle);
                ++calls;
                return true;
            });
            assert(result == (i == shots ? Result::Exhausted : Result::Fired));
        }
        assert(calls == shots);
        assert(plants.TryFire(10, 5, crowd, never) == Result::Missing);
    }
    assert(plants.Place(10, 1, Plant::ThornBloom, 5));
    assert(plants.Place(11, 1, Plant::GasSpore, 5));
    assert(!plants.Place(12, 1, Plant::Witherbloom, 5));
    assert(!plants.Place(11, 2, Plant::Witherbloom, 5));
    assert(plants.Place(12, 2, Plant::Witherbloom, 5));
    plants.RemoveOwner(1);
    assert(plants.TryFire(10, 5, crowd, never) == Result::Missing);
    assert(plants.TryFire(11, 5, crowd, never) == Result::Missing);
    assert(plants.TryFire(12, 5, crowd, accept) == Result::Fired);
    plants.Clear();
    assert(plants.TryFire(12, 5, crowd, never) == Result::Missing);
    assert(plants.Place(10, 1, Plant::GasSpore, 1));
    for (int i = 0; i < 2; ++i) assert(plants.TryFire(10, 5, crowd, accept) == Result::Fired);
    assert(plants.TryFire(10, 5, crowd, [&](Attack) {
        plants.Remove(10);
        return plants.Place(10, 2, Plant::GasSpore, 1);
    }) == Result::Missing);
    for (int i = 0; i < 2; ++i) assert(plants.TryFire(10, 5, crowd, accept) == Result::Fired);
    assert(plants.TryFire(10, 5, crowd, accept) == Result::Exhausted);
}
