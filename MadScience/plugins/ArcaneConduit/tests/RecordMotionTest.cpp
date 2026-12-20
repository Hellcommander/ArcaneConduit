#include "../src/RecordMotion.h"
#include <cassert>
#include <iostream>
struct V { float x,y,z; };
int main()
{
    using namespace ARC::RecordMotion;
    Helix<V> spiral;
    V sum{};
    for (int i=0; i<80; ++i) {
        const float dt = i%2 ? .015f : .01f;
        const V step = spiral.Step({0,0,1},20,1,1,dt);
        assert(step.z==0 && std::hypot(step.x,step.y)>6.f);
        sum.x+=step.x*dt;
        sum.y+=step.y*dt;
        if (i==39) assert(std::abs(sum.x+2.f)<.001f);
    }
    assert(std::hypot(sum.x,sum.y)<.001f);
    const auto turn = spiral.Step({1,0,0},10,100,3,.01f);
    assert(std::abs(turn.x)<.001f && std::hypot(turn.y,turn.z)<=7.001f);
    assert(spiral.Step({1,0,0},10,1,1,0).z==0);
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
