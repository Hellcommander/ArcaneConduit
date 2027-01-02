#pragma once
#include "Combat.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace aetherguard
{
struct WeaponStats
{
    float damage{18}, oxygen{40}, reach{1};
    float kg{1};
};

// Hit dispatch may run off the gameplay thread. Copy IDs only and validate
// against the actor's currently equipped primary on the next gameplay tick.
struct WeaponContact
{
    std::uint32_t actor{},target{},weapon{};
    bool Matches(std::uint32_t owner,std::uint32_t primary,std::uint32_t opponent,bool ranged) const
    {
        return !ranged && actor && actor==owner && weapon && weapon==primary &&
               target && target!=actor && (!opponent || target==opponent);
    }
};

inline bool FootInput(Input i) { return i==Input::highKick || i==Input::lowKick; }

inline float Slice(float total,Time from,Time to,Time duration)
{
    if (duration<=0 || to<=from) return 0.f;
    const auto elapsed=std::clamp<Time>(to,0,duration)-std::clamp<Time>(from,0,duration);
    return static_cast<float>(double(total)*double(elapsed)/double(duration));
}

struct Gear
{
    std::optional<WeaponStats> fists[2], feet[2];
    bool overlay{}, primary{}, ranged{};
    bool leftPrimary{};
    Grip grip{Grip::generic};
    const Loadout* primaryRule{}; // immutable row in the loaded catalog
    const char* SwingEvent(Swing swing) const
    {
        if (!primary || ranged) return nullptr;
        const bool opener=swing==Swing::opener;
        if (!primaryRule) return opener ? "MeleeAttack01" : "MeleeAttack02";
        const auto& name=opener ? primaryRule->opener : primaryRule->followUp;
        return name.empty() ? nullptr : name.c_str();
    }
    bool HandsBusy() const { return ranged || grip==Grip::longWeapon; }
    bool Paired(Side lead) const
    {
        const bool right=lead==Side::right;
        return primary && !HandsBusy() && right==leftPrimary && fists[right] && !fists[!right];
    }
    // Indices into the equipped L/R fists, L/R feet, primary and overlay.
    // A primary supplies a style preference but never unlocks a kit.
    int LeadIndex() const
    {
        if (primary && fists[!leftPrimary]) return -1; // weapon and fist claim the same hand
        if (leftPrimary && !Paired(Side::right)) return -1;
        if (fists[1]) return 1;
        if (fists[0] && !HandsBusy()) return 0;
        if (feet[1]) return 3;
        if (feet[0]) return 2;
        return overlay ? 5 : -1;
    }
    bool WeaponGuard() const { return primary && !ranged && LeadIndex()>=2; }
    std::optional<WeaponStats> Source(Side side,Input input) const
    {
        const int i=side==Side::right;
        if (!FootInput(input)) return HandsBusy() || (primary && !Paired(side)) ? std::nullopt : fists[i];
        if (feet[i]) return feet[i];
        // Preserve bare kicks for an equipped fist kit. Never borrow hand mods.
        if (overlay || (!HandsBusy() && fists[i])) return WeaponStats{};
        return {};
    }
};

// Snapshot the move's rate, never the actor's balance. Only elapsed slices
// are sent to the game, including when starting on an empty oxygen bar.
inline std::optional<WeaponStats> Price(WeaponStats value,float power,float cost)
{
    value.damage*=power;
    value.oxygen*=cost;
    if (!std::isfinite(value.damage) || value.damage<=0 || !std::isfinite(value.oxygen) ||
        value.oxygen<0) return {};
    if (!(value.reach>=.3f && value.reach<=3.f)) value.reach=1;
    return value;
}

// The native handler also emits player-only feedback. Mirror its meter
// allocation for NPCs without touching the player or maintaining a shadow bar.
struct ExertionMeters
{
    float oxygen, co2, oxygenMax, health, healthMax;
};

struct ExertionRules
{
    float co2PerOxygen, healthPerOxygen, minHealthFraction;
};

struct MeterChange
{
    float oxygenUsed;
    float co2Added;
    float healthLost;
};

template<class Modifier=std::identity>
inline std::optional<MeterChange> ActorExertion(float amount,ExertionMeters actor,
                                               ExertionRules rules,Modifier modify={})
{
    for (float v : {amount,actor.oxygen,actor.co2,actor.oxygenMax,actor.health,actor.healthMax,
                    rules.co2PerOxygen,rules.healthPerOxygen,rules.minHealthFraction})
        if (!std::isfinite(v)) return {};
    if (amount<0 || rules.co2PerOxygen<0 || rules.healthPerOxygen<0 ||
        actor.oxygenMax<=0 || actor.healthMax<=0) return {};

    const float available=std::max(0.f,actor.oxygen);
    const float used=std::min(amount,available);
    const float room=std::max(0.f,actor.oxygenMax-std::max(0.f,actor.co2));
    const float demand=(amount-used)*rules.co2PerOxygen;
    const float added=std::min(room,demand);
    // Convert only the excess back to oxygen units. An exact fill costs no HP.
    const float overflow=demand>room ? (demand-room)/rules.co2PerOxygen : 0.f;
    const float floor=actor.healthMax*std::clamp(rules.minHealthFraction,0.f,1.f);
    const float margin=std::max(0.f,actor.health-floor);
    const float loss=std::min(margin,overflow*rules.healthPerOxygen);
    if (!std::isfinite(demand)) return {};

    // Apply ModOxygenUse once per positive delta, then enforce each bound
    // even when a perk increases costs or the actor is already below the floor.
    const auto adjusted=[&](float value,float limit) {
        if (value<=0) return 0.f;
        const float result=modify(value);
        return std::isfinite(result) ? std::clamp(result,0.f,limit) : value;
    };
    return MeterChange{adjusted(used,available),adjusted(added,room),adjusted(loss,margin)};
}

inline std::string NextStyle(const Catalog& db, std::string_view current)
{
    if (current=="native") return "aetherguard:default";
    auto it=current=="aetherguard:default" ? db.styles.begin() : db.styles.upper_bound(current);
    if (it!=db.styles.end() && it->first=="aetherguard:default") ++it;
    return it==db.styles.end() ? "native" : it->first;
}

inline std::string ChoiceKey(std::string_view actor,std::string_view weapon)
{
    if (actor.empty() || weapon.empty()) return {};
    if (actor=="player") return std::string(weapon); // existing sidecar keys
    return std::to_string(actor.size())+"/"+std::string(actor)+"/"+std::string(weapon);
}
}
