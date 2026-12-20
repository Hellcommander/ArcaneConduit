#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

namespace RE { class Actor; class SpellItem; }

namespace ARC::SpellForms
{
    // Run on the field's existing hit cooldown, never on the frame clock.
    // Timed effects keep their own engine timer. Instant magnitudes share
    // one budget per actor, including after leaving and reentering.
    struct FieldTicks {
        int count{};
        std::string instant, timed;
        std::unordered_map<std::uint32_t,int> hits;
        void Prepare(const std::string& recipe, float life, float interval, int repeats=1)
        {
            auto data = nlohmann::json::parse(recipe,nullptr,false);
            if (!data.is_array() || data.size()!=3 || !data[2].contains("field")) return;
            auto& opts = data[2];
            opts.erase("field");
            opts.erase("tune");
            auto pulses = nlohmann::json::array(), timers = nlohmann::json::array();
            count = static_cast<int>(std::clamp(std::ceil(life / std::max(.01f,interval)),1.f,1000.f));
            for (const auto& effect : opts.at("effects")) {
                // If splitting would fall below the editor minimum, deliver
                // just that tiny effect once, without front-loading its peers.
                if (effect[2] != 0 || effect[1].get<double>() < .01 * count)
                    timers.push_back(effect);
                else pulses.push_back(effect);
            }
            if (!timers.empty()) {
                opts["effects"] = timers;
                timed = data.dump();
            }
            if (!pulses.empty()) {
                for (auto& p : pulses) p[1] = std::max(.01,p[1].get<double>() / count);
                opts["effects"] = pulses;
                instant = data.dump();
                // Weather bonuses repeat only the instant portion of a pulse.
                count *= repeats;
            } else count = 1;
        }
        int Next(std::uint32_t actor)
        {
            auto& n = hits[actor];
            return n < count ? ++n : 0;
        }
    };

    struct FieldContact {
        void Bind(RE::SpellItem* spell);
        void Prepare(float life, float interval, int repeats=1) {
            if (!Bound()) return;
            ticks.Prepare(recipe,life,interval,repeats);
        }
        void Apply(RE::Actor* caster, RE::Actor* target);
        bool Bound() const { return !recipe.empty(); }
        float radius{1.f}, duration{1.f};
    private:
        std::string recipe;
        FieldTicks ticks;
        struct Cached { RE::SpellItem* form{}; std::string key; };
        Cached instant, timed;
    };
}
