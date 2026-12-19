#include "../src/Caltrops.h"
#include <cassert>

int main()
{
    using namespace ARC::Saw;
    for (int fps : {1, 15, 30, 60, 144}) {
        CaltropTrail lead{4}, other{};
        int drops = 0;
        for (int frame = 0; frame < fps * 2; ++frame) {
            lead.Advance(1.f/fps, [&](float t) {
                ++drops;
                assert(t >= 0 && t <= 1);
                assert(std::abs((frame+t)/fps - drops*.16f) < .00001f);
            });
            other.Advance(1.f/fps, [](float) { assert(false); });
        }
        assert(drops == 4 && !lead.left);
    }
    MarkerLease slot{42};
    assert(!slot.Accept(41, 123)); // delayed result from previous use
    assert(!slot.Accept(42, 0));
    assert(slot.Accept(42, 123));
    assert(!slot.Accept(42, 124));
    assert(slot.ref == 123);
    slot = MarkerLease{43};
    assert(!slot.Accept(42, 123));
    assert(slot.Accept(43, 123)); // same reference, new placement
    CaltropLife trap;
    int hits = 0;
    assert(trap.Keep(.1f, []{ return false; }));
    assert(trap.Keep(.01f, []{ assert(false); return false; }));
    auto hostile = [&]{ ++hits; return true; };
    assert(!trap.Keep(.1f, hostile));
    assert(!trap.Keep(.1f, hostile));
    CaltropLife expired;
    assert(!expired.Keep(4.21f, hostile));
    assert(hits == 1);
}
