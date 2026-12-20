#pragma once

#include <string_view>

namespace ARC::FieldDelivery
{
    enum class Kind { None, Chains, Catch, Growth, Extract, Regrow, Amalgam };

    constexpr Kind Resolve(std::string_view key)
    {
        if (key == "HostOfChains") return Kind::Chains;
        if (key == "CatchProjectile") return Kind::Catch;
        if (key == "BurgeoningGrowth") return Kind::Growth;
        if (key == "Extract") return Kind::Extract;
        if (key == "Regrow") return Kind::Regrow;
        if (key == "Amalgam") return Kind::Amalgam;
        return Kind::None;
    }
}
