#include <cassert>
#include "../../../ArcaneConduit/MadScience/plugins/ArcaneConduit/src/SummonSeal.h"
#include <iostream>
#include <string>
#include "FluidTags.h"
#include "MaterialCatalog.h"
// Offline test fixture for the three built-in names used by the seals.
namespace FLP::Catalog {
std::optional<std::uint32_t> Lookup(std::string_view name) {
    if(name=="water")return 0;
    if(name=="plasma")return 20;
    if(name=="ember")return 21;
    return std::nullopt;
}
const Def& Get(std::uint32_t) noexcept {static Def def{};return def;}
}
int main(){
    std::string line;
    using namespace ARC::SummonSeal;
    State fallback;
    assert(!fallback.NeedsProbe(1) && fallback.Advance(5,7)==Action::None);
    State missing{true};
    for(int k=1;k<=8;++k) {
        assert(missing.NeedsProbe(.25f));
        assert(missing.Advance(5,Part("seed")|Part("band")|Part("band"))==
               (k==8 ? Action::Missing : Action::None));
    }
    assert(!missing.NeedsProbe(1) && !missing.bound && !Part("crownExtra"));
    State late{true};
    assert(late.NeedsProbe(.01f) && late.Advance(4,0)==Action::None);
    assert(!late.NeedsProbe(.1f) && late.NeedsProbe(.2f));
    assert(late.Advance(.9f,7)==Action::Fade && late.Advance(.4f,7)==Action::None);
    State dead{true};
    assert(dead.Advance(0,7)==Action::None);
    unsigned mask=0;
    int count=0;
    while(std::getline(std::cin,line)){
        auto t=FLP::ParseTags(line);
        assert(FLP::LooksLikeMorph(line)&&FLP::LooksLikeSegment(line));
        assert(t.group=="elinseal");
        assert(t.valid && t.hasHp && t.hp>0 && t.hasBreak && t.breakMode==FLP::BreakMode::Hide);
        assert(t.hasCollide && !t.collide && !t.hasMat);
        assert(t.absorb.size()==3 && t.absorb[0]==0 && t.absorb[1]==20 && t.absorb[2]==21);
        assert((t.id=="seed" && t.hasSwell && t.hasShrink) ||
               (t.id=="band" && t.hasExpand) || (t.id=="crown" && t.hasCompress));
        mask|=Part(t.id);
        if (++count%3==0) {
            State live{true};
            assert(live.Observe(42) && !live.Observe(42));
            assert(live.NeedsProbe(.1f));
            assert(live.Advance(6,mask)==Action::Open);
            assert(!live.NeedsProbe(.5f));
            assert(live.Advance(3,0)==Action::None);
            assert(live.Observe(0) && !live.bound && live.touched);
            assert(live.Observe(77) && live.NeedsProbe(.01f));
            assert(live.Advance(2.8f,3)==Action::None);
            assert(live.NeedsProbe(.3f) && live.Advance(2.5f,7)==Action::Restore);
            assert(!live.Observe(77) && live.Advance(2.f,7)==Action::None);
            assert(live.Advance(1.25f,0)==Action::Fade);
            assert(live.Advance(.5f,0)==Action::None);
            mask=0;
        }
    }
    assert(count==9);
    std::cout << count << " packed geometry names accepted by FluidTags.cpp\n";
}
