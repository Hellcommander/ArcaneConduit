#include "../src/RecordMotion.h"
#include <cassert>
#include <iostream>
struct V { float x,y,z; };
int main()
{
    using namespace ARC::RecordMotion;
    assert(Fuel(0,1)==1 && std::abs(Fuel(1,1)-.367879f)<.00001f);
    const auto left=Fan(V{0,0,1},-.5f), right=Fan(V{0,0,1},.5f);
    assert(left.x<0 && left.x==-right.x && std::abs(std::hypot(left.x,left.z)-1)<.0001f);
    assert(Tether(V{},V{2,0,0},4,.1f,1).x==2);
    const auto taut=Tether(V{4,0,0},V{5,0,0},4,.1f,1);
    assert(taut.y>0 && std::abs(std::hypot(4+taut.x*.1f,taut.y*.1f)-4)<.0001f);
    Loft arc;
    arc.Begin(30,15,6,1);
    float z=0;
    for (int i=0;i<100;++i) z+=arc.Step(.01f)*.01f;
    assert(std::abs(z-6.f)<.001f);
    for (int i=0;i<17;++i) z+=arc.Step(.061f)*.061f;
    assert(std::abs(z)<.001f && arc.Step(.01f)==0.f);
    Loft shortShot;
    shortShot.Begin(5,25,10,1);
    assert(shortShot.apex<=1.25f && shortShot.Step(0)==0.f);
    for (const V axis : {V{0,0,1},V{0,0,-1},V{.6f,.8f,0}}) {
        V total{};
        for (int i=0;i<4;++i) {
            const V child=Cone(axis,.35f,i*1.57079633f);
            assert(std::abs(std::hypot(child.x,child.y,child.z)-1)<.0001f);
            total.x+=child.x; total.y+=child.y; total.z+=child.z;
        }
        const float forward=4*std::cos(.35f);
        assert(std::hypot(total.x-axis.x*forward,total.y-axis.y*forward,total.z-axis.z*forward)<.0001f);
    }
    for (int count=1;count<=16;++count) {
        assert(Share(count)*count<=1.0001f);
        assert(Share(count)>=.05f);
    }
    assert(Share(2)==.5f && Share(2,.25f)==.25f);
    assert(StrandPhase(43,1)!=StrandPhase(43,0));
    assert(StrandAngle(0,8,.4f)>0 && StrandAngle(7,8,.4f)<.4f);
    assert(StrandAngle(2,8,.4f)<StrandAngle(3,8,.4f));
    SplitTravel split;
    assert(!split.Advance(4,10) && !split.Advance(240,10));
    assert(!split.Advance(5.99f,10) && split.Advance(.02f,10));
    Helix<V> first{}, second{};
    first.radial={1,0,0};
    second.radial={-1,0,0};
    for(int i=0;i<120;++i) {
        const auto a=first.Step({0,1,0},25,.85f,1,.016f);
        const auto b=second.Step({0,1,0},25,.85f,1,.016f);
        assert(std::hypot(a.x+b.x,a.y+b.y,a.z+b.z)<.0001f);
    }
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
