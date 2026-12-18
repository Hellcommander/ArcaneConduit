#include "Field.h"
#include <cassert>
int main() {
    using namespace CombatShields;
    Field automatic;
    assert(automatic.mode(false)==Mode::idle);
    assert(automatic.mode(true)==Mode::passive);
    assert(covers(Mode::passive,.9f) && !covers(Mode::passive,.8f));
    assert(covers(Mode::guard,.55f) && !covers(Mode::guard,-1));
    assert(!covers(Mode::spentGuard,1));
    automatic.block(Mode::spentPassive);
    assert(automatic.charge==6 && automatic.membrane()>0);
    automatic.advance(.06f,true);
    assert(automatic.membrane()==1 && !automatic.ready());
    automatic.advance(.50f,false);
    assert(automatic.membrane()==0 && automatic.mode(true)==Mode::idle);
    automatic.advance(1.2f,true);
    assert(automatic.mode(true)==Mode::parry);
    automatic.block(Mode::spentParry);
    assert(automatic.charge==26 && !automatic.ready());
    automatic.advance(.4f,false);
    automatic.advance(.01f,true);
    assert(automatic.mode(true)==Mode::guard);
    assert(automatic.discharge()==26 && automatic.discharge()==0);
    assert(automatic.charge==0 && automatic.membrane()>0 && !automatic.ready());
    assert(Field::pulseDamage(60,10,1)==30 && !Field::pulseDamage(60,10.01f,1));
    assert(!Field::pulseDamage(60,4,-1) && !Field::pulseDamage(12,6,1));
    Field timed;
    timed.advance(.1f,true);
    timed.advance(.181f,true);
    assert(timed.mode(true)==Mode::guard && !timed.discharge());
    CombatShields::Field f,guard;
    assert(!guard.ready());
    guard.advance(.01f,true);
    for(int i=0;i<5;++i) {
        assert(guard.ready());
        guard.block();
        assert(!guard.ready());
        guard.advance(.66f,true);
    }
    assert(guard.lockout>0 && guard.charge==60);
    guard.advance(3,false);
    assert(!guard.ready());
    assert(!f.impact(-1,40) && !f.impact(.5f,40) && !f.impact(1,0));
    f.advance(.1f,true);
    assert(f.impact(.5f,40) && f.scale(0)>0 && f.scale(1)==0);
    assert(!f.impact(1,40));
    f.advance(.1f,true);
    assert(f.scale(0)>f.scale(1) && f.scale(2)>0);
    for(int i=0;i<2;i++){assert(f.impact(1,110)); f.advance(.1f,true);}
    assert(f.lockout>0 && !f.impact(1,10));
    f.advance(3.1f,false);
    assert(f.scale(2)==0 && f.impact(1,20));
}
