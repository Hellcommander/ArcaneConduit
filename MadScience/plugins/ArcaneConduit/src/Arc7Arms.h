#pragma once
#include "Arc7Motion.h"
#include <bit>
#include <cstdint>

namespace ARC::Arc7
{
    // The visual tick owns the kit clocks. The camera pass consumes their
    // samples only after native IK and the DualWield mirror have finished.
    inline std::atomic<unsigned> visible{};
    inline std::atomic<std::uint64_t> graphClock[2]{};
    inline std::atomic<bool> drawn{}, occupiedLeft{};

    struct Gesture {
        float back, lift, pitch, cant, elbow, trigger, grip, thumb, roll;
    };

    // Timing follows Fire.csv. Finger pressure precedes the elbow catch.
    struct Pressure { float ms, trigger, squeeze, thumb, roll, fp, tp; };
    inline Pressure PressureAt(float age) {
        constexpr Pressure keys[]{
            {0,  .235f,.030f,.014f,0,0,0},
            {12, .287f,.057f,.021f,-.005f,.002f,.003f},
            {36, .294f,.091f,.037f,.011f,.019f,.043f},
            {62, .241f,.102f,.051f,.028f,.044f,.112f},
            {84, .155f,.085f,.055f,.041f,.040f,.151f},
            {105,.064f,.063f,.048f,.036f,.023f,.128f},
            {128,.012f,.039f,.033f,.019f,.009f,.077f},
            {156,0,.024f,.019f,-.004f,-.004f,.018f},
            {180,0,.017f,.011f,-.009f,-.005f,-.012f},
            {210,0,.008f,.004f,-.003f,0,-.006f},
            {246,0,.002f,0,0,0,.002f},
            {275,0,0,0,0,0,0}
        };
        auto a=keys[0];
        for (unsigned i=1;i<sizeof(keys)/sizeof(*keys);++i) {
            auto b=keys[i];
            if (age*1000.f<b.ms) {
                float t=Ease((age*1000.f-a.ms)/(b.ms-a.ms));
                return {age*1000.f, a.trigger+t*(b.trigger-a.trigger),a.squeeze+t*(b.squeeze-a.squeeze),
                    a.thumb+t*(b.thumb-a.thumb),a.roll+t*(b.roll-a.roll),
                    a.fp+t*(b.fp-a.fp),a.tp+t*(b.tp-a.tp)};
            }
            a=b;
        }
        return a;
    }
    inline Gesture GestureAt(float age,float draw,float charge,bool first,bool paired,bool left,bool sight) {
        const auto k=FireAt(age);
        const auto p=PressureAt(age);
        const float sign=left?-1.f:1.f;
        const float ready=Ease(draw/.24f),raise=Ease(draw/.085f)*(1-ready);
        const float tension=ready*std::clamp(charge,0.f,1.f);
        const float aim=sight?(first?.24f:.54f):1.f;
        const float recoil=first?(paired?.74f:.55f):(paired?1.24f:1.f);
        const float wrist=first?(paired?.55f:.42f):(paired?1.14f:.92f);
        constexpr float rad=.01745329252f;
        return {
            aim*(.021f*raise+.009f*tension+recoil*k.back*.001f),
            aim*(-.023f*raise+recoil*k.lift*.001f),
            aim*(-.135f*raise+wrist*k.pitch*rad),
            sign*aim*((paired?.048f:.009f)*ready+.092f*raise+wrist*k.cant*rad),
            sign*((first?.042f:.093f)*(paired?1.f:.58f)*ready+.032f*tension+
                (first?p.fp:p.tp)*(paired?1.f:.82f)),
            p.trigger+.065f*tension, .04f*ready+.047f*tension+p.squeeze,
            .017f*ready+.023f*tension+p.thumb, sign*p.roll*(first?.5f:1.f)
        };
    }
    // Rebase interrupted recovery on its actual last displayed pose.
    struct Recoil {
        Gesture last{},offset{};
        float prior{1};
        Gesture sample(float age,Gesture g) {
            constexpr float Gesture::* fields[]{&Gesture::back,&Gesture::lift,&Gesture::pitch,
                &Gesture::cant,&Gesture::elbow,&Gesture::trigger,&Gesture::grip,&Gesture::thumb,&Gesture::roll};
            for(auto field:fields) {
                if(age<prior) offset.*field=(prior<.275f || last.back!=0.f) ? last.*field-g.*field : 0.f;
                g.*field+=(offset.*field)*(1.f-Ease(age/.055f));
            }
            prior=age;
            return last=g;
        }
    };

    // Distance along the shoulder-to-wrist line and perpendicular bend.
    struct Bend { float reach, along, across; };
    inline Bend Triangle(float a, float b, float distance)
    {
        if (!(a>.12f && b>.12f && a<.55f && b<.55f && distance>.04f && distance<1.6f)) return {};
        const float r = std::clamp(distance, std::abs(a-b)+.002f, a+b-.0001f);
        const float x = (a*a-b*b+r*r)/(2.f*r);
        return {r,x,std::sqrt(std::max(0.f,a*a-x*x))};
    }
}
