#pragma once
#include "Bash.h"
#include "Clearance.h"
#include <thread>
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
    float height{}, reach{}, lateral{};
    bool sampled{}, raised{};
    bool update(const std::string& key,bool requested,const Pose& pose,V chest) {
        if (key.empty() || !pose.valid() || !std::isfinite(chest.norm2())) {
            *this={};
            return false;
        }
        const V offset=pose.origin-chest;
        const float z=offset.z, depth=offset.dot(pose.front);
        const float side=offset.dot(pose.right);
        if (!sampled || item!=key || !requested) {
            item=key;
            sampled=true;
            height=z;
            reach=depth;
            lateral=side;
            raised=false;
            return false;
        }
        if (raised) {
            if (z<-.34f || depth<.015f) {
                raised=false;
                height=z;
                reach=depth;
                lateral=side;
            }
        } else {
            height=(std::min)(height,z);
            reach=(std::min)(reach,depth);
            // Floor clearance can pin both carry and guard to the same
            // height. Require real inward travel into the torso corridor.
            lateral=(std::min)(lateral,side);
            const bool centered=side-lateral>=.075f && std::abs(side)<=.145f;
            raised=z>=-.25f && depth>=.06f && (z-height>=.05f || depth-reach>=.08f || centered);
        }
        return raised;
    }
};
enum class Strike { projectile, melee };
enum class Surface { miss, plate, field };
inline std::atomic_bool traceGuard{};
// Snapshot under the guard mutex, then format and log outside the physics lock.
struct BlockDecision {
    const char* reason{"idle"};
    Mode mode{Mode::idle};
    Surface surface{Surface::miss};
    V from{},to{};
    bool sampled{},braced{},powered{};
};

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

// Two game-thread samples, never skeleton pointers. Time zero is the
// latest publication. Outside one sample interval hold the endpoint pose.
struct PlateMotion {
    Pose previous{};
    float interval{};
    void sample(const Pose& old,const Pose& pose,float dt) {
        interval=0;
        if(!(dt>=.001f && dt<=.05f) || !old.valid() || !pose.valid() ||
           std::abs(old.scale-pose.scale)>.001f ||
           (old.origin-pose.origin).norm2()>144.f*dt*dt ||
           old.front.dot(pose.front)<.94f || old.up.dot(pose.up)<.94f ||
           old.right.dot(pose.right)<.94f) return;
        if((old.origin-pose.origin).norm2()<1e-12f &&
           (old.front-pose.front).norm2()<1e-12f &&
           (old.up-pose.up).norm2()<1e-12f) return;
        previous=old;
        interval=dt;
    }
    Pose at(const Pose& pose,float seconds) const {
        const float u=std::clamp(seconds/interval,-1.f,1.f);
        auto unit=[](V v){return v*(1.f/std::sqrt(v.norm2()));};
        const V front=unit(pose.front+(pose.front-previous.front)*u);
        const V right=unit(Bash::Plate::cross(front,pose.up+(pose.up-previous.up)*u));
        return {pose.origin+(pose.origin-previous.origin)*u,right,front,
                Bash::Plate::cross(right,front),pose.scale};
    }
    Surface sweep(const Pose& pose,V start,V end,float begin,float finish,float age) const {
        if(!interval || age<0 || age>interval || !(finish>begin) ||
           !std::isfinite(begin) || !std::isfinite(finish))
            return trace(pose,start,end,Strike::projectile,true);
        const float t0=begin+age,t1=finish+age;
        if(!(t1>t0)) return Surface::miss;
        const Pose local{{},{1,0,0},{0,1,0},{0,0,1}};
        V a=at(pose,t0).local(start);
        Surface best=Surface::miss;
        auto step=[&](float t){
            const V point=t==t1 ? end : start+(end-start)*((t-t0)/(t1-t0));
            const V b=at(pose,t).local(point);
            const auto hit=trace(local,a,b,Strike::projectile,true);
            if(hit!=Surface::miss) best=hit;
            a=b;
        };
        // Split at the limits of pose history. Approximate angular motion
        // by short chords, keeping plate priority for impact load.
        const float turn=(std::max)((pose.front-previous.front).norm2(),
                                     (pose.up-previous.up).norm2());
        const int n=turn>.000001f ? 8 : 1;
        for(int i=-n;i<=n;++i){
            const float t=interval*float(i)/n;
            if(t>t0 && t<t1) step(t);
            if(best==Surface::plate) return best;
        }
        step(t1);
        return best;
    }
};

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
    Surface coveredSurface(V source,Strike kind,bool missile=false,const PlateMotion* motion=nullptr,float age=0,BlockDecision* report=nullptr) const {
        if (mode==Mode::idle || spent(mode)) return Surface::miss;
        V target=chest;
        float begin{},finish{};
        const bool sampled=kind==Strike::projectile && missile &&
            MissileScope::path(chest,source,target,&begin,&finish);
        const V incoming=source-target;
        const float length=std::sqrt(incoming.norm2());
        if(report) {report->from=source;report->to=target;report->sampled=sampled;}
        if (!(length>.01f && covers(mode,incoming.dot(pose.front)/length))) {
            if(report) report->reason="direction";
            return Surface::miss;
        }
        if (!powered && (kind!=Strike::melee || !braced)) {
            if(report) report->reason="unpowered";
            return Surface::miss;
        }
        const auto hit=sampled && motion ? motion->sweep(pose,source,target,begin,finish,age) :
            trace(pose,source,target,kind,powered);
        if(report) {
            report->surface=hit;
            report->reason=hit==Surface::miss ? "geometry" : "caught";
        }
        return hit;
    }
};

// Poses are copied on the game thread. Physics callbacks never traverse a skeleton.
// Refreshing a pose cannot give a second pellet a token during the same interval.
class Guard {
public:
    using Clock=std::chrono::steady_clock;
    // Value-only handoff to the next game-thread tick. No engine callbacks under mutex.
    struct RayReturn {
        V start,end;
        float damage;
        std::string item;
        Clock::time_point expires;
        float nearest{1.f};
        bool nearer(V feet,V chest) {
            auto path=Clearance::world(start,end,true,false,0);
            path.actor(feet,chest);
            if(path.fraction>=nearest) return false;
            nearest=path.fraction;
            return true;
        }
    };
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
        ray.reset();
        pools.clear();
        for (auto& [key,value]:saved)
            if (!key.empty() && std::isfinite(value) && value>=0 && value<capacity)
                pools.emplace(key,value);
        pending=Mode::idle;
        attempts=count=0;
        frame={};
        armed=false;
        pendingCharge.reset();
        pendingImpactLoad=1.f;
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
    // A physical foothold does not consume the ballistic parry or its reserve.
    std::optional<Pose> springboard(Clock::time_point now=Clock::now()) {
        std::lock_guard lock(mutex);
        if(!frame.braced || frame.item.empty() || now<published || now>validUntil ||
           (frame.mode!=Mode::guard && frame.mode!=Mode::parry) || !frame.pose.valid()) return {};
        return frame.pose;
    }
    // Immutable by-value identity of one engine update. No reference, cell,
    // process-list or actor pointer is retained by the guard.
    struct Round {
        std::uint32_t id{},shooter{},target{};
        V start{},velocity{};
        float traveled{},range{},damage{};
        std::uint64_t era{};
        bool grenade{};
        float fuse{},age{};
        bool live() const {
            // Unknown/near-expiry throws are left to the native update.
            return !grenade || (std::isfinite(fuse) && fuse>.05f && age>=0 && std::isfinite(age));
        }
        bool matches(const Round& r) const {
            auto same=[](V a,V b){return a.x==b.x && a.y==b.y && a.z==b.z;};
            return grenade==r.grenade && fuse==r.fuse && age==r.age && era==r.era && id==r.id && shooter==r.shooter && target==r.target &&
                same(start,r.start) && same(velocity,r.velocity) &&
                traveled==r.traveled && range==r.range && damage==r.damage;
        }
        ReturnEnergy energy() const {
            return ReturnEnergy::afterImpact(std::sqrt(velocity.norm2()),damage,range,traveled);
        }
    };
    static constexpr auto maxAge=std::chrono::milliseconds(12);
    static constexpr unsigned maxPaths=16;
    std::uint64_t sceneTicket() {
        std::lock_guard lock(mutex);
        return armed && !spent(pending) ? publication : 0;
    }
    // Created only after the native adapter verifies Jobs::IsMainThread.
    struct ScenePass {std::uint64_t ticket; std::thread::id thread;};
    // Game thread only. Resolve hostility and player ownership before calling.
    template<class Query>
    bool prepare(ScenePass pass,const Round& shot,std::uint32_t owner,Query&& query,Clock::time_point now=Clock::now()) {
        std::unique_lock lock(mutex);
        if(!pass.ticket || pass.ticket!=publication || pass.thread!=std::this_thread::get_id() || !armed || spent(pending) ||
           now<published || now>=parryUntil || now>validUntil || attempts>=maxPaths ||
           !shot.live() || !owner || !shot.id || !shot.shooter || shot.shooter==owner ||
           !(shot.traveled>=0 && std::isfinite(shot.traveled) && std::isfinite(shot.range) &&
             std::isfinite(shot.damage) && std::isfinite(shot.start.norm2()))) return false;
        const float speed=std::sqrt(shot.velocity.norm2());
        if(!(speed>.01f && std::isfinite(speed)) ||
           !covers(Mode::parry,-shot.velocity.dot(frame.pose.front)/speed)) return false;
        const float window=std::chrono::duration<float>((std::min)(validUntil,parryUntil)-now).count();
        const float span=(std::min)({1.f/30.f,window,shot.energy().remaining/speed,shot.grenade?1.f/speed:INFINITY});
        if(!(span>0)) return false;
        // Conservative broad phase only. Actual contact uses the live dt
        // and moving-pose sweep on the update thread.
        const V d=frame.pose.origin-shot.start;
        const float closest=std::clamp(d.dot(shot.velocity)/(speed*speed),0.f,span);
        const float reach=shot.grenade ? 2.f*frame.pose.scale : 2.f;
        if((d-shot.velocity*closest).norm2()>reach*reach) return false;
        const V emitter=frame.pose.origin+frame.pose.front*(.35f*frame.pose.scale);
        if(shot.grenade && (shot.start-emitter).dot(frame.pose.front)<=0) return false;
        const auto epoch=publication;
        ++attempts;
        lock.unlock();
        // A throw already inside the catch volume can still be behind a wall.
        Clearance sight{};
        if(shot.grenade){
            sight=query(emitter,shot.start);
            if(sight.fraction!=1.f) return false;
        }
        const auto path=query(shot.start,shot.start+shot.velocity*span);
        lock.lock();
        if(epoch!=publication || !armed || spent(pending) || count>=maxPaths ||
           !(path.fraction>0 && path.fraction<=1)) return false;
        paths[count++]={shot,owner,span,now,path,sight};
        return true;
    }
    // Called with the updating missile's own scalar fields. The normal
    // redirect transaction checks publication again after this lookup.
    bool redirectWorker(const Round& shot,float dt,V& direction,std::uint32_t& owner,
                        Clock::time_point now=Clock::now()) {
        if(!shot.live()) return false;
        std::uint32_t verified{};
        auto lookup=[&](V a,V b,std::thread::id){
            std::lock_guard lock(mutex);
            for(unsigned i=0;i<count;++i){
                const auto& entry=paths[i];
                if(!entry.round.matches(shot)) continue;
                if(now<entry.checked || now-entry.checked>=maxAge) return Clearance{};
                auto result=Clearance::world(a,b,true,false,0);
                if(!result.fraction) return Clearance{};
                // The emitter-to-throw segment was independently checked
                // before storing this exact round for this publication.
                if(shot.grenade && (b-shot.start).norm2()==0)
                    return entry.sight.at(now)==1.f ? result : Clearance{};
                // Only use the verified prefix even when dt changes.
                const float span=(std::min)({dt,1.f/30.f,shot.grenade?1.f/std::sqrt(shot.velocity.norm2()):INFINITY,shot.energy().remaining/std::sqrt(shot.velocity.norm2()),
                    std::chrono::duration<float>((std::min)(validUntil,parryUntil)-now).count()});
                if(!(span>0)) return Clearance{};
                result.fraction=(std::min)(1.f,entry.seconds*entry.path.at(now)/span);
                verified=entry.owner;
                return result;
            }
            return Clearance{};
        };
        if(!redirect(lookup,shot.start,shot.velocity,dt,direction,shot.energy(),now,shot.grenade)) return false;
        owner=verified;
        return true;
    }
    // The physics worker receives a copied sight point. Never query the camera here.
    template<class Query>
    bool redirect(Query&& query,V start,V velocity,float dt,V& direction,const ReturnEnergy& result,Clock::time_point now=Clock::now(),bool grenade=false) {
        if (!ready() || !(dt>0 && std::isfinite(dt))) return false;
        const float speed=std::sqrt(velocity.norm2());
        if (!(speed>.01f && std::isfinite(speed))) return false;
        std::unique_lock lock(mutex);
        if (!armed || now>validUntil || now>=parryUntil || spent(pending)) return false;
        const auto& pose=frame.pose;
        if (!covers(Mode::parry,-velocity.dot(pose.front)/speed)) return false;
        const float window=std::chrono::duration<float>((std::min)(validUntil,parryUntil)-now).count();
        const float span=(std::min)({dt,1.f/30.f,window,result.remaining/speed,grenade?1.f/speed:INFINITY});
        const float age=std::chrono::duration<float>(now-published).count();
        const V emitter=pose.origin+pose.front*(.35f*pose.scale);
        auto intersects=[&](float seconds){
            const V end=start+velocity*seconds;
            if(!grenade) return motion.sweep(pose,start,end,0,seconds,age)!=Surface::miss;
            if(!pose.valid() || (start-emitter).dot(pose.front)<=0) return false;
            const V a=pose.local(start), delta=pose.local(end)-a;
            if(!(a.dot(delta)<0 && a.y*a.y>=.25f*a.norm2())) return false;
            const float t=std::clamp(-a.dot(delta)/delta.norm2(),0.f,1.f);
            return (a+delta*t).norm2()<=4.f;
        };
        if(!(span>0) || !intersects(span)) return false;
        const auto revision=publication;
        const auto owner=publisher;
        const auto before=Clock::now();
        lock.unlock();
        if(grenade && query(emitter,start,owner).fraction!=1.f) return false;
        const auto clear=query(start,start+velocity*span,owner);
        lock.lock();
        if(revision!=publication || !armed || spent(pending) ||
           !(clear.fraction>0 && clear.fraction<=1)) return false;
        const float timeLeft=window-std::chrono::duration<float>(Clock::now()-before).count();
        const float usable=(std::min)(span*clear.fraction,timeLeft);
        if(!(usable>0) || (usable<span && !intersects(usable))) return false;
        const V aim=frame.marker-start;
        // Hook.cpp changes velocity at the current position. A near marker
        // behind a fast round would otherwise send it back toward the bearer.
        if(!(aim.dot(pose.front)>0)) return false;
        const float distance=std::sqrt(aim.norm2());
        if (!(distance>.01f && std::isfinite(distance))) return false;
        auto& left=pools.try_emplace(frame.item,capacity).first->second;
        if (left<frame.mods.redirectCost) return false;
        direction=aim*(1.f/distance);
        left-=frame.mods.redirectCost;
        pendingMelee=false;
        pending=Mode::spentParry;
        pendingCharge=result.recovered;
        pendingImpactLoad=1.f;
        credit();
        wasRedirect=true;
        armed=false;
        return true;
    }
    void publish(GuardFrame next,Clock::time_point now=Clock::now()) {
        std::lock_guard lock(mutex);
        ++publication;
        attempts=count=0;
        publisher=std::this_thread::get_id();
        motion.interval=0;
        if(!frame.item.empty() && frame.item==next.item)
            motion.sample(frame.pose,next.pose,std::chrono::duration<float>(now-published).count());
        published=now;
        frame=std::move(next);
        armed=frame.mode==Mode::parry && frame.powered && frame.braced &&
            frame.aimed && !frame.item.empty() && !spent(pending);
        parryUntil=now+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<float>(frame.parryLeft));
        validUntil=now+std::chrono::milliseconds(150);
    }
    bool block(V source,Strike kind,Clock::time_point now=Clock::now(),std::optional<float> damage=std::nullopt,BlockDecision* report=nullptr,bool instant=false) {
        std::lock_guard lock(mutex);
        if(report) *report={ "idle",frame.mode,Surface::miss,source,frame.chest,false,frame.braced,frame.powered };
        if (now>validUntil || spent(pending)) {
            if(report) report->reason=now>validUntil ? "stale" : "spent";
            return false;
        }
        const auto surface=frame.coveredSurface(source,kind,damage.has_value(),&motion,
            std::chrono::duration<float>(now-published).count(),report);
        if (surface==Surface::miss) return false;
        if (frame.mode==Mode::parry && now>=parryUntil) frame.mode=Mode::guard;
        if(report) report->mode=frame.mode;
        if (kind==Strike::projectile && damage) {
            pendingCharge=ReturnEnergy::capture(*damage)*(frame.mode==Mode::passive ? .5f : 1.f);
            // The solid backing spreads the load. A catch on the projected edge
            // relies entirely on the field. Direct damage is the gameplay proxy.
            if (std::isfinite(*damage) && *damage>0) {
                pendingImpactLoad=.75f+(std::min)(*damage,160.f)/160.f;
                if (surface==Surface::field) pendingImpactLoad*=1.25f;
            }
        }
        pendingMelee=kind==Strike::melee;
        pending=frame.mode==Mode::passive ? Mode::spentPassive :
                frame.mode==Mode::parry ? Mode::spentParry : Mode::spentGuard;
        if(instant && kind==Strike::projectile && pending==Mode::spentParry && armed &&
           damage && *damage>0 && std::isfinite(*damage) && now>=published) {
            const auto start=frame.pose.origin;
            const auto aim=frame.marker-start;
            const float distance=std::sqrt(aim.norm2());
            const float left=MissileScope::remaining(std::sqrt((source-start).norm2()));
            if(left>.01f && distance>.01f && std::isfinite(distance) && aim.dot(frame.pose.front)>0) {
                auto& reserve=pools.try_emplace(frame.item,capacity).first->second;
                if(reserve>=frame.mods.redirectCost) {
                    ray=RayReturn{start,start+aim*((std::min)(distance,left)/distance),
                        *damage*ReturnEnergy::retained,frame.item,validUntil};
                    reserve-=frame.mods.redirectCost;
                    wasRedirect=true;
                    armed=false;
                }
            }
        }
        credit();
        return true;
    }
    Mode consume(std::optional<float>* recovered=nullptr,float* remaining=nullptr,bool* returned=nullptr,bool* melee=nullptr,float* impactLoad=nullptr,
                 std::optional<RayReturn>* outgoing=nullptr) {
        std::lock_guard lock(mutex);
        if(outgoing) *outgoing=std::move(ray);
        ray.reset();
        if (returned) *returned=wasRedirect;
        if (melee) *melee=pendingMelee;
        pendingMelee=false;
        if (recovered) *recovered=pendingCharge;
        if (impactLoad) *impactLoad=pendingImpactLoad;
        if (remaining) *remaining=pools.contains(frame.item)?pools.at(frame.item):capacity;
        pendingCharge.reset();
        pendingImpactLoad=1.f;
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
        ray.reset();
        pending=Mode::idle;
        attempts=count=0;
        frame={};
        armed=false;
        pendingCharge.reset();
        pendingImpactLoad=1.f;
        wasRedirect=false;
        validUntil={};
    }
private:
    std::optional<RayReturn> ray;
    std::atomic<bool> armed{};
    bool wasRedirect{},pendingMelee{};
    std::optional<float> pendingCharge;
    float pendingImpactLoad{1.f};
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
    std::uint64_t publication{};
    struct Checked { Round round; std::uint32_t owner; float seconds; Clock::time_point checked; Clearance path,sight; };
    std::array<Checked,maxPaths> paths{};
    unsigned attempts{},count{};
    std::thread::id publisher{};
    PlateMotion motion{};
    Clock::time_point published{};
    GuardFrame frame{};
    Clock::time_point validUntil{},parryUntil{};
    Mode pending{Mode::idle};
};
inline Guard guard;
}
