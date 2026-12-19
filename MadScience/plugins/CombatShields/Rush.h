#pragma once
#include "Bash.h"
#include <string>
namespace CombatShields {
struct Rush {
    Bash::V feet{};
    Bash::Pose plate{};
    std::string item;
    float elapsed{},run{},pushDelay{},intent{};
    bool down{},sampling{};
    struct Tick { Bash::Pose previous; float speed{},seconds{}; };
    Tick step(float dt,bool enabled,bool sprint,const std::string& key,Bash::V now,
              Bash::V forward,const Bash::Pose& current) {
        // A sprint tap works with toggled sprint. Holding sprint also works.
        const bool pressed=sprint && !down;
        down=sprint;
        if (!(dt>=0 && dt<=.14f)) { *this={}; return {}; }
        pushDelay=std::max(0.f,pushDelay-dt);
        intent=pressed ? 1.4f : std::max(0.f,intent-dt);
        if (!enabled || key.empty() || !current.valid() || (!sprint && !intent) ||
            !(current.front.dot(forward)>.65f)) {
            run=elapsed=0; sampling=false;
            if (!enabled && !pressed) intent=0;
            return {};
        }
        if (!sampling || key!=item) {
            run=elapsed=0; feet=now; plate=current; item=key; sampling=true; return {};
        }
        elapsed+=dt;
        if (elapsed+1e-6f<.10f) return {};
        const auto delta=now-feet;
        Tick tick{plate,delta.dot(forward)/elapsed,elapsed};
        plate=current; feet=now; elapsed=0;
        if (!(tick.speed>=3.2f && tick.speed<=11.f &&
            delta.norm2()<=1.6f*std::pow(delta.dot(forward),2.f) &&
            (tick.previous.origin-current.origin).norm2()<2.25f)) {
            run=0; return {};
        }
        run+=tick.seconds*tick.speed;
        return run>=.75f ? tick : Tick{};
    }
    static float damage(float base,Tick t) {
        return base*t.seconds*std::clamp(t.speed*.45f,1.4f,4.f);
    }
};
}
