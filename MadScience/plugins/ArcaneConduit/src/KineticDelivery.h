#pragma once
#include <string_view>

namespace ARC::KineticDelivery
{
    constexpr char Mode(std::string_view key)
    {
        if (key == "Host") return 'N';
        if (key == "Well") return 'F';
        if (key == "Spirally") return 'G';
        if (key == "Liquid") return 'J';
        if (key == "Imbue") return 'I';
        if (key == "Dash") return 'K';
        if (key == "SlowTime") return 'T';
        return 0;
    }
}
