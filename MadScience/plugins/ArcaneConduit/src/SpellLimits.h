#pragma once
#include <algorithm>
#include <nlohmann/json.hpp>

namespace ARC::SpellLimits
{
    // Absolute transport bounds are independent of the character loading a save.
    inline constexpr std::size_t effectsPerStage = 12;
    inline constexpr std::size_t recipeBytes = 4096;
    inline constexpr double magnitude = 10000000.;
    inline constexpr int powerPercent = 100000;
    struct Progress {
        int level=1, unity=0;
        int Bonus() const { return std::clamp(level,1,10000)-1+25*std::clamp(unity,0,400); }
        int Magnitude() const { return std::min(int(magnitude),100000+1000*Bonus()); }
        int Power() const { return std::min(powerPercent,10000+10*Bonus()); }
        bool Allows(const char* raw) const {
            using json=nlohmann::json;
            const auto doc=json::parse(raw,nullptr,false);
            if (!doc.is_array() || doc.size()<2 || !doc[1].is_array()) return false;
            for (const auto& layer:doc[1])
                if (layer.is_array() && layer.size()>1 && layer[1].is_number() && layer[1]>Power()) return false;
            if (doc.size()<3 || !doc[2].is_object()) return true;
            auto allowed=[&](const json& e) {
                return !e.is_array() || e.size()<2 || !e[1].is_number() || e[1]<=Magnitude();
            };
            for (auto key:{"effects","payload"}) {
                auto it=doc[2].find(key);
                if (it==doc[2].end() || !it->is_array() || it->empty()) continue;
                if ((*it)[0].is_array()) {
                    for (const auto& row:*it) if (!allowed(row)) return false;
                } else if (!allowed(*it)) return false;
            }
            return true;
        }
    };
}
