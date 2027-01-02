#pragma once
#include "Bash.h"
#include <optional>

namespace CombatShields::WallPounce {
using Bash::V;
using Bash::Pose;
enum class Phase { none, approach, rebound, missed };
enum class Clearance { unknown, blocked, clear };
// A lower kick keeps the same takeoff and landing. Never treat query
// failure as a reason to bypass the obstacle check.
template<class Check>
inline std::optional<float> kickArc(float apex,Check check) {
    if(!(apex>0 && std::isfinite(apex))) return {};
    const auto first=check(apex);
    if(first==Clearance::clear) return apex;
    if(first!=Clearance::blocked) return {};
    const float low=(std::max)(.24f,apex*.55f);
    if(low<apex && check(low)==Clearance::clear) return low;
    return {};
}
// Both clips use six frames at 30 Hz. The switch is sampled once per tick.
constexpr float plantTime=.20f, kickTime=.20f;
inline float turn(float initial,float away,float remaining) {
    const float t=std::clamp(1.f-remaining/plantTime,0.f,1.f);
    return initial+std::remainder(away-initial,6.283185307f)*t*t*(3.f-2.f*t);
}
inline int clip(Phase phase,float elapsed,float duration) {
    if(phase==Phase::approach && duration-elapsed<=plantTime) return 15;
    if(phase==Phase::rebound && elapsed<kickTime) return 16;
    return 0;
}
// Find solid backing below the viewing window, never the projected field.
inline std::optional<V> pad(const Pose& plate) {
    if(!plate.valid() || plate.up.z<.9f) return {};
    constexpr V from{0,.45f,-.08f}, step{0,-.45f,0};
    const float t=Bash::Plate::contactTime(from,step,.045f);
    if(!(t>=0 && t<=1)) return {};
    return plate.origin+(plate.front*(from.y+step.y*t)+plate.up*from.z)*plate.scale;
}
inline bool forward(const Pose& plate,V contact,V foe) {
    const auto delta=foe-contact;
    const float d2=delta.norm2();
    return d2>=2.25f && d2<=49 && delta.dot(plate.front)>.5f*std::sqrt(d2)
        && std::abs(delta.z)<2.5f;
}
inline std::optional<V> approach(const Pose& plate,V cat,V foe) {
    const auto contact=pad(plate);
    if(!contact || !forward(plate,*contact,foe)) return {};
    const auto inward=cat-*contact;
    if(!(inward.dot(plate.front)>.3f && inward.norm2()<=9 && std::abs(inward.z)<1.9f &&
        (foe-cat).norm2()>2.56f)) return {};
    return contact;
}
// NPC shields have no player guard frame. Require the mounted face to be
// upright and in front of the carrier, and lock the same hand until contact.
struct Choice {
    unsigned owner{};
    bool right{};
    float best=10.f;
    std::optional<V> point;
    void consider(unsigned id,bool hand,const Pose& plate,V cat,V foe) {
        auto at=approach(plate,cat,foe);
        if(!id || !at || (*at-cat).norm2()>=best) return;
        owner=id; right=hand; best=(*at-cat).norm2(); point=at;
    }
};
inline bool presented(const Pose& p,V feet,V facing) {
    return p.valid() && p.up.z>.9f && p.front.dot(facing)>.45f &&
        (p.origin-feet).dot(facing)>.05f && p.origin.z>feet.z+.12f;
}
inline std::optional<V> rebound(const Pose& plate,V cat,V foe) {
    const auto contact=pad(plate);
    if(!contact || !((cat-*contact).norm2()<=.12f*.12f) || !forward(plate,*contact,foe)) return {};
    const V delta=foe-cat;
    const float flat=std::hypot(delta.x,delta.y);
    if(!(flat>.6f)) return {};
    return V{foe.x-.5f*delta.x/flat,foe.y-.5f*delta.y/flat,foe.z};
}
}
