#pragma once
#include <array>
#include <cstdint>

namespace CombatShields {
// Protected by the shared input lock. Decide ownership at button-down, before
// the camera sees the queue. A complete tap may precede the next gameplay tick.
struct MoveInput {
    enum : unsigned { charge=1, sweep=2, rise=4 };
    std::array<std::uint32_t,3> keys{};
    std::uint32_t modifier{};
    unsigned owned{}, pending{}, observed{};
    bool active{};
    // Shield commands are a bitmask. Weapon interrupts need physical press
    // order, including A-B-A between two polls. Limit buffering to three ticks.
    unsigned weapon{}, count{};
    std::array<unsigned,3> taps{};

    unsigned bit(std::uint32_t code) const {
        if (code) for (unsigned i=0; i<keys.size(); ++i)
            if (keys[i]==code) return 1u<<i;
        return 0;
    }
    bool event(unsigned key,bool down,bool fresh,bool modified) {
        if (down && fresh) {
            owned &= ~key;
            if (active) {
                observed |= key;
                if (!modifier || modified) {
                    owned |= key;
                    if (!weapon) pending |= key;
                    else if (count<taps.size()) taps[count++]=key;
                }
            }
        }
        const bool mask=(owned & key)!=0;
        if (!down) owned &= ~key;
        return mask;
    }
    unsigned tick(bool ready,unsigned& seen,unsigned owner=0) {
        seen=observed;
        unsigned result=0;
        if (!ready || !active || owner!=weapon) count=0;
        else if (!owner) result=pending;
        else if (count) {
            result=taps[0];
            for(unsigned i=1;i<count;++i) taps[i-1]=taps[i];
            --count;
        }
        weapon=ready ? owner : 0;
        active=ready;
        pending=observed=0;
        return result;
    }
};
}
