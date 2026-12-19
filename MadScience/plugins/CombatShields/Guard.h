#pragma once
#include "Bash.h"
#include "Field.h"
#include "ReturnEnergy.h"
#include <chrono>
#include <mutex>
#include <atomic>
#include <map>
#include <cstdint>
#include <string>

namespace CombatShields {
using Bash::Pose;
using Bash::V;
// Sample the animated plate in chest-relative space on the game thread.
// A button press requests guard. Only actual motion can enter the raised state.
struct RaiseMotion {
    std::string item;
    float height{}, reach{};
    bool sampled{}, raised{};
    bool update(const std::string& key,bool requested,const Pose& pose,V chest) {
        if (key.empty() || !pose.valid() || !std::isfinite(chest.norm2())) {
            *this={};
            return false;
        }
        const V offset=pose.origin-chest;
        const float z=offset.z, depth=offset.dot(pose.front);
        if (!sampled || item!=key || !requested) {
            item=key;
            sampled=true;
            height=z;
            reach=depth;
            raised=false;
            return false;
        }
        if (raised) {
            if (z<-.34f || depth<.015f) {
                raised=false;
                height=z;
                reach=depth;
            }
        } else {
            height=(std::min)(height,z);
            reach=(std::min)(reach,depth);
            raised=z>=-.25f && depth>=.06f && (z-height>=.05f || depth-reach>=.08f);
        }
        return raised;
    }
};
enum class Strike { projectile, melee };
enum class Surface { miss, plate, field };

inline bool plateCrossing(V start,V delta,float margin) {
    return Bash::Plate::contactTime(start,delta,margin)<=1;
}

// membrane.py in weapon space: y=.342-.104*((x/.475)^2+((z+.09)/.63)^2).
// Solve from the near (target) end for precision with distant shooters.
inline bool membraneCrossing(V end,V back) {
    const double x=end.x/.475, z=(end.z+.09)/.63, dx=back.x/.475, dz=back.z/.63;
    const double a=.104*(dx*dx+dz*dz);
    const double b=back.y+.208*(x*dx+z*dz);
    const double c=end.y-.342+.104*(x*x+z*z);
    const double disc=b*b-4*a*c;
    if (disc<0 || back.y<=0) return false;
    const double denom=b+std::sqrt(disc);
    if (a<1e-14 && b<=0) return false;
    const double t=a<1e-14 ? -c/b : (b>=0 ? -2*c/denom : (-b+std::sqrt(disc))/(2*a));
    return t>=0 && t<=1 && (x+t*dx)*(x+t*dx)+(z+t*dz)*(z+t*dz)<=1.000001;
}

inline Surface trace(const Pose& pose,V source,V target,Strike type,bool powered) {
    if (!pose.valid() || !std::isfinite(source.norm2()) || !std::isfinite(target.norm2())) return Surface::miss;
    const V a=pose.local(source), b=pose.local(target), d=b-a;
    if (d.y>=-.001f || d.y*d.y<.01f*d.norm2()) return Surface::miss;
    if (plateCrossing(b,a-b,type==Strike::melee?.045f/pose.scale:0.f)) return Surface::plate;
    if (powered && type==Strike::projectile && membraneCrossing(b,a-b)) return Surface::field;
    return Surface::miss;
}

// Fallback for inventory entries without ExtraUniqueID. Maintain a session-local
// association through reordering. Never save process addresses to the sidecar.
class InventorySlots {
    std::map<std::pair<std::string,std::uintptr_t>,std::uint32_t> slots;
public:
    std::string identify(const std::string& base,std::uintptr_t token,std::uint32_t ordinal) {
        if (token) {
            auto key=std::make_pair(base,token);
            if (auto it=slots.find(key);it!=slots.end()) ordinal=it->second;
            else {
                auto taken=[&] {
                    for (const auto& [existing,index]:slots)
                        if (existing.first==base && ordinal==index) return true;
                    return false;
                };
                while (taken()) ++ordinal;
                slots.emplace(key,ordinal);
            }
        }
        return base+"#slot"+std::to_string(ordinal);
    }
};

struct GuardFrame {
    Pose pose{};
    V chest{};
    Mode mode{Mode::idle};
    bool powered{};
    bool braced{};
    V marker{};
    bool aimed{};
    std::string item{};
    float parryLeft{Modules::baseParrySeconds};
    Modules mods{};
    bool accept(V source,Strike kind,bool missile=false) const {
        if (mode==Mode::idle || spent(mode)) return false;
        V target=chest;
        if(kind==Strike::projectile && missile)MissileScope::path(chest,source,target);
        const V incoming=source-target;
        const float length=std::sqrt(incoming.norm2());
        if (!(length>.01f && covers(mode,incoming.dot(pose.front)/length))) return false;
        if (!powered && (kind!=Strike::melee || !braced)) return false;
        return trace(pose,source,target,kind,powered)!=Surface::miss;
    }
};

// Poses are copied on the game thread. Physics callbacks never traverse a skeleton.
// Refreshing a pose cannot give a second pellet a token during the same interval.
class Guard {
public:
    using Clock=std::chrono::steady_clock;
    using Reserves=std::map<std::string,float>;
    static constexpr float capacity=100, cost=25, rate=8;
    Reserves chargeSnapshot() {
        std::lock_guard lock(mutex);
        return capacitors;
    }
    void loadCharge(const Reserves& saved) {
        std::lock_guard lock(mutex);
        capacitors.clear();
        for (const auto& [key,value]:saved)
            if (!key.empty() && std::isfinite(value) && value>0 && value<=60)
                capacitors.emplace(key,value);
    }
    float chargeOf(const std::string& key) {
        std::lock_guard lock(mutex);
        auto it=capacitors.find(key);
        return it==capacitors.end() ? 0.f : it->second;
    }
    // Dispatch can run engine callbacks. Preserve new energy earned during it.
    void spendCharge(const std::string& key,float power) {
        std::lock_guard lock(mutex);
        auto it=capacitors.find(key);
        if (it==capacitors.end() || !(power>0 && std::isfinite(power))) return;
        it->second-=power;
        if (it->second<=0) capacitors.erase(it);
    }
    Reserves snapshot() {
        std::lock_guard lock(mutex);
        return pools;
    }
    void restore(Reserves saved) {
        std::lock_guard lock(mutex);
        pools.clear();
        for (auto& [key,value]:saved)
            if (!key.empty() && std::isfinite(value) && value>=0 && value<capacity)
                pools.emplace(key,value);
        pending=Mode::idle;
        frame={};
        armed=false;
        pendingCharge.reset();
        wasRedirect=false;
    }
    void recover(float dt,const std::string& equipped={},float equippedRate=rate) {
        if (!(dt>0 && dt<=.5f)) return;
        std::lock_guard lock(mutex);
        for (auto it=pools.begin();it!=pools.end();) {
            it->second+=(it->first==equipped ? equippedRate : rate)*dt;
            if (it->second>=capacity) it=pools.erase(it);
            else ++it;
        }
    }
    bool ready() const { return armed.load(std::memory_order_relaxed); }
    // The physics worker receives a copied sight point. Never query the camera here.
    bool redirect(V start,V velocity,float dt,V& direction,const ReturnEnergy& result,Clock::time_point now=Clock::now(),bool grenade=false) {
        if (!ready() || !(dt>0 && std::isfinite(dt))) return false;
        const float speed=std::sqrt(velocity.norm2());
        if (!(speed>.01f && std::isfinite(speed))) return false;
        std::lock_guard lock(mutex);
        if (!armed || now>validUntil || now>=parryUntil || spent(pending)) return false;
        const auto& pose=frame.pose;
        if (!covers(Mode::parry,-velocity.dot(pose.front)/speed)) return false;
        // Only turn a live round in the immediate vicinity of the shield.
        const V end=start+velocity*(std::min)(dt,1.f/speed);
        if (grenade) {
            // Sweep inbound throws through the two metre forward field.
            if (!pose.valid()) return false;
            const V a=pose.local(start), delta=pose.local(end)-a;
            if (!(a.y>0 && a.dot(delta)<0)) return false;
            const float t=std::clamp(-a.dot(delta)/delta.norm2(),0.f,1.f);
            const V closest=a+delta*t;
            if (!(closest.norm2()<=4.f && a.y*a.y>=.25f*a.norm2())) return false;
        } else if (trace(pose,start,end,Strike::projectile,true)==Surface::miss) return false;
        const V aim=frame.marker-start;
        const float distance=std::sqrt(aim.norm2());
        if (!(distance>.01f && std::isfinite(distance))) return false;
        auto& left=pools.try_emplace(frame.item,capacity).first->second;
        if (left<frame.mods.redirectCost) return false;
        direction=aim*(1.f/distance);
        left-=frame.mods.redirectCost;
        pendingMelee=false;
        pending=Mode::spentParry;
        pendingCharge=result.recovered;
        credit();
        wasRedirect=true;
        armed=false;
        return true;
    }
    void publish(GuardFrame next,Clock::time_point now=Clock::now()) {
        std::lock_guard lock(mutex);
        frame=std::move(next);
        armed=frame.mode==Mode::parry && frame.powered && frame.braced &&
            frame.aimed && !frame.item.empty() && !spent(pending);
        parryUntil=now+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(frame.parryLeft));
        validUntil=now+std::chrono::milliseconds(150);
    }
    bool block(V source,Strike kind,Clock::time_point now=Clock::now(),std::optional<float> damage=std::nullopt) {
        std::lock_guard lock(mutex);
        if (now>validUntil || spent(pending) || !frame.accept(source,kind,damage.has_value())) return false;
        if (frame.mode==Mode::parry && now>=parryUntil) frame.mode=Mode::guard;
        if (kind==Strike::projectile && damage)
            pendingCharge=ReturnEnergy::capture(*damage)*(frame.mode==Mode::passive ? .5f : 1.f);
        pendingMelee=kind==Strike::melee;
        pending=frame.mode==Mode::passive ? Mode::spentPassive :
                frame.mode==Mode::parry ? Mode::spentParry : Mode::spentGuard;
        credit();
        return true;
    }
    Mode consume(std::optional<float>* recovered=nullptr,float* remaining=nullptr,bool* returned=nullptr,bool* melee=nullptr) {
        std::lock_guard lock(mutex);
        if (returned) *returned=wasRedirect;
        if (melee) *melee=pendingMelee;
        pendingMelee=false;
        if (recovered) *recovered=pendingCharge;
        if (remaining) *remaining=pools.contains(frame.item)?pools.at(frame.item):capacity;
        pendingCharge.reset();
        wasRedirect=false;
        const Mode result=pending;
        if (spent(result)) armed=false;
        if (spent(result)) frame.mode=Mode::idle;
        pending=Mode::idle;
        return result;
    }
    bool reaction(V source,V impact,Clock::time_point now=Clock::now()) {
        std::lock_guard lock(mutex);
        if (now>validUntil || !frame.powered || !frame.pose.valid()) return false;
        if (!std::isfinite(impact.norm2()) || (impact-frame.chest).norm2()>4.f) return false;
        return trace(frame.pose,source,impact,Strike::projectile,true)!=Surface::miss;
    }
    void reset() {
        std::lock_guard lock(mutex);
        pending=Mode::idle;
        frame={};
        armed=false;
        pendingCharge.reset();
        wasRedirect=false;
        validUntil={};
    }
private:
    std::atomic<bool> armed{};
    bool wasRedirect{},pendingMelee{};
    std::optional<float> pendingCharge;
    Reserves pools,capacitors;
    // Caller holds mutex. Capture the item at contact, before a menu or hand swap.
    void credit() {
        if (!frame.powered || frame.item.empty()) return;
        const float gain=Field::charged(0.f,pending,pendingCharge)*frame.mods.conversion;
        if (gain>0) {
            auto& value=capacitors[frame.item];
            value=(std::min)(60.f,value+gain);
        }
    }
    std::mutex mutex;
    GuardFrame frame{};
    Clock::time_point validUntil{},parryUntil{};
    Mode pending{Mode::idle};
};
inline Guard guard;
}
