#include "ShieldStates.h"
#include <cassert>
#include <string>
using namespace CombatShields;
int main() {
    using State=ShieldStates::State;
    ShieldStates graph;
    ShieldStates::Frame f;
    std::string event;
    bool reject=false;
    auto step=[&](State expected,float dt=.016f) {
        event.clear();
        const auto previous=graph.current;
        auto same=previous==expected;
        graph.update(f,dt,[&](const char* e){event+=e;return !reject;});
        assert(graph.requested==expected);
        assert(graph.current==(reject ? previous : expected));
        std::string want=same ? "" : ShieldStates::events[static_cast<unsigned>(expected)];
        if(reject) want+="CS770A_GuardOff";
        assert(event==want);
    };
    step(State::Off);
    f.enabled=true;
    step(State::Carry);
    f.combat=true;
    step(State::Ready);
    f.held=true;
    step(State::Raise);
    f.parry=f.raised=true;
    step(State::Parry);
    f.parry=false;
    step(State::Guard);
    step(State::Guard);
    f.feet.x+=.02f;
    step(State::GuardWalk);
    step(State::GuardWalk);
    step(State::Guard,.14f);
    f.height=.9f;
    step(State::GuardCrouch);
    f.height=.32f;
    step(State::GuardProne);
    f.hitLoad=1;
    f.recovering=true;
    step(State::ImpactLight);
    f.hitLoad=0;
    step(State::Recovery,.1f);
    f.hitLoad=1.25f;
    step(State::ImpactHeavy);
    f.hitLoad=0;
    step(State::ImpactHeavy,.1f);
    f.hot=true;
    step(State::Overheat);
    f.hot=f.recovering=false;
    step(State::GuardProne,.2f);
    f.charging=true;
    step(State::Charge);
    f.charging=f.held=false;
    f.strike=Motion::Strike::bash;
    step(State::Bash);
    f.strike=Motion::Strike::sweep;
    step(State::Sweep);
    f.strike=Motion::Strike::rise;
    reject=true;
    step(State::RisingStrike);
    reject=false;
    f.enabled=false;
    step(State::Off);
    step(State::Off);
    // A rejected action must not replay after release or a stance change.
    f={}; f.enabled=f.held=f.raised=true;
    int calls=0;
    auto late=[&](const char*) {return ++calls==2;};
    graph.update(f,.016f,late);
    graph.update(f,.025f,late);
    assert(calls==1 && graph.current==State::Off);
    graph.update(f,.026f,late);
    assert(calls==2 && graph.current==State::Guard);
    f.height=.32f;
    for(int i=0;i<120;++i) graph.update(f,.016f,late);
    assert(calls==6 && graph.current==State::Guard); // two rejected transitions and both resets rejected
    f.enabled=false;
    graph.update(f,.016f,[](const char*){return true;});
    assert(graph.current==State::Off);
}
