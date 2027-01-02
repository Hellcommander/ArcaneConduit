#pragma once
#include "Motion.h"

namespace CombatShields {
// Animation only. GuardFrame and the physical pose still decide contact.
struct ShieldStates {
    enum class State { Off, Carry, Ready, Raise, Guard, GuardWalk, GuardCrouch,
        GuardProne, ImpactLight, ImpactHeavy, Parry, Bash, Sweep, RisingStrike,
        Charge, Overheat, Recovery, Firearm };
    static constexpr const char* events[]{
        "CS770A_GuardOff", "CS770A_Carry", "CS770A_Ready", "CS770A_Raise",
        "CS770A_Guard", "CS770A_GuardWalk", "CS770A_GuardCrouch",
        "CS770A_GuardProne", "CS770A_ImpactLight", "CS770A_ImpactHeavy",
        "CS770A_Parry", "CS770A_Bash", "CS770A_Sweep", "CS770A_RisingStrike",
        "CS770A_Charge", "CS770A_Overheat", "CS770A_Recovery", "CS770A_Firearm"
    };
    struct Frame {
        bool enabled{}, combat{}, held{}, raised{}, charging{}, parry{}, hot{}, recovering{};
        Motion::Strike strike{Motion::Strike::none};
        float height{1.24f}, hitLoad{};
        Bash::V feet{};
    };
    State current{State::Off}, impact{};
    State requested{State::Off};
    float retryAfter{};
    Bash::V previous{};
    float recoil{}, walk{};
    State choose(const Frame& f,float dt) {
        if (!f.enabled) {
            recoil=walk=0;
            return State::Off;
        }
        auto delta=f.feet-previous;
        previous=f.feet;
        dt=(std::max)(0.f,dt);
        walk=(std::max)(0.f,walk-dt);
        const float d2=delta.x*delta.x+delta.y*delta.y;
        if(current!=State::Off && dt>0 && dt<.2f && d2>.04f*dt*dt && d2<1.f)
            walk=.12f;
        recoil=(std::max)(0.f,recoil-dt);
        if(f.hitLoad>0) {
            const bool heavy=f.hitLoad>=1.25f;
            impact=heavy ? State::ImpactHeavy : State::ImpactLight;
            recoil=heavy ? .18f : .09f;
        }
        if(f.hot) return State::Overheat;
        if(f.strike==Motion::Strike::bash) return State::Bash;
        if(f.strike==Motion::Strike::sweep) return State::Sweep;
        if(f.strike==Motion::Strike::rise) return State::RisingStrike;
        if(recoil>0) return impact;
        if(f.charging) return State::Charge;
        if(f.recovering) return State::Recovery;
        if(!f.held) return f.combat ? State::Ready : State::Carry;
        if(!f.raised) return State::Raise;
        if(f.parry) return State::Parry;
        if(f.height<.65f) return State::GuardProne;
        if(f.height<1.05f) return State::GuardCrouch;
        return walk>0 ? State::GuardWalk : State::Guard;
    }
    template<class Send>
    void update(const Frame& f,float dt,Send send) {
        const auto next=choose(f,dt);
        const bool retry=requested==next;
        if(retry) {
            if(retryAfter<=0 || !(dt>0)) return;
            retryAfter-=dt;
            if(retryAfter>0) return;
        }
        requested=next;
        retryAfter=0;
        if(current==next) return;
        if(send(events[static_cast<unsigned>(next)])) {
            current=next;
            return;
        }
        if(!retry) retryAfter=.05f;
        if(current!=State::Off && next!=State::Off && send(events[0]))
            current=State::Off;
    }
};
}
