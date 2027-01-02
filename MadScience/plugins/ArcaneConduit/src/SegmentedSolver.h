#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace ARC::AdaptiveWhip {
// Measurements in metres between physics centres, independent of mesh pivots.
// Keep the original grip span fixed. The distal bar of the nunchaku is rigid.
struct Profile {
    const char* editor;
    std::string_view stem, selection, core;
    unsigned seats;
    float grip, compact, extended, packed, tipMass, stiffness, apex;
    bool tether, disarm;
    unsigned last() const { return seats-1; }
    // One mass unit per ordinary seat including the grip. The head uses
    // the solver's inverse-mobility ratio, shared by all its visual meshes.
    float linkMass(float kg,unsigned seat) const {
        if(seat>=seats || !std::isfinite(kg) || kg<=0) return 0;
        return kg*(seat==last()?tipMass:1.f)/(float(last())+tipMass);
    }
    float span(unsigned i,float deploy,float coil,float lock) const {
        if(i==1) return grip;
        return std::lerp(std::lerp(compact,extended,deploy)+
            (extended>compact?.026f:0.f)*coil,packed,lock);
    }
};
inline constexpr std::array profiles{
    Profile{"Arc_Weap_MagitechWhip","weap_magitech_whip","ag_whip:primary","AW_Core_11",
        12,.142f,.069f,.435f,.053f,1.f,1.f,.074f,true,true},
    Profile{"Arc_Weap_MagitechChain","weap_magitech_chain","ag_chain:primary","AW_Core_07",
        8,.125f,.122f,.386f,.098f,1.6f,1.1f,.082f,true,true},
    Profile{"Arc_Weap_MagitechFlail","weap_magitech_flail","ag_flail:primary","AW_Core_03",
        4,.213f,.213f,.59f,.204f,4.2f,.85f,.106f,false,false},
    Profile{"Arc_Weap_MagitechNunchaku","weap_magitech_nunchaku","ag_nunchaku:primary","AW_Core_02",
        3,.125f,.125f,.125f,.125f,1.7f,1.35f,.125f,false,false},
    Profile{"Arc_Weap_MagitechRope","weap_magitech_rope","ag_rope:primary","AW_Core_09",
        10,.105f,.105f,.359f,.079f,.85f,.72f,.074f,true,true}
};
inline std::array<unsigned,profiles.size()> enabledWeapons{};
inline const Profile* profile(unsigned weapon) {
    if(weapon) for(unsigned i=0;i<profiles.size();++i)
        if(enabledWeapons[i]==weapon) return &profiles[i];
    return nullptr;
}

// Project the entire moving line together, rather than steering independent
// rigid spokes from the grip. Two-way constraints let the head pull preceding
// links with it. Only the grip and first ferrule are kinematic.
template<class V> struct SegmentedSolver {
    static constexpr unsigned capacity=18;
    std::array<V,capacity> velocity{},before{},direction{};
    std::array<float,capacity> pitch{},mobility{};
    static float len(V v) {return std::sqrt(v.Dot(v));}
    static V unit(V d,V backup) {
        const float l=len(d);
        return l>.00001f?d*(1.f/l):backup;
    }
    static V limit(V d,float maxLength) {
        const float l=len(d);
        return l>maxLength?d*(maxLength/l):d;
    }
    template<class Joints>
    void solve(Joints& js,const Profile& rig,unsigned end,float h,float drive,float slack,V drift) {
        if(end<2 || h<=0) return;
        mobility[1]=0;
        js[1].p=js[1].rest;
        for(unsigned i=2;i<end;++i) {
            auto& p=js[i].p;
            const float u=float(i-1)/(end-2);
            const float inv=i+1==end ? 1.f/rig.tipMass:1.f;
            mobility[i]=inv;
            before[i]=p;
            // A light spring supplies the resting curve. The hand leads, the
            // tip catches up under tension, then coasts as tension falls.
            const float rate=std::lerp(8.f,4.f,u)*rig.stiffness+
                drive*std::lerp(58.f,23.f,u)*std::sqrt(inv);
            const float drag=std::exp(-h*(5.f+rate*.69f));
            const V gravity{0,0,-9.81f*slack};
            const V force=(js[i].rest-p)*(rate*rate)+gravity;
            p=p+drift+(velocity[i]+force*h)*(h*drag);
        }
        const auto constrain=[&](unsigned i) {
            auto& a=js[i-1].p;
            auto& b=js[i].p;
            const V delta=b-a;
            const V error=delta-unit(delta,direction[i])*pitch[i];
            const float weight=mobility[i]/(mobility[i]+mobility[i-1]);
            a=a+error*(1-weight);
            b=b-error*weight;
        };
        for(unsigned k=0;k<6;++k) {
            for(unsigned i=end-1;i>1;--i) constrain(i);
            for(unsigned i=2;i<end;++i) constrain(i);
        }
        // Remove residual stretch after a fast payout without forcing all
        // spans parallel. Prevent a 180 degree fold through the previous link.
        V prev=direction[1];
        for(unsigned i=2;i<end;++i) {
            const V origin=js[i-1].p;
            V d=unit(js[i].p-origin,direction[i]);
            if(d.Dot(prev)<-.73f) {
                const auto tangent=d-prev*d.Dot(prev);
                d=len(tangent)>.00001f ? unit(tangent,direction[i])*.683447f-prev*.73f : direction[i];
            }
            js[i].p=origin+d*pitch[i];
            velocity[i]=limit((js[i].p-before[i]-drift)*(1.f/h),68.f);
            prev=d;
        }
    }
};
}
