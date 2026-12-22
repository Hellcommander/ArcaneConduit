#pragma once
#include "LivingDesigner.h"
#include <functional>

namespace RE { class Projectile; }
namespace CMT::Designer::Emit {
    void EnableMissiles();
    void Initialize(RE::Projectile*);
    bool ProcessImpact(RE::Projectile*);
    using Commit = std::function<bool()>;
    using Payment = std::function<bool(const Commit&)>;
    // 1.16.244 launcher reads angles X and Z from +24 and +28.
    inline Vec launchAngles(Vec dir){
        return {-std::atan2(dir.z,std::hypot(dir.x,dir.y)),std::atan2(dir.x,dir.y),0};
    }
    inline const char* missileArt(Round type){
        switch(type){
            case Round::Spike: return "Arc_Proj_MagitechShell";
            case Round::Plasma: return "Arc_Proj_Fireburst";
            case Round::Venom: return "Arc_Proj_MyconidraThorn";
            default: return nullptr;
        }
    }
    // ProcessImpacts can run repeatedly, even with an empty contact list.
    struct Contact {
        bool consumed{};
        unsigned victim{};
        bool take(bool processed,unsigned shooter,unsigned collidee){
            if(consumed || processed || (collidee && collidee==shooter)) return false;
            consumed=true;
            victim=collidee; // zero means a world impact, never use the aimed target
            return true;
        }
    };
    // Surface batteries use full-strength data here. Apply low power once in damage().
    inline Projectile batteryBolt(float base){
        return {Round::Spike,std::isfinite(base)&&base>0?base:40.f,500.f,90.f,.8f};
    }
    // A hitscan battery has no useful time of flight. Keep its trigger cadence
    // (the ship firing hook is already rate limited) and bound the flight budget.
    inline Projectile spaceBolt(float base,float range){
        return {Round::Spike,std::isfinite(base)&&base>0?base:40.f,900.f,
                std::isfinite(range)&&range>0?std::min(range,10000.f):3000.f,0.f};
    }
    inline float damage(const Projectile& spec,bool surface,float lenses,float efficiency=1.f){
        return efficiency*(surface?std::min(35.f,.30f*spec.damage+3.f*std::clamp(lenses,0.f,2.f)):spec.damage);
    }
    inline float pulse(Round kind,int index){
        if(kind!=Round::Venom) return index==0?1.f:0.f;
        return index==0?.4f:index<=3?.2f:0.f;
    }
    inline float shieldFactor(Round type){
        return type==Round::Plasma?1.5f:type==Round::Spike?.75f:1.f;
    }
    inline float speed(const Projectile& spec,bool surface){
        return surface?spec.speed*.18f:spec.speed;
    }
    inline float reach(const Projectile& spec,bool surface){
        return surface?std::min(90.f,spec.range):spec.range;
    }
    struct Muzzle {Vec position,direction; unsigned host{}; float efficiency{1};};
    bool Launch(RE::TESObjectREFR* ship,RE::TESObjectREFR* target,const Muzzle& muzzle,
                const Projectile& spec,int key,bool surface,const Payment& pay);
    void Tick(float dt);
    void Reset();
    void Install();
}
