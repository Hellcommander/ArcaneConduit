#pragma once
#include "ChainDynamics.h"
#include <array>
namespace ARC::ChainDynamics {
template<class V> struct DriveSeat {
    unsigned id{0xffffffffu};
    V p{},velocity{};
    bool pinned{};
};
// Index zero is the first core body. Each new grip link is appended.
// Solve the axial relative velocity only. Never transfer a correction
// across a missing seat, or through a pinned wrap into the obstacle.
template<class V> void couple(std::array<DriveSeat<V>,7>& seats,unsigned count,
                              const std::vector<Link<V>>& js,float dt) {
    if(!count || count>6 || js.size()<count+2 || !(dt>0)) return;
    const float rate=std::min(26.f,.45f/dt);
    for(unsigned pass=0;pass<4;++pass) for(unsigned step=1;step<=count;++step) {
        unsigned k=pass%2?count+1-step:step;
        auto& a=seats[k-1];
        auto& b=seats[k];
        const auto i=count+1-k;
        if(a.id==0xffffffffu || b.id==0xffffffffu || a.id==b.id ||
           js[i].broken || js[i+1].broken || (a.pinned && b.pinned)) continue;
        V delta=b.p-a.p;
        float d=length(delta),rest=length(js[i].rest-js[i+1].rest);
        if(!(d>.001f && rest>.001f && d<rest+1.f)) continue;
        V axis=delta*(1.f/d);
        float speed=(b.velocity-a.velocity).Dot(axis);
        if(!std::isfinite(speed)) continue;
        float correction=std::clamp(speed+std::clamp((d-rest)*rate,-3.f,3.f),-4.f,4.f);
        V impulse=axis*(correction*(a.pinned || b.pinned?1.f:.5f));
        if(!a.pinned) a.velocity=a.velocity+impulse;
        if(!b.pinned) b.velocity=b.velocity-impulse;
    }
}
}
