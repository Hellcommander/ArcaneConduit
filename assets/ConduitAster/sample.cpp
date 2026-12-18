// Sample the same state machine used by the game for the editable mesh preview.
#include "../../../ArcaneConduit/MadScience/plugins/ArcaneConduit/src/AsterMotion.h"
#include <cstdio>
using namespace ARC::ConduitVisuals;
int main(int argc, char** argv)
{
    AsterMotion m;
    const bool summon=argc>1;
    const Pattern kind=!summon ? Pattern::Outward : argv[1][0]=='t' ? Pattern::Turret : Pattern::Creature;
    m.kind=kind;
    for (int frame=0; frame<(summon ? 31 : 54); ++frame) {
        if (frame==(summon ? 10 : 39)) m.Begin(kind,1,!summon);
        m.Tick(.05f,false,false,!summon && frame<39,std::min(1.f,frame/30.f),summon && frame<10,false,false,8,!summon);
        for (float x : {m.progress,m.spin,m.cage,m.DialAngle(),m.RingOffset(1),m.RingOffset(-1),
            m.RingAngle(1),m.RingAngle(-1),m.LensOffset(),m.drive,m.focus})
            std::printf("%.8g ",x);
        for (int i=0;i<8;++i) std::printf("%.8g ",m.Strand(i));
        for (int i=0;i<6;++i) {
            auto p=m.Particle(i);
            std::printf("%.8g %.8g %.8g %.8g ",p.x,p.y,p.z,p.scale);
        }
        for (int i=0;i<8;++i) std::printf("%.8g ",m.Hinge(i,false,false,1));
        std::puts("");
    }
}
