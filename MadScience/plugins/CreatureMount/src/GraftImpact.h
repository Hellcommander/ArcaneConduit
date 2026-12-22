#pragma once
#include "LivingDesigner.h"
#include <atomic>
#include <chrono>

namespace CMT::Designer::Impact {
    struct Box {
        unsigned owner{},host{},piece{};
        int index{};
        Row row{};
        Vec center,half;
        Basis axes;
        // Segment entry in [0,1]. Transform the ray, never inflate a rotated
        // thin rib to its axis-aligned world bounds.
        float entry(Vec from,Vec to) const {
            float nearT=0,farT=1;
            auto slab=[&](Vec axis,float extent){
                auto project=[&](Vec v){return axis.x*v.x+axis.y*v.y+axis.z*v.z;};
                float origin=project(from-center),delta=project(to-from);
                if(!(extent>0) || !std::isfinite(origin) || !std::isfinite(delta)) return false;
                if(std::abs(delta)<1e-7f) return std::abs(origin)<=extent;
                auto a=(-extent-origin)/delta,b=(extent-origin)/delta;
                nearT=std::max(nearT,std::min(a,b));
                farT=std::min(farT,std::max(a,b));
                return nearT<=farT;
            };
            return slab(axes.x,half.x)&&slab(axes.y,half.y)&&slab(axes.z,half.z)?nearT:2.f;
        }
    };
    inline Vec bounds(const Module& m,float scale){
        return {(m.skin==0?.16f:m.skin==1?.27f:.88f)*scale,m.reach*scale,
                (m.skin==0?.18f:m.skin==1?1.15f:.9f)*scale};
    }
    inline const Box* select(const std::vector<Box>& boxes,Vec from,Vec to,unsigned target,unsigned shooter){
        const Box* first=nullptr;
        float best=2;
        for(const auto& b:boxes){
            if(target && target==b.piece) return &b;
            if(target && target!=b.owner && target!=b.host) continue;
            if(shooter && (shooter==b.host || shooter==b.owner || shooter==b.piece)) continue;
            float t=b.entry(from,to);
            if(t<best){best=t;first=&b;}
        }
        return first;
    }
    using Clock=std::chrono::steady_clock;
    struct Contact {
        unsigned owner;
        int index;
        Row row;
        float damage;
        bool direct;
        Clock::time_point time;
        bool matches(const GraftHealth& state) const {
            return index>=0 && index<int(state.parts.size()) && state.parts[index].row==row;
        }
    };
    // Multiple contacts can precede a single hull sample. Split its original
    // integer budget, without rounding every pellet up to a full point.
    inline void distribute(GraftHealth& state,const std::vector<Contact>& hits,float loss,int root){
        float weight=0;
        for(auto& h:hits) if(h.matches(state)) weight+=h.damage;
        if(!(weight>0)){state.hit(loss,root);return;}
        if(!std::isfinite(loss)||loss<=0) return;
        int remaining=int(std::ceil(std::min(loss,1.f)*400));
        for(auto& h:hits) if(h.matches(state) && remaining){
            int share=std::clamp(int(std::round(remaining*h.damage/weight)),0,remaining);
            state.wound(h.index,share);
            remaining-=share;
            weight-=h.damage;
            if(weight<=0) break;
        }
    }
    inline std::atomic<bool> tracking{};
    // Hit callbacks can run synchronously inside a missile update.
    inline thread_local unsigned inFlight{};
    void sweep(unsigned id,unsigned shooter,Vec from,Vec to,float damage);
    void install();
}
