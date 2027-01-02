#pragma once
#include <cmath>
#include <cstdint>
#include <optional>
#include "Bash.h"

namespace CombatShields {
struct ReturnEnergy {
    // Constant mass: kinetic energy scales with the square of speed.
    static constexpr float retained=.85f;
    // Use direct damage as the energy proxy. Explosive payloads stay intact.
    static constexpr float efficiency=.5f;
    float speed, damage, range, recovered;
    float remaining{INFINITY};
    static float capture(float hit) {
        return std::isfinite(hit) && hit>0 ? (hit-hit*retained)*efficiency : 0.f;
    }
    static ReturnEnergy afterImpact(float incoming,float hit,float limit,float traveled) {
        // Preserve both the original range limit and the live odometer.
        const float remaining=limit>0 ? (std::max)(0.f,limit-traveled) : INFINITY;
        const float recovered=capture(hit);
        if (std::isfinite(hit) && hit>0) hit*=retained;
        return {incoming*std::sqrt(retained),hit,limit,recovered,remaining};
    }
};

// Only the synchronous gate for this missile can use the sample. Never retain
// engine references or match a later hit by elapsed time or shooter alone.
class MissileScope {
    inline static thread_local const MissileScope* current{};
    const MissileScope* previous;
    std::uint32_t shooter;
    float damage;
    Bash::V position{},velocity{};
    float traveled{}, limit{};
    bool instant{};
public:
    explicit MissileScope(std::uint32_t owner=0,float hit=0,Bash::V p={},Bash::V v={},float distance=0,
                          bool hitscan=false,float range=0)
        : previous(current),shooter(owner),damage(hit),position(p),velocity(v),traveled(distance),
          limit(range),instant(hitscan) { current=this; }
    static bool hitscan() { return current && current->instant; }
    // Only after sample() confirms the owner. Some instant shots have not
    // advanced the engine odometer yet when the damage gate runs.
    static float remaining(float inbound) {
        if(!hitscan() || !std::isfinite(current->limit) || current->limit<=0 ||
           !std::isfinite(current->traveled) || current->traveled<0 || !std::isfinite(inbound)) return 0;
        return current->limit-(std::max)(inbound,current->traveled);
    }
    // Only called after matching the shooter on this synchronous update.
    static bool path(Bash::V chest,Bash::V& from,Bash::V& to,float* beginSeconds=nullptr,float* endSeconds=nullptr) {
        if(!current || current->instant)return false;
        const float speed=std::sqrt(current->velocity.norm2());
        if(!(speed>.001f && std::isfinite(speed) && std::isfinite(current->position.norm2())))return false;
        const auto dir=current->velocity*(1.f/speed);
        const float along=(chest-current->position).dot(dir);
        // A delayed hit may be behind the sample, but never before the
        // start of our history. Collapse that case instead of reversing flight.
        const float history=std::clamp(current->traveled,0.f,1.5f);
        if(beginSeconds) *beginSeconds=-history/speed;
        if(endSeconds) *endSeconds=along/speed;
        from=current->position-dir*history;
        to=along<=-history ? from : current->position+dir*along;
        return true;
    }
    ~MissileScope() { current=previous; }
    MissileScope(const MissileScope&)=delete;
    MissileScope& operator=(const MissileScope&)=delete;
    template<class Matches>
    static std::optional<float> sample(Matches matches) {
        if (!current || !current->shooter || !matches(current->shooter)) return std::nullopt;
        return current->damage;
    }
};
}
