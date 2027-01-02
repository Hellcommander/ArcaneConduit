#pragma once
#include "SpellGrid.h"
#include <optional>
#include <string>
#include <string_view>

namespace RE { class TESObjectWEAP; class Actor; }
namespace ARC::WeaponRunes
{
    void RegisterSave();
    RE::TESObjectWEAP* Weapon(bool left);
    bool IsCaster(RE::TESObjectWEAP* weapon);
    std::string Key(RE::TESObjectWEAP* weapon, bool duplicateLeft = false);
    bool Has(std::string_view key);
    void RefitSling(RE::TESObjectWEAP* oldWeapon,RE::TESObjectWEAP* replacement);
    std::string Action(std::string_view verb, std::string_view key);
    std::optional<Grid::LayoutSnapshot> Profile();
    Grid::CompiledSpell Compile(bool fusion = false);
    Grid::CompiledSpell Compile(const Grid::LayoutSnapshot& layout, bool fusion);
    float Capacity();
    bool IsLeft();
    float LeftPower();
    void SetLeftPower(float power);
    // Only an observed debit at the native fire handler is eligible.
    void NotePaidLeft(RE::TESObjectWEAP* weapon, unsigned count);
    RE::TESObjectWEAP* TakePaidLeft();
    void ClearShots();
    struct LeftScope {
        explicit LeftScope(RE::TESObjectWEAP* weapon);
        ~LeftScope();
        LeftScope(const LeftScope&) = delete;
        LeftScope& operator=(const LeftScope&) = delete;
    private:
        RE::TESObjectWEAP* previous;
        float previousPower;
    };
}
