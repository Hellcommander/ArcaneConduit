#pragma once
#include "Bash.h"
#include "MotionKeys.h"
#include <cstddef>

namespace CombatShields::Motion {
using Bash::V;
// NiAVObject stores world axes in rows. Matrix * point instead takes a column.
template<class Matrix> inline V worldAxis(const Matrix& rotation,int i){
    const auto& row=rotation.entry[i];
    return {row[0],row[1],row[2]};
}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V v){return v*(1.f/std::sqrt((std::max)(1.e-10f,v.norm2())));}
inline Key mix(Key a,Key b,float t){
    return {a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.yaw+(b.yaw-a.yaw)*t};
}
template<std::size_t N> Key sample(const Key (&keys)[N],float t){
    const float f=std::clamp(t*60.f,0.f,float(N-1));
    const auto i=(std::min)(std::size_t(f),N-2);
    return mix(keys[i],keys[i+1],f-float(i));
}
enum class Strike { none, bash, sweep, rise };
inline float ease(float t){
    t=std::clamp(t,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
// One chest-local target for both skeletons. Keep the sight ray inside
// the clear pane, left of the weapon hand. Never use the chase camera origin.
struct Sight {
    float x{},z{.342f};
    static Sight project(V eye,V aim){
        if(!(eye.norm2()<1.f && aim.y>.55f && std::isfinite(aim.norm2()))) return {};
        constexpr auto rest=raiseKeys[16];
        const float depth=rest.y+.027f+.169f*std::cos(rest.yaw)+.080f*std::sin(rest.yaw);
        const auto ray=eye+aim*((depth-eye.y)/aim.y);
        return {std::clamp(ray.x,-.065f,.055f),std::clamp(ray.z,.180f,.422f)};
    }
    Key place(Key k) const {
        constexpr auto rest=raiseKeys[16];
        const float dx=x-.080f*std::cos(rest.yaw)+.169f*std::sin(rest.yaw)-rest.x;
        // At x=80 mm the crystal spans approx. 135..300 mm above
        // the grip. Leave room for recoil and knuckle offsets on both sides.
        const float dz=z-.215f-rest.z;
        // Carry low and outboard. Blend continuously through windups and
        // recoil, leaving the authored stroke intact above guard height.
        const float up=ease((k.z-raiseKeys[0].z)/(rest.z-raiseKeys[0].z));
        k.x+=.039f+(dx-.039f)*up;
        k.y+=.121f-.094f*up;
        k.z+=.149f+(dz-.149f)*up;
        k.yaw-=.19f*(1.f-up);
        return k;
    }
};
struct SightFilter {
    Sight current{};
    bool initialized{};
    Sight update(Sight target,float dt){
        if(!initialized) current=target;
        initialized=true;
        const float blend=1.f-std::exp(-24.f*std::clamp(dt,0.f,.1f));
        current.x+=(target.x-current.x)*blend;
        current.z+=(target.z-current.z)*blend;
        return current;
    }
};
// Wind up from the actual grip, drive through contact, then blend back to
// the current guard/carry target. Distances in metres, yaw in radians.
inline Key special(Strike move,float t,Key start,Key rest){
    const bool sweep=move==Strike::sweep;
    const Key wind=sweep ? Key{-.425f,.345f,-.025f,.69f} : Key{-.285f,.325f,-.134f,.16f};
    const Key hit=sweep ? Key{-.118f,.515f,.032f,-.35f} : Key{-.235f,.551f,.123f,.035f};
    const float peak=sweep ? .245f : .285f;
    if(t<.115f) return mix(start,wind,ease(t/.115f));
    if(t<peak) return mix(wind,hit,ease((t-.115f)/(peak-.115f)));
    return mix(hit,rest,ease((t-peak)/.265f));
}
struct Track {
    Strike move{Strike::bash};
    Key last{raiseKeys[0]},start{},basePose{raiseKeys[0]};
    float drive{};
    float lift{},bash{1},impact{1},brace{},lowerBlend{};
    Key step(float dt,bool held,bool strike,bool recoil,Strike action=Strike::bash,bool rushing=false){
        if (strike) { move=action; start=action==Strike::bash ? basePose : last; }
        if (strike) { bash=0; brace=lift*(60.f/16.f); }
        if (recoil) impact=0;
        // Keep the authored curve and strike clocks. Play the 16-frame
        // defensive raise in 178 ms, retaining the original release speed.
        lift=std::clamp(lift+(held ? 1.5f*dt : -dt),0.f,16.f/60);
        lowerBlend=std::clamp(lowerBlend+(held ? -dt : dt)*18.f,0.f,1.f);
        Key k=mix(sample(raiseKeys,lift),sample(lowerKeys,16.f/60-lift),lowerBlend);
        drive=std::clamp(drive+(rushing ? 9.f : -6.f)*dt,0.f,1.f);
        k=mix(k,{-.237f,.485f,.025f,.04f},ease(drive));
        if (move!=Strike::bash && bash<.55f) {
            k=special(move,bash,start,k);
            bash+=dt;
        } else if (bash<31.f/60) {
            auto b=mix(sample(bashKeys,bash),sample(braceBashKeys,bash),brace);
            // A partial raise/lower is not a linear mix of the two rest poses.
            // Carry its residual through windup only. Recoil is added separately.
            if (bash<.10f) {
                const auto ref=mix(bashKeys[0],braceBashKeys[0],brace);
                const float w=1.f-ease(bash/.10f);
                b.x+=(start.x-ref.x)*w;
                b.y+=(start.y-ref.y)*w;
                b.z+=(start.z-ref.z)*w;
                b.yaw+=(start.yaw-ref.yaw)*w;
            }
            k=mix(k,b,std::clamp((.517f-bash)*6.f,0.f,1.f));
            bash+=dt;
        }
        basePose=k;
        if (impact<.25f) {
            const auto r=sample(impactKeys,impact);
            k.x+=r.x-impactKeys[0].x;
            k.y+=r.y-impactKeys[0].y;
            k.z+=r.z-impactKeys[0].z;
            k.yaw+=r.yaw-impactKeys[0].yaw;
            impact+=dt;
        }
        last=k;
        return k;
    }
};
struct Arm {
    V elbow,wrist,grip,right,front;
};
// Chest-relative target. Solve against live lengths to avoid stretching custom rigs.
inline Arm solve(Key k,V shoulder,float upper,float lower,float chestHeight=1.25f){
    const float c=std::cos(k.yaw),s=std::sin(k.yaw);
    V right{c,s,0},front{-s,c,0};
    // Tuck the elbow as the chest drops. Keep the grip bar vertical.
    const float low=ease((.86f-chestHeight)/.45f);
    const float floorZ=-Bash::Plate::tree[0].z*Bash::Plate::unit+.045f-chestHeight;
    k.x+=.045f*low;
    k.z=(std::max)(floorZ,k.z);
    const V offset=right*(-.034f)+front*(-.075f)+V{0,0,-.021f};
    V delta=V{k.x,k.y,k.z}+offset-shoulder;
    // At full extension shorten the horizontal reach before losing clearance.
    const float reach=upper+lower-.005f;
    const float minZ=floorZ+offset.z-shoulder.z;
    if(minZ>0 && delta.norm2()>reach*reach && delta.z*reach<minZ*std::sqrt(delta.norm2())) {
        const float dz=(std::min)(minZ,reach);
        const float planar=std::sqrt((std::max)(0.f,reach*reach-dz*dz));
        delta=unit({delta.x,delta.y,0})*planar+V{0,0,dz};
    }
    const V dir=unit(delta);
    float d=std::clamp(std::sqrt(delta.norm2()),std::abs(upper-lower)+.005f,upper+lower-.005f);
    const float along=(upper*upper-lower*lower+d*d)/(2*d);
    const V pole{-.66f,-.25f,-1+.92f*low};
    const V side=unit(pole-dir*pole.dot(dir));
    V wrist=shoulder+dir*d;
    return {shoulder+dir*along+side*std::sqrt((std::max)(0.f,upper*upper-along*along)),
        wrist,wrist-offset,right,front};
}
}

