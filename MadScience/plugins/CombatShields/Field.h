#pragma once
#include <algorithm>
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
        heat=(std::min)(100.f,heat+value);
        if (heat>=100) lockout=3.f;
    }
    void block(Mode kind=Mode::spentGuard,std::optional<float> recovered=std::nullopt) {
        if (lockout>0) {
            // Only the physical melee guard is available during a thermal shutdown.
            recharge=1.f;
            return;
        }
        const bool timed=kind==Mode::spentParry, automatic=kind==Mode::spentPassive;
        recharge=automatic ? 1.6f : (timed ? .38f : .65f);
        // A matched missile has a measured yield, including zero for a harmless round.
        const float gain=recovered.value_or(timed ? 20.f : automatic ? 6.f : 12.f);
        charge=(std::min)(60.f,charge+gain);
        age=0;
        cooldown=.065f;
        addHeat(automatic ? 38.f : timed ? 16.f : 28.8f);
    }
    void advance(float dt, bool brace) {
        auto tick=[dt](float& t){t=(std::max)(0.f,t-dt);};
        tick(recharge); tick(cooldown); tick(lockout); tick(retry); tick(parry); tick(burst);
        if (brace && !braced && !retry && !recharge && !lockout) {
            parry=.18f;
            retry=.85f;
        }
        if (!brace) parry=0;
        braced=brace;
        age+=dt;
        heat=(std::max)(0.f,heat-dt*(lockout>0 ? 35.f : 14.f));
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

