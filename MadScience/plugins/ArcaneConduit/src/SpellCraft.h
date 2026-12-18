#pragma once
#include "SpellDB.h"
#include "Config.h"
#include <optional>

namespace ARC::SpellCraft
{
    struct Traits
    {
        int rangePercent{100};
        int hitscanRange{};
        int blastRadius{};
        int recordRadius{}, recordDamage{};
        int blastTargets{};
        int containment{};
        int fill{}, spillRadius{}, carrierArt{};
        std::string substance, spillSchool;
        int volley{1};
        int spread{100}, spiral{}, ricochets{};
    };

    // Kinetic energy follows squared speed. Round down to runtime form steps.
    constexpr float ReboundPower(float power, float restitution)
    {
        return static_cast<int>(power * restitution * restitution * 20.0f) / 20.0f;
    }

    constexpr float KineticEnergy(float mass, float speed)
    {
        return 0.5f * mass * speed * speed;
    }

    constexpr float BlastDamage(float distance, float radius, float peak)
    {
        if (!(radius > 0 && peak > 0 && distance >= 0 && distance <= radius)) return 0;
        return peak * (1.0f - 0.75f * distance / radius);
    }

    // Integer allocation ensures that all emitters share a single cast budget.
    constexpr int PayloadShare(int total, int count, int index)
    {
        return total > 0 && count > 0 && index >= 0 && index < count ?
            total / count + (index < total % count ? 1 : 0) : 0;
    }

    struct VolleyProfile
    {
        int count;
        float magnitude, size, blastRadius;
    };

    [[nodiscard]] VolleyProfile Volley(int emitters, int multiplier);

    struct Recipe
    {
        SpellDB::FormSpec spec;
        Traits traits;
        float cost{};
        std::string encoded;
        std::string school, material, follow, followDelivery;
        int count{1}, bounces{}, seeking{}, speed{100}, scale{100};
        float heat{1.0f};
        TriggerDef trigger;
    };

    // The UI and templates carry stable ids and component settings.
    // Validate component choices and calculate costs in the DLL.
    // Extract stable recipe identity without resolving any loaded form.
    std::string RecipeRune(std::string_view text);
    // Scratch v1 is [name, [], component object]. It needs no preset.
    bool IsScratchRecipe(std::string_view text);
    std::optional<Recipe> Decode(std::string_view text, std::size_t index);
    bool LoadComponents(std::string_view document);
    std::string Catalog();
}
