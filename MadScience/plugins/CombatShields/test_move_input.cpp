#include "MoveInput.h"
#include <cassert>
using CombatShields::MoveInput;

int main() {
    MoveInput m{{261,258,47},56};
    unsigned seen{};
    const auto charge=m.bit(261), sweep=m.bit(258), rise=m.bit(47);
    assert(charge==1 && sweep==2 && rise==4 && !m.bit(66));
    assert(!m.event(charge,true,true,true));
    assert(!m.tick(true,seen) && !seen);
    // Ordinary camera input stays native even if Alt is pressed later.
    assert(!m.event(sweep,true,true,false));
    assert(!m.event(sweep,true,false,true));
    assert(!m.event(sweep,false,false,true));
    assert(!m.tick(true,seen) && seen==sweep);
    // Short taps survive release before polling. Repeated holds do not refire.
    assert(m.event(sweep,true,true,true));
    assert(m.event(sweep,false,false,false));
    assert(m.event(rise,true,true,true));
    assert(m.tick(true,seen)==(rise|sweep) && seen==(rise|sweep));
    assert(m.event(rise,true,false,false));
    assert(!m.tick(true,seen) && !seen);
    assert(m.event(rise,false,false,false));
    assert(!m.owned);
    // Unequipping cancels the pending action but still masks its release.
    assert(m.event(charge,true,true,true));
    assert(!m.tick(false,seen) && seen==charge);
    assert(m.event(charge,false,false,false));
    assert(!m.tick(true,seen));
    m.modifier=0;
    m.keys[2]=0;
    assert(!m.bit(0) && !m.bit(47));
    assert(m.event(charge,true,true,false));
    assert(m.tick(true,seen)==charge);
}
