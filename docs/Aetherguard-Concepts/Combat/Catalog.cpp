#include "Combat.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <tuple>

namespace aetherguard
{
namespace
{
constexpr std::array inputNames{
    "high_punch", "low_punch", "high_kick", "low_kick", "high_guard", "low_guard", "chain"
};
constexpr std::array kindNames{"strike", "guard", "lunge"};
constexpr std::array conditionNames{"any", "hit", "blocked", "whiff", "arrival", "guarded"};
constexpr std::array sideNames{"left", "right"};
constexpr std::array slotNames{"fist","foot","primary","overlay"};
constexpr std::array gripNames{"auto","generic","knife","sword","impact","long"};

std::string_view Trim(std::string_view text)
{
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::vector<std::string_view> Fields(std::string_view text)
{
    std::vector<std::string_view> fields;
    for (;;) {
        const auto split = text.find('|');
        fields.push_back(Trim(text.substr(0, split)));
        if (split == std::string_view::npos) {
            return fields;
        }
        text.remove_prefix(split + 1);
    }
}

template<class T>
T Number(std::string_view text, T min, T max)
{
    T number{};
    const auto [end, result] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result != std::errc{} || end != text.data() + text.size() || !(number >= min && number <= max)) {
        throw std::runtime_error("invalid number: " + std::string(text));
    }
    return number;
}

template<class T, std::size_t N>
T Enum(const std::array<const char*,N>& names, std::string_view text)
{
    const auto found = std::find(names.begin(), names.end(), text);
    if (found == names.end()) {
        throw std::runtime_error("unknown value: " + std::string(text));
    }
    return static_cast<T>(found - names.begin());
}

std::string FoldPlugin(std::string_view name)
{
    std::string folded(name);
    for (char& c : folded) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        }
    }
    return folded;
}

bool IdPart(std::string_view text)
{
    return !text.empty() && text.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") == std::string_view::npos;
}

void OwnedId(std::string_view nameSpace, std::string_view value)
{
    if (!value.starts_with(nameSpace) || value.size() <= nameSpace.size() + 1 ||
        value[nameSpace.size()] != ':' || !IdPart(value.substr(nameSpace.size() + 1))) {
        throw std::runtime_error("record ID must be owned by pack: " + std::string(value));
    }
}

template<class T>
void Add(T& table, typename T::mapped_type record)
{
    const auto id = record.id;
    if (!table.emplace(id, std::move(record)).second) {
        throw std::runtime_error("duplicate ID: " + id);
    }
}

void Validate(const Catalog& data)
{
    for (const auto& [id, move] : data.moves) {
        if (move.cue.empty()) {
            throw std::runtime_error(id + ": missing animation cue");
        }
        if (move.kind == Kind::strike && (move.startup >= move.duration || move.reach <= 0 || move.value <= 0)) {
            throw std::runtime_error(id + ": invalid strike timing, reach or damage factor");
        }
        if (move.kind == Kind::lunge &&
            (move.duration <= 0 || move.value <= 0 || move.value >= move.reach || move.cooldown < move.duration)) {
            throw std::runtime_error(id + ": invalid lunge range, stop distance or timing");
        }
    }
    for (const auto& [id, style] : data.styles) {
        for (std::size_t i = 0; i < style.neutral.size(); ++i) {
            const auto input = static_cast<Input>(i);
            const Kind kind = input == Input::chain ? Kind::lunge :
                (input == Input::highGuard || input == Input::lowGuard ? Kind::guard : Kind::strike);
            const auto found = data.moves.find(style.neutral[i]);
            if (found == data.moves.end() || found->second.kind != kind) {
                throw std::runtime_error(id + ": incompatible neutral move for " + inputNames[i]);
            }
        }
    }
    for (const auto& [id, route] : data.routes) {
        const auto style = data.styles.find(route.style);
        const auto from = data.moves.find(route.from);
        const auto to = data.moves.find(route.to);
        if (style == data.styles.end() || from == data.moves.end() || to == data.moves.end()) {
            throw std::runtime_error(id + ": missing style or move reference");
        }
        if (route.when == Condition::arrival) {
            if (auto it=data.landingReturns.find(id); it!=data.landingReturns.end()) {
                const auto& link=it->second;
                if (to->second.kind!=Kind::strike || link.returnOpen<to->second.startup ||
                    link.returnOpen>link.returnClose || link.returnClose>=to->second.duration)
                    throw std::runtime_error(id+": invalid landing return window");
            }
            const auto index = static_cast<std::size_t>(route.input);
            bool isGuard = route.input == Input::highGuard || route.input == Input::lowGuard;
            if (from->second.kind != Kind::lunge || route.open != 0 || route.close != 0 ||
                route.input == Input::chain || (isGuard && style->second.neutral[index] != route.to) ||
                to->second.kind != (isGuard ? Kind::guard : Kind::strike)) {
                throw std::runtime_error(id + ": invalid lunge arrival route");
            }
        } else if (route.when == Condition::guarded) {
            const auto& neutral = style->second.neutral;
            const bool heldGuard = route.from == neutral[static_cast<std::size_t>(Input::highGuard)] ||
                                   route.from == neutral[static_cast<std::size_t>(Input::lowGuard)];
            if (!heldGuard || route.input >= Input::highGuard || to->second.kind != Kind::strike ||
                route.open > route.close) {
                throw std::runtime_error(id + ": invalid guard counter");
            }
        } else if (from->second.kind != Kind::strike || to->second.kind == Kind::guard ||
                   route.input == Input::highGuard || route.input == Input::lowGuard ||
                   (route.input == Input::chain) != (to->second.kind == Kind::lunge) ||
                   route.open > route.close || route.close >= from->second.duration) {
            throw std::runtime_error(id + ": invalid strike cancel window or destination");
        }
    }
    for (const auto& [id, link] : data.meleeLinks) {
        const auto move=data.moves.find(link.move);
        if (!data.styles.contains(link.style) || link.input>Input::lowKick ||
            move==data.moves.end() || move->second.kind!=Kind::strike ||
            link.returnOpen<move->second.startup || link.returnClose<link.returnOpen ||
            link.returnClose>=move->second.duration)
            throw std::runtime_error(id+": invalid melee link or return window");
    }
    for (const auto& [id, window] : data.guardCancels) {
        const auto it=data.moves.find(id);
        const auto [open,close]=window;
        if (it==data.moves.end() || it->second.kind!=Kind::strike || open>close ||
            close>=it->second.duration || (open<=it->second.startup && close>=it->second.startup))
            throw std::runtime_error(id + ": guard window must be before or after contact");
    }
    for (const auto& [id, mult] : data.costs) {
        if (!data.moves.contains(id) || data.moves.at(id).kind==Kind::guard)
            throw std::runtime_error(id + ": cost requires strike or lunge");
    }
    for (const auto& [id, row] : data.loadouts) {
        if (row.provider.empty() || (!row.local && row.key.empty()) ||
            (row.style != "native" && !(row.slot==Slot::primary && row.style=="inherit") &&
             !data.styles.contains(row.style))) {
            throw std::runtime_error(id + ": missing provider, record or style");
        }
    }
    for (const auto& [id, reaction] : data.reactions) {
        const auto it = data.moves.find(id);
        if (it == data.moves.end() || it->second.kind != Kind::strike ||
            reaction.minimum >= reaction.maximum || reaction.maximum > it->second.reach ||
            reaction.cue.empty() || !IdPart(reaction.cue)) {
            throw std::runtime_error(id + ": invalid reaction or missing strike");
        }
    }
    for (const auto& row : data.weapons) {
        if (!data.styles.contains(row.style)) {
            throw std::runtime_error(row.plugin + ": missing weapon style " + row.style);
        }
    }
}

void Read(Catalog& data, const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("could not open moveset pack");
    }
    std::string nameSpace;
    std::string line;
    int lineNumber = 0;
    try {
        while (std::getline(file, line)) {
            ++lineNumber;
            std::string_view text(line);
            if (lineNumber == 1 && text.starts_with("\xEF\xBB\xBF")) {
                text.remove_prefix(3);
            }
            text = Trim(text);
            if (text.empty() || text.starts_with('#')) {
                continue;
            }
            auto f = Fields(text);
            std::optional<Combination> gate;
            if (!nameSpace.empty() && path.extension()==".techniques") {
                if(f.size()<6 || f[0]!="require" || (f[5]!="route" && f[5]!="melee_link"))
                    throw std::runtime_error("expected equipment requirement and route or melee_link");
                gate=Combination{std::string(f[1]),std::string(f[2]),std::string(f[3]),std::string(f[4])};
                if(!gate->valid() || (gate->left=="*" && gate->right=="*" && gate->feet=="*" && gate->overlay=="*"))
                    throw std::runtime_error("invalid equipment requirement");
                f.erase(f.begin(),f.begin()+5);
            }
            if (nameSpace.empty()) {
                if (f.size() != 3 || f[0] != "pack" || f[1] != "1" || !IdPart(f[2])) {
                    throw std::runtime_error("expected pack|1|namespace");
                }
                nameSpace = f[2];
            } else if (f[0] == "move" && f.size() == 10) {
                OwnedId(nameSpace, f[1]);
                Add(data.moves, Move{std::string(f[1]), Enum<Kind>(kindNames, f[2]), std::string(f[3]),
                    Number<Time>(f[4],0,10000), Number<Time>(f[5],0,10000), Number<Time>(f[6],0,10000),
                    Number<float>(f[7],0,100), Number<float>(f[8],0,25), Number<Time>(f[9],0,60000)});
            } else if (f[0] == "style" && f.size() == 2 + inputCount) {
                OwnedId(nameSpace, f[1]);
                Style style{std::string(f[1]), {}};
                for (std::size_t i = 0; i < inputCount; ++i) {
                    style.neutral[i] = f[2+i];
                }
                Add(data.styles, std::move(style));
            } else if (f[0] == "route" && (f.size()==10 || f.size()==12)) {
                OwnedId(nameSpace, f[1]);
                Add(data.routes, Route{std::string(f[1]), std::string(f[2]), std::string(f[3]),
                    Enum<Input>(inputNames, f[4]), std::string(f[5]), Number<Time>(f[6],0,10000),
                    Number<Time>(f[7],0,10000), Enum<Condition>(conditionNames, f[8]), Number<int>(f[9],-1000,1000),gate});
                if (f.size()==12) {
                    const auto& route=data.routes.at(std::string(f[1]));
                    if (route.when!=Condition::arrival) throw std::runtime_error("return requires arrival");
                    Add(data.landingReturns,MeleeLink{route.id,route.style,route.input,route.to,0,
                        Number<Time>(f[10],0,10000),Number<Time>(f[11],0,10000),route.priority});
                }
            } else if (f[0]=="melee_link" && f.size()==9) {
                OwnedId(nameSpace,f[1]);
                Add(data.meleeLinks,MeleeLink{std::string(f[1]),std::string(f[2]),
                    Enum<Input>(inputNames,f[3]),std::string(f[4]),Number<Time>(f[5],1,1000),
                    Number<Time>(f[6],0,10000),Number<Time>(f[7],0,10000),Number<int>(f[8],-1000,1000),gate});
            } else if (f[0]=="guard_cancel" && f.size()==4) {
                OwnedId(nameSpace,f[1]);
                data.guardCancels.emplace(f[1],std::pair{Number<Time>(f[2],0,10000),Number<Time>(f[3],0,10000)});
            } else if (f[0] == "cost" && f.size()==3) {
                OwnedId(nameSpace,f[1]);
                if (!data.costs.emplace(f[1],Number<float>(f[2],0.05f,5.f)).second)
                    throw std::runtime_error("duplicate move cost");
            } else if (f[0] == "loadout" && (f.size()==8 || f.size()==9 || f.size()==11 || f.size()==13)) {
                OwnedId(nameSpace,f[1]);
                std::uint32_t local{};
                std::string key;
                if (f[3]=="dynamic") {
                    key=f[5];
                } else if (f[3]=="plugin" && f[5].starts_with("0x")) {
                    const auto hex=f[5].substr(2);
                    const auto [end,ec]=std::from_chars(hex.data(),hex.data()+hex.size(),local,16);
                    if (ec!=std::errc{} || end!=hex.data()+hex.size() || !local || local>0xffffff)
                        throw std::runtime_error("invalid loadout local form");
                } else throw std::runtime_error("expected dynamic key or plugin local ID");
                Loadout row{std::string(f[1]),Enum<Slot>(slotNames,f[2]),
                    std::string(f[4]),key,local,Enum<Side>(sideNames,f[6]),std::string(f[7])};
                if (f.size()>8) {
                    if (row.slot!=Slot::primary) throw std::runtime_error("grip requires primary");
                    row.grip=Enum<Grip>(gripNames,f[8]);
                }
                if (f.size()>=11) {
                    const auto event=[](std::string_view name) {
                        if (name=="-") return std::string{};
                        if (name.size()>96 || !IdPart(FoldPlugin(name)) || FoldPlugin(name).starts_with("aetherguard_"))
                            throw std::runtime_error("invalid external swing event");
                        return std::string(name);
                    };
                    row.opener=event(f[9]);
                    row.followUp=event(f[10]);
                }
                if (f.size()==13) {
                    row.timing.windup=Number<Time>(f[11],0,4000);
                    row.timing.buffer=Number<Time>(f[12],0,500);
                    if (row.timing.windup && row.timing.buffer>row.timing.windup)
                        throw std::runtime_error("input buffer exceeds swing windup");
                }
                Add(data.loadouts,std::move(row));
            } else if (f[0] == "reaction" && f.size() == 7) {
                OwnedId(nameSpace, f[1]);
                Add(data.reactions, Reaction{std::string(f[1]), std::string(f[2]),
                    Number<Time>(f[3],1,150), Number<float>(f[4],.3f,2.f),
                    Number<float>(f[5],.3f,2.f), Number<float>(f[6],.1f,2.f)});
            } else if (f[0] == "weapon" && f.size() == 5) {
                auto form = f[2];
                if (!form.starts_with("0x") || f[1].empty()) {
                    throw std::runtime_error("expected plugin name and 0x local FormID");
                }
                form.remove_prefix(2);
                std::uint32_t localForm{};
                const auto [end, ec] = std::from_chars(form.data(), form.data()+form.size(), localForm, 16);
                if (ec != std::errc{} || end != form.data()+form.size() || !localForm || localForm > 0xFFFFFF ||
                    data.FindWeapon(f[1], localForm)) {
                    throw std::runtime_error("invalid or duplicate local weapon FormID");
                }
                data.weapons.push_back({FoldPlugin(f[1]), localForm, std::string(f[3]), Enum<Side>(sideNames, f[4])});
            } else {
                throw std::runtime_error("unknown row or wrong number of fields");
            }
        }
        if (nameSpace.empty() || file.bad()) {
            throw std::runtime_error("empty or unreadable pack");
        }
        Validate(data);
    } catch (const std::exception& error) {
        throw std::runtime_error(path.filename().string() + ":" + std::to_string(lineNumber) + ": " + error.what());
    }
}
}

const Weapon* Catalog::FindWeapon(std::string_view plugin, std::uint32_t localForm) const
{
    const auto folded = FoldPlugin(plugin);
    const auto found = std::find_if(weapons.begin(), weapons.end(), [&](const Weapon& weapon) {
        return weapon.localForm == localForm && weapon.plugin == folded;
    });
    return found == weapons.end() ? nullptr : &*found;
}

Catalog Catalog::Load(const std::filesystem::path& directory)
{
    Catalog result;
    const auto base = directory / "aetherguard.aeg";
    Read(result, base);
    std::map<std::filesystem::path, std::string> addons;
    for (const auto& entry : std::filesystem::directory_iterator(directory)) {
        if (entry.is_regular_file() && entry.path() != base &&
            (entry.path().extension() == ".aeg" || entry.path().extension()==".techniques")) {
            addons.emplace(entry.path(), "");
        }
    }
    bool progress;
    do {
        progress = false;
        for (auto it = addons.begin(); it != addons.end();) {
            auto candidate = result;
            try {
                Read(candidate, it->first);
                result = std::move(candidate);
                it = addons.erase(it);
                progress = true;
            } catch (const std::runtime_error& error) {
                it->second = error.what();
                ++it;
            }
        }
    } while (progress && !addons.empty());
    for (const auto& [path, diagnostic] : addons) {
        result.diagnostics.push_back(diagnostic);
    }
    return result;
}
}
