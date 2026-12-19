#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ARC::Saw {
    // One budget per cast. Only the lead disc can scatter these.
    struct CaltropTrail {
        int left{};
        float elapsed{};
        static constexpr float interval = 4.f / 25.f;
        template<class Drop>
        void Advance(float dt, Drop drop) {
            if (left <= 0 || !(dt > 0.f) || !std::isfinite(dt)) return;
            float next = interval - elapsed;
            while (left && next <= dt + 1.e-6f) {
                --left;
                drop(std::clamp(next / dt, 0.f, 1.f));
                next += interval;
            }
            elapsed = std::clamp(interval - next + dt, 0.f, interval);
        }
    };

    // The VM can finish placement after the trap fired or a different
    // save loaded. The serial identifies this use of a pooled reference.
    struct MarkerLease {
        std::uint64_t serial{};
        std::uint32_t ref{};
        bool Accept(std::uint64_t request, std::uint32_t id) {
            if (!serial || request != serial || !id || ref) return false;
            ref = id;
            return true;
        }
    };

    struct CaltropLife {
        float life = 105.f / 25.f;
        float scan{};
        template<class Contact>
        bool Keep(float dt, Contact contact) {
            life -= dt;
            if (life <= 0.f) return false;
            scan -= dt;
            if (scan > 0.f) return true;
            scan = .08f;
            if (!contact()) return true;
            life = 0.f;
            return false;
        }
    };
}
