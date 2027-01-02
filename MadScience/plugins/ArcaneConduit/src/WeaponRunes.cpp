#include "WeaponRunes.h"
#include "Templates.h"
#include "DualCast.h"
#include "Conduit.h"
#include "ConduitClone.h"
#include "Config.h"
#include "Targeting.h"
#include "Essence.h"
#include "SaveSidecar.h"
#include "VirtualIds.h"
#include "DynamicForms.h"
#include <format>
#include "Util/FormLookup.h"
#include "../../DualWield/src/DualWield.h"
#include "RE/A/Actor.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESObjectWEAP.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <deque>
#include <map>
#include <mutex>

namespace ARC::WeaponRunes
{
    namespace {
        std::mutex lock;
        std::map<std::string, std::string> bindings;
        std::map<std::string, Grid::LayoutSnapshot> decoded;
        struct Shot { RE::TESFormID id; std::chrono::steady_clock::time_point at; };
        std::deque<Shot> paidLeft;
        thread_local RE::TESObjectWEAP* scopedLeft = nullptr;
        thread_local float scopedPower = 1.f;
        std::string Normal(std::string_view key) {
            std::string result(key);
            std::ranges::transform(result, result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return result;
        }
    }

    void RegisterSave() {
        static bool registered = false;
        if (registered) return;
        registered = true;
        SFCF::SaveSidecar::Register("arcaneWeaponRunes",
            []() -> nlohmann::json {
                std::scoped_lock guard(lock);
                return bindings;
            },
            [](const nlohmann::json* data) {
                std::scoped_lock guard(lock);
                bindings.clear();
                decoded.clear();
                paidLeft.clear();
                if (!data || !data->is_object()) return;
                for (auto it = data->begin(); it != data->end(); ++it)
                    if (it.value().is_string()) bindings.emplace(Normal(it.key()), it.value().get<std::string>());
            });
    }

    RE::TESObjectWEAP* Weapon(bool left) {
        if (left && scopedLeft) return scopedLeft;
        auto* player = RE::PlayerCharacter::GetSingleton();
        if (!player) return nullptr;
        RE::TESObjectWEAP* found = nullptr;
        player->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
            auto* weapon = item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
            if (weapon && item.IsEquipped() && (DW::Native::HandOf(item.flags.underlying()) == 1) == left) {
                found = weapon;
                return RE::BSContainer::ForEachResult::kStop;
            }
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return found;
    }

    bool IsCaster(RE::TESObjectWEAP* weapon) {
        // The original Conduit has the workbench association, but no
        // KW_MagitechCaster. Retyping replaces Anim* slots only, so the
        // association survives on a crafted pistol and after reload.
        return weapon && (weapon->HasKeywordString(Targeting::kMagitechCasterKeyword) ||
            weapon->HasKeywordString("ma_ARC7") || weapon->HasKeywordString("ma_Arc_Conduit") ||
            weapon == SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(Config::Get().ConduitWeapon()));
    }

    std::string Key(RE::TESObjectWEAP* weapon, bool duplicateLeft) {
        if (!weapon) return {};
        auto key = SFCF::VirtualIds::NameString(weapon->GetFormID());
        // Created forms retain their runtime ID in the exact-save DynamicForms
        // sidecar. VirtualIds intentionally returns empty for 0xFF forms.
        if (key.empty() && SFCF::DynamicForms::IsDynamic(weapon))
            key = std::format("dynamic:{:08X}", weapon->GetFormID());
        if (key.empty()) return {};
        if (duplicateLeft) key += "|left";
        return Normal(key);
    }

    void RefitSling(RE::TESObjectWEAP* oldWeapon,RE::TESObjectWEAP* replacement) {
        if (!oldWeapon || !replacement || !replacement->HasKeywordString("ma_ARC7")) return;
        for (bool left:{false,true}) {
            auto from=Key(oldWeapon,left),to=Key(replacement,left);
            if (from.empty() || to.empty() || from==to) continue;
            std::scoped_lock guard(lock);
            if (auto it=bindings.find(from); it!=bindings.end()) {
                bindings[to]=it->second;
                decoded.erase(to);
            }
        }
    }

    bool Has(std::string_view key) {
        std::scoped_lock guard(lock);
        return bindings.contains(Normal(key));
    }

    std::string Action(std::string_view verb, std::string_view key) {
        if (key.empty()) return "No weapon selected.";
        const auto id = Normal(key);
        if (verb == "runesave") {
            auto snapshot = Grid::ExportLayout();
            auto encoded = Templates::EncodeLayout(snapshot, "weapon");
            if (encoded.empty()) return "Could not save the spell grid.";
            std::scoped_lock guard(lock);
            bindings[id] = std::move(encoded);
            decoded[id] = std::move(snapshot);
            return {};
        }
        if (verb == "runeclear") {
            std::scoped_lock guard(lock);
            bindings.erase(id);
            decoded.erase(id);
            return {};
        }
        if (verb == "runeload") {
            std::string encoded;
            {
                std::scoped_lock guard(lock);
                auto it = bindings.find(id);
                if (it == bindings.end()) return "This weapon has no saved runes.";
                encoded = it->second;
            }
            Grid::LayoutSnapshot layout;
            auto result = Templates::DecodeKit(encoded, layout);
            if (!result.ok) return result.error;
            result = Templates::ApplyLayout(layout);
            return result.ok ? std::string{} : result.error;
        }
        return "Unknown rune action.";
    }

    bool IsLeft() { return scopedLeft != nullptr; }
    float LeftPower() { return scopedPower; }
    void SetLeftPower(float power) { scopedPower = std::clamp(power, 0.f, 1.f); }

    std::optional<Grid::LayoutSnapshot> Profile() {
        auto* weapon = Weapon(IsLeft());
        auto key = Key(weapon, IsLeft() && (weapon == Weapon(false) || Has(Key(weapon, true))));
        if (key.empty()) return {};
        std::string encoded;
        {
            std::scoped_lock guard(lock);
            auto cached = decoded.find(key);
            if (cached != decoded.end()) return cached->second;
            auto it = bindings.find(key);
            if (it == bindings.end()) return {};
            encoded = it->second;
        }
        Grid::LayoutSnapshot layout;
        if (!Templates::DecodeKit(encoded, layout).ok) {
            // A bad assignment must refuse the cast, never use another gun's layout.
            return Grid::LayoutSnapshot{};
        }
        {
            std::scoped_lock guard(lock);
            auto it = bindings.find(key);
            if (it != bindings.end() && it->second == encoded) decoded[key] = layout;
        }
        return layout;
    }

    Grid::CompiledSpell Compile(const Grid::LayoutSnapshot& layout, bool fusion) {
        auto primary = Grid::CompileLayoutBank(layout, layout.activeBank);
        if (!fusion || !primary.valid || layout.activeBank >= Grid::kBankCount) return primary;
        const auto stored = layout.storedBank;
        if (stored >= Grid::kBankCount || stored == layout.activeBank) {
            primary.valid = false;
            primary.error = "No distinct fusion partner in this weapon's layout";
            return primary;
        }
        auto a = layout.banks[layout.activeBank], b = layout.banks[stored];
        a.insert(a.end(), layout.relays[layout.activeBank].begin(), layout.relays[layout.activeBank].end());
        b.insert(b.end(), layout.relays[stored].begin(), layout.relays[stored].end());
        return DualCast::Mutate(primary, Grid::CompileLayoutBank(layout, stored), a, b);
    }

    Grid::CompiledSpell Compile(bool fusion) {
        if (auto profile = Profile()) return Compile(*profile, fusion);
        return fusion ? DualCast::Mutate() : Grid::Compile();
    }

    float Capacity() {
        const auto& cfg = Config::Get();
        auto* weapon = Weapon(IsLeft());
        if (weapon && !cfg.PlayerRankOverride()) {
            if (const auto capacity = ConduitClone::CapacityOf(weapon); capacity > 0.f) return capacity;
            if (const auto rank = ConduitClone::RankOf(weapon); rank > 0)
                return cfg.CapacityForRank(std::min(rank, cfg.MaxRank()));
        }
        if (!weapon) return Conduit::Capacity();
        if (const auto overrideRank = cfg.PlayerRankOverride(); overrideRank != 0)
            return cfg.CapacityForRank(std::min(overrideRank, cfg.MaxRank()));
        auto* player = Essence::PlayerActor();
        auto* av = SFCF::Forms::ByEditorID<RE::ActorValueInfo>(cfg.RankActorValue());
        const float raw = player && av ? player->GetActorValue(*av) : 1.f;
        const auto rank = std::isfinite(raw) ? static_cast<unsigned>(std::clamp(raw, 1.f, static_cast<float>(std::max(1u, cfg.MaxRank())))) : 1u;
        return cfg.CapacityForRank(rank);
    }

    void NotePaidLeft(RE::TESObjectWEAP* weapon, unsigned count) {
        if (!IsCaster(weapon) || weapon->HasKeywordString("ma_ARC7")) return;
        std::scoped_lock guard(lock);
        const auto now = std::chrono::steady_clock::now();
        for (unsigned i = 0; i < count && i < 16; ++i) paidLeft.push_back({weapon->GetFormID(), now});
        while (paidLeft.size() > 32) paidLeft.pop_front();
    }

    RE::TESObjectWEAP* TakePaidLeft() {
        std::scoped_lock guard(lock);
        const auto now = std::chrono::steady_clock::now();
        while (!paidLeft.empty()) {
            const auto shot = paidLeft.front();
            paidLeft.pop_front();
            if (now - shot.at > std::chrono::milliseconds(250)) continue;
            auto* form = RE::TESForm::LookupByID(shot.id);
            if (form) return form->As<RE::TESObjectWEAP>();
        }
        return nullptr;
    }

    void ClearShots() { std::scoped_lock guard(lock); paidLeft.clear(); }
    LeftScope::LeftScope(RE::TESObjectWEAP* weapon) : previous(scopedLeft), previousPower(scopedPower) { scopedLeft = weapon; scopedPower = 1.f; }
    LeftScope::~LeftScope() { scopedLeft = previous; scopedPower = previousPower; }
}

