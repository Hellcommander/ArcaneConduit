#include "SpellCraft.h"
#include "Config.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ARC::SpellCraft
{
    using json = nlohmann::json;

    static const SpellDB::FormSpec* Lookup(const FormDef& form)
    {
        return SpellDB::Form(SpellDB::FormRune(form.spellEditorID));
    }

    static const std::unordered_map<std::string, std::vector<std::string>> handlers{
                {"Flight", {"Spiral","Homing","Orbit","Pierce","Bounce","Cluster"}},
                {"NeedleShower", {"Orbit","Twining","Pierce"}}, {"Saw", {"Homing","Bounce","Pierce","Pull"}},
                {"Meteorite", {"Pull","Bounce","Homing"}}, {"ColdSpiral", {"Pull","Bounce","Homing"}},
                {"LightningOrb", {"Pull","Homing","Bounce"}}, {"MagmaOrb", {"Bounce"}},
                {"ElectricCharge", {"Orbit","Twining","Pierce","EnergyLeach"}}, {"ElectricOrb", {"Homing"}},
                {"Bloom", {}}, {"Chain", {}}, {"Flail", {}}, {"VineOrb", {}}, {"DragonBreath", {}}
            };
    constexpr int coreCost = 12, switchCost = 4;

    // Loaded alongside the packed SpellDB. Recipes refer to stable EditorIDs.
    static json components;
    bool LoadComponents(std::string_view document)
    {
        components = nullptr;
        auto db = json::parse(document, nullptr, false);
        if (!db.is_object() || db["version"] != 1) return false;
        for (const auto* section : {"projectiles", "explosions"}) {
            const auto& entries = db[section];
            if (!entries.is_object() || entries.empty() || entries.size() > 32) return false;
            for (const auto& [id, label] : entries.items()) {
                if (!id.starts_with(section[0] == 'p' ? "Arc_Proj_" : "Arc_Expl_") ||
                    id.size() > 64 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos ||
                    !label.is_string() || label.get_ref<const std::string&>().size() > 48) return false;
            }
        }
        components = std::move(db);
        return true;
    }

    std::string Catalog()
    {
        json rows = json::array();
        for (const auto& form : Config::Get().Forms()) {
            const auto* spec = Lookup(form);
            if (!spec || spec->effects.empty()) continue;
            json effects = json::array();
            for (const auto& effect : spec->effects) {
                effects.push_back({ effect.mgef, effect.magnitude, effect.duration });
            }
            std::vector<std::string> parts;
            for (const auto& key : spec->keywords)
                if (key.starts_with("Arc_Behavior_")) parts.push_back(key.substr(13));
            rows.push_back({ spec->rune, form.displayName, form.school, form.essenceCost, effects, form.material, parts });
        }
        // One capability table per catalog, shared with the recipe validator.
        if (!rows.empty()) rows[0].push_back({handlers, coreCost, switchCost});
        if (!rows.empty() && !components.is_null()) {
            rows[0].push_back(components);
            if (rows.dump(-1, ' ', true).size() > 128 * 1024) rows[0].erase(8);
        }
        return rows.dump(-1, ' ', true);
    }

    // Scratch schema: [name, [], {school, material, delivery, effects,
    // mod, when, payload}]. Grid index is routing metadata only.
    static bool Integer(const json& n, int low, int high)
    {
        return n.is_number_integer() && n >= low && n <= high;
    }

    VolleyProfile Volley(int emitters, int multiplier)
    {
        multiplier = std::clamp(multiplier, 1, 4);
        const float share = 1.0f / static_cast<float>(multiplier);
        // The runtime form pool quantizes magnitude to steps of 0.05.
        // Round down so a three-way split never returns more than its source.
        return {std::clamp(emitters, 1, 6) * multiplier, std::floor(20.0f * share) / 20.0f,
                std::cbrt(share), std::sqrt(share)};
    }

    static std::optional<Recipe> BuildScratch(const json& data, std::size_t index)
    {
        const auto& forms = Config::Get().Forms();
        const auto& options = data.at(2);
        if (!options.is_object() || !data[1].empty()) return {};
        Recipe result;
        result.spec.rune = "craft:new";
        result.spec.castType = "ff";
        result.spec.keywords = { "Arc_Rune" };
        result.spec.name = data[0].get<std::string>();
        if (result.spec.name.empty()) result.spec.name = "Custom spell";
        result.school = options.at("school").get<std::string>();
        result.material = options.at("material").get<std::string>();
        result.spec.delivery = options.at("delivery").get<std::string>();
        if (result.school.empty() || std::ranges::find(forms, result.school, &FormDef::school) == forms.end() ||
            std::ranges::find(forms, result.material, &FormDef::material) == forms.end()) return {};
        if (result.spec.delivery != "self" && result.spec.delivery != "touch" && result.spec.delivery != "actor" &&
            result.spec.delivery != "aimed") return {};
        if (options.contains("record") != (result.spec.delivery == "aimed")) return {};
        if (result.spec.delivery == "self") result.spec.keywords.push_back("Arc_Behavior_Self");
        const auto& effects = options.at("effects");
        if (!effects.is_array() || (effects.empty() && !options.contains("cargo")) || effects.size() > 6) return {};
        for (const auto& row : effects) {
            if (!row.is_array() || row.size() != 3 || !row[0].is_string() ||
                !row[1].is_number() || !Integer(row[2], 0, 60)) return {};
            const auto id = row[0].get<std::string>();
            // Duration-only presets are valid only where the loaded archetype uses them.
            const double value = row[1].get<double>();
            const int duration = row[2].get<int>();
            if (!std::isfinite(value) || value < 0 || value > 200 ||
                (value < 0.01 && (value != 0 || duration == 0))) return {};
            const auto known = std::ranges::any_of(forms, [&](const FormDef& form) {
                const auto* spec = Lookup(form);
                return spec && std::ranges::any_of(spec->effects, [&](const auto& e) { return e.mgef == id && (value > 0 || (e.magnitude == 0 && e.duration > 0)); });
            });
            if (!known) return {};
            const auto magnitude = static_cast<float>(value);
            result.spec.effects.push_back({ id, magnitude, 0, duration });
            result.cost += (4.0f + magnitude * 0.4f) * (1.0f + duration * 0.15f);
        }
        const auto& mod = options.at("mod");
        if (!mod.is_array() || mod.size() != 5 || !Integer(mod[0], 1, 6) || !Integer(mod[1], 0, 5) ||
            !Integer(mod[2], 0, 100) || !Integer(mod[3], 25, 250) || !Integer(mod[4], 25, 300)) return {};
        result.count = mod[0].get<int>();
        result.bounces = mod[1].get<int>();
        result.seeking = mod[2].get<int>();
        result.speed = mod[3].get<int>();
        result.scale = mod[4].get<int>();
        if (result.spec.delivery != "touch" && (result.count != 1 || result.bounces || result.seeking ||
            result.speed != 100 || result.scale != 100)) return {};
        const float load = (result.count - 1) * 0.75f + result.bounces * 0.35f +
            result.seeking * 0.005f + std::max(0, result.speed - 100) * 0.002f +
            std::max(0, result.scale - 100) * 0.001f;
        result.cost *= 1.0f + load;
        result.heat = 1.0f + load * 0.3f;
        if (result.spec.delivery == "aimed") {
            const auto& r = options.at("record");
            if (components.is_null() || options.contains("traits") || !r.is_array() || r.size() != 10 || !Integer(r[8],0,8) || !Integer(r[9],0,100) ||
                !r[0].is_string() || !r[4].is_string() || !r[7].is_string() ||
                !Integer(r[1],5,75) || !Integer(r[2],5,60) || !Integer(r[3],0,200) ||
                !Integer(r[5],0,4) || !Integer(r[6],0,90)) return {};
            const auto body = r[0].get<std::string>(), blast = r[4].get<std::string>(), child = r[7].get<std::string>();
            result.traits.recordRadius = r[8].get<int>();
            result.traits.recordDamage = r[9].get<int>();
            if (blast.empty() ? (result.traits.recordRadius || result.traits.recordDamage) : !result.traits.recordRadius) return {};
            const int n = r[5].get<int>(), cone = r[6].get<int>();
            if (!components.at("projectiles").contains(body) ||
                (!blast.empty() && !components.at("explosions").contains(blast)) ||
                (n && (blast.empty() || !components.at("projectiles").contains(child))) ||
                (!n && (cone || !child.empty()))) return {};
            result.spec.projectile = json{{"base",body},{"speed",r[1]},{"reach",r[2]},{"gravity",r[3]}}.dump();
            result.spec.range = r[2].get<float>() * 70.0f;
            if (!blast.empty()) {
                json impact{{"base",blast},{"spawnCount",n},{"spawnSpread",cone}};
                if (n) impact["fragment"] = child;
                result.spec.explosion = impact.dump();
            }
            result.cost += 5 + r[1].get<int>() * .2f + r[2].get<int>() * .15f +
                std::abs(100 - r[3].get<int>()) * .03f + (blast.empty() ? 0 : 4) + n * 2 + cone * .02f +
                result.traits.recordDamage * (.08f + .015f * result.traits.recordRadius);
        }
        // Existing recipes have no trait object. Keep their cost and delivery.
        if (const auto it = options.find("traits"); it != options.end()) {
            const auto& traits = *it;
            if (!traits.is_object() || (traits.size() != 4 && traits.size() != 5) ||
                !Integer(traits.at("range"), 25, 175) || !Integer(traits.at("hitscan"), 0, 60) ||
                !Integer(traits.at("containment"), 0, 100)) return {};
            auto& t = result.traits;
            t.rangePercent = traits.at("range").get<int>();
            t.hitscanRange = traits.at("hitscan").get<int>();
            t.containment = traits.at("containment").get<int>();
            if (t.hitscanRange && (t.hitscanRange < 5 || result.spec.delivery != "actor")) return {};
            if (const auto volley = traits.find("volley"); volley != traits.end()) {
                if (!Integer(*volley, 1, 4)) return {};
                t.volley = volley->get<int>();
            } else if (traits.size() != 4) return {};
            if (result.spec.delivery != "touch" && (t.rangePercent != 100 || t.containment || t.volley > 1)) return {};
            const float effectCost = result.cost;
            const auto& blast = traits.at("blast");
            if (!blast.is_null()) {
                if ((!t.hitscanRange && result.spec.delivery != "touch") || !blast.is_array() ||
                    blast.size() != 2 || !Integer(blast[0], 1, 8) || !Integer(blast[1], 1, 8)) return {};
                t.blastRadius = blast[0].get<int>();
                t.blastTargets = blast[1].get<int>();
                result.cost += 6.0f + t.blastRadius * 3.0f + t.blastTargets * 4.0f;
            }
            // Hitscan's delivery surcharge exceeds the full projectile trait budget.
            if (t.hitscanRange) result.cost += effectCost * 7.0f + 55.0f + t.hitscanRange * 1.5f;
            else result.cost += std::max(0, t.rangePercent - 100) * 0.12f + t.containment * 0.20f +
                (t.volley - 1) * 4.0f;
        }
        // Independent flight parameters. Explosions consume the shard on first contact.
        if (options.contains("flight")) {
            auto& t = result.traits;
            const auto& f = options.at("flight");
            if (options.contains("behavior") || result.spec.delivery != "touch" ||
                !f.is_array() || f.size() != 3 || !Integer(f[0], 0, 200) ||
                !Integer(f[1], 0, 100) || !Integer(f[2], 0, 3)) return {};
            t.spread = f[0].get<int>();
            t.spiral = f[1].get<int>();
            t.ricochets = f[2].get<int>();
            if ((t.ricochets && (t.blastRadius || t.containment)) ||
                (t.spread != 100 && result.count * t.volley == 1)) return {};
            result.cost += 0.04f * std::abs(100 - t.spread) + 0.08f * t.spiral +
                t.ricochets * (4.0f + result.cost * 0.65f);
        }
        if (options.contains("cargo")) {
            const auto& cargo = options.at("cargo");
            auto& t = result.traits;
            if (!cargo.is_array() || cargo.size() != 3 || !Integer(cargo[0],1,100) ||
                !Integer(cargo[1],1,6) || !Integer(cargo[2],0,1) || options.contains("behavior") ||
                result.spec.delivery != "touch" || t.containment || t.ricochets || t.blastRadius ||
                result.material.empty()) return {};
            t.fill = cargo[0].get<int>();
            t.spillRadius = cargo[1].get<int>();
            t.carrierArt = cargo[2].get<int>();
            t.substance = result.material;
            t.spillSchool = result.school;
            const float speed = result.speed / 100.0f;
            result.cost += 5 + t.fill * (.10f + .12f * speed * speed) + t.spillRadius * 2.0f +
                (result.count - 1) * 2.0f + result.bounces + result.seeking * .04f;
        }
        // A single dispatch handler, plus independent switches read by that handler.
        // Never accept arbitrary keyword IDs or borrow a donor spell.
        if (options.contains("behavior")) {
            const auto& parts = options.at("behavior");
            if (!parts.is_array() || parts.empty() || parts.size() > 7 ||
                result.spec.delivery != "touch" || result.traits.volley > 1 ||
                result.traits.blastRadius || result.traits.containment ||
                result.traits.rangePercent != 100) return {};
            const auto handler = handlers.find(parts[0].get<std::string>());
            if (handler == handlers.end()) return {};
            // Flight is a group of motion/contact flags, not an engine keyword.
            const bool flight = handler->first == "Flight";
            if (flight && parts.size() == 1) return {};
            if (flight) result.cost += coreCost;
            for (std::size_t i = flight ? 1 : 0; i < parts.size(); ++i) {
                const auto part = parts[i].get<std::string>();
                if (i && std::ranges::find(handler->second, part) == handler->second.end()) return {};
                const auto key = "Arc_Behavior_" + part;
                if (std::ranges::find(result.spec.keywords, key) != result.spec.keywords.end() ||
                    !std::ranges::any_of(forms, [&](const FormDef& form) {
                        const auto* spec = Lookup(form);
                        return spec && std::ranges::find(spec->keywords, key) != spec->keywords.end();
                    })) return {};
                result.spec.keywords.push_back(key);
                result.cost += i ? switchCost : coreCost;
            }
        }
        const auto& when = options.at("when");
        if (!when.is_null()) {
            if (!when.is_array() || when.size() != 5 || !Integer(when[0], 1, 14) ||
                !Integer(when[1], 1, 300) || !Integer(when[2], 1, 8) ||
                !Integer(when[3], 1, 10000) || !Integer(when[4], 0, 100)) return {};
            auto& trigger = result.trigger;
            trigger.kind = static_cast<TriggerKind>(when[0].get<int>());
            if (trigger.kind >= TriggerKind::kTotal) return {};
            trigger.displayName = "Custom trigger";
            trigger.delaySeconds = when[1].get<int>() / 10.0f;
            trigger.repeats = when[2].get<int>();
            trigger.threshold = when[3].get<float>();
            if (trigger.kind == TriggerKind::kOnLowEssence || trigger.kind == TriggerKind::kOnDurability) {
                if (trigger.threshold > 100) return {};
                trigger.threshold /= 100;
            }
            trigger.consumePercent = when[4].get<int>() / 100.0f;
            const bool repeats = trigger.kind == TriggerKind::kPeriodic || trigger.kind == TriggerKind::kOnDistance;
            if (!repeats && trigger.repeats != 1) return {};
            const auto& payload = options.at("payload");
            if (!payload.is_array() || payload.empty() || payload.size() > 3) return {};
            // Older recipes store one effect tuple. New recipes can carry up to three.
            const auto followEffects = payload[0].is_string() ? json::array({payload}) : payload;
            const json next = {
                {"school", result.school}, {"material", result.material},
                {"delivery", options.at("target")}, {"effects", followEffects},
                {"mod", {1, 0, 0, 100, 100}}, {"when", nullptr}
            };
            const auto child = BuildScratch(json::array({ "Follow-up", json::array(), next }), index);
            if (!child) return {};
            result.follow = child->encoded;
            result.followDelivery = child->spec.delivery;
            trigger.capacity = 40.0f + 20.0f * trigger.repeats + std::ceil(child->cost * 0.5f);
            result.cost += child->cost * trigger.repeats * 1.15f;
            result.heat += 0.1f * trigger.repeats;
        }
        result.encoded = data.dump();
        return result;
    }

    std::string RecipeRune(std::string_view text)
    {
        if (text.empty() || text.size() > 768) return {};
        const auto data = json::parse(text, nullptr, false);
        if (!data.is_array() || (data.size() != 2 && data.size() != 3) || !data[0].is_string() || !data[1].is_array()) return {};
        if (data.size() == 3 && data[1].empty() && data[2].is_object()) return "craft:new";
        if (data.size() != 2 || data[1].empty() || !data[1][0].is_array() || data[1][0].size() != 3 || !data[1][0][0].is_string()) return {};
        return data[1][0][0].get<std::string>();
    }

    bool IsScratchRecipe(std::string_view text)
    {
        return RecipeRune(text) == "craft:new";
    }

    std::optional<Recipe> Decode(std::string_view text, std::size_t index)
    {
        const auto& forms = Config::Get().Forms();
        if (text.empty() || text.size() > 768) return {};
        const auto data = json::parse(text, nullptr, false);
        if (!data.is_array() || (data.size() != 2 && data.size() != 3) || !data[0].is_string() || !data[1].is_array()) return {};
        const auto& name = data[0].get_ref<const std::string&>();
        const auto& layers = data[1];
        if (name.size() > 96 || layers.size() > 3 ||
            std::ranges::any_of(name, [](unsigned char c) { return c < 32; })) return {};
        if (data.size() == 3) {
            try { return BuildScratch(data, index); }
            catch (const json::exception&) { return {}; }
        }
        if (index >= forms.size() || layers.empty()) return {};
        Recipe result;
        const auto* base = Lookup(forms[index]);
        if (!base) return {};
        result.spec = *base;
        result.spec.effects.clear();
        if (!name.empty()) result.spec.name = name;
        for (const auto& layer : layers) {
            if (!layer.is_array() || layer.size() != 3 || !layer[0].is_string()) return {};
            const auto& rune = layer[0].get_ref<const std::string&>();
            const auto* spec = SpellDB::Form(rune);
            if (!spec || spec->effects.empty()) return {};
            const FormDef* donor = &forms[index];
            if (result.spec.effects.empty()) {
                if (rune != base->rune) return {};
            } else {
                auto match = std::ranges::find(forms, spec->spellEditorID, &FormDef::spellEditorID);
                if (match == forms.end()) return {};
                donor = &*match;
            }
            for (int i : {1, 2}) {
                if (!layer[i].is_number_integer() || layer[i] < 25 || layer[i] > 200) return {};
            }
            const float potency = layer[1].get<int>() / 100.0f;
            const float time = layer[2].get<int>() / 100.0f;
            float durationCost = 1.0f;
            for (auto effect : spec->effects) {
                effect.magnitude *= potency;
                if (effect.duration > 0) {
                    const auto original = effect.duration;
                    effect.duration = std::max(1, static_cast<int>(std::round(original * time)));
                    durationCost = std::max(durationCost, static_cast<float>(effect.duration) / original);
                }
                result.spec.effects.push_back(effect);
            }
            result.cost += donor->essenceCost * std::max(1.0f, potency) * durationCost;
        }
        if (!std::isfinite(result.cost) || result.cost < 0) return {};
        result.encoded = data.dump();
        return result;
    }
}
