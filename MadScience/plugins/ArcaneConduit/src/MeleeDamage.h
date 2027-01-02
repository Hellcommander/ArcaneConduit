#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
#include <cstring>

namespace ARC::MeleeMesh {
// Match Gear's independent left/right fist and foot records.
constexpr unsigned limbSlot(bool foot,bool right) { return (foot?2u:0u)+unsigned(right); }

// Starfield 1.16.244. The hit builder scales these eight amounts together
// after mitigation. Never scale pointers, block fractions, flags or IDs.
struct alignas(16) HitStorage {
    std::array<unsigned char,0xf0> bytes{};
    template<class T> T read(unsigned offset) const {
        T value;
        std::memcpy(&value,bytes.data()+offset,sizeof(value));
        return value;
    }
    template<class T> void write(unsigned offset,const T& value) {
        std::memcpy(bytes.data()+offset,&value,sizeof(value));
    }
    bool scale(float factor) {
        if(!std::isfinite(factor) || factor<=0) return false;
        for(unsigned offset:{0x90u,0x94u,0x98u,0x9cu,0xa0u,0xb4u,0xbcu,0xc0u}) {
            const float value=read<float>(offset)*factor;
            if(!std::isfinite(value)) return false;
            write(offset,value);
        }
        return true;
    }
};
static_assert(sizeof(HitStorage)==0xf0);
struct WeaponKey {
    std::uint32_t actor{},form{},hand{};
    const void* instance{};
    bool operator==(const WeaponKey&) const = default;
    template<class Fire> bool submit(WeaponKey current,std::uint32_t target,Fire fire) const {
        if(!actor || !form || hand>1 || !target || actor==target || current!=*this) return false;
        fire(hand);
        return true;
    }
};
// Native equip indices come from the actor's race, independently of the
// left/right side used by the animation. Never default an unknown boot to 0.
constexpr unsigned noSlot=~0u;
enum class WeaponRole { segmented, fist, boot };
constexpr bool usableSlot(WeaponRole role,unsigned index,bool hasStack) {
    // Boots never inherit a held weapon's index. An unindexed weapon
    // needs an explicit registration as a limb and a live stack query.
    if(index==noSlot) return role!=WeaponRole::segmented && hasStack;
    return role!=WeaponRole::boot || index>1;
}
template<class Lookup>
unsigned resolveSlot(const void* wanted,Lookup lookup) {
    if(wanted) for(unsigned i=0;i<64;++i) {
        auto* slot=lookup(i);
        if(!slot) break;
        if(slot==wanted) return i;
    }
    return noSlot;
}
struct ImpactSource {
    std::uint32_t actor{},target{},form{},slot{};
    const void* instance{};
    std::array<float,3> point{};
    bool matches(const ImpactSource& other) const {
        if(!actor || !target || !form || actor!=other.actor ||
           target!=other.target || form!=other.form || slot!=other.slot ||
           instance!=other.instance) return false;
        // Distinguish outward and return passes on the same target.
        for(unsigned i=0;i<3;++i)
            if(!(std::abs(point[i]-other.point[i])<=.001f)) return false;
        return true;
    }
};
enum class Verdict { waiting,hit,blocked,miss };
struct Receipt {
    ImpactSource expected{};
    std::uint64_t after{};
    std::int64_t until{};
    Verdict poll(std::int64_t now,auto& events) {
        if(!expected.actor || now>until) return Verdict::miss;
        for(auto& e:events) if(e.serial>after && expected.matches(e.source)) {
            e.serial=0;
            expected.actor=0;
            return e.verdict;
        }
        return Verdict::waiting;
    }
};
struct HitEvent { ImpactSource source; std::uint64_t serial; Verdict verdict; };
// One controller per actor. Only an accepted, animation-only event owns
// damage. Never attach this ledger to a native attack or TESHitEvent.
struct SwingDamage {
    using Time=std::int64_t;
    Time start{},marker{},duration{},elapsed{};
    bool consumed{};
    Time previous{};
    bool running() const {return duration>0;}
    bool begin(Time now,Time contact,Time total,bool accepted) {
        if(running() || !accepted || contact<=0 || total<=contact) return false;
        *this={now,contact,total};
        return true;
    }
    bool advance(Time now) {
        if(!running() || now<=start+elapsed) return false;
        previous=elapsed;
        elapsed=std::min(duration,now-start);
        return !consumed && previous<marker+100 && elapsed>=marker-85 && elapsed<duration;
    }
    template<class Apply> bool impact(double fraction,bool blocked,Apply apply) {
        if(!running() || consumed || elapsed<=previous || !std::isfinite(fraction) ||
           fraction<0 || fraction>1 || elapsed>=duration) return false;
        const double at=double(previous)+double(elapsed-previous)*fraction;
        if(at<double(marker-85) || at>=double(marker+100)) return false;
        consumed=true;
        return !blocked && apply();
    }
};
}
