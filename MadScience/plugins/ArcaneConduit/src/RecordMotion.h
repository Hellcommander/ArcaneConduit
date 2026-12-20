#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ARC::RecordMotion
{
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
