#pragma once
#include <algorithm>
#include <cmath>

namespace CMT::Atmosphere
{
    constexpr float probe = 512.f;
    constexpr float hover = 4.f;
    inline bool driveable(float rise, float normalZ, float distance)
    {
        return std::isfinite(rise) && normalZ >= .78f && normalZ <= 1.01f &&
            std::abs(rise) <= std::min(.65f, .16f + distance * .8f);
    }

    inline float speed(bool boost, bool precision)
    {
        return precision ? 8.f : boost ? 48.f : 24.f;
    }

    // Cruise holds world altitude over falling terrain. Descend to resume skimming.
    inline float vertical(float clearance, int lift, bool landing, float dt)
    {
        dt = std::clamp(dt, 0.f, .12f);
        if (landing)
            return std::clamp(.05f - clearance, -(clearance > 6.f ? 14.f : 2.f)*dt, 3.f*dt);
        const float minimum = std::min(hover - clearance, 12.f*dt);
        const float demand = lift > 0 ? 12.f*dt : lift < 0 ? -14.f*dt : 0.f;
        return std::max(minimum, std::min(demand, probe - 8.f - clearance));
    }

    inline bool safeLanding(float normalZ)
    {
        return std::isfinite(normalZ) && normalZ >= .65f;
    }
}
