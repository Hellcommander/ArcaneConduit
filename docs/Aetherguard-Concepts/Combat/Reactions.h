#pragma once
#include "Combat.h"
#include <cmath>
#include <utility>

namespace aetherguard
{
// NPC clips start on confirmed contact. Never retain engine pointers across ticks.
struct Contact
{
    float gap, elevation, forward, facing;
    bool human, grounded, clear;
};

inline bool CanReact(const Reaction& row, Result result, const Contact& c)
{
    return result == Result::hit && c.human && c.grounded && c.clear &&
           c.gap >= row.minimum && c.gap <= row.maximum && std::abs(c.elevation) <= .10f &&
           c.forward >= .965f && c.facing >= .94f;
}

struct Reactions
{
    std::uint32_t target{};
    Time until{};
    std::string event;

    template<class Send>
    void Stop(Send send)
    {
        if (const auto old = std::exchange(target, 0u)) {
            send(old, event + "_End");
        }
    }

    template<class Send>
    bool Begin(const Reaction& row, Side side, std::uint32_t actor, Time now, Send send)
    {
        if (!actor) return false;
        Stop(send);
        event = (side == Side::right ? "Aetherguard_NPC_R_" : "Aetherguard_NPC_L_") + row.cue;
        if (!send(actor, event)) return false;
        target = actor;
        until = now + (row.frames * 1000 + 29) / 30;
        return true;
    }

    template<class Send>
    void Tick(Time now, bool valid, Send send)
    {
        if (!valid || now >= until) Stop(send);
    }
};
}
