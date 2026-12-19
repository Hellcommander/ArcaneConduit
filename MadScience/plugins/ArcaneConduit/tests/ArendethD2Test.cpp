#include "../src/RiftAccretion.h"
#include "../src/RiftCompression.h"
#include "../src/RiftDetonation.h"
#include "../src/ArendethImpact.h"
#include <cassert>
#include <cmath>
int main()
{
    using ARC::Arendeth::Sound;
    namespace Det = ARC::RiftDetonation;
    static_assert(Det::Recipe("Micro-Singularity Pellet","OnImpact","Vacuum Collapse"));
    static_assert(!Det::Recipe("Micro-Singularity Pellet","OnImpact","Singularity"));
    static_assert(!Det::Recipe("Micro-Singularity Pellet","OnKill","Vacuum Collapse"));
    static_assert(Det::Power(0,6)==0.5f && Det::Power(3,6)==0.75f);
    static_assert(Det::Power(6,6)==1 && Det::Power(8,6)==1 && Det::Power(1,0)==1);
    static_assert(Det::Owned(7,7,true,1) && !Det::Owned(7,8,true,1));
    static_assert(!Det::Owned(7,7,false,1) && !Det::Owned(7,7,true,0));
    static_assert(Det::PlaneFraction(-100,100)==0.5f && Det::PlaneFraction(300,-100)==0.75f);
    static_assert(Det::PlaneFraction(1,2)<0 && Det::PlaneFraction(0,0)<0);
    namespace Press = ARC::RiftCompression;
    static_assert(Press::Radius(320, 4) == 320);
    static_assert(Press::Radius(320, 2) == 240);
    static_assert(Press::Radius(320, -1) == 160);
    static_assert(Press::Pull(190,320) == 0 && Press::Pull(321,320) == 0);
    static_assert(Press::Pull(240,320) == 200);
    static_assert(Press::Pressure(0,320,320) == 0);
    static_assert(Press::Pressure(10,320,160) == 4);
    static_assert(Press::Pressure(100,320,160) == 6);
    static_assert(std::string_view(Sound("Shearwind","OnImpact","Gustbloom")) == "d2_swa_gale_burst");
    static_assert(!Sound("Shearwind","OnKill","Gustbloom"));
    static_assert(!Sound("Shearwind","OnImpact","Cryobloom"));
    static_assert(Sound("Rimeshard","Shard Burst","Rimeshard (echo)") != nullptr);
    ARC::DimRift::RiftAccretion a;
    assert(a.Reach(300) == 300);
    for (int n=0;n<3;++n) a.Cross(false);
    assert(a.mass==9 && a.Reach(300)==300);
    a.Cross(false);
    assert(std::abs(a.Reach(300)-350)<0.001f);
    a.Cross(true);
    assert(a.mass==22);
    a.Tick(0.1f);
    assert(a.mass==22);
    a.Tick(0.1f);
    assert(a.mass==21);
    for(int n=0;n<100;++n) a.Cross(true);
    assert(a.mass==100 && std::abs(a.Reach(300)-500)<0.001f);
    assert(a.Extend()==2 && a.Extend()==0);
    a.Tick(0.2f);
    assert(a.mass==92);
}
