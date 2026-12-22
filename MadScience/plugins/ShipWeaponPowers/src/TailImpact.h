#pragma once
#include <algorithm>
#include <cmath>

namespace SWP::TailImpact
{
    // Relative motion in metres. Sweep the entire interval, including contacts
    // that begin and end between samples. Reject discontinuities and resting rubs.
    struct Point { float x,y,z; };
    constexpr float Dot(Point a,Point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    constexpr bool Crosses(Point a,Point b,float radius)
    {
        Point d{b.x-a.x,b.y-a.y,b.z-a.z};
        const float dd=Dot(d,d);
        const float t=dd>0 ? std::clamp(-Dot(a,d)/dd,0.f,1.f):0.f;
        Point p{a.x+t*d.x,a.y+t*d.y,a.z+t*d.z};
        return Dot(p,p)<=radius*radius;
    }
    constexpr float Force(float speed)
    {
        return speed>=12.f && speed<=700.f ? std::min(.32f,.025f+.0018f*(speed-12.f)):0.f;
    }
    constexpr bool Strike(bool touched,float cooldown,float force)
    {
        return !touched && cooldown<=0 && force>0;
    }
    struct Damage { float shield,hull; };
    constexpr Damage Split(float force,float shield)
    {
        const float absorbed=std::min(force,std::max(0.f,shield));
        return {absorbed,.45f*(force-absorbed)};
    }
    static_assert(Split(.25f,1.f).shield==.25f && Split(.25f,1.f).hull==0);
    static_assert(Split(.25f,.125f).shield==.125f && Split(.25f,.125f).hull==.05625f);
    static_assert(Split(.32f,0.f).hull>.143f && Split(.32f,0.f).hull<.145f);
    static_assert(Crosses({-10,0,0},{10,0,0},2));
    static_assert(!Crosses({-10,3,0},{10,3,0},2));
    static_assert(!Crosses({4,0,0},{5,0,0},2));
    static_assert(Crosses({0,0,0},{0,0,0},2));
    static_assert(!Strike(true,0,Force(100)) && !Strike(false,.5f,Force(100)));
    static_assert(Strike(false,0,Force(100)) && Force(200)==.32f);
    static_assert(Force(11)==0 && Force(701)==0);
}
