#pragma once
#include "ChainLease.h"
#include <cmath>
namespace ARC::ChainDynamics::Native {
constexpr unsigned invalid=~0u, none=0x7fffffffu;
struct Pair {
    unsigned a{invalid}, b{invalid};
    float length{};
    bool valid() const {
        return a!=invalid && b!=invalid && (a&0xffffffu)!=(b&0xffffffu)
            && length>=.025f && length<=3.f;
    }
    bool touches(unsigned id) const {return a==id || b==id;}
};
struct Joint {
    Pair ends{};
    unsigned id{none};
    void* data{};
};
using Plan=std::array<Pair,Lease::count>;
struct Row {
    void* world{};
    std::weak_ptr<Lease> owner;
    unsigned key{};
    Plan wanted{};
    std::array<Joint,Lease::count> owned{};
};
struct Table {
    std::array<Row,Registry::capacity*3> rows{};
    // Only copy IDs on the game thread. Neither NiNodes nor body pointers
    // survive a frame. The registry issues non-repeating lease keys.
    void publish(void* world,const std::shared_ptr<Lease>& group,const Plan& plan) {
        Row* free=nullptr;
        for(auto& row:rows) {
            if(row.world && row.owner.expired()) {
                bool empty=true;
                for(const auto& edge:row.owned) if(edge.id!=none) empty=false;
                if(empty) row={};
            }
            if(!row.world) {if(!free) free=&row; continue;}
            if(row.key!=group->base) continue;
            if(row.world==world && !row.owner.expired()) {row.wanted=plan;return;}
            row.owner.reset();
        }
        if(free) {
            free->world=world;free->key=group->base;
            free->owner=group;free->wanted=plan;
        }
    }
    template<class Backend> void sync(void* world,Backend& backend) {
        for(auto& row:rows) if(row.world==world) {
            auto pool=row.owner.lock();
            bool expired=!pool || !registry.current(pool);
            for(unsigned i=0;i<Lease::count;++i) {
                auto& edge=row.owned[i];
                auto p=expired?Pair{}:row.wanted[i];
                if(edge.id!=none) {
                    if(!backend.matches(edge)) {edge={};continue;}
                    if(p.valid() && p.a==edge.ends.a && p.b==edge.ends.b &&
                       backend.active(edge)) continue;
                    backend.drop(edge);
                    edge={};
                }
                if(p.valid() && backend.ready(p)) {
                    edge=backend.create(p);
                    if(edge.id!=none && !backend.active(edge)) {
                        if(backend.matches(edge)) backend.drop(edge);
                        edge={};
                    }
                }
            }
            if(expired) row={};
        }
    }
    template<class Backend> void remove(void* world,const unsigned* ids,int count,Backend& backend) {
        for(auto& row:rows) if(row.world==world) {
            for(unsigned i=0;i<Lease::count;++i) {
                auto& e=row.owned[i];
                auto& p=row.wanted[i];
                for(int j=0;j<count;++j) {
                    if(p.touches(ids[j])) p={};
                    if(e.id!=none && e.ends.touches(ids[j])) {
                        if(backend.matches(e)) backend.drop(e);
                        e={};
                    }
                }
            }
            bool empty=true;
            for(auto& e:row.owned) if(e.id!=none) empty=false;
            if(empty) {
                for(auto& pending:row.wanted) if(pending.valid()) empty=false;
                if(empty || row.owner.expired()) row={};
            }
        }
    }
};
void Submit(void*,const std::shared_ptr<Lease>&,const Plan&);
}
