#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>

namespace ARC::VenomCalling
{
    using ID = std::uint32_t;
    enum class Plant { ThornBloom, GasSpore, Witherbloom };

    constexpr int PlantLimit(int level)
    {
        return level > 0 ? std::min(5, 1 + level / 5) : 0;
    }

    constexpr unsigned Charges(Plant kind, int level)
    {
        if (level <= 0) return 0;
        switch (kind) {
        case Plant::ThornBloom: return 8u + level;
        case Plant::GasSpore: return 3u + level / 4;
        case Plant::Witherbloom: return 4u + level / 3;
        }
        return 0;
    }

    enum class Brood { Larva, Swarm, Serpent, Toad, Hulk };
    constexpr int Count(Brood kind, int rank) {
        if (rank<=0) return 0;
        switch (kind) {
        case Brood::Larva: return std::min(7,2+rank/4);
        case Brood::Serpent: return std::min(3,1+rank/8);
        case Brood::Swarm: case Brood::Toad: return std::min(4,1+rank/6);
        default: return 1;
        }
    }
    constexpr int Resistance(int rank) { return rank>0 ? std::min(75,10+3*rank) : 0; }
    constexpr int Shorten(int rank) { return std::clamp(rank*4,0,75); }
    constexpr int Pierce(int rank) { return std::clamp(rank*2,0,30); }
    constexpr float Mastery(int rank,bool personal) {
        return rank<=0 ? 1.f : 1.f+.01f*(personal ? 14+6*rank : 8*rank);
    }
    constexpr float PoisonFactor(int mastery,bool personal,int resist) {
        const int reduction=std::clamp(resist-Pierce(mastery),-40,100);
        return Mastery(mastery,personal)*(1.f-.01f*reduction);
    }
    constexpr float AcidFactor(int resist,int corrosion,bool branded) {
        return 1.f-.01f*std::clamp((branded ? resist*4/10 : resist)-std::clamp(corrosion,0,10),-10,100);
    }
    struct Candidate {
        ID actor;
        float metres;
        bool livingHostile;  // relative to the owner
        bool visible;
    };

    struct Attack {
        ID source, owner, trigger;
        Plant kind;
        int level;
        int clouds;  // one radial emission centred at source, regardless of trigger count
    };

    enum class Result { Missing, Idle, Rejected, Fired, Exhausted };

    // One roster per loaded world. The adapter owns references, payloads and the
    // attack timer. Call TryFire once per ready attack, never per nearby actor.
    class Sentries {
        struct Entry {
            ID owner;
            Plant kind;
            int level;
            unsigned left;
            bool firing{};
        };
        std::unordered_map<ID, std::shared_ptr<Entry>> live;

    public:
        bool Place(ID source, ID owner, Plant kind, int level)
        {
            const auto shots = Charges(kind, level);
            if (!source || !owner || source == owner || !shots) return false;
            const auto count = std::count_if(live.begin(), live.end(),
                [owner](const auto& pair) { return pair.second->owner == owner; });
            if (count >= PlantLimit(level)) return false;
            return live.emplace(source, std::make_shared<Entry>(Entry{owner, kind, level, shots})).second;
        }

        void Remove(ID source) { live.erase(source); }
        void RemoveOwner(ID owner)
        {
            std::erase_if(live, [owner](const auto& pair) { return pair.second->owner == owner; });
        }
        void Clear() { live.clear(); }

        // Dispatch returns true once a bolt or ring is launched, even if it misses.
        // A hit may synchronously dismiss the plant or replace it under the same ID.
        template<class Dispatch>
        Result TryFire(ID source, float range, std::span<const Candidate> nearby, Dispatch dispatch)
        {
            auto it = live.find(source);
            if (it == live.end()) return Result::Missing;
            const auto current = it->second;
            auto& plant = *current;
            if (plant.firing || !std::isfinite(range) || range <= 0) return Result::Idle;
            ID target{};
            float best = range;
            for (const auto& c : nearby) {
                if (!c.actor || c.actor == plant.owner || c.actor == source ||
                    !c.livingHostile || !c.visible || !std::isfinite(c.metres) ||
                    c.metres < 0 || c.metres > best) continue;
                if (c.metres == best && target && c.actor >= target) continue;
                best = c.metres;
                target = c.actor;
            }
            if (!target) return Result::Idle;
            const int clouds = plant.kind == Plant::GasSpore ? std::min(10, 3 + plant.level / 4) : 0;
            plant.firing = true;
            struct Reset { bool& flag; ~Reset() { flag = false; } } reset{plant.firing};
            const bool launched = dispatch(Attack{source, plant.owner, target, plant.kind, plant.level, clouds});
            const auto after = live.find(source);
            if (after == live.end() || after->second != current) return Result::Missing;
            if (!launched) return Result::Rejected;
            if (--plant.left) return Result::Fired;
            Remove(source);
            return Result::Exhausted;
        }
    };
}
