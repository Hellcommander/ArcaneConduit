#include "SpellCraft.h"
#include "AstralRecipe.h"
#include "PassiveMods.h"
#include "SpellLimits.h"
#include "TelekinesisDelivery.h"
#include "HorrorDelivery.h"
#include "WaveDelivery.h"
#include "DeviceDelivery.h"
#include "SwayDelivery.h"
#include "FieldDelivery.h"
#include "AngelDelivery.h"
#include "KineticDelivery.h"
#include "ProjectileModifiers.h"
#include "ImpactUnits.h"
#include "Disaster.h"
#include "SummonActors.h"
#include "KnifeCarrier.h"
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
                {"NeedleShower", {"Orbit","Twining","Pierce"}}, {"Saw", {"Homing","Bounce","Pierce","Pull","Embed","Caltrops"}},
                {"Mortar", {}},
                {"Meteorite", {"Pull","Bounce","Homing"}}, {"ColdSpiral", {"Pull","Bounce","Homing"}},
                {"LightningOrb", {"Pull","Homing","Bounce"}}, {"MagmaOrb", {"Bounce"}},
                {"ElectricCharge", {"Orbit","Twining","Pierce","EnergyLeach"}}, {"ElectricOrb", {"Homing"}},
                {"Bloom", {}}, {"Chain", {}}, {"Flail", {}}, {"VineOrb", {}}, {"DragonBreath", {}}
            };
    // Only secondary cast hooks. Never toggle a primary delivery or a
    // profile's identity. Entries also define canonical recipe order.
    static const std::unordered_map<std::string, std::vector<std::string>> switches{
        {"Magitech", {"Piercing","Forking","Shadowphase","Seeking","Spirally","Wildmagic"}},
        {"Mine", {"ChargedRunes","Wildmagic","EnergyLeach","Groundburst","Forking"}},
        {"Turret", {"ChargedRunes","EnergyLeach"}},
        {"Field", {"Groundburst","Forking"}}, {"Storm", {"Wildmagic","Shadowphase"}}, {"Well", {"EnergyLeach"}},
        // LiveProjectile observes these flags independently. Keep the
        // authored base flag and never combine secondary splitting systems.
        {"ChargedRunes", {"Seeking","Piercing","EnergyLeach","Groundburst"}},
        {"EnergyLeach", {"Seeking","Piercing","ChargedRunes","Groundburst"}},
        {"Seeking", {"ChargedRunes","Piercing","EnergyLeach","Groundburst"}},
        {"Piercing", {"Seeking","ChargedRunes","EnergyLeach"}},
        {"Forking", {"Seeking","ChargedRunes","EnergyLeach"}},
        {"Stun", {"Seeking","ChargedRunes"}}, {"Irradiate", {"Seeking","Piercing"}},
        {"Wildmagic", {"Seeking","ChargedRunes","EnergyLeach"}},
        {"GravityMatrix", {"Seeking","ChargedRunes"}},
        {"LobbingGrenade", {"Seeking","EnergyLeach"}},
        {"DevouringChaos", {"Seeking","ChargedRunes"}},
        {"Drone", {"EnergyLeach","Groundburst"}}, {"Mortar", {"EnergyLeach","Wildmagic"}},
        {"Saw", {"Piercing","Forking"}}, {"LightningOrb", {"Piercing","Forking"}},
        {"ChaosBalls", {"Piercing","Forking"}}, {"FlameLance", {"ChargedRunes","Piercing"}},
        {"MiniTwister", {"ChargedRunes","Wildmagic"}}, {"MagneticTwister", {"Wildmagic"}},
        {"RatSwarm", {"EnergyLeach"}}, {"ReflectEnergy", {"Wildmagic"}},
        {"ShadowVortex", {"Wildmagic"}}, {"Shrinkwarp", {"Wildmagic"}}, {"Twining", {"Wildmagic"}},
        {"ClusterBomb", {"Seeking"}}, {"Splitter", {"Seeking"}}, {"Hydra", {"Seeking"}},
        {"Groundburst", {"Wildmagic"}}, {"Shadowphase", {"Wildmagic"}},
        {"SlowTime+Pull", {"Forking"}}, {"Beam", {"Forking"}}, {"Pulse", {"Forking"}}, {"Push", {"Forking"}}, {"Pull", {"Forking"}},
        // Horror and telekinesis read these switches at construct creation.
        {"Tendril", {"Forking"}}, {"Maw", {"Forking"}}, {"Eye", {"Forking"}},
        {"Mass", {"Forking"}}, {"Weave", {"Forking"}}, {"Wraith", {"Forking"}},
        {"Seed", {"Forking"}}, {"Flesh", {"Forking"}}, {"Rift", {"Forking"}},
        {"Parasite", {"Forking"}}, {"Flytrap", {"Forking"}},
        {"Lift", {"EnergyLeach"}}, {"Crush", {"EnergyLeach"}}, {"Throw", {"EnergyLeach"}},
        {"Slam", {"EnergyLeach"}}, {"Gyre", {"EnergyLeach"}}, {"Plate", {"EnergyLeach"}},
        {"Scatter", {"EnergyLeach"}}, {"Restrain", {"EnergyLeach"}}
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
            if (!entries.is_object() || entries.empty() || entries.size() > 8192) return false;
            for (const auto& [id, label] : entries.items()) {
                if (!id.starts_with(section[0] == 'p' ? "Arc_Proj_" : "Arc_Expl_") ||
                    id.size() > 64 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos ||
                    !label.is_string() || label.get_ref<const std::string&>().size() > 48) return false;
            }
        }
        components = std::move(db);
        return true;
    }

    // Reflect the effective modes after behaviours.json overrides. Construct
    // commands and device deployment bypass Flux's normal profile dispatch.
    static std::unordered_map<std::string, char> fluxModes;
    void ClearFluxModes() { fluxModes.clear(); }
    void SetFluxMode(std::string_view id, std::string_view mode)
    {
        if (id == "Arc_Spell_FluxDeployTurret") { fluxModes[std::string(id)] = 'D'; return; }
        if (id == "Arc_Spell_FluxGolemSelfDestruct") { fluxModes[std::string(id)] = 'X'; return; }
        if (id == "Arc_Spell_FluxGolemOverdrive" || id == "Arc_Spell_FluxReinforceGolem" ||
            id == "Arc_Spell_FluxTransferConsciousness") { fluxModes[std::string(id)] = 'O'; return; }
        static const std::unordered_map<std::string, char> codes{
            {"bolt",'B'}, {"field",'F'}, {"beam",'E'}, {"breath",'H'}, {"bloom",'L'},
            {"cloak",'C'}, {"ward",'W'}, {"repair",'R'}, {"summon",'S'}, {"drone",'S'}};
        if (auto it = codes.find(std::string(mode)); it != codes.end())
            fluxModes[std::string(id)] = it->second;
    }

    static char DeliveryMode(const SpellDB::FormSpec& profile, const std::vector<std::string>& parts)
    {
        if (parts.empty()) return '-';
        if (parts.front() == "Flux") {
            const auto it = fluxModes.find(profile.spellEditorID);
            return it == fluxModes.end() ? '-' : it->second;
        }
        // Each code describes a pair of controls understood by the handler.
        static const std::unordered_map<std::string,char> controls{
            {"Horology",'Z'}, {"SteamCone",'Z'}, {"Ratchet",'Z'}, {"Cograil",'Z'}, {"PilotSeal",'Z'}, {"CryoCrust",'Z'}, {"GravTether",'Z'}, {"Umbra",'Z'}, {"StarSpike",'Z'}, {"Prism",'Z'}, {"Stake",'Z'}, {"Glyph",'Z'}, {"WatchRune",'Z'}, {"BreachMark",'Z'}, {"TacticsDash",'Z'}, {"TracerNet",'Z'}, {"Lattice",'Z'},
            {"HostOfChains",'Z'}, {"AngelSeraph",'Z'}, {"AngelCherub",'Z'}, {"AngelOphanim",'Z'},
            {"Calm",'Z'}, {"Frenzy",'Z'}, {"CatchProjectile",'Z'}, {"DimRift",'Z'},
            {"Extract",'Z'}, {"Regrow",'Z'}, {"BurgeoningGrowth",'Z'},
            {"Dash",'K'}, {"Liquid",'J'}, {"Host",'N'}, {"Amalgam",'M'},
            {"Air",'V'}, {"CellG",'V'}, {"Spirally",'G'}, {"Cloak",'C'},
            {"Lift",'Q'}, {"Crush",'Q'}, {"Throw",'Q'}, {"Slam",'Q'},
            {"Gyre",'Q'}, {"Plate",'Q'}, {"Scatter",'Q'}, {"Restrain",'Q'},
            {"Tendril",'U'}, {"Maw",'U'}, {"Eye",'U'}, {"Mass",'U'}, {"Weave",'U'},
            {"Wraith",'U'}, {"Seed",'U'}, {"Flesh",'U'}, {"Rift",'U'}, {"Parasite",'U'}, {"Flytrap",'U'},
            {"Beam",'b'}, {"Push",'b'}, {"Pull",'b'}, {"Pulse",'p'},
            {"Well",'F'}, {"Turret",'D'}, {"Mine",'m'}, {"Drone",'d'}
        };
        if (const auto it = controls.find(parts.front()); it != controls.end()) return it->second;
        if (parts.front() == "Repair") return 'R';
        if (parts.front() == "Ward") return 'W';
        if (parts.front() == "Hydro") return 'Y';
        if (parts.front() == "Bloom") return 'L';
        if (parts.front() == "Lane") return 'A';
        if (parts.size() != 1) return '-';
        if (parts.front() == "Portal") return 'P';
        if (parts.front() == "Imbue") return 'I';
        if (parts.front() == "SlowTime") return 'T';
        if (parts.front() == "Field") return 'F';
        return '-';
    }

    // Scratch shapes use a fixed dispatch keyword and their own base cost.
    // No FormSpec, rune or static spell supplies behavior or pricing.
    struct Shape {
        int cost;
        char tuning;
        const char* keyword;
        bool SupportsImpact(std::string_view key) const {
            if (KineticDelivery::Mode(key)) return true;
            if (Angel::Delivery::Resolve(key) != Angel::Delivery::Kind::kNone) return true;
            if (FieldDelivery::Resolve(key) != FieldDelivery::Kind::None) return true;
            if (Sway::Delivery::Resolve(key) != Sway::Delivery::Kind::None) return true;
            if (ImpactUnits::Find(key)) return true;
            if (Device::Delivery::Resolve(key) != Device::Delivery::Kind::None) return true;
            if (Wave::Delivery::Resolve(key) != Wave::Delivery::Kind::None) return true;
            if (tuning == 'U') return Horror::Delivery::Resolve(key) != Horror::Delivery::Kind::kNone;
            if (tuning == 'Q') return Telekinesis::Delivery::Resolve(key) != Telekinesis::Delivery::Kind::kNone;
            return tuning == 'Y' || tuning == 'P' || key == "DimRift" || key == "RiftPair";
        }
    };
    // Keep the eight original wire IDs readable. Named entries distinguish
    // dispatchers that share the same tuning controls (e.g. Prism and Glyph).
    static const std::unordered_map<std::string, Shape> shapes{
        {"B",{18,'B',"Flux"}}, {"E",{18,'E',"Flux"}}, {"H",{25,'H',"Flux"}},
        {"F",{19,'F',"Field"}}, {"L",{18,'L',"Bloom"}}, {"C",{22,'C',"Cloak"}},
        {"W",{21,'W',"Ward"}}, {"R",{13,'R',"Repair"}},
        {"Horology",{16,'Z',"Horology"}},
        {"SteamCone",{14,'Z',"SteamCone"}},
        {"Ratchet",{16,'Z',"Ratchet"}},
        {"Cograil",{14,'Z',"Cograil"}},
        {"PilotSeal",{14,'Z',"PilotSeal"}},
        {"CryoCrust",{14,'Z',"CryoCrust"}},
        {"GravTether",{16,'Z',"GravTether"}},
        {"Umbra",{14,'Z',"Umbra"}},
        {"StarSpike",{16,'Z',"StarSpike"}},
        {"Prism",{16,'Z',"Prism"}},
        {"Stake",{18,'Z',"Stake"}},
        {"Glyph",{18,'Z',"Glyph"}},
        {"WatchRune",{18,'Z',"WatchRune"}},
        {"BreachMark",{12,'Z',"BreachMark"}},
        {"TacticsDash",{12,'Z',"TacticsDash"}},
        {"TracerNet",{10,'Z',"TracerNet"}},
        {"Lattice",{14,'Z',"Lattice"}},
        {"Lane",{20,'A',"Lane"}},
        {"SlowTime",{24,'T',"SlowTime"}},
        {"AngelSeraph",{44,'Z',"AngelSeraph"}},
        {"AngelCherub",{40,'Z',"AngelCherub"}},
        {"AngelOphanim",{46,'Z',"AngelOphanim"}},
        {"Frenzy",{18,'Z',"Frenzy"}},
        {"Calm",{16,'Z',"Calm"}},
        {"Liquid",{20,'J',"Liquid"}},
        {"Imbue",{16,'I',"Imbue"}},
        {"Dash",{20,'K',"Dash"}},
        {"Host",{28,'N',"Host"}},
        {"Extract",{16,'Z',"Extract"}},
        {"Regrow",{18,'Z',"Regrow"}},
        {"Amalgam",{28,'M',"Amalgam"}},
        {"Spirally",{14,'G',"Spirally"}},
        {"HostOfChains",{22,'Z',"HostOfChains"}},
        {"CatchProjectile",{14,'Z',"CatchProjectile"}},
        {"DimRift",{28,'Z',"DimRift"}}, {"RiftPair",{48,'Z',"DimRift"}},
        {"BurgeoningGrowth",{18,'Z',"BurgeoningGrowth"}},
        {"WaterSplash",{10,'Y',"Hydro"}}, {"WaterBolt",{12,'Y',"Hydro"}},
        {"WaterJet",{14,'Y',"Hydro"}}, {"SplashStep",{12,'Y',"Hydro"}},
        {"GeyserBurst",{18,'Y',"Hydro"}}, {"Undertow",{18,'Y',"Hydro"}},
        {"WaterVortex",{20,'Y',"Hydro"}}, {"WhirlpoolBlast",{18,'Y',"Hydro"}},
        {"TidalWave",{24,'Y',"Hydro"}}, {"Deluge",{32,'Y',"Hydro"}},
        {"Mistform",{16,'Y',"Hydro"}}, {"BrineSkin",{16,'Y',"Hydro"}},
        {"Riptide",{14,'Y',"Hydro"}}, {"FlashFreeze",{18,'Y',"Hydro"}},
        {"IceLance",{16,'Y',"Hydro"}}, {"FogBank",{16,'Y',"Hydro"}},
        {"SteamBurst",{16,'Y',"Hydro"}},
        {"ChaoticRift",{42,'P',"Portal"}}, {"VoidMaw",{48,'P',"Portal"}},
        {"TemporalFracture",{50,'P',"Portal"}}, {"PlasmaBreach",{44,'P',"Portal"}},
        {"NaniteGate",{46,'P',"Portal"}},
        {"Lift",{24,'Q',"Lift"}}, {"Crush",{26,'Q',"Crush"}},
        {"Throw",{25,'Q',"Throw"}}, {"Slam",{25,'Q',"Slam"}},
        {"Gyre",{27,'Q',"Gyre"}}, {"Plate",{26,'Q',"Plate"}},
        {"Scatter",{28,'Q',"Scatter"}}, {"Restrain",{23,'Q',"Restrain"}},
        {"Tendril",{30,'U',"Tendril"}}, {"Maw",{28,'U',"Maw"}}, {"Eye",{26,'U',"Eye"}},
        {"Mass",{27,'U',"Mass"}}, {"Weave",{24,'U',"Weave"}}, {"Wraith",{25,'U',"Wraith"}},
        {"Seed",{26,'U',"Seed"}}, {"Flesh",{29,'U',"Flesh"}}, {"Rift",{28,'U',"Rift"}},
        {"Parasite",{27,'U',"Parasite"}}, {"Flytrap",{36,'U',"Flytrap"}},
        {"Beam",{24,'b',"Beam"}}, {"Push",{14,'b',"Push"}}, {"Pull",{15,'b',"Pull"}},
        {"Pulse",{20,'p',"Pulse"}}, {"Well",{20,'F',"Well"}},
        {"Turret",{22,'D',"Turret"}}, {"Mine",{20,'m',"Mine"}}, {"Drone",{18,'d',"Drone"}},
    };

    constexpr int airCost = 20, gravityCost = 22;
    static const auto fieldCosts = [] {
        std::unordered_map<std::string,int> costs{
        {"Storm",18},{"SteelRain",18},{"Hailstorm",18},{"MiniTwister",16},{"MagneticTwister",24},{"ShadowVortex",18},
        {"VoidRelay",14},{"WailOfTheHollow",18},{"ToxicBacklash",15},{"VoidCorrosionBeam",24},{"Ghostform",10},{"VoidPurge",10},{"HeatLeach",17},{"SpectralShot",16},{"VoidFade",10},{"VoidDrift",10},{"SlipIntoNothing",10},{"PressureSpike",18},{"CapillaryRupture",18},{"CirculatoryLock",18},{"HypertensiveField",18},{"BloodPuppetry",18},{"SanguineChannel",18},{"ContagiousRupture",18},{"BloodshedSpawn",18},{"Bloodward",18},{"SanguineCorruption",18},{"SanguineRupture",18},{"PressureDump",18},{"SoulDrain",18},{"CorrosivePulse",19},{"CorruptionChain",24},{"VoidSpawn",25},{"SporeLash",13},{"VoidBloom",32},{"DeathCapBurst",18},{"VoidCollapse",18},{"Unmake",22},{"Possess",20},{"RiftSeed",18},{"EventHorizon",22},{"SpatialCompression",28},
        {"RiftCollapse",42},{"TemporalFracture",50}};
        for (const auto& p : Disaster::patterns) costs.emplace(p.key,p.cost);
        return costs;
    }();
    static bool Summon(const SpellDB::FormSpec& spec)
    {
        const auto mode = fluxModes.find(spec.spellEditorID);
        return mode != fluxModes.end() && mode->second == 'S' &&
            SummonActors::Find(spec.spellEditorID) && !spec.effects.empty() &&
            std::ranges::find(spec.keywords,"Arc_Behavior_Flux") != spec.keywords.end();
    }

    // Keep flight state on the primary. Each row lists alternatives for
    // one companion. Only Shadowphase attaches at launch.
    static const json projectilePairs = {
        {"Shadowphase",{"Ward","SlowTime","Umbra"}},
        {"BurgeoningGrowth",{"SlowTime"}},
        {"Horology",{"Slam"}},
        {"Dash",{"Slam"}},
        {"Glyph",{"Restrain"}},
        {"WatchRune",{"Restrain"}},
        {"Splitter",{"Prism"}},
        {"GravTether",{"Chain"}},
        {"Forking",{"Shadowphase","Mine"}},
        {"Shrinkwarp",{"Shadowphase"}},
        {"Tendril",{"Cloak"}},
        {"Umbra",{"Cloak"}},
        {"LobbingGrenade",{"Shadowphase","Cluster","Field","Chain","Bloom"}},
        {"Bloom",{"Cluster","Field","Liquid","Repair","Storm"}},
        {"Saw",{"Cluster"}},
        {"Field",{"Ward"}},
        {"Lane",{"Ward"}},
        {"PilotSeal",{"Ward"}},
        {"Mine",{"Ward","Field","Restrain"}},
        {"ChargedRunes",{"Ward","Mine","Turret"}},
        {"CatchProjectile",{"Ward"}},
        {"Groundburst",{"Mine","Field","Slam"}},
        {"Cluster",{"Mine","Ward","Glyph"}},
        {"LightningOrb",{"Field","Well"}},
        {"Flail",{"Well","Imbue"}},
        {"SlowTime",{"Field"}},
        {"Storm",{"Field","Liquid","Lane"}},
        {"Liquid",{"Field"}}
    };

    static constexpr std::string_view contactKeys[] = {
        "GravityMatrix","DevouringChaos","EnergyLeach","Wildmagic","Embed",
        "ElectricCharge","Stun","Irradiate","Beam","Push","Pull","Pulse","Calm","Frenzy"
    };

    std::string Catalog(const KnifeCarrier::Inventory& knives, const BombCarrier::Choices& bombs)
    {
        json rows = json::array();
        json summons = json::object();
        std::string modes;
        for (const auto& form : Config::Get().Forms()) {
            const auto* spec = Lookup(form);
            if (!spec || spec->effects.empty()) continue;
            if (Summon(*spec)) summons[spec->rune] = std::max(12.f,form.essenceCost);
            json effects = json::array();
            for (const auto& effect : spec->effects) {
                effects.push_back({ effect.mgef, effect.magnitude, effect.duration });
            }
            std::vector<std::string> parts;
            for (const auto& key : spec->keywords)
                if (key.starts_with("Arc_Behavior_")) parts.push_back(key.substr(13));
            modes += DeliveryMode(*spec, parts);
            rows.push_back({ spec->rune, form.displayName, form.school, form.essenceCost, effects, form.material, parts });
        }
        // One capability table per catalog, shared with the recipe validator.
        if (!rows.empty()) {
            json units = json::object();
            for (const auto& p : ImpactUnits::profiles) units[std::string(p.key)] = p.instant ? "Power" : "Duration";
            json impacts = json::object(), costs = json::object(), tuning = json::object();
            for (const auto& part:Passive::chainParts) impacts[part.id]=part.cost;
            for (const auto& entry : ProjectileModifiers::entries)
                impacts[std::string(entry.name)] = entry.cost;
            for (const auto& [id, cost] : fieldCosts)
                if (KineticDelivery::Mode(id)=='v') impacts[id] = cost;
            for (const auto& [id, shape] : shapes) {
                costs[id] = shape.cost;
                const std::string impactName{KineticDelivery::ImpactName(id)};
                if (shape.SupportsImpact(impactName)) impacts[impactName] = shape.cost;
                tuning[id] = std::string(1, shape.tuning);
            }
            rows[0].push_back({handlers, coreCost, switchCost, 1, switches, modes, costs, tuning,
                json{{"Air",airCost},{"CellG",gravityCost}},fieldCosts,
                json{{"astral",1},{"passives",Passive::Catalog()},{"motion",1},{"cellImpact",true},{"contacts",contactKeys},{"mix",true},{"pairs",projectilePairs},{"summons",summons},{"impacts",impacts},{"units",units}}});
        }
        if (!rows.empty() && !components.is_null()) {
            rows[0].push_back(components);
            // Runtime discovery appends runes beyond the static UI catalog.
            json names = json::array();
            for (const auto& m : Config::Get().Modifiers()) names.push_back(m.displayName);
            rows[0].push_back(std::move(names));
            rows[0].push_back(knives.mask);
            json carried = json::array();
            for (int index : knives.mods) {
                const auto& pattern = KnifeCarrier::Registered().mods.at(index - KnifeCarrier::firstMod);
                carried.push_back({pattern.key,pattern.label});
            }
            rows[0].push_back(std::move(carried));
            rows[0].push_back(bombs);
        }
        auto encoded = rows.dump(-1, ' ', true);
        return encoded.size() <= 128 * 32768 ? encoded : std::string{};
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
        if ((options.contains("mix") || options.contains("paired") || options.contains("contacts") || options.contains("impactShape") || options.contains("motion") || options.contains("summon")) && result.spec.delivery != "aimed") return {};
        if (result.spec.delivery == "self") result.spec.keywords.push_back("Arc_Behavior_Self");
        const auto& effects = options.at("effects");
        // Derive eligibility from the actual delivery and payload, never a
        // user-supplied label. A projectile pays through its decoded child.
        if (options.contains("venomMods")) {
            if (!Integer(options.at("venomMods"),1,3) || options.contains("bomb")) return {};
            if (!options.contains("field") && !options.contains("fieldTune")) return {};
        }
        if (options.contains("astral")) {
            const auto settings = AstralFire::Parse(options);
            if (!settings) return {};
            result.spec.delivery = "astral";
            result.cost = static_cast<float>(settings->Cost());
            result.encoded = data.dump();
            return result;
        }
        if (options.contains("bomb") && options.contains("passives")) return {};
        if (options.contains("bomb")) {
            // The consumed WEAP supplies the entire payload. No free copies,
            // recursive children or hidden damage layers from a previous route.
            const auto& slot = options.at("bomb");
            if (options.size()!=6 || result.spec.delivery!="touch" || !slot.is_array() ||
                slot.size()!=2 || !slot[0].is_string() || !slot[1].is_string() ||
                effects!=json::array() || options.at("mod")!=json::array({1,0,0,100,100})) return {};
            result.bomb=slot[0].get<std::string>();
            result.throwMode=slot[1].get<std::string>();
            if (!BombCarrier::Key(result.bomb) || !BombCarrier::Units(result.throwMode)) return {};
            const int tier=BombCarrier::Tier(result.bomb);
            if (!tier) return {};
            result.cost=BombCarrier::Cost(tier,result.throwMode);
            result.spec.delivery="bomb";
            result.encoded=data.dump();
            return result;
        }
        if (!effects.is_array() || (effects.empty() && !options.contains("cargo")) || effects.size() > SpellLimits::effectsPerStage) return {};
        for (const auto& row : effects) {
            if (!row.is_array() || row.size() != 3 || !row[0].is_string() ||
                !row[1].is_number() || !Integer(row[2], 0, 60)) return {};
            const auto id = row[0].get<std::string>();
            // Duration-only presets are valid only where the loaded archetype uses them.
            const double value = row[1].get<double>();
            const int duration = row[2].get<int>();
            if (!std::isfinite(value) || value < 0 || value > SpellLimits::magnitude ||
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
            constexpr std::string_view cosmicPrefix="Arc_Proj_Imported_d2_fx_cm_";
            if (body.starts_with(cosmicPrefix)) {
                result.traits.cosmicBody=body.substr(cosmicPrefix.size());
                result.traits.cosmicSpeed=r[1].get<int>();
                result.traits.cosmicReach=r[2].get<int>();
            }
            result.traits.recordRadius = r[8].get<int>();
            result.traits.recordDamage = r[9].get<int>();
            if (blast.empty() ? (result.traits.recordRadius || result.traits.recordDamage) : !result.traits.recordRadius) return {};
            const int n = r[5].get<int>(), cone = r[6].get<int>();
            if (!components.at("projectiles").contains(body) ||
                (!blast.empty() && !components.at("explosions").contains(blast)) ||
                (n && (blast.empty() || !components.at("projectiles").contains(child))) ||
                (!n && (cone || !child.empty()))) return {};
            json projectile{{"base",body},{"speed",r[1]},{"reach",r[2]},{"gravity",r[3]}};
            if (options.contains("motion")) {
                const auto& m = options.at("motion");
                if (!m.is_array() || m.size()!=4 || !Integer(m[0],0,100) || !Integer(m[1],0,3) ||
                    !Integer(m[2],0,20) || !Integer(m[3],0,5)) return {};
                auto& motion = result.traits.motion;
                motion = {m[0].get<int>(),m[1].get<int>(),m[2].get<int>(),m[3].get<int>()};
                result.cost += motion.Cost(result.cost);
                if (motion.orbit) projectile["orbit"] = motion.orbit;
            }
            if (options.contains("summon")) {
                const auto rune = options.at("summon").get<std::string>();
                const auto* spec = SpellDB::Form(rune);
                if (!spec || spec->rune != rune || !Summon(*spec)) return {};
                const auto row = std::ranges::find(forms,spec->spellEditorID,&FormDef::spellEditorID);
                if (row == forms.end() || Lookup(*row) != spec) return {};
                result.traits.summon = spec->spellEditorID;
                result.cost += std::max(12.f,row->essenceCost);
            }
            const auto parseImpact = [&](const json& impact, DeliveryTuning& t, float& price) {
                if (!impact.is_array() || impact.size()!=3 || !impact[0].is_string() ||
                    !Integer(impact[1],50,150) || !Integer(impact[2],50,150)) return false;
                const auto name = impact[0].get<std::string>();
                const char mode = KineticDelivery::Mode(name);
                int cost;
                if (const auto* part=Passive::ChainPartFor(name)) {
                    t.mode='~';
                    t.variant=part->id;
                    cost=part->cost;
                } else if (const auto* modifier = ProjectileModifiers::Find(name)) {
                    t.mode = 'j';
                    t.variant = modifier->name;
                    cost = modifier->cost;
                } else if (mode=='v') {
                    const auto field = fieldCosts.find(name);
                    if (field == fieldCosts.end() || name == "Possess") return false;
                    t.mode = mode;
                    t.variant = field->first;
                    cost = field->second;
                } else {
                    const std::string legacy(1, mode);
                    const auto it = shapes.find(mode && KineticDelivery::ImpactName(legacy)==name ? legacy : name);
                    if (it == shapes.end() || !it->second.SupportsImpact(name)) return false;
                    t.mode = it->second.tuning;
                    t.variant = KineticDelivery::ImpactName(it->first);
                    cost = it->second.cost;
                }
                t.projectileImpact = true;
                t.extent = impact[1].get<int>() * .01f;
                t.secondary = impact[2].get<int>() * .01f;
                const float extent = std::max(1.f,t.extent);
                price = cost * extent * extent * std::max(1.f,t.secondary);
                result.traits.impactMaterial = result.material;
                result.traits.impactSchool = result.school;
                result.cost += price;
                return true;
            };
            if (options.contains("impactShape") &&
                !parseImpact(options.at("impactShape"), result.traits.tuning, result.traits.impactCost)) return {};
            if (options.contains("paired")) {
                auto& paired = result.traits.paired;
                const auto it = projectilePairs.find(std::string(result.traits.tuning.variant));
                if (it == projectilePairs.end() ||
                    !parseImpact(options.at("paired"),paired.tuning,paired.cost) ||
                    std::find(it->begin(),it->end(),std::string(paired.tuning.variant)) == it->end()) return {};
            }
            if (options.contains("contacts")) {
                const auto& rows = options.at("contacts");
                if (!rows.is_array() || rows.empty() || rows.size()>2) return {};
                for (const auto& row : rows) {
                    ContactEffect effect;
                    if (!parseImpact(row,effect.tuning,effect.cost)) return {};
                    const auto key = effect.tuning.variant;
                    if (std::ranges::find(contactKeys,key)==std::end(contactKeys) ||
                        key==result.traits.tuning.variant ||
                        std::ranges::any_of(result.traits.contacts,[&](const auto& prev){ return prev.tuning.variant==key; }))
                        return {};
                    result.traits.contacts.push_back(effect);
                }
            }
            bool extraBranches = false, extraActors = false;
            if (options.contains("mix")) {
                const auto& rows = options.at("mix");
                auto& t = result.traits;
                if (!t.tuning.projectileImpact || !rows.is_array() || rows.empty()) return {};
                for (const auto& row : rows) {
                    ContactEffect effect;
                    if (!parseImpact(row,effect.tuning,effect.cost)) return {};
                    const auto key = effect.tuning.variant;
                    const auto same = [key](const ContactEffect& e){ return e.tuning.variant==key; };
                    if (Passive::ChainPartFor(key) && (Passive::ChainPartFor(t.tuning.variant) ||
                        std::ranges::any_of(t.mix,[](const auto& e){return Passive::ChainPartFor(e.tuning.variant)!=nullptr;}))) return {};
                    if (key==t.tuning.variant || same(t.paired) || std::ranges::any_of(t.contacts,same) ||
                        std::ranges::any_of(t.mix,same)) return {};
                    if (const auto* m=ProjectileModifiers::Find(key))
                        extraBranches |= ProjectileModifiers::Branches(m->kind);
                    extraActors |= effect.tuning.mode=='v' || key=="Imbue" || key=="Field" ||
                        key=="Cloak" || key=="Ward" || key=="Chain";
                    t.mix.push_back(effect);
                }
            }
            // Give standalone chain shapes their preset's PMIS spread. Explicit spread wins.
            auto& chainTraits=result.traits;
            auto shape=chainTraits.tuning.variant;
            for (const auto& layer:chainTraits.mix)
                if (Passive::ChainPartFor(layer.tuning.variant)) shape=layer.tuning.variant;
            const auto* primary=ProjectileModifiers::Find(chainTraits.tuning.variant);
            std::string spreadBody=body;
            if ((shape=="ChainWhirl" || shape=="ShackleVolley") && !extraBranches &&
                !(primary && ProjectileModifiers::Branches(primary->kind)) &&
                chainTraits.paired.tuning.variant!="Cluster") {
                ContactEffect spread;
                const bool whirl=shape=="ChainWhirl";
                if (!parseImpact(json::array({whirl?"ChaosBalls":"NeedleShower",whirl?145:85,75}),
                    spread.tuning,spread.cost)) return {};
                // Authored child bodies carry their own single contact via donor fallback.
                // No explicit shape is inherited, so this cannot spawn another fan.
                const auto* donor=whirl ? "Arc_Proj_Imported_d2_fx_chm_whirlarc" : "Arc_Proj_Imported_d2_fx_chm_shackle";
                if (components.at("projectiles").contains(donor)) spreadBody=donor;
                // The chain part already pays for its built-in spread.
                result.cost-=spread.cost;
                chainTraits.mix.push_back(spread);
                extraBranches=true;
            }
            // Branch spells are separate aimed records. Never inherit a trigger,
            // summon, blast, orbit around the shooter or another split.
            const auto variant = result.traits.tuning.variant;
            if (const auto* modifier=ProjectileModifiers::Find(variant);
                extraBranches || (modifier && (ProjectileModifiers::Branches(modifier->kind) ||
                             result.traits.paired.tuning.variant=="Cluster"))) {
                json branch{{"school",result.school},{"material",result.material},{"delivery","aimed"},
                    {"record",{spreadBody,r[1],r[2],r[3],"",0,0,"",0,0}},
                    {"effects",effects},{"mod",{1,0,0,100,100}},{"when",nullptr}};
                // Fork children keep the phase cycle without inheriting another split.
                if (result.traits.paired.tuning.variant=="Shadowphase")
                    branch["impactShape"] = options.at("paired");
                const auto& m = result.traits.motion;
                const int bounce = (variant=="ChaosBalls" || spreadBody=="Arc_Proj_Imported_d2_fx_chm_whirlarc" && shape=="ChainWhirl") ? std::max(2,m.bounces) : m.bounces;
                if (m.homing || m.pierces || bounce)
                    branch["motion"] = {m.homing,m.pierces,0,bounce};
                result.traits.branchPayload = json::array({"Branch",json::array(),branch}).dump();
                if (result.traits.branchPayload.size()>SpellLimits::recipeBytes) return {};
            }
            // Secondary hits carry only direct actor effects, never the missile or its triggers.
            const auto companion = result.traits.paired.tuning.variant;
            if (extraActors || companion=="Cloak" || companion=="Storm" || companion=="Chain" || companion=="Imbue" || variant=="Chain" || result.traits.motion.pierces || result.traits.tuning.mode=='v' || result.traits.tuning.variant=="Imbue" ||
                result.traits.tuning.variant=="Field" || result.traits.tuning.variant=="Cloak" ||
                variant=="Ward" || result.traits.paired.tuning.variant=="Ward" ||
                result.traits.paired.tuning.variant=="Field") {
                json hit{{"school",result.school},{"material",result.material},{"delivery","actor"},
                    {"effects",effects},{"mod",{1,0,0,100,100}},{"when",nullptr}};
                result.traits.piercePayload = json::array({"Pierce",json::array(),hit}).dump();
                if (result.traits.piercePayload.size()>SpellLimits::recipeBytes) return {};
            }
            result.spec.projectile = projectile.dump();
            result.spec.range = r[2].get<float>();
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
        if (options.contains("knife")) {
            const auto& key = options.at("knife");
            if (!key.is_string() || result.spec.delivery != "touch" || result.traits.carrierArt ||
                options.contains("behavior") || options.contains("shape") || options.contains("pattern") ||
                options.contains("field") || options.contains("record") || options.contains("tune")) return {};
            const auto saved = key.get<std::string>();
            result.traits.knife = KnifeCarrier::Index(saved);
            // Preserve the saved path key if its optional pack was removed.
            if (!result.traits.knife && KnifeCarrier::ModKey(saved)) result.traits.knife = 1;
            if (!result.traits.knife) return {};
        }
        // A profile selects only the authored dispatch pattern. Effects, material,
        // school and trigger still come from the scratch recipe. Reject stale
        // signatures instead of silently changing a saved spell on DB updates.
        char tuningMode = '-';
        if (options.contains("field")) {
            const auto it = fieldCosts.find(options.at("field").get<std::string>());
            if (it == fieldCosts.end() || !options.contains("tune") || result.spec.delivery != "touch" ||
                options.contains("shape") || options.contains("pattern") || options.contains("behavior") ||
                options.contains("traits") || options.contains("flight") || options.contains("cargo") ||
                options.contains("Air") || options.contains("CellG") || !options.at("when").is_null() ||
                options.at("mod") != json::array({1,0,0,100,100})) return {};
            tuningMode = 'v';
            // Reuse existing engine keywords. Keep the selected component across save/reload.
            if (it->first == "SteelRain" || it->first == "Hailstorm" || Disaster::Find(it->first)) {
                result.traits.tuning.variant = it->first;
                result.spec.keywords.emplace_back("Arc_Behavior_Storm");
            } else if (VoidMagic::IsField(it->first)) {
                result.traits.tuning.variant = it->first;
                result.spec.keywords.emplace_back("Arc_Behavior_Field");
            } else if (it->first == "Possess") {
                result.traits.tuning.variant = it->first;
                // The aim selects a race. Only the player receives the authored effects.
                result.spec.delivery = "self";
                result.spec.keywords.emplace_back("Arc_Behavior_Self");
            } else if (it->first == "RiftSeed" || it->first == "EventHorizon" ||
                       it->first == "SpatialCompression" || it->first == "RiftCollapse" ||
                       it->first == "TemporalFracture") {
                result.traits.tuning.variant = it->first;
                result.spec.keywords.emplace_back(it->first == "TemporalFracture" ? "Arc_Behavior_Portal" :
                    it->first == "RiftSeed" ? "Arc_Behavior_Field" : "Arc_Behavior_Well");
            } else result.spec.keywords.emplace_back("Arc_Behavior_" + it->first);
            result.cost += it->second;
        }
        if (options.contains("shape")) {
            const auto shape = options.at("shape").get<std::string>();
            const auto entry = shapes.find(shape);
            if (entry == shapes.end() || !options.contains("tune") ||
                options.contains("pattern") || options.contains("behavior") ||
                options.contains("cargo") || options.contains("flight") || options.contains("traits") ||
                result.spec.delivery != "touch" || result.count != 1 || result.bounces ||
                result.seeking || result.speed != 100 || result.scale != 100) return {};
            const auto& def = entry->second;
            tuningMode = def.tuning;
            if (tuningMode == 'Y' || tuningMode == 'P' || shape == "RiftPair")
                result.traits.tuning.variant = entry->first;
            result.spec.keywords.emplace_back(std::string("Arc_Behavior_") + def.keyword);
            result.cost += static_cast<float>(def.cost);
            if (tuningMode == 'B' || tuningMode == 'E' || tuningMode == 'H') {
                if (result.material.empty()) return {};
                result.traits.shapeMaterial = result.material;
            }
        }
        if (options.contains("pattern")) {
            const auto& pattern = options.at("pattern");
            if (!pattern.is_array() || (pattern.size() != 2 && pattern.size() != 3) || !pattern[0].is_string() ||
                options.contains("behavior") || options.contains("cargo") || options.contains("flight") ||
                result.spec.delivery != "touch" || result.traits.volley > 1 ||
                result.traits.blastRadius || result.traits.containment ||
                result.traits.rangePercent != 100) return {};
            const auto rune = pattern[0].get<std::string>();
            const auto* profile = SpellDB::Form(rune);
            if (!profile || profile->rune != rune || profile->effects.empty()) return {};
            const auto row = std::ranges::find(forms, profile->spellEditorID, &FormDef::spellEditorID);
            if (row == forms.end() || Lookup(*row) != profile) return {};
            std::vector<std::string> parts;
            for (const auto& key : profile->keywords) {
                if (!key.starts_with("Arc_Behavior_")) continue;
                parts.push_back(key.substr(13));
                result.spec.keywords.push_back(key);
            }
            if (parts.empty() || parts == std::vector<std::string>{"Self"} || pattern[1] != json(parts)) return {};
            // Optional third element lists differences from the authored flags.
            // Removing an included flag never discounts the base profile.
            if (pattern.size() == 3) {
                const auto allowed = switches.find(parts == std::vector<std::string>{"SlowTime","Pull"} ?
                    "SlowTime+Pull" : parts.front());
                const auto& changes = pattern[2];
                if (allowed == switches.end() || !changes.is_array() || changes.empty() ||
                    changes.size() > allowed->second.size()) return {};
                std::size_t next = 0;
                for (const auto& flag : allowed->second) {
                    if (next == changes.size() || changes[next] != flag) continue;
                    ++next;
                    auto key = "Arc_Behavior_" + flag;
                    auto& keywords = result.spec.keywords;
                    if (std::erase(keywords, key)) continue;
                    if (!std::ranges::any_of(forms, [&](const auto& form) {
                        const auto* spec = Lookup(form);
                        return spec && std::ranges::find(spec->keywords, key) != spec->keywords.end();
                    })) return {};
                    keywords.push_back(key);
                    result.cost += switchCost;
                }
                if (next != changes.size()) return {};
            }
            result.spec.behaviorRune = rune;
            const float points = static_cast<float>(coreCost + (parts.size() - 1) * switchCost);
            result.cost += std::max(points, static_cast<float>(row->essenceCost));
            tuningMode = DeliveryMode(*profile, parts);
        }
        if (options.contains("shapeFlags")) {
            if (!options.contains("shape")) return {};
            const auto allowed = switches.find(options.at("shape").get<std::string>());
            const auto& flags = options.at("shapeFlags");
            if (allowed == switches.end() || !flags.is_array() || flags.empty()) return {};
            std::size_t next = 0;
            for (const auto& flag : allowed->second) {
                if (next == flags.size() || flags[next] != flag) continue;
                ++next;
                result.spec.keywords.emplace_back("Arc_Behavior_" + flag);
                result.cost += switchCost;
            }
            if (next != flags.size()) return {};
        }
        if (options.contains("tune")) {
            const auto mode = tuningMode;
            const auto& values = options.at("tune");
            if (mode == '-' || !values.is_array() || values.size() != (mode == 'B' ? 6u : 3u) ||
                values[0] != std::string(1, mode) || !Integer(values[1], 50, mode == 'V' ? 100 : 150) ||
                !Integer(values[2], 50, 150)) return {};
            auto& tune = result.traits.tuning;
            tune.mode = mode;
            if (mode == 'v') {
                if (tune.variant == "TemporalFracture") tune.mode = 'P';
                if (tune.variant == "RiftCollapse") tune.mode = 'Z';
            }
            tune.extent = values[1].get<int>() * .01f;
            tune.secondary = values[2].get<int>() * .01f;
            // A wider area or faster bolt scales quadratically. Reductions
            // never subsidize an upgrade or discount the authored profile.
            const float extent = std::max(1.f, tune.extent);
            result.cost *= extent * extent * std::max(1.f, tune.secondary);
            if (mode == 'B') {
                if (!Integer(values[3],0,2) || !Integer(values[4],0,2) || !Integer(values[5],0,3)) return {};
                tune.homing = values[3].get<int>();
                tune.burst = values[4].get<int>();
                tune.pierce = values[5].get<int>();
                result.cost *= 1.f + .25f * (tune.pierce + (tune.homing == 2) + (tune.burst == 2));
            }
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
            // Saw::ContactOf gives Embed priority. Do not charge for a
            // second contact response that the blade would never execute.
            if (handler->first == "Saw" && std::ranges::find(parts, "Embed") != parts.end() &&
                (std::ranges::find(parts, "Bounce") != parts.end() ||
                 std::ranges::find(parts, "Pierce") != parts.end())) return {};
            if (flight) result.cost += coreCost;
            for (std::size_t i = flight ? 1 : 0; i < parts.size(); ++i) {
                const auto part = parts[i].get<std::string>();
                if (i && std::ranges::find(handler->second, part) == handler->second.end()) return {};
                // A disc-local accessory needs no fake SPEL keyword.
                if (part == "Caltrops") {
                    if (handler->first != "Saw" || result.traits.caltrops) return {};
                    result.traits.caltrops = true;
                    result.cost += switchCost;
                    continue;
                }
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
        // Cell effects are paid once per successful primary cast, independent
        // of projectile count, effect magnitude and repeated trigger payloads.
        const auto reduction = [&](const char* key, CellReduction& out, int points) {
            if (!options.contains(key)) return true;
            const auto& row = options.at(key);
            if (!row.is_array() || row.size() != 2 || !Integer(row[0],1,100) || !Integer(row[1],1,60) ||
                std::ranges::find(result.spec.keywords,std::string("Arc_Behavior_")+key) != result.spec.keywords.end())
                return false;
            out = {row[0].get<int>(), row[1].get<int>()};
            result.cost += points * (0.5f + out.percent * .005f) * (0.5f + out.seconds / 16.f);
            return true;
        };
        if (!reduction("Air",result.traits.air,airCost) || !reduction("CellG",result.traits.gravity,gravityCost))
            return {};
        if (options.contains("cellImpact")) {
            if (result.spec.delivery != "aimed" || options.at("cellImpact") != true ||
                (!result.traits.air.seconds && !result.traits.gravity.seconds)) return {};
            result.traits.cellImpact = true;
        }
        if (options.contains("passives") && !options.contains("fieldTune")) {
            auto key=options.value("field",options.value("shape",std::string{}));
            if (!result.traits.cosmicBody.empty()) key="Cosmic";
            else if (result.spec.delivery=="self") key="CosmicSelf";
            else if (result.traits.knife) key="Knife";
            else if (options.contains("impactShape")) key=options.at("impactShape")[0].get<std::string>();
            else if (options.contains("record") && options.at("record")[0].get<std::string>().starts_with("Arc_Proj_Imported_d2_fx_akn_"))
                key="Knife";
            if (result.spec.delivery=="aimed" && !result.traits.knife && result.traits.cosmicBody.empty()) {
                auto* part=Passive::ChainPartFor(result.traits.tuning.variant);
                for (const auto& e:result.traits.mix) if (auto* p=Passive::ChainPartFor(e.tuning.variant)) part=p;
                if (!part && options.contains("record")) part=Passive::ChainBody(options.at("record")[0].get_ref<const std::string&>());
                if (part) key=part->id;
            }
            int price=0;
            if (!Passive::Decode(options.at("passives"),key,result.traits.passives,price)) return {};
            result.cost+=price;
        }
        if (options.contains("venomMods") && options.contains("field")) {
            auto* pattern=Disaster::Find(options.at("field").get<std::string>());
            if (!pattern || !pattern->VenomSummon()) return {};
            const auto mask=options.at("venomMods").get<int>();
            if ((mask&2) && !std::ranges::any_of(result.spec.effects,[](const auto& e){
                    return e.mgef=="Arc_MGEF_Decay";
                })) return {};
            result.cost+=((mask&1) ? 14 : 0)+((mask&2) ? 25 : 0);
        }
        const auto& when = options.at("when");
        if (when.is_null() && options.contains("fieldTune")) return {};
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
            if (!payload.is_array() || payload.empty() || payload.size() > SpellLimits::effectsPerStage) return {};
            // Older recipes store one effect tuple. New recipes can carry a list of effect tuples.
            const auto followEffects = payload[0].is_string() ? json::array({payload}) : payload;
            json next = {
                {"school", result.school}, {"material", result.material},
                {"delivery", options.at("target")}, {"effects", followEffects},
                {"mod", {1, 0, 0, 100, 100}}, {"when", nullptr}
            };
            const auto target = options.at("target").get<std::string>();
            if (target == "Possess") return {}; // requires a fresh aim at a companion
            if (fieldCosts.contains(target)) {
                if (!options.contains("fieldTune")) return {};
                next["delivery"] = "touch";
                next["field"] = target;
                next["tune"] = options.at("fieldTune");
                if (options.contains("passives")) next["passives"]=options.at("passives");
                if (options.contains("venomMods")) next["venomMods"]=options.at("venomMods");
            } else if (options.contains("fieldTune")) return {};
            const auto child = BuildScratch(json::array({ "Follow-up", json::array(), next }), index);
            if (!child) return {};
            result.traits.bindRiftPellet = trigger.kind == TriggerKind::kImpact && target == "RiftCollapse";
            if (result.traits.bindRiftPellet) result.traits.passives=child->traits.passives;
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
        if (text.empty() || text.size() > SpellLimits::recipeBytes) return {};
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
        if (text.empty() || text.size() > SpellLimits::recipeBytes) return {};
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
                if (!layer[i].is_number_integer() || layer[i] < 25 || layer[i] > (i == 1 ? SpellLimits::powerPercent : 200)) return {};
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
