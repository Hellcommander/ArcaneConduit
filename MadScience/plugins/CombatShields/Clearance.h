#pragma once
#include "Bash.h"
#include <chrono>

namespace CombatShields {
// Non-owning scene data never crosses the callback. An unknown query gives
// no usable segment. Distances and the one millimetre tie margin are metres.
struct Clearance {
    using V=Bash::V;
    V start{},delta{};
    float length{},fraction{};
    using Clock=std::chrono::steady_clock;
    static constexpr auto step=std::chrono::microseconds(500);
    std::array<float,24> slices{};
    Clock::time_point origin{};
    bool timed{};
    float at(Clock::time_point now) const {
        if(!timed) return fraction;
        if(now<origin) return 0;
        const auto i=(now-origin)/step;
        return i<static_cast<decltype(i)>(slices.size()) ? slices[i] : 0.f;
    }
    static Clearance world(V a,V b,bool queried,bool hit,float distance) {
        const float len=std::sqrt((b-a).norm2());
        if(!queried || !(len>.0001f && std::isfinite(len))) return {};
        Clearance path{a,b-a,len,1};
        if(hit) {
            if(!(distance>=0 && distance<=len*1.001f)) return {};
            path.limit(distance/len);
        }
        return path;
    }
    void limit(float t) {
        fraction=(std::min)(fraction,(std::max)(0.f,t-.001f/length));
    }
    // Secondary humanoid approximation for actors omitted by the world ray.
    // Sweep a point against a torso capsule and a smaller head sphere.
    void actor(V feet,V chest,float pad=0) {
        if(!fraction) return;
        const V spine=chest-feet;
        const float len2=spine.norm2();
        if(!(len2>.0001f && std::isfinite(len2))) {fraction=0;return;}
        const V a=feet+spine*.18f, b=chest, axis=b-a, rel=start-a;
        auto sphere=[&](V center,float r){
            const float t=Bash::Plate::root(start-center,delta,r+pad);
            if(t<=1) limit(t);
        };
        sphere(a,.235f);
        sphere(b,.235f);
        sphere(feet+spine*1.23f,.16f);
        const float h=rel.dot(axis)/axis.norm2(), k=delta.dot(axis)/axis.norm2();
        const float t=Bash::Plate::root(rel-axis*h,delta-axis*k,.235f+pad);
        if(t<=1 && h+k*t>=0 && h+k*t<=1) limit(t);
    }
};
}
