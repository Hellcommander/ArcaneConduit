#pragma once
#include <algorithm>
#include <cmath>

namespace BoltGravity
{
    constexpr float kEarth = 9.80665f;
    constexpr float kDefault = 0.20f;

    inline float Scale(float configured)
    {
        return std::isfinite(configured) ? std::clamp(configured, 0.f, 2.f) : kDefault;
    }

    // PlanetContext supplies local g, including ship/artificial gravity.
    inline float Acceleration(float localG, float scale, bool launcher)
    {
        if (!std::isfinite(localG) || localG < 0.f) localG = 1.f;
        // Preserve the grenade's original initial curvature at 19.5 m/s (0.85 rad/s).
        return localG * (launcher ? 0.85f * 19.5f : kEarth * Scale(scale));
    }

    // Integrate in m/s, keeping the unmodulated velocity separate from the
    // visible weave. A horizontal oscillation must not reset downward velocity.
    template <class V>
    bool Step(V& heading, float& speed, V& velocity, float acceleration, float dt, float weave)
    {
        if (!(speed > 0.f && dt > 0.f && std::isfinite(speed) && std::isfinite(dt) &&
              std::isfinite(acceleration) && std::isfinite(weave))) return false;
        V base{heading.x*speed, heading.y*speed, heading.z*speed - acceleration*dt};
        const float n = std::sqrt(base.x*base.x + base.y*base.y + base.z*base.z);
        if (!(n > 0.f && std::isfinite(n))) return false;
        heading = V{base.x/n,base.y/n,base.z/n};
        speed = n;
        velocity = base;
        if (weave != 0.f) {
            const float c = 1.f/std::sqrt(1.f + weave*weave);
            velocity.x = (base.x + weave*base.y)*c;
            velocity.y = (base.y - weave*base.x)*c;
        }
        return true;
    }
}
