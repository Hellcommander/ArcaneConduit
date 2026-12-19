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
// The blocked capture put the upper rail at the reticle. Aim 65 mm
// lower on the pane, raising the arm without moving the hand off its grip.
inline float guardLift(float sightZ){
    return std::clamp(sightZ-.147f-raiseKeys[16].z,.006f,.243f);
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
struct Track {
    float lift{},bash{1},impact{1},brace{},lowerBlend{};
    Key step(float dt,bool held,bool strike,bool recoil){
        if (strike) { bash=0; brace=lift*(60.f/16.f); }
        if (recoil) impact=0;
        lift=std::clamp(lift+(held ? dt : -dt),0.f,16.f/60);
        lowerBlend=std::clamp(lowerBlend+(held ? -dt : dt)*18.f,0.f,1.f);
        Key k=mix(sample(raiseKeys,lift),sample(lowerKeys,16.f/60-lift),lowerBlend);
        if (bash<31.f/60) {
            const auto b=mix(sample(bashKeys,bash),sample(braceBashKeys,bash),brace);
            k=mix(k,b,std::clamp((.517f-bash)*6.f,0.f,1.f));
            bash+=dt;
        }
        if (impact<.25f) {
            const auto r=sample(impactKeys,impact);
            k.x+=r.x-impactKeys[0].x;
            k.y+=r.y-impactKeys[0].y;
            k.z+=r.z-impactKeys[0].z;
            k.yaw+=r.yaw-impactKeys[0].yaw;
            impact+=dt;
        }
        return k;
    }
};
struct Arm {
    V elbow,wrist,grip,right,front;
};
// Chest-relative target. Solve against live lengths to avoid stretching custom rigs.
inline Arm solve(Key k,V shoulder,float upper,float lower){
    const float c=std::cos(k.yaw),s=std::sin(k.yaw);
    V right{c,s,0},front{-s,c,0};
    const V offset=right*(-.034f)+front*(-.075f)+V{0,0,-.021f};
    const V delta=V{k.x,k.y,k.z}+offset-shoulder;
    const V dir=unit(delta);
    float d=std::clamp(std::sqrt(delta.norm2()),std::abs(upper-lower)+.005f,upper+lower-.005f);
    const float along=(upper*upper-lower*lower+d*d)/(2*d);
    const V pole{-.66f,-.25f,-1};
    const V side=unit(pole-dir*pole.dot(dir));
    V wrist=shoulder+dir*d;
    return {shoulder+dir*along+side*std::sqrt((std::max)(0.f,upper*upper-along*along)),
        wrist,wrist-offset,right,front};
}
}

