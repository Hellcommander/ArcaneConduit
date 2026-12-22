#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ARC::RecordMotion
{
    // Add the exact vertical displacement over a tick to the engine's
    // base velocity. Remove it before homing so the arc cannot compound.
    struct Loft {
        float span{}, apex{}, elapsed{}, lift{};
        void Begin(float distance, float speed, float height, float tangent) {
            span=std::clamp(distance/(std::max)(speed,.1f),.15f,6.f);
            apex=(std::min)(height,.25f*speed*span*tangent);
        }
        float Step(float dt) {
            if (!(dt>0.f && span>0.f && elapsed<span)) return lift=0.f;
            const float before=elapsed/span;
            elapsed=(std::min)(span,elapsed+dt);
            const float after=elapsed/span;
            return lift=4.f*apex*(after-before)*(1.f-before-after)/dt;
        }
    };

    inline float Fuel(float age, float tau) {
        return std::exp(-age / (std::max)(.01f,tau));
    }

    // Fan out around the incoming axis, including near-vertical shots.
    template<class V>
    V Fan(V axis, float radians) {
        const float flat = std::hypot(axis.x,axis.y);
        const V side = flat>.001f ? V{-axis.y/flat,axis.x/flat,0.f} : V{1.f,0.f,0.f};
        const float c=std::cos(radians), s=std::sin(radians);
        return {axis.x*c+side.x*s,axis.y*c+side.y*s,axis.z*c};
    }

    // Predict the next position, project a taut chain onto its sphere, and
    // steer toward that point. Slack leaves the engine velocity unchanged.
    template<class V>
    V Tether(V offset, V velocity, float length, float dt, float swing) {
        if (!(dt>0.f && length>0.f)) return velocity;
        V p{offset.x+dt*velocity.x,offset.y+dt*velocity.y,offset.z+dt*velocity.z};
        const float r=std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);
        if (r<=length) return velocity;
        const float angle=swing*dt, c=std::cos(angle), s=std::sin(angle);
        const float q=length/r;
        return {((p.x*c-p.y*s)*q-offset.x)/dt,((p.y*c+p.x*s)*q-offset.y)/dt,(p.z*q-offset.z)/dt};
    }

    // Runtime forms quantize magnitudes in 5% steps. Round down before
    // spawning siblings so rounding cannot amplify the paid effect.
    inline float Share(int count, float limit=1.f) {
        const float fraction=(std::min)(limit,1.f/std::clamp(count,1,16));
        return std::floor(20.f*std::clamp(fraction,.05f,1.f))*.05f;
    }

    // Needle volleys re-form toward the closest hostile over a short
    // interval. Scatter is deterministic for a given projectile and strand.
    inline float StrandPhase(unsigned id, int index) {
        return static_cast<float>(id%360)*.017453293f + 2.39996323f*index;
    }
    inline float StrandAngle(int index, int count, float cone) {
        return cone*std::sqrt((index+.5f)/(std::max)(1,count));
    }

    struct SplitTravel {
        float metres{};
        bool Advance(float distance, float threshold) {
            if (distance>0.f && distance<200.f) metres+=distance;
            return metres>=threshold;
        }
    };

    // A ring perpendicular to the shot. A two-way split mirrors the
    // lateral velocity, and four children occupy two orthogonal planes.
    template<class V>
    V Cone(V axis, float angle, float phase) {
        const float flat=std::hypot(axis.x,axis.y);
        const V side=flat>1e-6f ? V{-axis.y/flat,axis.x/flat,0.f} : V{1.f,0.f,0.f};
        const V up{axis.y*side.z-axis.z*side.y,axis.z*side.x-axis.x*side.z,axis.x*side.y-axis.y*side.x};
        const float a=std::cos(angle), b=std::sin(angle)*std::cos(phase), c=std::sin(angle)*std::sin(phase);
        return {axis.x*a+side.x*b+up.x*c,axis.y*a+side.y*b+up.y*c,axis.z*a+side.z*b+up.z*c};
    }

    // Integrate a circular transverse offset as a velocity for the real missile.
    // Transport the radial vector when homing changes the forward axis.
    template<class V>
    struct Helix {
        V radial{}, lateral{};
        V Step(V axis, float speed, float radius, float turns, float dt) {
            lateral = {};
            if (!(dt > 0 && speed > 0 && radius > 0 && turns > 0)) return lateral;
            const auto dot = [](V a,V b) { return a.x*b.x+a.y*b.y+a.z*b.z; };
            const float proj = dot(radial,axis);
            V r{radial.x-axis.x*proj,radial.y-axis.y*proj,radial.z-axis.z*proj};
            if (dot(r,r)<1e-6f)
                r = std::abs(axis.z)<.9f ? V{-axis.y,axis.x,0.f} : V{axis.z,0.f,-axis.x};
            const float inv = 1.f/std::sqrt(dot(r,r));
            r = V{r.x*inv,r.y*inv,r.z*inv};
            const V tangent{axis.y*r.z-axis.z*r.y,axis.z*r.x-axis.x*r.z,axis.x*r.y-axis.y*r.x};
            const float omega = 6.2831853f*turns;
            const float c = std::cos(omega*dt), sn = std::sin(omega*dt);
            radial = V{r.x*c+tangent.x*sn,r.y*c+tangent.y*sn,r.z*c+tangent.z*sn};
            const float scale = (std::min)(radius,.7f*speed/omega)/dt;
            lateral = V{(radial.x-r.x)*scale,(radial.y-r.y)*scale,(radial.z-r.z)*scale};
            return lateral;
        }
    };

    struct Settings {
        int homing{}, pierces{}, orbit{}, bounces{}; // %, extra actors, tenths of a second, walls
        constexpr bool Active() const { return homing || pierces || orbit || bounces; }
        constexpr float Cost(float effects) const {
            return homing * .10f + pierces * (4.f + effects) + orbit * .8f + bounces * 5.f;
        }
        bool operator==(const Settings&) const = default;
    };

    struct Contacts {
        std::array<std::uint32_t,3> passed{};
        int count{}, reflected{};
        bool Seen(std::uint32_t actor) const {
            return actor && std::find(passed.begin(), passed.end(), actor) != passed.end();
        }
        bool Pierce(std::uint32_t actor, int limit) {
            if (!actor || Seen(actor) || count >= limit || count >= 3) return false;
            passed[count++] = actor;
            return true;
        }
    };

    template<class V>
    bool Reflect(V& velocity, V normal) {
        const float n2 = normal.x*normal.x+normal.y*normal.y+normal.z*normal.z;
        if (!(n2 > 1e-6f) || !std::isfinite(n2)) return false;
        const float dot = velocity.x*normal.x+velocity.y*normal.y+velocity.z*normal.z;
        if (!std::isfinite(dot) || std::abs(dot)<1e-5f) return false;
        const float k = 2.f*dot/n2;
        velocity = V{(velocity.x-k*normal.x)*.85f,(velocity.y-k*normal.y)*.85f,
                     (velocity.z-k*normal.z)*.85f};
        return true;
    }

    // Steer toward a 2 m horizontal ring at muzzle height. Only change
    // velocity: the engine still sweeps the missile against real geometry.
    template<class V>
    V OrbitVelocity(V offset, float speed) {
        const float r = std::hypot(offset.x,offset.y);
        const float x = r > .001f ? offset.x/r : 1.f, y = r > .001f ? offset.y/r : 0.f;
        const float radial = std::clamp((2.f-r)*6.f,-8.f,8.f);
        V v{x*radial-y*9.f,y*radial+x*9.f,std::clamp(-offset.z*5.f,-5.f,5.f)};
        const float scale = (std::min)(1.f,speed/std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z));
        return {v.x*scale,v.y*scale,v.z*scale};
    }
}
