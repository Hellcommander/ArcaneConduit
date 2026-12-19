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
    static float capture(float hit) {
        return std::isfinite(hit) && hit>0 ? (hit-hit*retained)*efficiency : 0.f;
    }
    static ReturnEnergy afterImpact(float incoming,float hit,float limit,float traveled) {
        // Preserve both the original range limit and the live odometer.
        (void)traveled;
        const float recovered=capture(hit);
        if (std::isfinite(hit) && hit>0) hit*=retained;
        return {incoming*std::sqrt(retained),hit,limit,recovered};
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
    float traveled{};
public:
    explicit MissileScope(std::uint32_t owner=0,float hit=0,Bash::V p={},Bash::V v={},float distance=0)
        : previous(current),shooter(owner),damage(hit),position(p),velocity(v),traveled(distance) { current=this; }
    // Only called after matching the shooter on this synchronous update.
    static bool path(Bash::V chest,Bash::V& from,Bash::V& to) {
        if(!current)return false;
        const float speed=std::sqrt(current->velocity.norm2());
        if(!(speed>.001f && std::isfinite(speed) && std::isfinite(current->position.norm2())))return false;
        const auto dir=current->velocity*(1.f/speed);
        const float along=(chest-current->position).dot(dir);
        to=current->position+dir*along;
        // At low speeds the previous tick can already have crossed the plate.
        from=current->position-dir*std::clamp(current->traveled,0.f,1.5f);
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
