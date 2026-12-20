#pragma once

#include <string_view>

namespace ARC::Sway::Delivery
{
    enum class Kind { None, Calm, Frenzy };

    constexpr Kind Resolve(std::string_view key)
    {
        return key == "Calm" ? Kind::Calm : key == "Frenzy" ? Kind::Frenzy : Kind::None;
    }

    struct Settings { float radiusUnits, duration, aggression; };

    // Crossfire and Misgive share a radius and lifetime. Do not take the
    // first damage effect's magnitude or duration from the custom carrier.
    constexpr Settings Tune(Kind kind, float extent, float secondary)
    {
        return {380.f * extent, 8.f * secondary, kind == Kind::Frenzy ? 3.f : 0.f};
    }
}
