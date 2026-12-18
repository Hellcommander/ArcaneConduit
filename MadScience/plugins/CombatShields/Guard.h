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
enum class Strike { projectile, melee };
enum class Surface { miss, plate, field };

// Clip a segment against a box, including parallel rays and endpoint contact.
inline bool clipAxis(float origin,float delta,float half,float& nearT,float& farT) {
    if (std::abs(delta)<1e-6f) return std::abs(origin)<=half;
    float a=(-half-origin)/delta, b=(half-origin)/delta;
    if (a>b) std::swap(a,b);
    nearT=(std::max)(nearT,a);
    farT=(std::min)(farT,b);
    return nearT<=farT;
}
inline bool plateCrossing(V start,V delta,float margin) {
    for (const auto& box:Bash::boxes) {
        const V p=start-box.center;
        float lo=0,hi=1;
        if (clipAxis(p.x,delta.x,box.half.x+margin,lo,hi) &&
            clipAxis(p.y,delta.y,box.half.y+margin,lo,hi) &&
            clipAxis(p.z,delta.z,box.half.z+margin,lo,hi)) return true;
    }
    return false;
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
    if (plateCrossing(a,d,type==Strike::melee?.045f:0.f)) return Surface::plate;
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
    float parryLeft{.18f};
    bool accept(V source,Strike kind) const {
        if (mode==Mode::idle || spent(mode)) return false;
        const V incoming=source-chest;
        const float length=std::sqrt(incoming.norm2());
        if (!(length>.01f && covers(mode,incoming.dot(pose.front)/length))) return false;
        if (!powered && (kind!=Strike::melee || !braced)) return false;
        return trace(pose,source,chest,kind,powered)!=Surface::miss;
    }
};

// Poses are copied on the game thread. Physics callbacks never traverse a skeleton.
// Refreshing a pose cannot give a second pellet a token during the same interval.
class Guard {
public:
    using Clock=std::chrono::steady_clock;
    using Reserves=std::map<std::string,float>;
    static constexpr float capacity=100, cost=25, rate=8;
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
    void recover(float dt) {
        if (!(dt>0 && dt<=.5f)) return;
        std::lock_guard lock(mutex);
        for (auto it=pools.begin();it!=pools.end();) {
            it->second+=rate*dt;
            if (it->second>=capacity) it=pools.erase(it);
            else ++it;
        }
    }
    bool ready() const { return armed.load(std::memory_order_relaxed); }
    // The physics worker receives a copied sight point. Never query the camera here.
    bool redirect(V start,V velocity,float dt,V& direction,const ReturnEnergy& result,Clock::time_point now=Clock::now()) {
        if (!ready() || !(dt>0 && std::isfinite(dt))) return false;
        const float speed=std::sqrt(velocity.norm2());
        if (!(speed>.01f && std::isfinite(speed))) return false;
        std::lock_guard lock(mutex);
        if (!armed || now>validUntil || now>parryUntil || spent(pending)) return false;
        const auto& pose=frame.pose;
        if (!covers(Mode::parry,-velocity.dot(pose.front)/speed)) return false;
        // Only turn a live round in the immediate vicinity of the shield.
        const V end=start+velocity*(std::min)(dt,1.f/speed);
        if (trace(pose,start,end,Strike::projectile,true)==Surface::miss) return false;
        const V aim=frame.marker-start;
        const float distance=std::sqrt(aim.norm2());
        if (!(distance>.01f && std::isfinite(distance))) return false;
        auto& left=pools.try_emplace(frame.item,capacity).first->second;
        if (left<cost) return false;
        direction=aim*(1.f/distance);
        left-=cost;
        pending=Mode::spentParry;
        pendingCharge=result.recovered;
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
        if (now>validUntil || spent(pending) || !frame.accept(source,kind)) return false;
        if (kind==Strike::projectile && damage)
            pendingCharge=ReturnEnergy::capture(*damage)*(frame.mode==Mode::passive ? .5f : 1.f);
        pending=frame.mode==Mode::passive ? Mode::spentPassive :
                frame.mode==Mode::parry ? Mode::spentParry : Mode::spentGuard;
        return true;
    }
    Mode consume(std::optional<float>* recovered=nullptr,float* remaining=nullptr,bool* returned=nullptr) {
        std::lock_guard lock(mutex);
        if (returned) *returned=wasRedirect;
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
    bool wasRedirect{};
    std::optional<float> pendingCharge;
    Reserves pools;
    std::mutex mutex;
    GuardFrame frame{};
    Clock::time_point validUntil{},parryUntil{};
    Mode pending{Mode::idle};
};
inline Guard guard;
}
