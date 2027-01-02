#pragma once
#include "Clearance.h"
#include <chrono>
#include <cstdint>

namespace CombatShields {
// Main-thread only. A worker receives just the earliest clear time.
class MovingCover {
    using V=Bash::V;
    using Clock=std::chrono::steady_clock;
    struct Body {
        std::uint32_t id{};
        V center{},chest{},velocity{};
        float radius{},uncertainty{};
        bool actor{};
    };
    struct Sample {
        std::array<Body,512> bodies{};
        unsigned count{};
        bool full{};
        Clock::time_point stamp{};
        std::uint64_t era{},ticket{};
    };
    Sample samples[2]{};
    unsigned index{};
    float gap{};
    void add(Body b) {
        auto& s=samples[index];
        if(!b.id || !std::isfinite(b.center.norm2()) || !std::isfinite(b.chest.norm2()) ||
           !(b.radius>=0 && std::isfinite(b.radius)) || s.count==s.bodies.size()){
            s.full=true;return;
        }
        const auto& last=samples[1-index];
        b.uncertainty=b.actor?12.f:16.f; // unseen, discontinuous or newly loaded
        if(gap>0){
            auto end=last.bodies.begin()+last.count;
            auto p=std::lower_bound(last.bodies.begin(),end,b.id,
                [](const Body& r,std::uint32_t id){return r.id<id;});
            if(p!=end && p->id==b.id && p->actor==b.actor){
                const V v=(b.center-p->center)*(1.f/gap);
                if(v.norm2()<=40.f*40.f){
                    b.velocity=v;
                    b.uncertainty=b.actor ? 1.23f*std::sqrt(((b.chest-p->chest)*(1.f/gap)-v).norm2())
                                          : std::abs(b.radius-p->radius)/gap;
                    if(!b.actor) b.radius=(std::max)(p->radius,b.radius);
                }
            }
        }
        s.bodies[s.count++]=b;
    }
public:
    void begin(std::uint64_t ticket,std::uint64_t era,Clock::time_point now) {
        const auto& last=samples[index];
        index=1-index;
        auto& s=samples[index];
        s.count=0;s.full=false;s.ticket=ticket;s.era=era;s.stamp=now;
        gap=std::chrono::duration<float>(now-last.stamp).count();
        if(last.full || era!=last.era || ticket!=last.ticket+1 || !(gap>=.001f && gap<=.05f)) gap=0;
    }
    void actor(std::uint32_t id,V feet,V chest){add({id,feet,chest,{},0,0,true});}
    void prop(std::uint32_t id,V center,float radius){add({id,center,{}, {},radius});}
    void finish() {
        auto& s=samples[index];
        std::sort(s.bodies.begin(),s.bodies.begin()+s.count,[](const Body& a,const Body& b){return a.id<b.id;});
    }
    // First test the entire latency interval. Refine only paths where a
    // moving body could change the answer. Workers receive numbers only.
    void cached(Clearance& path,std::uint32_t shooter,std::uint64_t ticket,std::uint64_t era,
                Clock::time_point now,float flight,float exposure=0,float pad=0) const {
        const Clearance base=path;
        clip(path,shooter,ticket,era,now,flight,.012f+exposure,pad);
        if(path.fraction==base.fraction || !base.fraction) return;
        path.timed=true;
        path.origin=now;
        path.fraction=0;
        for(unsigned i=0;i<path.slices.size();++i){
            Clearance slice=base;
            clip(slice,shooter,ticket,era,now+Clearance::step*i,flight,.0005f+exposure,pad);
            path.slices[i]=slice.fraction;
            path.fraction=(std::max)(path.fraction,slice.fraction);
        }
    }
    void clip(Clearance& path,std::uint32_t shooter,std::uint64_t ticket,std::uint64_t era,
              Clock::time_point now,float flight,float delay,float pad=0) const {
        const auto& s=samples[index];
        const float age=std::chrono::duration<float>(now-s.stamp).count();
        if(!ticket || s.full || ticket!=s.ticket || era!=s.era ||
           !(age>=0 && age<.05f && flight>=0 && flight<=.034f && delay>=0 && delay<=.05f)){
            path.fraction=0;return;
        }
        for(unsigned i=0;i<s.count && path.fraction>0;++i){
            const auto& b=s.bodies[i];
            if(b.id==shooter) continue;
            // A stationary prop's world collider is more precise than its
            // render bound. Keep actor proxies even at zero velocity.
            const float speed=std::sqrt(b.velocity.norm2());
            if(!b.actor && speed==0 && b.uncertainty==0) continue;
            const V offset=b.velocity*(age+delay*.5f);
            const float margin=pad+speed*delay*.5f+b.uncertainty*(age+delay+flight);
            Clearance rel=path;
            rel.delta=path.delta-b.velocity*flight;
            if(b.actor) rel.actor(b.center+offset,b.chest+offset,margin);
            else {
                const float t=Bash::Plate::root(path.start-(b.center+offset),rel.delta,b.radius+margin);
                if(t<=1) rel.limit(t);
            }
            path.fraction=rel.fraction;
        }
    }
};
}
