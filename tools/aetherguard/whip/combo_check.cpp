#include "../../../MadScience/plugins/ArcaneConduit/src/AdaptiveWhip.h"
#include <cassert>
#include <iostream>
using namespace ARC::AdaptiveWhip;
int main() {
    for(int fps:{15,30,60,120,144,240}) {
        Look look{0,0,1.f/fps,3.5f,0,0,true};
        for(auto move:{cut,slash,crack,wave,hook,reap}) {
            WhipCombo combo{};
            State w{};
            w.begin(reap,.41f,1.12f);
            combo.previous=w.move;
            look.modified=true;
            assert(!combo.update(look,true));
            look.modified=false;
            assert(!combo.update(look,false,move));
            for(int i=0;i<2*fps;++i) {
                assert(!combo.update(look,false));
                assert(combo.active && combo.previous==reap && combo.selected==move);
            }
            assert(combo.update(look,true)==move && !combo.active);
            assert(w.move==reap && w.sequence==1 && w.blades);
            assert(!combo.update(look,false));
        }
        WhipCombo combo{};
        look.modified=true;
        assert(!combo.update(look,true));
        look.modified=false;
        look.yaw=.2f;
        ++look.motion;
        assert(!combo.update(look,false) && combo.selected==slash);
        assert(combo.update(look,true)==slash);
        combo.previous=crack;
        look.modified=true;
        assert(!combo.update(look,true));
        assert(combo.update(look,true)==slash);
    }
    std::cout<<"Whip selection, delayed commit, mouse, hotkeys and prior stroke passed at 15-240 FPS.\n";
}
