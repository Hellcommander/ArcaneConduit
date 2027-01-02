#include "ShieldGraph.h"
#include "Motion.h"
#include "Guard.h"
#include <cassert>
#include <cstdio>
#include <string>
using namespace CombatShields;

int main(){
    ShieldGraph graph;
    std::string events;
    auto send=[&](const char* name){events+=name;return true;};
    graph.update(false,true,send);
    graph.update(true,false,send);
    graph.update(true,false,send);
    graph.update(true,true,send);
    graph.update(false,true,send);
    graph.update(false,false,send);
    assert(events=="BlockStartBlockHitStartBlockStop");
    graph.update(true,false,[](const char*){return false;});
    graph.update(true,true,send);
    graph.update(false,false,send);
    assert(events=="BlockStartBlockHitStartBlockStop");
    events.clear();
    graph.update(true,false,send,true);
    graph.update(true,true,send,true);
    graph.update(false,false,send);
    assert(events=="CS770A_GuardOnBlockStartBlockHitStartBlockStopCS770A_GuardOff");
    events.clear();
    graph.update(true,false,[&](const char* event){
        events+=event;
        return std::string(event)!="BlockStart";
    },true);
    graph.update(false,false,send,true);
    assert(events=="CS770A_GuardOnBlockStartCS770A_GuardOff");
    events.clear();
    graph.update(true,false,[&](const char* event){
        events+=event;
        return std::string(event)!="CS770A_GuardOn";
    },true);
    graph.update(false,false,send,true);
    assert(events=="CS770A_GuardOnBlockStartBlockStop");
    for(bool succeeds:{false,true}) {
        int starts=0;
        events.clear();
        auto delayed=[&](const char* name) {
            events+=name;
            return std::string(name)!="BlockStart" || (++starts==2 && succeeds);
        };
        graph.update(true,false,delayed,true);
        graph.update(true,false,delayed,true);
        assert(starts==1);
        graph.update(true,false,delayed,true,true);
        graph.update(true,false,delayed,true,true);
        graph.update(false,false,delayed,true,true);
        assert(starts==2);
        assert(events==std::string("CS770A_GuardOnBlockStartCS770A_GuardOffCS770A_GuardOnBlockStart")+
            (succeeds ? "BlockStopCS770A_GuardOff" : "CS770A_GuardOff"));
        assert(!graph.requested && !graph.accepted && !graph.retried);
    }
    for(int fps:{30,60,90,120,144}) for(float h:{1.25f,.78f,.41f,.30f,.18f}){
        Motion::Track t;
        RaiseMotion gate;
        int raised=0,complete=0;
        for(int i=0;i<=fps/2;++i){
            auto k=t.step(1.f/fps,i>0,false,false);
            const auto a=Motion::solve(Motion::Sight{}.place(k),{-.2f,0,.025f},.271f,.24f,h);
            const Pose p{a.grip,a.right,a.front,{0,0,1}};
            if(gate.update("A",i>0,p,{}) && !raised)raised=i;
            if(t.lift>=16.f/60 && !complete)complete=i;
            if(!i && gate.raised)return 2;
        }
        printf("%d Hz chest %.2f m guard %.1f ms full %.1f ms\n",fps,h,1000.f*raised/fps,1000.f*complete/fps);
        if(!raised || raised>complete || complete>fps*.178f+1)return 1;
    }
}
