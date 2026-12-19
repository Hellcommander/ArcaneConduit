#pragma once
#include <algorithm>
#include <cmath>
#include <array>
namespace CombatShields::Bash {
struct V {
    float x{},y{},z{};
    V operator+(V b) const { return {x+b.x,y+b.y,z+b.z}; }
    V operator-(V b) const { return {x-b.x,y-b.y,z-b.z}; }
    V operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(V b) const { return x*b.x+y*b.y+z*b.z; }
    float norm2() const { return dot(*this); }
};
struct Pose {
    V origin{},right{},front{},up{};
    float scale{1};
    bool valid() const {
        auto unit=[](V a){return std::abs(a.norm2()-1)<.025f;};
        return scale>.5f && scale<1.6f && std::isfinite(origin.norm2()) &&
            unit(right) && unit(front) && unit(up) &&
            std::abs(right.dot(front))<.025f && std::abs(front.dot(up))<.025f &&
            std::abs(up.dot(right))<.025f;
    }
    V local(V p) const {
        V d=p-origin;
        return V{d.dot(right),d.dot(front),d.dot(up)}*(1.f/scale);
    }
};
}
#include "Plate.h"
namespace CombatShields::Bash {
inline bool touches(V p,float radius) {
    return radius>=0 && Plate::contactTime(p,{},radius)<=1;
}
// Interpolate in the moving shield's local frame. Never bridge camera or cell jumps.
inline float contact(const Pose& from,const Pose& to,V center,float radius) {
    if(!to.valid() || !std::isfinite(center.norm2()) || !(radius>0)) return 2;
    const V end=to.local(center);
    if(!from.valid() || (from.origin-to.origin).norm2()>.81f ||
       from.front.dot(to.front)<.5f || from.up.dot(to.up)<.5f)
        return touches(end,radius/to.scale)?1.f:2.f;
    V start=from.local(center);
    // Continuous local sweep. Subdivide only scale changes, never skip thin edges.
    const int steps=1+int(std::abs(to.scale-from.scale)*100);
    for(int i=0;i<steps;++i){
        float t=float(i)/steps;
        V delta=(end-start)*(1.f/steps);
        float hit=Plate::contactTime(start+delta*float(i),delta,radius/(from.scale+t*(to.scale-from.scale)));
        if(hit<=1)return (i+hit)/steps;
    }
    return 2;
}
}
