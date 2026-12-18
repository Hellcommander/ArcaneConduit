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
// Meters in CS770_Body space. Keep the exposed grip and energy surface out.
struct Box { V center,half; };
inline constexpr Box boxes[]{
    {{0,.18f,.035f},{.247f,.047f,.185f}},    // face
    {{0,.218f,0},{.102f,.027f,.102f}},       // reactor boss
    {{0,.17f,.263f},{.222f,.043f,.043f}},    // brow
    {{0,.17f,.343f},{.141f,.04f,.037f}},
    {{-.264f,.17f,.076f},{.030f,.046f,.158f}}, // left lip
    {{.264f,.17f,.076f},{.030f,.046f,.158f}},  // right lip
    {{0,.17f,-.243f},{.207f,.045f,.093f}},    // skirt and pointed toe
    {{0,.17f,-.384f},{.158f,.045f,.048f}},
    {{0,.17f,-.481f},{.099f,.038f,.049f}},
    {{0,.17f,-.565f},{.048f,.03f,.035f}}
};
inline float excess(float a,float half){return (std::max)(0.f,std::abs(a)-half);}
inline bool touches(V p,float radius) {
    for (auto box:boxes) {
        V d=p-box.center;
        V gap{excess(d.x,box.half.x),excess(d.y,box.half.y),excess(d.z,box.half.z)};
        if(gap.norm2()<=radius*radius)return true;
    }
    return false;
}
// Interpolate in the moving shield's local frame. Never bridge camera or cell jumps.
inline float contact(const Pose& from,const Pose& to,V center,float radius) {
    if(!to.valid() || !std::isfinite(center.norm2()) || !(radius>0)) return 2;
    const V end=to.local(center);
    if(!from.valid() || (from.origin-to.origin).norm2()>.81f ||
       from.front.dot(to.front)<.5f || from.up.dot(to.up)<.5f)
        return touches(end,radius/to.scale)?1.f:2.f;
    V start=from.local(center);
    int steps=std::clamp(int(std::ceil(std::sqrt((end-start).norm2())/.035f)),1,48);
    for(int i=0;i<=steps;++i) {
        const float t=float(i)/steps;
        if(touches(start+(end-start)*t,radius/(from.scale+t*(to.scale-from.scale))))return t;
    }
    return 2;
}
}
