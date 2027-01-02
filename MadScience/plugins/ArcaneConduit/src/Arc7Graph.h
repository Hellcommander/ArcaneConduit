#pragma once
#include <algorithm>
#include <cmath>
namespace ARC::Arc7::Graph {
struct Vec {float x,y,z;};
struct Pose { Vec channels[38]; };
inline constexpr Pose clips[12][10]={
#include "Arc7Bank.inl"
};
inline constexpr unsigned Clip(bool first,bool paired,bool left,bool sight){
    return (first?6u:0u)+(paired?(left?4u:2u):0u)+unsigned(sight);
}
inline Pose Mix(const Pose& a,const Pose& b,float w){
    Pose result{};
    for(int i=0;i<38;i++){
        auto x=a.channels[i],y=b.channels[i];
        result.channels[i]={x.x+w*(y.x-x.x),x.y+w*(y.y-x.y),x.z+w*(y.z-x.z)};
    }
    return result;
}
inline Pose Sample(unsigned clip,float age){
    if(clip>=12 || !(age>=0 && age<.30f)) return {};
    float frame=age*30.f;
    int i=std::min(8,static_cast<int>(frame));
    return Mix(clips[clip][i],clips[clip][i+1],frame-i);
}
struct Track {
    unsigned serial{},clip{};
    Pose previous{},start{};
    bool active{},interrupted{};
    void Reset(unsigned ticket){*this={}; serial=ticket;}
    Pose Tick(unsigned ticket,float age,unsigned route){
        if(serial!=ticket){
            start=previous;
            interrupted=active;
            serial=ticket;
            clip=route;
            active=age<.3f;
        }
        if(!(age>=0 && age<.3f))active=false;
        if(!active)return previous={};
        auto pose=Sample(clip,age);
        if(interrupted && age<.055f){
            float u=age/.055f;
            pose=Mix(start,pose,u*u*(3.f-2.f*u));
        }
        return previous=pose;
    }
};
}
