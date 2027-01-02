#include "MovingCover.h"
#include <cassert>
#include <cstdio>
#include <chrono>
#include <memory>
using namespace CombatShields;
using namespace std::chrono;
int main(){
    using V=Bash::V;
    auto storage=std::make_unique<MovingCover>();
    auto& cover=*storage;
    auto t=steady_clock::time_point{}+seconds(3);
    int tests=0,misses=0,extra=0,blocked=0,exactErrors=0;
    // At z=0 the torso capsule has a circular section. Solve minimum
    // separation in XY independently using double precision.
    for(bool actor:{false,true}) for(int fps:{30,60,120,240})
    for(int speed:{-20,-10,-3,3,10,20}) for(int mm=-800;mm<=800;mm+=20){
        const float x=mm*.001f;
        const int ms=1000/fps;
        for(int i=-1;i<=0;++i){
            cover.begin(i+2,8,t+milliseconds(i*ms));
            const float cx=x+i*speed*ms*.001f;
            if(actor) cover.actor(17,{cx,2,-1.25f},{cx,2,0});
            else cover.prop(17,{cx,2,0},.20f);
            cover.finish();
        }
        for(double age:{0.,.003,.006,.009,.0119}){
            const double start=x+age*speed;
            const double tc=std::clamp((2.*200-start*speed)/(200.*200+speed*speed),0.,.02);
            const double dist=std::hypot(start+speed*tc,2.-200*tc);
            const bool expected=dist<=(actor?.235:.20);
            auto exact=Clearance::world({0,4,0},{0,0,0},true,false,0);
            auto cached=exact;
            cover.clip(exact,0,2,8,t+microseconds(int(age*1000000+.5)),.02f,0);
            cover.cached(cached,0,2,8,t,.02f);
            cached.fraction=cached.at(t+microseconds(int(age*1000000+.5)));
            if((exact.fraction<1)!=expected) ++exactErrors;
            if(expected) ++blocked;
            if(expected && cached.fraction==1) ++misses;
            if(!expected && cached.fraction<1) ++extra;
            ++tests;
        }
    }
    printf("cases=%d actual contacts=%d exact-time mismatches=%d missed obstructions=%d conservative refusals=%d\n",tests,blocked,exactErrors,misses,extra);
    assert(!misses && !exactErrors);
    auto observe=[&](int ticket,int era,int age){
        auto c=Clearance::world({0,4,0},{0,0,0},true,false,0);
        cover.clip(c,0,ticket,era,t+milliseconds(age),.02f,.012f);return c.fraction;
    };
    assert(observe(3,8,0)==0 && observe(2,9,0)==0 && observe(2,8,51)==0);
    cover.begin(3,9,t);cover.prop(17,{.30f,2,0},.15f);cover.finish();
    assert(observe(3,9,0)<1); // Cold history leaves room for unmeasured motion.
    cover.begin(4,9,t+milliseconds(10));
    for(unsigned id=1;id<=513;id++) cover.prop(id,{5,5,5},.1f);
    cover.finish();assert(observe(4,9,10)==0);
    puts("PASS cold history, wrong ticket, world reset, stale and over-capacity samples");
}
