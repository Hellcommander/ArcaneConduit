#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace ARC::VoidMagic {
    enum class Kind { None, Collapse, Unmake, Spawn, Lash, Bloom, Burst, Drain, Pulse, Chain, Relay, Wail, Backlash, Beam, Ghost, Purge, Leach, Spectral, Fade, Drift, Slip, Spike, Rupture, Lock, Dump, HypertensiveField, BloodPuppetry, SanguineChannel, ContagiousRupture, BloodshedSpawn, Bloodward, SanguineCorruption, SanguineRupture };
    constexpr Kind Identify(std::string_view key) {
        return key=="VoidCollapse" ? Kind::Collapse : key=="Unmake" ? Kind::Unmake :
            key=="VoidSpawn" ? Kind::Spawn : key=="SporeLash" ? Kind::Lash :
            key=="VoidBloom" ? Kind::Bloom : key=="DeathCapBurst" ? Kind::Burst :
            key=="SoulDrain" ? Kind::Drain : key=="CorrosivePulse" ? Kind::Pulse :
            key=="CorruptionChain" ? Kind::Chain :
            key=="VoidRelay" ? Kind::Relay :
            key=="WailOfTheHollow" ? Kind::Wail :
            key=="ToxicBacklash" ? Kind::Backlash :
            key=="VoidCorrosionBeam" ? Kind::Beam :
            key=="Ghostform" ? Kind::Ghost :
            key=="VoidPurge" ? Kind::Purge :
            key=="HeatLeach" ? Kind::Leach :
            key=="SpectralShot" ? Kind::Spectral :
            key=="VoidFade" ? Kind::Fade :
            key=="VoidDrift" ? Kind::Drift :
            key=="SlipIntoNothing" ? Kind::Slip :
            key=="PressureSpike" ? Kind::Spike : key=="CapillaryRupture" ? Kind::Rupture :
            key=="CirculatoryLock" ? Kind::Lock : key=="PressureDump" ? Kind::Dump :
            key=="HypertensiveField" ? Kind::HypertensiveField :
            key=="BloodPuppetry" ? Kind::BloodPuppetry :
            key=="SanguineChannel" ? Kind::SanguineChannel :
            key=="ContagiousRupture" ? Kind::ContagiousRupture :
            key=="BloodshedSpawn" ? Kind::BloodshedSpawn :
            key=="Bloodward" ? Kind::Bloodward :
            key=="SanguineCorruption" ? Kind::SanguineCorruption :
            key=="SanguineRupture" ? Kind::SanguineRupture :
            Kind::None;
    }
    constexpr bool IsField(std::string_view key) { return Identify(key)!=Kind::None; }
    struct Seeds {
        int count{};
        float left{};
        bool Add(int gain) {
            if (gain<=0) return false;
            left=20.f;
            count=std::min(10,count+std::min(gain,10));
            if (count<10) return false;
            count=0;
            return true;
        }
        bool Expire(float dt) { if ((left-=dt)>0) return false; count=0; return true; }
    };
    constexpr int Room(int owner,int total,int requested) {
        return std::max(0,std::min({10-owner,24-total,requested}));
    }
    constexpr float Delay(Kind k) { return k==Kind::Collapse ? 12.f/25.f : k==Kind::Unmake ? 20.f/25.f : .15f; }
    constexpr float Radius(Kind k) { return k==Kind::HypertensiveField || k==Kind::SanguineRupture ? 4.f : k==Kind::Dump ? 3.f : k==Kind::Wail ? 6.f : k==Kind::Backlash ? 4.f : k==Kind::Ghost ? 3.f : k==Kind::Collapse ? 3.f : k==Kind::Pulse ? 5.f : k==Kind::Bloom ? 4.f : k==Kind::Spawn || k==Kind::Burst ? 2.f : .75f; }
    constexpr int Hits(Kind k) { return k==Kind::Collapse ? 2 : 1; }
    struct Strain {
        int stacks{};
        float life{};
        bool Charge() {
            life=10.f;
            stacks+=2;
            if (stacks<10) return false;
            stacks=0;
            return true;
        }
        void Age(float dt) { if ((life-=dt)<=0) stacks=0; }
    };
    struct Corrosion {
        float exposed{}, bonus{};
        int stacks{};
        float remaining{};
        bool Expired(float dt) { if ((exposed-=dt)<=0) bonus=0; return (remaining-=dt)<=0.f; }
        int Apply(Kind k,int surge,int extra=0,bool stripped=false) {
            stacks=std::min(20,stacks+std::clamp(extra,0,20)+(k==Kind::Collapse || k==Kind::Pulse ? 2 : k==Kind::Unmake ? 3 : 1));
            remaining=8.f;
            const double poison=stacks+(k==Kind::Collapse ? 2 : 0)+2.*surge;
            return int(std::round(poison*(1.+.10*stacks+.15*surge)*(stripped?1.15:1.)));
        }
    };
}
