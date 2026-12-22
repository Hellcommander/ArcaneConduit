#pragma once
#include "SpellLimits.h"
#include <atomic>
#include <cmath>

namespace ARC::Passive {
    // One snapshot for all reads, including DynamicAV evaluator callbacks.
    inline std::atomic<int> progress{};
    inline void Sync(SpellLimits::Progress p) {progress.store(p.Bonus());}
    constexpr int Cap(int bonus,int initial=20) {return initial+bonus/2;}
    constexpr int RankAt(int base,int bonus,int initial=20) {
        return base<=0 ? 0 : std::min(Cap(bonus,initial),base+bonus/5);
    }
    constexpr int MaxStored=Cap(19999,100);
    constexpr int Slow(int rank) {return rank>0 ? std::min(60,15+rank*2) : 0;}
    constexpr float Touch(int rank) {return rank>0 ? .01f*std::min(30,8+rank) : 0.f;}
    constexpr float CastFactor(bool outlet) {return outlet ? 1.f/1.15f : 1.f;}
    // Keep simulation lifetimes and spatial queries bounded at deep levels.
    constexpr float Lifetime(int rank) {return std::clamp(1.f+.025f*(rank-1),1.f,3.f);}
}
