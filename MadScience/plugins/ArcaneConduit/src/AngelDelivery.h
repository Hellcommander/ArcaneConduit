#pragma once

#include <cstdint>
#include <string_view>

namespace ARC::Angel::Delivery
{
    enum class Kind : std::uint8_t { kSeraph, kCherub, kOphanim, kNone };

    constexpr Kind Resolve(std::string_view key)
    {
        if (key == "AngelSeraph") return Kind::kSeraph;
        if (key == "AngelCherub") return Kind::kCherub;
        if (key == "AngelOphanim") return Kind::kOphanim;
        return Kind::kNone;
    }
}
