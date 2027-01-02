// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// The canonical Starfield arithmetic is shared directly, never copied.
#include "EssencePool.h"
#include "EssenceDefaults.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace ACport {
namespace Pool = ARC::Essence::Pool;
struct State {
    float current = Defaults::Base, max = Defaults::Base, gearCost = 0, regen = Defaults::Base * Defaults::RegenPct, delay = Defaults::Delay, cooldown = 0;
    std::array<float,2> held{};
    std::array<bool,2> charging{};
};
class Essence {
    std::mutex mutex;
    std::unordered_map<std::uint32_t, State> actors;
    static bool valid(float n) { return std::isfinite(n) && n >= 0; }
    static float rate(const State& s) { return s.cooldown > 0 || s.charging[0] || s.charging[1] ? 0.f : s.regen; }
    static bool slotOK(int slot) { return slot >= 0 && slot < 2; }
    static float cost(const State& s, float nominal) { return Pool::SpellCost(nominal,s.gearCost); }
public:
    // Caller must assign a nonzero, unique key scoped to the *current save*;
    // not a weapon, hand, item, or truncated engine handle.
    bool Configure(std::uint32_t key, int rank, float bonus, float gearCapacity, float gearRegen,
                   float gearDelay, float gearCost, bool inCombat) {
        if (!key || rank < 1 || rank > 10000 || !valid(bonus) || bonus > 10000000 || !valid(gearCapacity) ||
            !valid(gearRegen) || !valid(gearDelay) || !valid(gearCost)) return false;
        std::lock_guard guard(mutex);
        auto [it, fresh] = actors.try_emplace(key);
        auto& s = it->second;
        s.max = Pool::Ceiling(Defaults::Base, Defaults::PerRank, static_cast<std::uint32_t>(rank),
            bonus + Pool::GearBonus(gearCapacity, Pool::kGearCapacityMax), true);
        s.current = fresh ? s.max : Pool::Bound(s.current,s.max);
        s.gearCost = Pool::GearBonus(gearCost,Pool::kGearCostReductionMax);
        s.regen = s.max * Defaults::RegenPct * Pool::GearRegen(1.f,gearRegen) * (inCombat ? Defaults::CombatMult : 1.f);
        s.delay = Defaults::Delay*(1.f-Pool::GearBonus(gearDelay,Pool::kGearDelayMax));
        return true;
    }
    float Get(std::uint32_t key) { std::lock_guard g(mutex); auto i=actors.find(key); return i==actors.end()?0:i->second.current; }
    float Max(std::uint32_t key) { std::lock_guard g(mutex); auto i=actors.find(key); return i==actors.end()?0:i->second.max; }
    float Percent(std::uint32_t key) { std::lock_guard g(mutex); auto i=actors.find(key); return i==actors.end()||i->second.max<=0?0:i->second.current/i->second.max; }
    float Rate(std::uint32_t key) { std::lock_guard g(mutex); auto i=actors.find(key); return i==actors.end()?0:rate(i->second); }
    float Tick(std::uint32_t key, float seconds) {
        std::lock_guard g(mutex); auto i=actors.find(key); if(i==actors.end()) return 0;
        auto& s=i->second; if(!valid(seconds)) return s.current;
        // Use a bounded simulation step; caller owns the clock and must not tick once per gun.
        seconds=std::min(seconds, 60.f);
        float active=std::max(0.f,seconds-s.cooldown);
        s.cooldown=std::max(0.f,s.cooldown-seconds);
        if (!s.charging[0] && !s.charging[1]) s.current=Pool::Bound(s.current+active*s.regen,s.max);
        return s.current;
    }
    bool Spend(std::uint32_t key,float nominal) {
        std::lock_guard g(mutex); auto i=actors.find(key); if(i==actors.end()||!valid(nominal)) return false;
        auto& s=i->second; float remaining;
        if(!Pool::TryDebit(s.current,cost(s,nominal),remaining)) return false;
        s.current=remaining; if(nominal>0) s.cooldown=s.delay; return true;
    }
    void Drain(std::uint32_t key,float nominal) {
        std::lock_guard g(mutex); auto i=actors.find(key); if(i==actors.end()||!valid(nominal)) return;
        auto& s=i->second; s.current=Pool::Bound(s.current-nominal,s.max); if(nominal>0) s.cooldown=s.delay;
    }
    void Refill(std::uint32_t key) {
        std::lock_guard g(mutex); auto i=actors.find(key); if(i==actors.end()) return;
        auto& s=i->second; if(!s.charging[0]&&!s.charging[1]) s.current=s.max;
    }
    bool Begin(std::uint32_t key,int slot,float nominal) {
        std::lock_guard g(mutex); auto i=actors.find(key);
        if(i==actors.end()||!slotOK(slot)||!valid(nominal)) return false;
        auto& s=i->second; if(s.charging[slot]) return false;
        float amount=cost(s,nominal), remaining;
        if(!Pool::TryDebit(s.current,amount,remaining)) return false;
        s.current=remaining; s.held[slot]=amount; s.charging[slot]=true; return true;
    }
    bool Commit(std::uint32_t key,int slot) {
        std::lock_guard g(mutex); auto i=actors.find(key);
        if(i==actors.end()||!slotOK(slot)||!i->second.charging[slot]) return false;
        auto& s=i->second; s.charging[slot]=false; s.held[slot]=0; s.cooldown=s.delay; return true;
    }
    bool Cancel(std::uint32_t key,int slot) {
        std::lock_guard g(mutex); auto i=actors.find(key);
        if(i==actors.end()||!slotOK(slot)||!i->second.charging[slot]) return false;
        auto& s=i->second; s.current=Pool::Bound(s.current+s.held[slot],s.max);
        s.charging[slot]=false; s.held[slot]=0; return true;
    }
    void Forget(std::uint32_t key) { std::lock_guard g(mutex); actors.erase(key); }
    void Reset() { std::lock_guard g(mutex); actors.clear(); }
};
inline Essence essence;
}
