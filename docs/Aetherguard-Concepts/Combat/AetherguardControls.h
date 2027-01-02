#pragma once

#include "Combat.h"

namespace aetherguard
{
// The host combines keyboard and pad before sampling. Edges include taps
// that completed between frames. Guard and the selectors track held state.
struct Buttons
{
    bool attack{};
    bool chain{};
    bool guard{};
    bool kick{};
    bool low{};
    std::optional<bool> guardLow{};
};

class Controls
{
public:
    void Update(Combat& combat, Buttons buttons, Time now)
    {
        const auto guard = buttons.guardLow.value_or(buttons.low) ? Input::lowGuard : Input::highGuard;
        if (held_ && (!buttons.guard || *held_ != guard)) {
            combat.Release(*held_, now);
            held_.reset();
        }
        if (buttons.guard && !held_) {
            const bool cancel=combat.CanGuardCancel(now);
            combat.Press(guard, now);
            held_ = guard;
            if (cancel) return;
        }
        // A simultaneous lunge and strike requests the strike on arrival.
        if (buttons.chain) {
            Tap(combat, Input::chain, now);
        }
        if (buttons.attack) {
            const auto high = buttons.kick ? Input::highKick : Input::highPunch;
            const auto low = buttons.kick ? Input::lowKick : Input::lowPunch;
            Tap(combat, buttons.low ? low : high, now);
        }
        combat.Tick(now);
    }

private:
    static void Tap(Combat& combat, Input input, Time now)
    {
        combat.Press(input, now);
        combat.Release(input, now);
    }

    std::optional<Input> held_;
};

// Convert a world-space impact into a guard lane in the player's frame.
// Local X points right, Y forward and Z up from the feet, in metres.
inline bool CoversImpact(Side side, Height height, float x, float y, float z)
{
    return x*x + y*y <= 1.44f && y >= -0.15f && z >= 0.f && z <= 2.4f &&
           (side == Side::right ? x >= 0.f : x < 0.f) &&
           (height == Height::high ? z >= 1.05f : z < 1.05f);
}
}
