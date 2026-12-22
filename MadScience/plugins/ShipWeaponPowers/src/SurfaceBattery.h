#pragma once
#include <algorithm>
#include <cmath>

namespace SWP::Battery
{
    constexpr float capacity = 200.f;
    constexpr float surfaceFactor = .30f;
    constexpr float impact(float force, bool inSpace)
    {
        return inSpace ? force : force * surfaceFactor;
    }
    inline float cost(float configured, bool surface)
    {
        const float full = std::isfinite(configured) && configured > 0.f ? configured : 8.f;
        return surface ? full * .25f : full;
    }

    inline float surfaceDamage(float base)
    {
        // Some ship weapons store only typed damage. Use a modest fallback.
        return std::isfinite(base) && base > 0.f ? std::min(35.f, impact(base,false)) : 12.f;
    }

    inline float surfaceBite(float trust, float lenses)
    {
        const float bond = std::isfinite(trust) ? std::clamp(trust,0.f,1.f) : 0.f;
        return surfaceDamage(12.f + 12.f*bond + 2.f*std::clamp(lenses,0.f,2.f));
    }
}
