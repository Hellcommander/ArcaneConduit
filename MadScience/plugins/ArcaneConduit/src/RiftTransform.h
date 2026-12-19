#pragma once
#include <cmath>

namespace ARC::RiftTransform
{
    // Local coordinates travel with the aperture. Keep the world up direction
    // when possible, switching reference axes for near-vertical openings.
    template<class V> struct Basis {
        V right, up, normal;
        explicit Basis(V axis) : normal(axis)
        {
            if (normal.Unitize() < 1.e-5f) normal = V{0,1,0};
            const V ref = std::abs(normal.z) > 0.999f ? V{0,1,0} : V{0,0,1};
            right = normal.Cross(ref);
            right.Unitize();
            up = right.Cross(normal);
        }
        V rotate(const V& v, const Basis& to) const
        {
            return to.right*v.Dot(right) + to.up*v.Dot(up) + to.normal*v.Dot(normal);
        }
        V offset(const V& v, const Basis& to) const
        {
            return to.right*v.Dot(right) + to.up*v.Dot(up);
        }
        bool crosses(const V& prev, const V& next, float radius) const
        {
            const float d0=prev.Dot(normal), d1=next.Dot(normal);
            if (!(d0 < 0 && d1 >= 0 && radius > 0)) return false;
            const auto at=prev+(next-prev)*(d0/(d0-d1));
            return at.Dot(at) <= radius*radius;
        }
    };
}
