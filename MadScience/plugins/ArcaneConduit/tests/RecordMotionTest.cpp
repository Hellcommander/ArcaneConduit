#include "../src/RecordMotion.h"
#include <cassert>
#include <iostream>
struct V { float x,y,z; };
int main()
{
    using namespace ARC::RecordMotion;
    Contacts hits;
    assert(!hits.Pierce(0,3) && !hits.Pierce(1,0));
    assert(hits.Pierce(1,3) && !hits.Pierce(1,3));
    assert(hits.Pierce(2,3) && hits.Pierce(3,3) && !hits.Pierce(4,3));
    V v{3,-4,0};
    assert(!Reflect(v,V{}) && Reflect(v,V{0,2,0}));
    assert(std::abs(v.y-3.4f)<.001f && std::abs(v.x-2.55f)<.001f);
    V p{.5f,0,1};
    float angle=0;
    for(int i=0;i<120;++i) {
        const auto step=OrbitVelocity(p,40);
        const auto old=p;
        p.x+=step.x/60; p.y+=step.y/60; p.z+=step.z/60;
        angle+=std::atan2(old.x*p.y-old.y*p.x,old.x*p.x+old.y*p.y);
    }
    assert(angle>6.28f && std::abs(std::hypot(p.x,p.y)-2)<.1f && std::abs(p.z)<.01f);
    std::cout<<"Orbit convergence, wall reflection and distinct piercing budgets passed\n";
}
