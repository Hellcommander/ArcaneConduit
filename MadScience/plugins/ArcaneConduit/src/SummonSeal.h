#pragma once
#include <string_view>
#include <cstdint>

namespace ARC::SummonSeal
{
    enum class Action { None, Open, Restore, Fade, Missing };
    struct State {
        bool companion{};
        bool bound{};
        bool fading{};
        unsigned probes{};
        float delay{};
        // Identity only. Never dereference a pointer retained across frames.
        std::uintptr_t scene{};
        float checkIn{};
        bool opened{};
        bool touched{};
        bool Observe(std::uintptr_t current) {
            if (scene==current) return false;
            scene=current;
            bound=false;
            delay=0.f;
            probes=0;
            return true;
        }
        bool NeedsProbe(float dt) {
            if (!companion || bound || probes>=8) return false;
            delay-=dt;
            if (delay>0.f) return false;
            delay=.25f;
            ++probes;
            touched=true;
            return true;
        }
        Action Advance(float life, unsigned matches) {
            if (!companion || fading || life<=0.f) return Action::None;
            if (!bound) {
                if (matches!=7) return probes==8 ? Action::Missing : Action::None;
                bound=true;
                if (life>1.25f) {
                    if (opened) return Action::Restore;
                    opened=true;
                    return Action::Open;
                }
            }
            if (life>1.25f) return Action::None;
            fading=true;
            return Action::Fade;
        }
    };
    constexpr unsigned Part(std::string_view id) {
        return id=="seed" ? 1u : id=="band" ? 2u : id=="crown" ? 4u : 0u;
    }
}
