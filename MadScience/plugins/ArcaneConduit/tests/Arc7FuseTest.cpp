#include "Arc7Fuse.h"
#include <cassert>
#include <string>
using namespace ARC::Arc7;
int main(){
    for(unsigned i=0;i<=5100;++i)
        assert(PartMs("mod_ARC7_Fuse_"+std::to_string(i))==(ValidFuse(i)?i:0));
    for(auto key:{"mod_ARC7_Fuse_0100","mod_ARC7_Fuse_100s","mod_ARC7_Fuse_","mod_Fuse_100"})
        assert(!PartMs(key));
    for(unsigned i=100;i<=5000;i+=100){
        Fuse a{Seconds(i)},b{Seconds(5100-i)};
        Pulse pulse;
        assert(!a.Release(false,a.delay-.001f));
        assert(b.Release(true,.005f) && !b.Release(false,6.f));
        assert(pulse.Trail(0,a.delay) && !pulse.Trail(.001f,a.delay));
        assert(!pulse.Trail(a.delay,a.delay));
        assert(a.Release(false,a.delay) && !a.Release(true,a.delay));
        assert(pulse.Flash() && !pulse.Flash() && !pulse.Trail(0,a.delay));
    }
}
