#pragma once
#include <string_view>
#include <algorithm>
#include <cmath>

namespace ARC::ProjectileModifiers
{
    // Stable storage for DeliveryTuning::variant, including restored recipes.
    enum class Kind { None, Matrix, Chaos, Leach, Warp, Rune, Wild, Phase, Bloom, ClusterBomb, Hydra, Forking, Saw, LightningOrb, MagmaOrb, Flail, ElectricOrb, ElectricCharge, ReflectEnergy, Chain, Stun, Irradiate, DragonBreath, FlameLance, VineOrb, ColdSpiral, Groundburst, Mortar, Meteorite, LobbingGrenade, Splitter, ChaosBalls, NeedleShower, Twining, RatSwarm, Embed, Cluster, Portal };
    struct Entry {
        std::string_view name;
        Kind kind;
        int cost;
    };
    inline constexpr Entry entries[] = {
        {"GravityMatrix",Kind::Matrix,24}, {"DevouringChaos",Kind::Chaos,32},
        {"EnergyLeach",Kind::Leach,18}, {"Shrinkwarp",Kind::Warp,22},
        {"ChargedRunes",Kind::Rune,20}, {"Wildmagic",Kind::Wild,16},
        {"Shadowphase",Kind::Phase,18},
        {"Bloom",Kind::Bloom,18},
        {"ClusterBomb",Kind::ClusterBomb,24},
        {"Hydra",Kind::Hydra,36},
        {"Forking",Kind::Forking,22},
        {"Saw",Kind::Saw,18},
        {"LightningOrb",Kind::LightningOrb,26},
        {"MagmaOrb",Kind::MagmaOrb,28},
        {"Flail",Kind::Flail,20},
        {"ElectricOrb",Kind::ElectricOrb,24},
        {"ElectricCharge",Kind::ElectricCharge,28},
        {"ReflectEnergy",Kind::ReflectEnergy,22},
        {"Chain",Kind::Chain,24},
        {"Stun",Kind::Stun,14},
        {"Irradiate",Kind::Irradiate,16},
        {"DragonBreath",Kind::DragonBreath,22},
        {"FlameLance",Kind::FlameLance,20},
        {"VineOrb",Kind::VineOrb,26},
        {"ColdSpiral",Kind::ColdSpiral,30},
        {"Groundburst",Kind::Groundburst,18},
        {"Mortar",Kind::Mortar,24},
        {"Meteorite",Kind::Meteorite,32},
        {"LobbingGrenade",Kind::LobbingGrenade,18},
        {"Splitter",Kind::Splitter,22},
        {"ChaosBalls",Kind::ChaosBalls,30},
        {"NeedleShower",Kind::NeedleShower,26},
        {"Twining",Kind::Twining,24},
        {"RatSwarm",Kind::RatSwarm,28},
        {"Embed",Kind::Embed,16},
        {"Cluster",Kind::Cluster,20},
        {"Portal",Kind::Portal,42}
    };
    constexpr bool Branches(Kind k) {
        return k==Kind::Splitter || k==Kind::ChaosBalls || k==Kind::NeedleShower ||
               k==Kind::Twining || k==Kind::Cluster || k==Kind::ClusterBomb ||
               k==Kind::Hydra || k==Kind::Forking || k==Kind::ColdSpiral || k==Kind::Meteorite;
    }

    // One Twining companion, an even Splitter pattern, or a bounded spray.
    // Splitter uses its second control for distance rather than count.
    inline int Children(Kind k, unsigned count, float secondary) {
        if (k==Kind::Twining) return 1;
        if (k==Kind::Splitter) return count>=4 ? 4 : 2;
        return std::clamp(static_cast<int>(std::lround(count*secondary)),1,12);
    }

    // The preset period is one transition. Preserve its average frequency
    // while allowing a different fraction of the cycle to be solid.
    constexpr float PhaseSpan(float period, float duty, bool solid) {
        return 2.f * period * (solid ? duty : 1.f-duty);
    }

    constexpr const Entry* Find(std::string_view key) {
        for (const auto& entry : entries)
            if (entry.name == key) return &entry;
        return nullptr;
    }
}
