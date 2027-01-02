#pragma once
#include <algorithm>
#include <array>
#include <string_view>
#include <cmath>

namespace ARC::GravityPoleaxe {
struct Momentum {
    float speed{}, remaining{}, retract{};
    void release(float velocity,float room) {
        speed=std::min(velocity,24.f);
        remaining=std::clamp(room,0.f,4.8f);
        retract=.07f;
    }
    // Turn the residual velocity toward native movement, including reverse.
    static float steer(float heading,float desired,float dt) {
        const float delta=std::remainder(desired-heading,6.2831853f);
        return heading+std::clamp(delta,-14.f*dt,14.f*dt);
    }
    static float resistance(bool grounded,float density) {
        if (grounded || !std::isfinite(density)) return 4.8f;
        return 4.8f*std::clamp(density/1.225f,0.f,3.f);
    }
    float advance(float dt,float drag=4.8f,bool grounded=true) {
        retract=std::max(0.f,retract-dt);
        // Free flight has no target-based stopping distance. Integrate
        // velocity exactly, including the zero-density limit.
        if (drag<=0.f) return speed*dt;
        const float travelFree=speed*(-std::expm1(-drag*dt))/drag;
        const float travel=grounded?std::min(remaining,travelFree):travelFree;
        if (grounded) remaining-=travel;
        speed*=std::exp(-drag*dt);
        if ((grounded && remaining<=.001f) || speed<.08f) speed=0;
        return travel;
    }
};
// +Y runs down each blade from hub to tip. Positive X rotation raises
// the tip. Coning and local airfoil twist are independent.
struct Rotor {
    static constexpr float quarter=1.570796327f;
    static constexpr float span=1.70f;
    static float deployment(float spool) {
        // Keep the projected blades stowed until the weapon clears the hand.
        const float t=std::clamp((spool-.60f)/.40f,0.f,1.f);
        return t*t*(3.f-2.f*t);
    }
    static float cone(float spool,float flare) {
        return deployment(spool)*(.2268928f+.13962634f*std::clamp(flare,0.f,1.f));
    }
    static float thrust(float spool) {
        // Swept area and angular speed squared, normalised at full lift.
        const float speed=deployment(spool)*spool;
        return speed*speed;
    }
    static float braking(float spool,float flare) {
        // Unpowered autorotation trades descent speed for flare. Keep a
        // positive sink rate even at maximum pitch so the feet can settle.
        return 1.f-.22f*deployment(spool)*std::clamp(flare,0.f,1.f);
    }
    static float ceiling() { return 2.33f+span*std::sin(cone(1,1))+.10f; }
};
struct Spin {
    float age{}, phase{}, bladePhase{}, pulse{}, lift{}, rotor{};
    bool active{}, queued{};
    float launch{};
    // The chain owns vertical movement until the tether retracts.
    bool liftInput(float dt,bool chain,bool kick,bool tap) {
        if (chain) {
            queued |= kick || tap;
            launch=0;
            return false;
        }
        const bool requested=kick || launch>0;
        launch=std::max(0.f,launch-dt);
        return requested;
    }
    void finishPull(bool released) {
        if (queued && released) launch=.55f+std::max(0.f,.58f-age);
        queued=false;
    }
    float cost(float seconds) const { return seconds*(10.f+9.f*rotor); }
    enum Action { idle, winding, cast, turn, strike, stop };
    Action step(float dt,bool start,bool held,bool up,bool interrupted) {
        if (interrupted || !(dt>0 && dt<=.18f)) return active ? stop : idle;
        if (!active && !start) return idle;
        active=true;
        if (!held) return age<.24f ? cast : stop;
        const float before=age;
        age+=dt;
        if (age<.24f) return winding;
        dt=age-std::max(before,.24f);
        const bool airborne=up && age>=.58f;
        const float blendTime=airborne?std::min(dt,age-.58f):dt;
        rotor=std::clamp(rotor+(airborne?6.f:-6.f)*blendTime,0.f,1.f);
        // Start with a fast pirouette then settle into a travelling sweep.
        const float opening=std::min(dt,std::max(0.f,.85f-before));
        phase=std::fmod(phase+dt*10.f+opening*6.f,6.2831853f);
        bladePhase=std::fmod(bladePhase+dt*rotor*12.f,6.2831853f);
        pulse-=dt;
        if (pulse>0) return turn;
        pulse+=.32f;
        return strike;
    }
};
template<class Items>
bool paired(const Items& worn,const Items& required) {
    for (int i : {0,2,3,4}) if (!required[i] || worn[i]!=required[i]) return false;
    return !worn[1];
}

struct Heat {
    // Percent of the safe pool. The second half of the rail is the overload reserve.
    static float advance(float heat,float seconds,float metres,float radians) {
        if (!(seconds>0 && seconds<=.18f)) return heat;
        if (radians<=0) return std::max(0.f,heat-18.f*seconds);
        const float travel=metres<=seconds*27.f ? std::max(0.f,metres) : 0.f;
        return std::min(200.f,heat+1.1f*radians+4.f*travel);
    }
    static float excess(float heat) { return std::clamp((heat-100.f)*.01f,0.f,1.f); }
    static float exposure(float thermal,float ward) {
        return 1.f-std::clamp((thermal+ward)*.01f,0.f,1.f);
    }
    static float windCost(bool rotor) { return rotor?65.f:40.f; }
};

struct Descent {
    bool active{}, lockLift{};
    float altitude{},age{},flareAngle{};
    void begin(float height) {
        active=lockLift=true;
        age=flareAngle=0;
        altitude=height;
    }
    // Follow the terrain under the current horizontal position, never the
    // takeoff elevation. A ledge can extend the landing indefinitely.
    float step(float dt,float clearance,Spin& spin) {
        age+=dt;
        const float blend=std::clamp(age/.52f,0.f,1.f);
        const float flare=std::clamp(clearance/.85f,0.f,1.f);
        flareAngle=std::max(flareAngle,.5f*blend+.5f*(1.f-flare));
        spin.rotor=std::min(1.f,spin.rotor+dt*5.f);
        const float fall=(.65f+.85f*flare)*std::min(1.f,.32f+age*3.f)*Rotor::braking(spin.rotor,flareAngle);
        altitude-=dt*fall;
        spin.phase=std::fmod(spin.phase+dt*(10.f-6.8f*blend)*(.55f+.45f*flare),6.2831853f);
        spin.bladePhase=std::fmod(spin.bladePhase+dt*(12.f-7.f*blend)*flare,6.2831853f);
        return altitude;
    }
};

struct Orbit {
    float blend{},rotor{},radius{};
    void update(float dt,float lift) {
        blend=std::min(1.f,blend+dt/.27f);
        rotor+=(lift-rotor)*(1.f-std::exp(-7.f*dt));
    }
    float ease() const {return blend*blend*(3.f-2.f*blend);}
    float distance() const {return 4.65f+1.15f*rotor;}
    float pitch(float look) const {
        const float desired=std::clamp(.40f+.12f*rotor+.65f*look,-.4f,1.18f);
        return look+(desired-look)*ease();
    }
    float clip(float dt,float room) {
        const float limit=std::min(room,distance());
        if (radius<=0 || limit<radius) radius=limit;
        else radius+=(limit-radius)*(1.f-std::exp(-5.f*dt));
        return radius;
    }
};

struct GuardBreak {
    float age{};
    static constexpr float turn=.46f, open=.85f, immune=2.f;
    bool exposed() const {return age<open;}
    bool ready() const {return age>=immune;}
    float yaw() const {
        const float t=std::clamp(age/turn,0.f,1.f);
        return 6.2831853f*t*t*(3.f-2.f*t);
    }
};
struct Moves {
    static constexpr std::string_view defaults="074500";
    static constexpr std::array<std::string_view,6> allowed{"0123678","0123678","01234","01235","012","012"};
    static bool valid(std::string_view code) {
        if (code.size()!=allowed.size()) return false;
        for (size_t i=0;i<code.size();++i)
            if (allowed[i].find(code[i])==std::string_view::npos) return false;
        return true;
    }
    // The thrust sweeps only the point, with a separate recovery stroke.
    static constexpr float extension=.20f, recovery=.43f;
    static float tipReach(float age) {
        const float t=std::clamp(age<=extension?age/extension:(recovery-age)/(recovery-extension),0.f,1.f);
        return 1.04f+1.14f*t*t*(3.f-2.f*t);
    }
    struct Shot { float cost,range,damage,force; };
    static constexpr std::array<Shot,4> shots{{
        {15,22,20,-7}, {13,18,24,9}, {18,16,14,6}, {22,20,42,-8}
    }};
    static float rate(char mode) { return mode=='1'?1.35f:mode=='2'?.75f:1.f; }
    static float sustain(float dt,float rotor,char spin,char lift) {
        return dt*(10.f*rate(spin)+9.f*rotor*rate(lift));
    }
    template<class Point>
    static Point impulse(unsigned mode,Point direction) {
        return (mode<2?direction:Point{0,0,1})*shots[mode].force;
    }
};
}
