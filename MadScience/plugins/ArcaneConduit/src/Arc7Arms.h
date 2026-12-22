#pragma once
#include "Arc7Motion.h"

namespace ARC::Arc7
{
    // The visual tick owns the kit clocks. The camera pass consumes their
    // samples only after native IK and the DualWield mirror have finished.
    inline std::atomic<unsigned> visible{};
    inline std::atomic<float> shotAge[2]{}, windup{};
    inline std::atomic<bool> drawn{}, occupiedLeft{};

    struct Gesture {
        float back, lift, pitch, cant, elbow, trigger, grip;
    };

    inline Gesture GestureAt(float age, float draw, float charge, bool first, bool paired, bool left, bool sight)
    {
        const float sign = left ? -1.f : 1.f;
        const float ready = Ease(draw/.24f);
        const float raise = Ease(draw/.085f)*(1.f-ready);
        const float snap = Ease(age/.042f)*(1.f-Ease((age-.042f)/.112f));
        const float catchLoad = Ease((age-.086f)/.073f)*(1.f-Ease((age-.159f)/.116f));
        const float tension = ready*std::clamp(charge,0.f,1.f);
        const float k = (first ? .70f : 1.f)*(sight ? .38f : 1.f);
        const float brace = paired ? 1.f : .74f;
        return {
            k*(.029f*raise + .014f*tension + .036f*brace*snap + .005f*catchLoad),
            k*(-.027f*raise + .008f*brace*snap - .004f*catchLoad),
            k*(-.16f*raise + .135f*brace*snap - .035f*catchLoad),
            k*sign*((paired ? .077f : .022f)*ready + .13f*raise + .05f*snap),
            sign*(first ? .7f : 1.f)*((paired ? .128f : .065f)*ready + .085f*snap + .046f*tension),
            .29f*(1.f-Ease((age-.035f)/.099f)) + .09f*tension,
            .044f*ready + .055f*tension + .088f*snap + .026f*catchLoad
        };
    }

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
