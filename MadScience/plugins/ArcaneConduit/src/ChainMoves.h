#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ARC::ChainMoves {
// Game-thread exchange. The input hook only writes to the existing locked MoveInput.
struct Route {
    unsigned bound{}, previous{}, request{};
    unsigned poll(unsigned main, bool shield, unsigned keys) {
        const unsigned id = shield ? 0 : main && main==bound ? main : 0;
        request = id && previous==id ? keys : 0;
        previous=id;
        return shield ? keys : 0;
    }
    unsigned take(unsigned weapon) {
        unsigned value=bound && weapon==bound && previous==bound ? request : 0;
        request=0;
        return value;
    }
};
inline Route route;
enum Kind { chain, flail, nunchaku, rope, whip, none };
inline Kind kind(std::string_view stem) {
    constexpr std::string_view names[]={"chain","flail","nunchaku","rope","whip"};
    for(unsigned i=0;i<none;i++) if(stem.ends_with(names[i])) return Kind(i);
    return none;
}
struct Ability {
    const char* name;
    float cost, seconds, links, sideways, lift, curl, delay, push;
};
inline constexpr Ability abilities[][3]={
    {{"Seeking arc",16,4.2f,6,0,.05f,.15f,.10f,-5},
     {"Chain curtain",19,.83f,5,1.5f,.1f,.24f,.14f,3},
     {"Hook lift",23,.78f,4,.12f,1.2f,.68f,.19f,-2}},
    {{"Hammer cast",21,.78f,4,0,-.65f,.08f,.15f,7},
     {"Pendulum",24,.99f,3,1.8f,-.35f,.16f,.18f,6},
     {"Meteor fall",29,1.06f,4,.08f,-1.45f,.24f,.21f,5}},
    {{"Piston pair",10,.43f,1,0,.38f,0,.04f,2},
     {"Cross beat",12,.52f,2,1.1f,0,.21f,.08f,3},
     {"Snap uppercut",14,.46f,1,.3f,1.1f,.08f,.05f,1}},
    {{"Lasso",14,1.12f,6,0,.26f,1.8f,.22f,-4},
     {"Coil sweep",17,1.21f,6,1.1f,.18f,1.28f,.28f,-3},
     {"Hoist",19,1.08f,5,.08f,1.05f,1.24f,.2f,-1}},
    {{"Whip crack",12,.62f,6,0,.78f,.06f,.33f,4},
     {"Serpent wave",16,.84f,6,1.42f,.12f,.22f,.44f,3},
     {"Sky lash",18,.72f,5,.12f,1.42f,.12f,.34f,2}}
};
struct Cast {
    const Ability* spell{};
    Kind family{none};
    float age{}, scan{}, retarget{}, initialReach{};
    unsigned focus{};
    // Count successful activations, even when a short move has already
    // recovered. A refused move never extends the window.
    static constexpr float comboWindow=.8f, extraPerStep=.25f;
    float remaining{}, nominal{};
    unsigned depth{};
    bool returning{};
    bool arcs() const {return spell==&abilities[chain][0];}
    bool recall(unsigned button) {
        if(!arcs() || button!=1 || returning) return false;
        returning=true;
        focus=0;
        age=std::max(age,spell->seconds-1.1f);
        return true;
    }
    template<class J,class V> void guide(J& js,V target) const {
        if(!arcs() || returning || js.size()<2) return;
        // Aim the connected prefix along an arcing path. No endpoint warp.
        V old=js.front().rest;
        float blend=std::clamp(std::min(age*4.f,(spell->seconds-age)*2.f),0.f,1.f);
        for(size_t i=1;i<js.size() && !js[i].broken;i++){
            V d=js[i].rest-old;
            old=js[i].rest;
            float len=std::sqrt(d.Dot(d));
            V dir=target-js[i-1].rest;
            dir.z+=.32f*(1.f-float(i)/(js.size()-1));
            float dist=std::sqrt(dir.Dot(dir));
            if(dist>.001f) {
                V wanted=d*(1-blend)+dir*(blend*len/dist);
                float m=std::sqrt(wanted.Dot(wanted));
                if(m>.001f) d=wanted*(len/m);
            }
            js[i].rest=js[i-1].rest+d;
        }
    }
    std::vector<unsigned> struck;
    template<class Debit> bool start(Kind k,unsigned key,Debit pay,unsigned extended=0) {
        if(k>=none || (key!=1 && key!=2 && key!=4)) return false;
        auto& a=abilities[k][key==1?0:key==2?1:2];
        // A mid-swing redirect is a paid change of intent. Nothing in the
        // outgoing cast or the solver is reset on refusal.
        if(spell && (spell==&a || family!=k)) return false;
        const unsigned next=remaining>0 && k==family ? depth+1 : 1;
        const float price=a.cost*(1.f+extraPerStep*float(next-1));
        if(!std::isfinite(price) || !pay(price)) return false;
        nominal=price;
        depth=next;
        remaining=comboWindow;
        initialReach=float(std::min(extended,6u));
        struck.clear(); // exactly one contact per foe for the new move
        returning=false; focus=0; retarget=0; spell=&a; family=k; age=scan=0;
        return true;
    }
    void tick(float dt) {
        if(!(dt>0) || !std::isfinite(dt)) return;
        remaining=std::max(0.f,remaining-dt);
        if(remaining<.00001f) { remaining=0; depth=0; }
        if(spell && (age+=dt)>=spell->seconds) spell=nullptr;
    }
    float reach() const {
        if(!spell || returning) return 0;
        float t=age/spell->seconds;
        float ramp=std::clamp(t*6,0.f,1.f);
        return (initialReach+(spell->links-initialReach)*ramp)*std::clamp((1-t)*3,0.f,1.f);
    }
    // Ease into a new command from the travelling links. Preserve velocity,
    // pitch, pinning and the solver's contact records, including during recall.
    template<class J> void inherit(J& js) const {
        if(!spell || age>=.14f || js.size()<2) return;
        float t=age/.14f;
        float w=t*t*(3-2*t);
        auto old=js.front().rest;
        for(size_t i=1;i<js.size() && !js[i].broken;i++) {
            auto d=js[i].rest-old;
            old=js[i].rest;
            auto actual=js[i].p-js[i-1].p;
            float len=std::sqrt(d.Dot(d)), span=std::sqrt(actual.Dot(actual));
            if(span>.00001f) {
                auto v=d*w+actual*((1-w)*len/span);
                float m=std::sqrt(v.Dot(v));
                if(m>.00001f) d=v*(len/m);
            }
            js[i].rest=js[i-1].rest+d;
        }
    }
    // Rotate the rest direction of each intact segment, preserving its current pitch.
    template<class J> void pose(J& js,float yaw) const {
        if(!spell || arcs() || js.size()<2) return;
        auto old=js.front().rest;
        using V=decltype(old);
        constexpr float pi=3.14159265f;
        for(size_t i=1;i<js.size() && !js[i].broken;i++){
            auto delta=js[i].rest-old;
            old=js[i].rest;
            float len=std::sqrt(delta.Dot(delta));
            float u=float(i)/(js.size()-1), lag=u*spell->delay;
            float t=std::clamp((age/spell->seconds-lag)/(1-lag),0.f,1.f);
            float w=std::sin(pi*t);
            float beat=family==nunchaku ? 2.f : 1.f;
            float arc=spell->sideways*std::sin((t*2-1)*beat*pi*.68f)+spell->curl*u*u;
            float pitch=spell->lift*(family==flail || family==whip ?
                -std::sin((family==whip?4.f:2.f)*pi*t) : std::sin(pi*(t-.26f)*beat));
            V axis{std::sin(yaw+arc)*std::cos(pitch),std::cos(yaw+arc)*std::cos(pitch),std::sin(pitch)};
            V d=delta*(1-w*w)+axis*(len*w*w);
            float mag=std::sqrt(d.Dot(d));
            js[i].rest=js[i-1].rest+(mag>.00001f ? d*(len/mag) : delta);
        }
    }
};
}
