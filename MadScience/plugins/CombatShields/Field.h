#pragma once
#include <algorithm>
#include "Modules.h"
#include <cmath>
#include <optional>

namespace CombatShields {
enum class Mode { idle, passive, guard, parry, spentPassive, spentGuard, spentParry };
constexpr bool spent(Mode m) { return m>=Mode::spentPassive; }
constexpr bool covers(Mode m,float facing) {
    return (m==Mode::passive && facing>=.8660254f) ||
           ((m==Mode::guard || m==Mode::parry) && facing>=.5f);
}
struct Field {
    float heat{}, lockout{}, age{1.f}, cooldown{}, recharge{}, charge{};
    float parry{}, retry{}, burst{};
    bool braced{};
    Modules mods{};
    Mode mode(bool active) const {
        if (!active || recharge>0 || lockout>0) return Mode::idle;
        return braced ? (parry>0 ? Mode::parry : Mode::guard) : Mode::passive;
    }
    Mode defensiveMode(bool active) const {
        if (active && braced && lockout>0 && recharge<=0) return Mode::guard;
        return mode(active);
    }
    bool ready() const { return braced && mode(true)!=Mode::idle; }
    void addHeat(float value) {
        heat=(std::min)(100.f,heat+value*mods.heat);
        if (heat>=100) lockout=mods.shutdown;
    }
    static float charged(float current,Mode kind,std::optional<float> recovered) {
        const float gain=recovered.value_or(kind==Mode::spentParry ? 20.f : kind==Mode::spentPassive ? 6.f : 12.f);
        return std::isfinite(gain) && gain>0 ? (std::min)(60.f,current+gain) : current;
    }
    void block(Mode kind=Mode::spentGuard,std::optional<float> recovered=std::nullopt) {
        if (lockout<=0) charge=charged(charge,kind,recovered);
        blockEffects(kind);
    }
    void blockEffects(Mode kind,bool melee=false,float impactLoad=1.f) {
        if (lockout>0) {
            // Only the physical melee guard is available during a thermal shutdown.
            recharge=mods.meleeRecovery*mods.recovery;
            return;
        }
        const bool timed=kind==Mode::spentParry, automatic=kind==Mode::spentPassive;
        recharge=(automatic ? 1.6f : (timed ? .38f : .65f))*mods.recovery*(melee ? mods.meleeRecovery : mods.projectileRecovery)*impactLoad;
        age=0;
        cooldown=.065f;
        addHeat((automatic ? 38.f : timed ? 16.f : 28.8f)*impactLoad);
    }
    void advance(float dt, bool brace, bool testPerfectParry=false) {
        auto tick=[dt](float& t){t=(std::max)(0.f,t-dt);};
        tick(recharge); tick(cooldown); tick(lockout); tick(retry); tick(parry); tick(burst);
        if (brace && !braced && !retry && !recharge && !lockout) {
            parry=mods.parrySeconds;
            retry=.85f;
        }
        // Refresh the real, finite intercept window on each raised frame.
        // The normal recovery, heat and stale-pose gates still apply.
        if (brace && testPerfectParry) parry=mods.parrySeconds;
        if (!brace) parry=0;
        braced=brace;
        age+=dt;
        heat=(std::max)(0.f,heat-dt*(lockout>0 ? 35.f : 14.f*mods.cooling));
    }
    bool impact(float facing, float damage) {
        if (!(damage>0 && std::isfinite(damage) && facing >= (braced ? .342f : .707f)) ||
            lockout>0 || cooldown>0) return false;
        age=0;
        cooldown=.065f;
        addHeat(std::clamp(damage*.45f,5.f,45.f));
        return true;
    }
    float discharge() {
        if (!braced || charge<12 || lockout>0 || burst>0) return 0;
        const float power=charge;
        charge=0;
        recharge=(std::max)(.85f,recharge);
        age=0;
        burst=.48f;
        addHeat(12+power*.25f);
        return power;
    }
    static float pulseDamage(float power,float meters,float facing) {
        if (!(power>=12 && meters>.01f && meters<=4.f+power*.1f && facing>=.5f)) return 0;
        return power*(1.f-.5f*meters/(4.f+power*.1f));
    }
    float membrane() const {
        if (lockout>0 || age>=.52f) return 0;
        const float t=std::clamp(age/.055f,0.f,1.f);
        const float decay=std::clamp((.52f-age)/.16f,0.f,1.f);
        return (.26f+.74f*t*(2-t))*decay*decay*(3-2*decay);
    }
    float scale(int ring) const {
        float t=(age-.045f*ring)/.21f;
        return t>=0 && t<1 ? .22f+.85f*t*(2-t) : 0.f;
    }
};
}

