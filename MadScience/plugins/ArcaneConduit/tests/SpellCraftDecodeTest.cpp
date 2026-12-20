// Link only SpellCraft.cpp. Minimal fake database and Config stand in for the
// loaded ESM/pack, so the real decoder and cost rules execute without SFSE.
#include "../src/KineticDelivery.h"
#include "../src/SpellCraft.h"
#include "../src/FieldContact.h"
#include "../src/Disaster.h"
#include "../src/HydroDelivery.h"
#include "../src/PortalDelivery.h"
#include "../src/TelekinesisDelivery.h"
#include "../src/HorrorDelivery.h"
#include "../src/WaveDelivery.h"
#include "../src/DeviceDelivery.h"
#include "../src/SwayDelivery.h"
#include "../src/FieldDelivery.h"
#include "../src/AngelDelivery.h"
#include "../src/ImpactUnits.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <map>
#include <limits>
#include <nlohmann/json.hpp>

namespace ARC {
static std::vector<FormDef>* fixture;
Config& Config::Get()
{
    static Config config;
    if (config._forms.empty()) {
        FormDef a;
        a.displayName = "Fire"; a.spellEditorID = "Arc_Fire";
        a.school = "Pyrolysis"; a.material = "ember"; a.essenceCost = 10;
        FormDef b;
        b.displayName = "Mend"; b.spellEditorID = "Arc_Mend";
        b.school = "Vitalics"; b.material = "gel"; b.essenceCost = 12;
        config._forms = {a, b};
    }
    fixture = &config._forms;
    return config;
}
namespace SpellDB {
static std::map<std::string,FormSpec> catalog;
static std::map<std::string,std::string> runes;
std::string FormRune(std::string_view id) { return runes.contains(std::string(id)) ? runes.at(std::string(id)) : std::string(id); }
const FormSpec* Form(std::string_view id)
{
    if (!catalog.empty()) {
        auto it = catalog.find(std::string(id));
        return it == catalog.end() ? nullptr : &it->second;
    }
    static const FormSpec fire = [] {
        FormSpec s; s.rune = s.spellEditorID = "Arc_Fire"; s.name = "Fire";
        s.keywords = {"Arc_Behavior_NeedleShower","Arc_Behavior_Pierce"}; s.delivery = "touch"; s.effects = {{"MGEF_Damage", 20, 0, 5}}; return s;
    }();
    static const FormSpec mend = [] {
        FormSpec s; s.rune = s.spellEditorID = "Arc_Mend"; s.name = "Mend";
        s.delivery = "self"; s.effects = {{"MGEF_Mend", 10, 0, 2}}; return s;
    }();
    return id == fire.rune ? &fire : id == mend.rune ? &mend : nullptr;
}
}
}

int main(int argc, char** argv)
{
    namespace TK = ARC::Telekinesis::Delivery;
    struct Point { float x,y,z; };
    namespace Units = ARC::ImpactUnits;
    assert(std::size(Units::profiles)==16);
    for (const auto& profile : Units::profiles) {
        assert(Units::Find(profile.key)==&profile);
        const auto tuned = Units::Tune({2.f,18.f,6.f,.35f,.45f,6},profile.instant,1.5f,.5f);
        assert(tuned.radius==3.f && tuned.limit==6);
        if (profile.instant) assert(tuned.damage==9.f && tuned.duration==0.f);
        else assert(tuned.damage==18.f && tuned.duration==3.f);
    }
    assert(Units::Find("Glyph") && !Units::Find("Glyph")->instant);
    assert(Units::Find("CryoCrust")->instant && !Units::Find("RiftPair"));
    assert(Units::Tune({1,1,1,2,.5f,1},false,1,.5f).armTime==0.f);
    namespace Device = ARC::Device::Delivery;
    namespace Sway = ARC::Sway::Delivery;
    static_assert(Sway::Resolve("Crossfire")==Sway::Kind::None);
    constexpr auto calm = Sway::Tune(Sway::Resolve("Calm"),.5f,1.5f);
    constexpr auto frenzy = Sway::Tune(Sway::Resolve("Frenzy"),1.5f,.5f);
    static_assert(calm.aggression==0 && calm.radiusUnits==190 && calm.duration==12);
    static_assert(frenzy.aggression==3 && frenzy.radiusUnits==570 && frenzy.duration==4);
    assert(Device::InFlight(Device::Resolve("StarSpike")) && Device::InFlight(Device::Resolve("Cograil")));
    assert(!Device::InFlight(Device::Resolve("Mine")) && Device::Resolve("Tripcharge")==Device::Kind::None);
    assert(Device::Exposure(10.f,5.f,0.f,2.f)==.4f);
    assert(Device::Exposure(5.f,5.f,0.f,2.f)==.4f);
    assert(Device::Exposure(10.f,5.f,5.f,2.f)==0.f);
    assert(Device::Exposure(10.f,-4.f,0.f,2.f)==0.f);
    assert(Device::Exposure(0.f,0.f,0.f,2.f)==0.f);
    assert(Device::Falloff(1.f,2.f)==.5f && Device::Falloff(3.f,2.f)==0.f);
    namespace Wave = ARC::Wave::Delivery;
    assert(Wave::Resolve("Beam")==Wave::Kind::Beam && Wave::Resolve("Pressurejet")==Wave::Kind::None);
    assert(Wave::Resolve("Pulse")==Wave::Kind::Pulse && Wave::Resolve("Push")==Wave::Kind::Push);
    assert(Wave::Reach(Wave::Kind::Pull,30,12)==12 && Wave::Reach(Wave::Kind::Pull,12,30)==12);
    assert(Wave::Reach(Wave::Kind::Push,30,12)==30);
    assert(Wave::Direction(Point{0,0,-4},Point{1,0,0}).z==-1.f);
    assert(Wave::Direction(Point{},Point{0,2,0}).y==1.f);
    assert(Wave::Direction(Point{},Point{}).z==1.f);
    assert(Wave::Sweep(0.f,2.f,10.f,.25f,12.f)==4.5f);
    assert(Wave::Sweep(4.5f,2.f,10.f,.25f,12.f)==7.f);
    assert(Wave::Sweep(7.f,2.f,10.f,1.f,12.f)==12.f);
    namespace Abyss = ARC::Horror::Delivery;
    const Point origin{1,2,3}, collision{4,6,9};
    auto vine = Abyss::TrailStart(collision,Point{0,3,9},origin,5.f);
    assert(vine.x==4 && vine.y==1 && vine.z==9);
    vine = Abyss::TrailStart(collision,Point{},origin,5.f);
    assert(vine.x==1 && vine.y==2 && vine.z==9);
    vine = Abyss::TrailStart(collision,Point{0,0,-1},collision,5.f);
    assert(vine.x==4 && vine.y==1 && vine.z==9);
    assert(Abyss::PhaseRate(8.f,4.3f)==1.f);
    assert(3.7f*Abyss::PhaseRate(4.f,4.3f)>4.3f);
    assert(Abyss::Advance(1.f,20.f,.25f)==1.f && Abyss::Advance(10.f,20.f,.25f)==5.f);
    assert(Abyss::Resolve("Rift")==Abyss::Kind::kRift && Abyss::Resolve("RiftPair")==Abyss::Kind::kNone);
    assert(Abyss::Resolve("EldritchSeed")==Abyss::Kind::kNone && Abyss::Resolve("Seed")==Abyss::Kind::kSeed);
    const auto incoming = TK::Direction(Point{3,4,0}, Point{0,0,-1});
    assert(std::abs(incoming.x-.6f)<.001f && std::abs(incoming.y-.8f)<.001f);
    assert(TK::Direction(Point{}, Point{0,0,-3}).z == -1.f);
    assert(TK::Direction(Point{}, Point{}).y == 1.f);
    assert(TK::Resolve("Masslift")==TK::Kind::kNone);
    assert(TK::Resolve("Throw")==TK::Kind::kThrow);
    const auto hold = [](TK::Kind kind, unsigned slot){
        return TK::Hold(kind, Point{12,23,34}, Point{0,1,0}, Point{3,4,5}, 2.f,4.f,0.f,slot,2);
    };
    assert(hold(TK::Kind::kLift,0).z==36.f && hold(TK::Kind::kThrow,0).x==12.f);
    assert(hold(TK::Kind::kRestrain,0).z==5.f && hold(TK::Kind::kSlam,0).z==4.f);
    assert(hold(TK::Kind::kCrush,0).z==34.f);
    assert(hold(TK::Kind::kPlate,0).x==13.f && hold(TK::Kind::kPlate,1).x==11.f);
    assert(hold(TK::Kind::kGyre,0).x==16.f && hold(TK::Kind::kGyre,1).x==8.f);
    assert(hold(TK::Kind::kScatter,0).x==13.f && hold(TK::Kind::kScatter,1).x==11.f);
    using namespace ARC;
    using json = nlohmann::json;
    {
        auto bomb=json::parse(R"(["Throw",[],{"school":"Pyrolysis","material":"ember","delivery":"touch","effects":[],"mod":[1,0,0,100,100],"bomb":["FragGrenade","direct"]}])");
        assert(!SpellCraft::Decode(bomb.dump(),0));
        BombCarrier::recipes["FragGrenade"]={"fragGrenadeExplosion",3};
        const auto single=SpellCraft::Decode(bomb.dump(),0);
        assert(single && single->cost==40 && single->spec.delivery=="bomb");
        bomb[2]["bomb"][1]="salvo";
        const auto triple=SpellCraft::Decode(bomb.dump(),0);
        assert(triple && triple->cost==140 && triple->spec.effects.empty());
        bomb[2]["cost"]=1;
        assert(!SpellCraft::Decode(bomb.dump(),0));
        bomb[2].erase("cost");
        bomb[2]["effects"]={{"MGEF_Damage",10,0}};
        assert(!SpellCraft::Decode(bomb.dump(),0));
        bomb[2]["effects"]=json::array();
        bomb[2]["bomb"][1]="free";
        assert(!SpellCraft::Decode(bomb.dump(),0));
        BombCarrier::recipes.clear();
    }
    if (argc == 4) {
        (void)Config::Get();
        auto& forms = *fixture;
        forms.clear();
        const auto db = json::parse(std::ifstream(argv[1]));
        const auto root = std::filesystem::path(argv[1]).parent_path().parent_path();
        const auto flux = json::parse(std::ifstream(root.parent_path() / "MadScience/ImportedSpellProfiles.json"));
        const auto rules = json::parse(std::ifstream(root / "behaviours.json"), nullptr, true, true);
        const auto modes = rules.value("fluxModes", json::object());
        for (const auto& [id, row] : flux.items())
            SpellCraft::SetFluxMode(id, modes.value(id, row.value("mode", std::string("bolt"))));
        for (const auto& row : db.at("forms")) {
            FormDef form;
            form.displayName = row.at("name").get<std::string>();
            form.spellEditorID = row.at("spellEditorID").get<std::string>();
            form.material = row.at("material").get<std::string>();
            form.school = row.at("school").get<std::string>();
            form.essenceCost = row.at("cost").get<float>();
            forms.push_back(form);
            const auto rune = row.at("rune").get<std::string>();
            SpellDB::runes[form.spellEditorID] = rune;
            auto& spec = SpellDB::catalog[rune];
            spec.rune = rune;
            spec.spellEditorID = form.spellEditorID;
            spec.keywords = row.at("behaviorKeywords").get<std::vector<std::string>>();
            for (const auto& e : row.at("effects"))
                spec.effects.push_back({e.at("mgef").get<std::string>(), e.at("magnitude").get<float>(),
                    e.at("area").get<float>(), e.at("duration").get<int>()});
        }
        const auto components = json::parse(std::ifstream(root / "SpellDB/components.json"),nullptr,true,true);
        assert(SpellCraft::LoadComponents(components.dump()));
        if (std::string_view(argv[2]) == "export") {
            const auto rows = SpellCraft::Catalog();
            assert(rows.size() <= 128 * 32768 && json::parse(rows)[0].at(8) == components);
            std::ofstream(argv[3]) << rows;
            return 0;
        }
        std::ranges::reverse(forms);
        const auto recipes = json::parse(std::ifstream(argv[3]));
        if (std::string_view(argv[2]) == "rifts") {
            assert(recipes.size() == 6);
            for (auto row : recipes) {
                const auto target = row[2].value("target", "");
                row[0] = "Renamed test";
                const auto spell = SpellCraft::Decode(row.dump(),0);
                assert(spell && spell->spec.spellEditorID.empty());
                const auto restored = SpellCraft::Decode(spell->encoded,0);
                assert(restored && restored->follow == spell->follow);
                if (row[2].contains("shape")) {
                    assert(restored->traits.tuning.variant == "RiftPair" && restored->follow.empty());
                    assert(restored->spec.keywords.back() == "Arc_Behavior_DimRift");
                } else {
                    assert(restored->traits.bindRiftPellet == (target=="RiftCollapse"));
                    assert(restored->trigger.kind == TriggerKind::kImpact);
                    const auto child = SpellCraft::Decode(restored->follow,0);
                    assert(child && child->traits.tuning.variant == target);
                    assert(child->spec.spellEditorID.empty());
                    row[2]["target"] = "UnknownRift";
                    assert(!SpellCraft::Decode(row.dump(),0));
                }
            }
            std::cout << "Six renamed Riftcaller recipes decoded and restored successfully\n";
            return 0;
        }
        assert(recipes.size() >= forms.size());
        for (const auto& entry : recipes) {
            const auto decoded = SpellCraft::Decode(entry.at(0).get<std::string>(), 0);
            assert(decoded && decoded->spec.spellEditorID.empty());
            auto input = json::parse(entry.at(0).get<std::string>());
            const auto field = input[2].value("field", "");
            if (field == "Hailstorm" || Disaster::Find(field)) {
                assert(decoded->traits.tuning.variant == field);
                assert(decoded->spec.effects.size() == input[2]["effects"].size());
                assert(decoded->follow.empty());
            }
            if (input[2].contains("when") && !input[2]["when"].is_null()) {
                const auto& when = input[2]["when"];
                const auto& trigger = decoded->trigger;
                const int kind = when[0].get<int>();
                assert(static_cast<int>(trigger.kind) == kind && trigger.repeats == when[2]);
                assert(std::abs(trigger.delaySeconds * 10 - when[1].get<float>()) < .001f);
                assert(std::abs(trigger.consumePercent * 100 - when[4].get<float>()) < .001f);
                const float unit = kind == 6 || kind == 14 ? 100.f : 1.f;
                assert(std::abs(trigger.threshold * unit - when[3].get<float>()) < .001f);
                const auto child = SpellCraft::Decode(decoded->follow,0);
                assert(child && child->follow.empty());
                assert(trigger.capacity == 40 + 20 * trigger.repeats + std::ceil(child->cost * .5f));
                if (!input[2].contains("fieldTune"))
                    assert(decoded->followDelivery == input[2].at("target"));
            }
            if (input[2].contains("fieldTune")) {
                const auto child = SpellCraft::Decode(decoded->follow,0);
                const auto& tune = input[2]["fieldTune"];
                assert(child && child->follow.empty() && decoded->followDelivery == "touch");
                const auto target = input[2]["target"].get<std::string>();
                const auto mode = target=="TemporalFracture" ? 'P' : target=="RiftCollapse" ? 'Z' : 'v';
                assert(child->traits.tuning.mode == mode && child->spec.behaviorRune.empty());
                std::map<std::string,std::string> variants{
                    {"SteelRain","Storm"},{"Hailstorm","Storm"},{"RiftSeed","Field"},{"EventHorizon","Well"},
                    {"SpatialCompression","Well"},{"RiftCollapse","Well"},{"TemporalFracture","Portal"}};
                for (const auto& p:Disaster::patterns) variants.emplace(p.key,"Storm");
                assert(child->traits.tuning.variant == (variants.contains(target) ? target : ""));
                assert(json(child->spec.keywords) == json::array({"Arc_Rune",
                    "Arc_Behavior_" + (variants.contains(target) ? variants.at(target) : target)}));
                assert(std::abs(child->traits.tuning.extent * 100 - tune[1].get<int>()) < .001f);
                assert(std::abs(child->traits.tuning.secondary * 100 - tune[2].get<int>()) < .001f);
                const auto& payload = input[2]["payload"];
                assert(child->spec.effects.size() == (payload[0].is_string() ? 1 : payload.size()));
                SpellForms::FieldTicks ticks;
                ticks.Prepare(decoded->follow,4.f,.5f);
                auto pulses = json::array(), timers = json::array();
                for (const auto& effect : json::parse(decoded->follow).at(2).at("effects").get<json::array_t>()) {
                    if (effect[2] == 0 && effect[1].get<double>() >= .08) pulses.push_back(effect);
                    else timers.push_back(effect);
                }
                assert(ticks.instant.empty() == pulses.empty() && ticks.timed.empty() == timers.empty());
                if (!ticks.instant.empty()) {
                    const auto hit = SpellCraft::Decode(ticks.instant,0);
                    assert(hit && hit->traits.tuning.mode == 0 && ticks.count == 8);
                    assert(hit->spec.effects.size() == pulses.size());
                    for (std::size_t i = 0; i < pulses.size(); ++i) {
                        const auto& effect = hit->spec.effects[i];
                        assert(effect.mgef == pulses[i][0] && effect.duration == 0);
                        assert(std::abs(effect.magnitude * ticks.count - pulses[i][1].get<float>()) < .001f);
                    }
                    for (int i=1; i<=8; ++i) assert(ticks.Next(1)==i);
                    assert(ticks.Next(1)==0 && ticks.Next(2)==1);
                    auto mixed = json::parse(decoded->follow);
                    auto tiny = pulses[0];
                    tiny[1] = .01;
                    mixed[2]["effects"] = json::array({pulses[0],tiny});
                    SpellForms::FieldTicks split;
                    split.Prepare(mixed.dump(),4.f,.5f);
                    assert(split.count==8 && json::parse(split.instant)[2]["effects"][0][1] == pulses[0][1].get<double>()/8);
                    assert(json::parse(split.timed)[2]["effects"][0][1]==.01);
                }
                if (!ticks.timed.empty()) {
                    const auto timer = SpellCraft::Decode(ticks.timed,0);
                    assert(timer && timer->spec.effects.size()==timers.size());
                    assert(json::parse(ticks.timed)[2]["effects"] == timers);
                    if (ticks.instant.empty()) assert(ticks.Next(1)==1 && ticks.Next(1)==0);
                }
                assert(!ticks.timed.empty() || !ticks.instant.empty());
                auto bad = input;
                bad[2]["fieldTune"][2] = 151;
                assert(!SpellCraft::Decode(bad.dump(),0));
                bad = input;
                bad[2]["target"] = "actor";
                assert(!SpellCraft::Decode(bad.dump(),0));
                bad = input;
                bad[2].erase("fieldTune");
                assert(!SpellCraft::Decode(bad.dump(),0));
            }
            auto checkCell = [&](const char* key,const SpellCraft::CellReduction& cell) {
                if (!input[2].contains(key)) {
                    assert(!cell.seconds && !cell.percent);
                    return;
                }
                assert(input[2][key] == json::array({cell.percent,cell.seconds}));
                assert(std::abs(cell.Apply(2.f) - (2.f - .02f*cell.percent)) < .00001f);
                for (auto bad : {json::array({0,8}),json::array({101,8}),json::array({20,0}),
                                json::array({20,61}),json::array({50.5,8}),json::array({20})}) {
                    auto broken = input;
                    broken[2][key] = bad;
                    assert(!SpellCraft::Decode(broken.dump(),0));
                }
            };
            checkCell("Air",decoded->traits.air);
            checkCell("CellG",decoded->traits.gravity);
            if (input[2].contains("behavior")) {
                auto& behavior = input[2]["behavior"];
                if (behavior[0] == "Mortar") {
                    assert(decoded->spec.behaviorRune.empty());
                    assert(json(decoded->spec.keywords) == json::array({"Arc_Rune","Arc_Behavior_Mortar"}));
                    behavior.push_back("Hydro");
                    assert(!SpellCraft::Decode(input.dump(),0));
                } else if (behavior[0] == "Saw" && std::ranges::find(behavior,"Embed") != behavior.end()) {
                    assert(std::ranges::find(decoded->spec.keywords,"Arc_Behavior_Embed") != decoded->spec.keywords.end());
                    for (const auto* conflict : {"Pierce","Bounce"}) {
                        behavior.push_back(conflict);
                        assert(!SpellCraft::Decode(input.dump(),0));
                        behavior.erase(behavior.size()-1);
                    }
                }
            }
            assert(decoded->spec.behaviorRune == entry.at(1).get<std::string>());
            if (entry.size() == 6) {
                assert(decoded->spec.behaviorRune.empty() && json(decoded->spec.keywords) == entry[3]);
                assert(std::string(1,decoded->traits.tuning.mode) == entry[4][0]);
                assert(json::parse(decoded->encoded)[2]["shape"] == entry[5]);
                const auto m = decoded->traits.tuning.mode;
                if (m == 'Y' || m == 'P') {
                    assert(decoded->traits.tuning.variant == entry[5].get<std::string>());
                    auto renamed = json::parse(decoded->encoded);
                    renamed[0] = "Icefall Mistform Void Deluge";
                    const auto variant = SpellCraft::Decode(renamed.dump(),0);
                    assert(variant && variant->traits.tuning.variant == decoded->traits.tuning.variant);
                    if (m == 'Y') {
                        const auto key = variant->traits.tuning.variant;
                        const auto direct = ARC::Hydro::Delivery::Resolve(key, "", renamed[0].get<std::string>(), false);
                        const auto fused = ARC::Hydro::Delivery::Resolve(key, "", "Mortar", true);
                        assert(direct && direct->mode != ARC::Hydro::Delivery::Mode::Fall);
                        assert(fused && fused->mode == ARC::Hydro::Delivery::Mode::Fall);
                        assert(fused->freezeGround == (key == "IceLance"));
                    } else {
                        const auto key = variant->traits.tuning.variant;
                        const auto direct = ARC::Portal::Delivery::Resolve(key, renamed[0].get<std::string>());
                        assert(direct && direct == ARC::Portal::Delivery::Resolve("", key));
                    }
                }
                if (m == 'B' || m == 'E' || m == 'H')
                    assert(decoded->traits.shapeMaterial == decoded->material && !decoded->material.empty());
                auto bad = json::parse(decoded->encoded);
                for (const auto& flags : {json::array(),json::array({"EnergyLeach","EnergyLeach"}),
                                          json::array({"Stun"}),json::array({"Lift"})}) {
                    bad[2]["shapeFlags"] = flags;
                    assert(!SpellCraft::Decode(bad.dump(),0));
                }
                bad[2]["shapeFlags"] = {"EnergyLeach"};
                assert(bool(SpellCraft::Decode(bad.dump(),0)) == (m == 'Q' || entry[5] == "Well" ||
                    entry[5] == "Mine" || entry[5] == "Turret" || entry[5] == "Drone"));
                bad[2]["shapeFlags"] = {"Forking"};
                assert(bool(SpellCraft::Decode(bad.dump(),0)) == (m == 'U' || m == 'b' || m == 'p' || m == 'm'));
                bad[2]["shapeFlags"] = {"EnergyLeach","Forking"};
                assert(bool(SpellCraft::Decode(bad.dump(),0)) == (entry[5] == "Mine"));
                bad[2]["shapeFlags"] = {"Forking","EnergyLeach"};
                assert(!SpellCraft::Decode(bad.dump(),0));
                bad[2].erase("shapeFlags");
                bad[2]["pattern"] = {"unknown", {"Flux"}};
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2].erase("pattern");
                bad[2]["mod"][0] = 2;
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2]["mod"][0] = 1;
                bad[2]["shape"] = "invalid";
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2]["shape"] = entry[5];
                bad[2]["tune"][0] = "unknown";
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2].erase("tune");
                assert(!SpellCraft::Decode(bad.dump(), 0));
            } else if (entry.size() == 5) {
                const auto& tune = decoded->traits.tuning;
                const auto& values = entry.at(4);
                assert(std::string(1,tune.mode) == values[0]);
                assert(std::abs(tune.extent * 100 - values[1].get<int>()) < .001f);
                assert(std::abs(tune.secondary * 100 - values[2].get<int>()) < .001f);
                if (tune.mode == 'B')
                    assert(tune.homing == values[3] && tune.burst == values[4] && tune.pierce == values[5]);
                auto bad = json::parse(decoded->encoded);
                bad[2]["tune"][1] = 151;
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2]["tune"][1] = 100;
                if (tune.mode == 'V') {
                    bad[2]["tune"][1] = 101;
                    assert(!SpellCraft::Decode(bad.dump(), 0));
                    bad[2]["tune"][1] = 100;
                }
                bad[2]["tune"][0] = "unknown";
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2]["tune"][0] = tune.mode == 'X' ? "F" : "X";
                assert(!SpellCraft::Decode(bad.dump(), 0));
                bad[2]["tune"] = values;
                bad[2].erase("pattern");
                assert(!SpellCraft::Decode(bad.dump(), 0));
            } else if (entry.size() > 3) {
                assert(json(decoded->spec.keywords) == entry.at(3));
                auto bad = json::parse(entry.at(0).get<std::string>());
                auto& delta = bad[2]["pattern"][2];
                const auto first = delta[0];
                delta.push_back(first);
                assert(!SpellCraft::Decode(bad.dump(), 0));
                delta = json::array({"Self"});
                assert(!SpellCraft::Decode(bad.dump(), 0));
            }
            assert(std::abs(decoded->cost - entry.at(2).get<float>()) < .01f);
            const auto restored = SpellCraft::Decode(decoded->encoded, forms.size());
            if (decoded->spec.delivery == "aimed") {
                const auto r = json::parse(entry.at(0).get<std::string>())[2]["record"];
                const auto projectile = json::parse(decoded->spec.projectile);
                assert(restored && restored->traits.motion==decoded->traits.motion &&
                    restored->traits.summon==decoded->traits.summon);
                if (input[2].contains("impactShape")) {
                    const auto& impact = input[2]["impactShape"];
                    const auto& t = restored->traits.tuning;
                    assert(t.projectileImpact && t.variant == impact[0].get<std::string>());
                    assert(std::abs(t.extent * 100 - impact[1].get<int>()) < .001f);
                    assert(std::abs(t.secondary * 100 - impact[2].get<int>()) < .001f);
                    assert(restored->traits.impactMaterial == input[2]["material"]);
                    assert(restored->traits.impactSchool == input[2]["school"]);
                    assert(ARC::KineticDelivery::Mode(t.variant) ? t.mode==ARC::KineticDelivery::Mode(t.variant) :
                           ARC::Angel::Delivery::Resolve(t.variant)!=ARC::Angel::Delivery::Kind::kNone ? t.mode=='Z' :
                        ARC::FieldDelivery::Resolve(t.variant)!=ARC::FieldDelivery::Kind::None ?
                        t.mode == (t.variant=="Amalgam" ? 'M' : 'Z') :
                        Sway::Resolve(t.variant)!=Sway::Kind::None ? t.mode=='Z' :
                        Device::Resolve(t.variant)!=Device::Kind::None ?
                        t.mode == (t.variant=="Turret" ? 'D' : t.variant=="Drone" ? 'd' : t.variant=="Mine" ? 'm' : 'Z') :
                        Wave::Resolve(t.variant)!=Wave::Kind::None ? t.mode == (t.variant == "Pulse" ? 'p' : 'b') :
                        Units::Find(t.variant) ? t.mode == (t.variant == "Lane" ? 'A' : 'Z') :
                        (t.variant == "RiftPair" || t.variant == "DimRift") ? t.mode == 'Z' :
                        t.mode == 'U' ? Abyss::Resolve(t.variant)!=Abyss::Kind::kNone :
                        t.mode == 'Q' ? TK::Resolve(t.variant)!=TK::Kind::kNone :
                        t.mode == 'P' ? ARC::Portal::Delivery::Resolve(t.variant,"").has_value() :
                        t.mode == 'Y' && ARC::Hydro::Delivery::Resolve(t.variant,"","",false));
                }
                if (input[2].contains("motion")) {
                    const auto& m=decoded->traits.motion;
                    assert(input[2]["motion"]==json::array({m.homing,m.pierces,m.orbit,m.bounces}));
                    assert(projectile.value("orbit",0)==m.orbit);
                    if (m.pierces) {
                        const auto hit=SpellCraft::Decode(decoded->traits.piercePayload,0);
                        assert(hit && hit->spec.delivery=="actor" && hit->spec.projectile.empty() &&
                            hit->spec.explosion.empty() && hit->follow.empty() && hit->traits.summon.empty() &&
                            !hit->traits.tuning.projectileImpact && !hit->traits.motion.Active() && hit->spec.effects.size()==decoded->spec.effects.size());
                    }
                }
                if (input[2].contains("summon"))
                    assert(SpellDB::FormRune(decoded->traits.summon)==input[2]["summon"]);
                assert(projectile["base"] == r[0] && projectile["speed"] == r[1] &&
                    projectile["reach"] == r[2] && projectile["gravity"] == r[3]);
                assert(decoded->traits.recordRadius == r[8] && decoded->traits.recordDamage == r[9]);
                if (r[4] == "") assert(decoded->spec.explosion.empty());
                else {
                    const auto blast = json::parse(decoded->spec.explosion);
                    assert(blast["base"] == r[4] && blast["spawnCount"] == r[5] && blast["spawnSpread"] == r[6]);
                    if (r[5] != 0) assert(blast["fragment"] == r[7]);
                    else assert(!blast.contains("fragment"));
                }
                assert(restored && restored->spec.projectile == decoded->spec.projectile &&
                    restored->spec.explosion == decoded->spec.explosion &&
                    restored->traits.recordDamage == decoded->traits.recordDamage &&
                    restored->traits.recordRadius == decoded->traits.recordRadius);
            }
            assert(restored && restored->traits.tuning.mode == decoded->traits.tuning.mode &&
                restored->follow == decoded->follow &&
                restored->traits.air.percent == decoded->traits.air.percent &&
                restored->traits.air.seconds == decoded->traits.air.seconds &&
                restored->traits.gravity.percent == decoded->traits.gravity.percent &&
                restored->traits.gravity.seconds == decoded->traits.gravity.seconds &&
                restored->traits.tuning.variant == decoded->traits.tuning.variant &&
                restored->traits.shapeMaterial == decoded->traits.shapeMaterial &&
                restored->spec.keywords == decoded->spec.keywords &&
                restored->spec.behaviorRune == decoded->spec.behaviorRune);
        }
        std::cout << recipes.size() << " editor recipes decoded and restored in reverse catalog order\n";
        return 0;
    }
    const auto raw = R"(["Healing weave",[],{"school":"Vitalics","material":"gel","delivery":"self","effects":[["MGEF_Mend",10,2]],"mod":[1,0,0,100,100],"when":null,"payload":null,"target":"actor"}])";
    // Neither fixture form carries Flux, and no profile modes are registered.
    auto standalone = json::parse(raw);
    standalone[2]["delivery"] = "touch";
    standalone[2]["shape"] = "E";
    standalone[2]["tune"] = {"E",120,95};
    const auto beam = SpellCraft::Decode(standalone.dump(), 9999);
    assert(beam && beam->spec.behaviorRune.empty() && beam->spec.spellEditorID.empty());
    assert(beam->traits.tuning.mode == 'E' && beam->traits.shapeMaterial == "gel");
    assert(beam->spec.keywords.back() == "Arc_Behavior_Flux");
    standalone[2]["shape"] = "Prism";
    standalone[2]["tune"] = {"Z",125,95};
    const auto prism = SpellCraft::Decode(standalone.dump(), 9999);
    standalone[2]["shape"] = "Glyph";
    const auto glyph = SpellCraft::Decode(standalone.dump(), 9999);
    assert(prism && glyph && prism->encoded != glyph->encoded);
    assert(prism->spec.keywords.back() == "Arc_Behavior_Prism");
    assert(glyph->spec.keywords.back() == "Arc_Behavior_Glyph");
    assert(prism->spec.behaviorRune.empty() && glyph->spec.behaviorRune.empty());
    const auto a = SpellCraft::Decode(raw, 0);
    const auto b = SpellCraft::Decode(raw, 1);
    const auto c = SpellCraft::Decode(raw, std::numeric_limits<std::size_t>::max());
    assert(a && b && c && a->encoded == b->encoded && a->encoded == c->encoded);
    assert(a->spec.spellEditorID.empty() && a->spec.rune == "craft:new");
    assert(std::ranges::find(a->spec.keywords, "Arc_Behavior_Self") != a->spec.keywords.end());
    assert(std::abs(a->cost - 10.4f) < .001f);
    assert(SpellCraft::IsScratchRecipe(raw));
    assert(SpellCraft::RecipeRune(raw) == "craft:new");
    assert(SpellCraft::RecipeRune("broken").empty());
    auto& forms = const_cast<std::vector<FormDef>&>(Config::Get().Forms());
    std::reverse(forms.begin(), forms.end());
    assert(SpellCraft::Decode(a->encoded, 0)->encoded == a->encoded);

    auto parts = json::parse(raw);
    parts[2]["delivery"] = "touch";
    auto patterned = parts;
    patterned[2]["pattern"] = {"Arc_Fire", {"NeedleShower","Pierce"}};
    auto mixed = SpellCraft::Decode(patterned.dump(), 1);
    assert(mixed && mixed->spec.behaviorRune == "Arc_Fire" && mixed->spec.spellEditorID.empty());
    assert(mixed->spec.effects.front().mgef == "MGEF_Mend" && mixed->spec.keywords.size() == 3);
    assert(mixed->cost >= 26.39f && SpellCraft::Decode(mixed->encoded, 0)->spec.behaviorRune == "Arc_Fire");
    patterned[2]["behavior"] = {"Flight","Pierce"};
    assert(!SpellCraft::Decode(patterned.dump(), 0));
    patterned[2].erase("behavior");
    patterned[2]["pattern"][1] = {"NeedleShower"};
    assert(!SpellCraft::Decode(patterned.dump(), 0));
    patterned[2]["pattern"][0] = "Unknown";
    assert(!SpellCraft::Decode(patterned.dump(), 0));
    parts[2]["behavior"] = {"NeedleShower","Pierce"};
    auto split = SpellCraft::Decode(parts.dump(), 0);
    assert(split && split->spec.spellEditorID.empty() && split->spec.effects[0].mgef == "MGEF_Mend");
    assert(split->spec.keywords.at(2) == "Arc_Behavior_Pierce" && std::abs(split->cost - 26.4f) < .001f);
    assert(SpellCraft::Decode(split->encoded, 1)->encoded == split->encoded);
    parts[2]["behavior"].push_back("Pierce");
    assert(!SpellCraft::Decode(parts.dump(), 0));
    parts[2]["behavior"] = {"NeedleShower","Pull"};
    assert(!SpellCraft::Decode(parts.dump(), 0));
    parts[2]["behavior"] = {"Unknown"};
    assert(!SpellCraft::Decode(parts.dump(), 0));
    static_assert(SpellCraft::BlastDamage(0,4,40)==40);
    static_assert(SpellCraft::BlastDamage(2,4,40)==25);
    static_assert(SpellCraft::BlastDamage(4,4,40)==10);
    static_assert(SpellCraft::BlastDamage(4.001f,4,40)==0);
    static_assert(SpellCraft::BlastDamage(0,0,40)==0);
    auto native = json::parse(raw);
    native[2]["delivery"]="aimed";
    native[2]["record"]={"Arc_Proj_A",30,40,100,"Arc_Expl_B",2,30,"Arc_Proj_A",4,40};
    assert(!SpellCraft::Decode(native.dump(),0));
    assert(SpellCraft::LoadComponents(R"({"version":1,"projectiles":{"Arc_Proj_A":"Test"},"explosions":{"Arc_Expl_B":"Test"}})"));
    auto aimed=SpellCraft::Decode(native.dump(),0);
    assert(aimed && aimed->traits.recordRadius==4 && aimed->traits.recordDamage==40);
    assert(json::parse(aimed->spec.explosion)["fragment"]=="Arc_Proj_A");
    assert(json::parse(aimed->spec.projectile)["speed"]==30);
    assert(SpellCraft::Decode(aimed->encoded,1)->encoded==aimed->encoded);
    assert(std::abs(aimed->cost - 41.6f)<.001f);
    for (const auto* key : {"Host","Well","Spirally","Liquid","Imbue","Dash","SlowTime","AngelSeraph","AngelCherub","AngelOphanim","HostOfChains","CatchProjectile","BurgeoningGrowth","Extract","Regrow","Amalgam"}) {
        auto shot = native;
        shot[2]["impactShape"] = {key,50,150};
        shot[2]["motion"] = {100,3,20,5};
        const auto cast = SpellCraft::Decode(shot.dump(),0);
        assert(cast && cast->traits.tuning.projectileImpact && cast->traits.tuning.variant == key);
        assert(cast->traits.impactSchool == shot[2]["school"] && cast->traits.impactCost > 0);
        assert(cast->spec.keywords == aimed->spec.keywords && cast->follow.empty());
        const auto pierced = SpellCraft::Decode(cast->traits.piercePayload,0);
        assert(pierced && !pierced->traits.tuning.projectileImpact && pierced->spec.projectile.empty());
        auto contact = json::parse(raw);
        contact[2]["impactShape"] = {key,100,100};
        assert(!SpellCraft::Decode(contact.dump(),0));
    }
    auto coat = native;
    coat[2].erase("motion");
    coat[2]["impactShape"] = {"Imbue",135,80};
    const auto coated = SpellCraft::Decode(coat.dump(),0);
    assert(coated && !coated->traits.motion.Active());
    const auto strike = SpellCraft::Decode(coated->traits.piercePayload,0);
    assert(strike && strike->spec.delivery=="actor" && strike->spec.projectile.empty());
    assert(strike->follow.empty() && strike->spec.explosion.empty() && strike->traits.piercePayload.empty());
    auto gate=native;
    gate[2]["impactShape"]={"RiftPair",150,125};
    auto pair=SpellCraft::Decode(gate.dump(),0);
    assert(pair && pair->traits.tuning.projectileImpact && pair->traits.tuning.variant=="RiftPair");
    assert(pair->spec.keywords==aimed->spec.keywords && pair->follow.empty());
    assert(std::abs(pair->cost-aimed->cost-135.f)<.001f);
    for (const auto& invalid : json::parse(R"([["SlowTime",100,151],["Fire",100,100],["Deluge",49,100],
        ["FlashFreeze",100,151],["WaterBolt",99.5,100],["RiftPair"],null])")) {
        gate[2]["impactShape"]=invalid;
        assert(!SpellCraft::Decode(gate.dump(),0));
    }
    auto touch=json::parse(raw);
    touch[2]["impactShape"]={"WaterJet",100,100};
    assert(!SpellCraft::Decode(touch.dump(),0));
    auto moving=native;
    moving[2]["motion"]={100,3,20,5};
    assert(SpellCraft::Decode(moving.dump(),0));
    for(int i=0;i<4;++i) {
        auto bad=moving;
        bad[2]["motion"][i]=moving[2]["motion"][i].get<int>()+1;
        assert(!SpellCraft::Decode(bad.dump(),0));
        bad[2]["motion"][i]=-1;
        assert(!SpellCraft::Decode(bad.dump(),0));
    }
    moving[2]["summon"]="Arc_Fire";
    assert(!SpellCraft::Decode(moving.dump(),0));
    moving[2].erase("summon");
    moving[2].erase("record");
    moving[2]["delivery"]="touch";
    assert(!SpellCraft::Decode(moving.dump(),0));
    for (int i=0; i<10; ++i) {
        auto broken=native;
        broken[2]["record"][i]=999;
        assert(!SpellCraft::Decode(broken.dump(),0));
    }
    native[2]["record"][4]="Arc_Expl_Missing";
    assert(!SpellCraft::Decode(native.dump(),0));
    auto carrier = json::parse(raw);
    carrier[2]["delivery"]="touch";
    carrier[2]["effects"]=json::array();
    assert(!SpellCraft::Decode(carrier.dump(),0));
    carrier[2]["cargo"]={50,3,1};
    auto filled=SpellCraft::Decode(carrier.dump(),0);
    assert(filled && filled->spec.effects.empty() && filled->traits.substance=="gel");
    assert(filled->traits.fill==50 && filled->traits.spillRadius==3 && std::abs(filled->cost-22)<.001);
    assert(SpellCraft::Decode(filled->encoded,1)->encoded==filled->encoded);
    for(int count=1;count<=24;++count) for(int fill=1;fill<=100;++fill){
        int total=0;
        for(int i=0;i<count;++i) total+=SpellCraft::PayloadShare(fill*100,count,i);
        assert(total==fill*100);
    }
    for(auto bad:{json{0,3,0},json{101,3,0},json{100,7,0},json{50,3,2}}){
        auto test=carrier;test[2]["cargo"]=bad;assert(!SpellCraft::Decode(test.dump(),0));
    }
    carrier[2]["flight"]={100,0,1};
    assert(!SpellCraft::Decode(carrier.dump(),0));
    carrier[2].erase("flight");
    carrier[2]["effects"]={{"MGEF_Mend",10,2}};
    assert(SpellCraft::Decode(carrier.dump(),0));
    std::cout<<"PASS 2400 material splits, carrier with and without effects, validation, reload"<<std::endl;
    auto fractional = json::parse(raw);
    fractional[2]["effects"][0][1] = 0.25;
    const auto low = SpellCraft::Decode(fractional.dump(), 0);
    assert(low && low->spec.effects[0].magnitude == 0.25f);
    assert(std::abs(low->cost - 5.33f) < .001f);
    assert(SpellCraft::Decode(low->encoded, 1)->spec.effects[0].magnitude == 0.25f);
    for (double mag : {210., 5000.25, 100000., 10000000.}) {
        fractional[2]["effects"][0][1] = mag;
        auto high = SpellCraft::Decode(fractional.dump(), 0);
        assert(high && high->spec.effects[0].magnitude == mag);
        auto restored = SpellCraft::Decode(high->encoded, 1);
        assert(restored && restored->spec.effects[0].magnitude == mag);
    }
    for (const double bad : {0.0, 0.001, -0.25, 10000000.001}) {
        fractional[2]["effects"][0][1] = bad;
        assert(!SpellCraft::Decode(fractional.dump(), 0));
    }

    auto custom = json::parse(raw);
    custom[2]["delivery"] = "touch";
    custom[2]["traits"] = {{"range", 175}, {"hitscan", 0}, {"containment", 100}, {"blast", {8, 8}}};
    custom[2]["mod"] = {6, 5, 100, 250, 300};
    const auto projectile = SpellCraft::Decode(custom.dump(), 0);
    assert(projectile && projectile->traits.rangePercent == 175 && projectile->traits.containment == 100);
    assert(projectile->traits.blastRadius == 8 && projectile->traits.blastTargets == 8);
    assert(std::abs(projectile->cost - 169.0f) < .001f);
    custom[2]["delivery"] = "actor";
    custom[2]["mod"] = {1, 0, 0, 100, 100};
    assert(!SpellCraft::Decode(custom.dump(), 0)); // reject projectile traits on actor delivery
    custom[2]["traits"]["range"] = 100;
    custom[2]["traits"]["containment"] = 0;
    custom[2]["traits"]["hitscan"] = 5;
    const auto hitscan = SpellCraft::Decode(custom.dump(), 0);
    assert(hitscan && hitscan->traits.hitscanRange == 5 && hitscan->cost > projectile->cost);
    auto reopened = SpellCraft::Decode(hitscan->encoded, 1);
    assert(reopened && reopened->traits.hitscanRange == 5 && reopened->cost == hitscan->cost);
    custom[2]["traits"]["blast"] = {9, 8};
    assert(!SpellCraft::Decode(custom.dump(), 0));
    custom[2]["traits"]["blast"] = {3, 0};
    assert(!SpellCraft::Decode(custom.dump(), 0));

    auto shards = json::parse(raw);
    shards[2]["delivery"] = "touch";
    shards[2]["traits"] = {{"range", 100}, {"hitscan", 0}, {"containment", 0}, {"blast", {4, 3}}, {"volley", 3}};
    const auto volley = SpellCraft::Decode(shards.dump(), 0);
    assert(volley && volley->traits.volley == 3);
    assert(std::abs(volley->cost - 48.4f) < .001f);
    for (int n = 2; n <= 4; ++n) {
        const auto profile = SpellCraft::Volley(6, n);
        assert(profile.count == 6 * n && profile.magnitude * n <= 1.0f);
        assert(profile.size < 1.0f && std::abs(profile.blastRadius * profile.blastRadius * n - 1) < .001f);
    }
    static_assert(SpellCraft::ReboundPower(1.0f, 0.82f) == 0.65f);
    static_assert(SpellCraft::ReboundPower(0.30f, 0.82f) == 0.20f);
    static_assert(SpellCraft::ReboundPower(0.05f, 0.82f) == 0.0f);
    static_assert(SpellCraft::KineticEnergy(40, 2200) == 4 * SpellCraft::KineticEnergy(10, 2200));
    static_assert(SpellCraft::KineticEnergy(10, 100) == 4 * SpellCraft::KineticEnergy(10, 50));
    auto flight = shards;
    flight[2]["flight"] = {50,75,2};
    assert(!SpellCraft::Decode(flight.dump(),0));
    flight[2]["traits"]["blast"] = nullptr;
    const auto curved = SpellCraft::Decode(flight.dump(),0);
    assert(curved && curved->traits.ricochets == 2 && curved->traits.spiral == 75);
    assert(std::abs(curved->cost - (18.4f * 2.3f + 16.0f)) < .001f);
    assert(SpellCraft::Decode(curved->encoded,1)->traits.spread == 50);
    flight[2]["traits"]["containment"] = 10;
    assert(!SpellCraft::Decode(flight.dump(),0));
    flight[2]["traits"]["containment"] = 0;
    for (auto invalid : {json{201,0,0},json{100,-1,0},json{100,0,4},json{100,0.5,1}}) {
        flight[2]["flight"] = invalid;
        assert(!SpellCraft::Decode(flight.dump(),0));
    }
    auto regression = json::parse(raw);
    regression[2]["delivery"] = "touch";
    regression[2]["effects"][0][1] = 40;
    regression[2]["mod"][0] = 4;
    const auto four = SpellCraft::Decode(regression.dump(),0);
    assert(four && std::abs(four->cost - 84.5f)<.001f && std::abs(four->heat - 1.675f)<.001f);
    shards[2]["traits"]["volley"] = 5;
    assert(!SpellCraft::Decode(shards.dump(), 0));
    shards[2]["traits"]["volley"] = 2;
    shards[2]["traits"]["hitscan"] = 25;
    shards[2]["delivery"] = "actor";
    assert(!SpellCraft::Decode(shards.dump(), 0));

    auto data = json::parse(raw);
    data[2]["delivery"] = "touch";
    data[2]["mod"] = {2, 1, 50, 150, 100};
    data[2]["when"] = {5, 10, 2, 25, 50};
    data[2]["payload"] = {"MGEF_Damage", 10, 0};
    const auto triggered = SpellCraft::Decode(data.dump(), 0);
    assert(triggered && triggered->count == 2 && triggered->bounces == 1);
    assert(triggered->trigger.repeats == 2 && triggered->trigger.capacity == 84);
    const auto child = SpellCraft::Decode(triggered->follow, 99);
    assert(child && child->spec.spellEditorID.empty() && child->spec.delivery == "actor");
    assert(child->spec.effects.size() == 1 && child->spec.effects[0].mgef == "MGEF_Damage");
    assert(child->trigger.kind == TriggerKind::kNone);

    const auto legacy = data;
    data[2]["payload"] = json::array({legacy[2]["payload"], {"MGEF_Mend", 10, 2}});
    const auto combined = SpellCraft::Decode(data.dump(), 0);
    assert(combined && combined->trigger.capacity == 90);
    assert(std::abs(combined->cost - triggered->cost - 10.4f * 2 * 1.15f) < .001f);
    const auto follow = SpellCraft::Decode(combined->follow, 99);
    assert(follow && follow->spec.effects.size() == 2 && follow->spec.effects[1].mgef == "MGEF_Mend");
    assert(follow->count == 1 && follow->trigger.kind == TriggerKind::kNone);
    data[2]["payload"][1][0] = "missing-effect";
    assert(!SpellCraft::Decode(data.dump(), 0));
    data[2]["payload"] = json::array();
    assert(!SpellCraft::Decode(data.dump(), 0));
    data[2]["payload"] = json::array({legacy[2]["payload"], legacy[2]["payload"],
                                     legacy[2]["payload"], legacy[2]["payload"]});
    assert(!SpellCraft::Decode(data.dump(), 0));
    data = legacy;

    data[2]["effects"][0][0] = "missing-effect";
    assert(!SpellCraft::Decode(data.dump(), 0));
    assert(SpellCraft::RecipeRune(data.dump()) == "craft:new"); // preserve invalid authored data
    data[2]["effects"][0][0] = "MGEF_Mend";
    data[2]["delivery"] = "self"; // the contact mods would be incompatible
    assert(!SpellCraft::Decode(data.dump(), 0));

    const auto preset = R"(["Preset",[["Arc_Fire",100,100]]])";
    assert(!SpellCraft::IsScratchRecipe(preset));
    assert(SpellCraft::RecipeRune(preset) == "Arc_Fire");
    assert(!SpellCraft::Decode(preset, 0)); // now Mend sits at index 0
    const auto old = SpellCraft::Decode(preset, 1);
    auto boosted = SpellCraft::Decode(R"(["Preset",[["Arc_Fire",10000,100]]])", 1);
    assert(boosted && boosted->cost == 1000);
    assert(!SpellCraft::Decode(R"(["Preset",[["Arc_Fire",100001,100]]])", 1));
    assert(!SpellCraft::Decode(R"(["Preset",[["Arc_Fire",100,201]]])", 1));
    assert(old && old->spec.spellEditorID == "Arc_Fire" && old->cost == 10);
    std::cout << "SpellCraftDecode: scratch identity, reordered catalog, costs, trigger child, validation and legacy preset passed\n";
}
