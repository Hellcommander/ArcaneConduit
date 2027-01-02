#pragma once
#include "SpellLimits.h"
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
        void Prepare(const std::string& recipe, float life, float interval, int repeats=1, double power=1.)
        {
            auto data = nlohmann::json::parse(recipe,nullptr,false);
            if (!data.is_array() || data.size()!=3 || (!data[2].contains("field") && data[2].value("delivery","")!="actor")) return;
            auto& opts = data[2];
            opts.erase("venomMods");
            opts.erase("passives");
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
                for (auto& p : pulses) p[1] = std::clamp(power*p[1].get<double>() / count,.01,SpellLimits::magnitude);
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

    // Hydromancy routes contact through armor-aware kinetics. All other
    // effects remain in the editable recipe and retain normal spell delivery.
    inline double ExtractPressure(std::string& recipe) {
        auto data=nlohmann::json::parse(recipe,nullptr,false);
        if (!data.is_array() || data.size()!=3 || !data[2].contains("effects")) return 0.;
        auto& effects=data[2]["effects"];
        double pressure=0.;
        for (auto it=effects.begin();it!=effects.end();) {
            if ((*it)[0]=="Arc_MGEF_Contact" && (*it)[2]==0) {
                pressure+=(*it)[1].get<double>();
                it=effects.erase(it);
            } else ++it;
        }
        recipe=data.dump();
        return pressure;
    }
    struct FieldContact {
        int VenomMods() const {
            const auto data=nlohmann::json::parse(recipe,nullptr,false);
            return data.is_array() && data.size()==3 && data[2].is_object() ? data[2].value("venomMods",0) : 0;
        }
        // Divert only the immediate damage rows. Leave custom control and timed effects alone.
        void ConvertToArc() {
            auto data=nlohmann::json::parse(recipe,nullptr,false);
            if (!data.is_array() || data.size()!=3 || !data[2].contains("effects")) return;
            for (auto& row:data[2]["effects"])
                if (row[0]=="Arc_MGEF_Contact" && row[2]==0) row[0]="Arc_MGEF_Arc";
            recipe=data.dump();
        }
        double StormDamage(bool divert) {
            auto data=nlohmann::json::parse(recipe,nullptr,false);
            if (!data.is_array() || data.size()!=3 || !data[2].contains("effects")) return 0;
            auto& fx=data[2]["effects"];
            double amount=0;
            for (auto it=fx.begin();it!=fx.end();) {
                if ((*it)[2]==0 && ((*it)[0]=="Arc_MGEF_Contact" || (*it)[0]=="Arc_MGEF_Arc")) {
                    amount+=(*it)[1].get<double>();
                    if (divert) { it=fx.erase(it); continue; }
                }
                ++it;
            }
            if (divert) recipe=data.dump();
            return amount;
        }
        double TakePressure() { return ExtractPressure(recipe); }
        void Bind(RE::SpellItem* spell);
        // Retain the authored quill delivery but use the complete edited effect list.
        std::string EffectsOn(const std::string& delivery) const {
            if (!Bound()) return delivery;
            auto base=nlohmann::json::parse(delivery);
            base.at(2)["effects"]=nlohmann::json::parse(recipe).at(2).at("effects");
            return base.dump();
        }
        void BindActorEffects(const std::string& effects) { recipe = effects; }
        void Prepare(float life, float interval, int repeats=1, double power=1.) {
            if (!Bound()) return;
            ticks.Prepare(recipe,life,interval,repeats,power);
        }
        // Keep built-in reactions separate from the editable field payload.
        void Reaction(const char* effect, int magnitude, int seconds, bool prepare=true) {
            using json=nlohmann::json;
            recipe=json::array({"Weather reaction",json::array(),json{
                {"field","BreakingWeather"},{"school","Atmospherics"},{"material","mist"},
                {"delivery","touch"},{"mod",{1,0,0,100,100}},{"target","actor"},{"when",nullptr},{"payload",nullptr},
                {"effects",{{effect,magnitude,seconds}}}}}).dump();
            if (prepare) Prepare(1.f,1.f);
        }
        void Rearm(std::uint32_t actor) { ticks.hits.erase(actor); }
        void Apply(RE::Actor* caster, RE::Actor* target);
        bool selfPayload{};
        bool elemental{};
        bool projectile{}; // A missile already reported the hit that placed this field.
        bool Bound() const { return !recipe.empty(); }
        float radius{1.f}, duration{1.f};
    private:
        std::string recipe;
        FieldTicks ticks;
        struct Cached { RE::SpellItem* form{}; std::string key; };
        Cached instant, timed;
    };
}
