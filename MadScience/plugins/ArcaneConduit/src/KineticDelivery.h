#pragma once
#include <string_view>
#include "VoidMagic.h"
#include "Disaster.h"

namespace ARC::KineticDelivery
{
    // Legacy standalone shapes have one-letter IDs. Use their full names
    // in projectile recipes so donors and impact choices share an ID.
    constexpr std::string_view ImpactName(std::string_view key)
    {
        if (key == "F") return "Field";
        if (key == "C") return "Cloak";
        if (key == "W") return "Ward";
        if (key == "R") return "Repair";
        return key;
    }

    constexpr char Mode(std::string_view key)
    {
        // Deluge is the existing Hydro wave impact. Keep its cost and saved delivery.
        if (key=="Deluge") return 0;
        for (const auto& p:Disaster::patterns)
            if (key==p.key && (!p.Thorn() || p.ThornImpact())) return 'v';
        if (VoidMagic::IsField(key) || key == "Storm" || key == "SteelRain" || key == "Hailstorm" ||
            key == "MiniTwister" || key == "MagneticTwister" || key == "ShadowVortex") return 'v';
        if (key == "Field") return 'F';
        if (key == "Cloak") return 'C';
        if (key == "Ward") return 'W';
        if (key == "Repair") return 'R';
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
