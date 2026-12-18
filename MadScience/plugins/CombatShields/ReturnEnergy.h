#pragma once
#include <cmath>
#include <cstdint>
#include <optional>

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
        // The engine compares accumulated distance against the total range.
        // Leave unset limits and exhausted shots alone. Never reset the odometer.
        if (std::isfinite(limit) && traveled>=0 && limit>traveled)
            limit=traveled+(limit-traveled)*retained;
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
public:
    explicit MissileScope(std::uint32_t owner=0,float hit=0)
        : previous(current),shooter(owner),damage(hit) { current=this; }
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
