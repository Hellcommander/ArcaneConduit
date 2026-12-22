#pragma once
#include <algorithm>
#include <atomic>
#include "BoltGravity.h"
#include <cmath>

namespace ARC::Arc7
{
    inline constexpr float speed = 120.f; // metres per second at release
    inline float Drop(float seconds, float localG)
    {
        return .5f * BoltGravity::Acceleration(localG, 1.f, false) * seconds * seconds;
    }
    inline float Ease(float t)
    {
        t = std::clamp(t, 0.f, 1.f);
        return t*t*(3.f-2.f*t);
    }

    // All distances in metres. The two cord ends follow the fork tips
    // and meet at the moving charge, including during the initial wind-up.
    struct Pose {
        float pull, spread, piston, crystal, spin;
    };
    inline Pose Sample(float age, float equippedTime)
    {
        const float open = Ease(equippedTime/.18f);
        const float wind = Ease((equippedTime-.09f)/.19f);
        const float release = Ease(age/.044f);
        const float load = Ease((age-.09f)/.105f);
        const float tension = Ease((age-.17f)/.105f);
        const float kick = Ease(age/.042f)*(1.f-Ease((age-.042f)/.108f));
        const float ring = Ease((age-.042f)/.055f)*(1.f-Ease((age-.097f)/.068f));
        return {
            .016f*wind*(1.f-release+tension) - .009f*kick + .003f*ring,
            -.009f*(1.f-open) + .006f*kick - .002f*ring,
            -.012f*kick + .004f*ring - .006f*(1.f-open),
            wind*(1.f-Ease((age-.018f)/.026f)+load),
            3.14159265f*(wind+release+load)
        };
    }

    inline std::atomic<unsigned> shots[2]{};
    inline void Fire(bool left) { shots[left].fetch_add(1); }

    struct Motion {
        float equippedTime{}, phase{}, age{1}, angle{}, pending{};
        unsigned last{};
        void Tick(float dt, unsigned serial, bool equipped)
        {
            const unsigned count = serial - last;
            last = serial;
            if (!equipped) {
                age = 1;
                equippedTime = angle = pending = 0;
                return;
            }
            constexpr float notch = .785398163f;
            if (count) {
                equippedTime = 1.f;
                pending += count * notch;
                age = 0;
            }
            equippedTime = std::min(1.f, equippedTime + dt);
            phase = std::fmod(phase + dt * 3.f, 6.28318531f);
            age = count ? 0.f : std::min(age + dt, 1.f);
            const float step = std::min(pending, dt * notch / .13f);
            pending -= step;
            angle = std::fmod(angle + step, 6.28318531f);
        }
    };
}
