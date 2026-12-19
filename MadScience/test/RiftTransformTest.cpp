#include "../plugins/ArcaneConduit/src/RiftTransform.h"
#include <cassert>
#include <cstdio>

struct V {
    float x,y,z;
    float Dot(V b) const {return x*b.x+y*b.y+z*b.z;}
    V Cross(V b) const {return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
    V operator*(float s) const {return {x*s,y*s,z*s};}
    V operator+(V b) const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b) const {return {x-b.x,y-b.y,z-b.z};}
    float Unitize() {
        float l=std::sqrt(Dot(*this));
        if(l>0) *this=*this*(1/l);
        return l;
    }
};
int main() {
    using Frame=ARC::RiftTransform::Basis<V>;
    V axes[]={{0,0,1},{0,0,-1},{1,0,0},{0,1,0},{1,2,3},{-1,3,-7},{0,0,0}};
    for(auto n:axes) {
        Frame a(n);
        auto d=a.normal;
        assert(a.crosses(d*(-1.f),d,1));
        assert(!a.crosses(d,d*(-1.f),1));
        assert(!a.crosses(a.right*1.1f-d,a.right*1.1f+d,1));
        assert(a.crosses(a.right*0.99f-d,a.right*0.99f+d,1));
        assert(!a.crosses(d,d,1));
        for(auto m:axes) {
            Frame b(m);
            V v={-2,4,-6};
            auto out=a.rotate(v,b);
            auto err=b.rotate(out,a)-v;
            assert(err.Dot(err)<1e-8f);
            assert(std::abs(v.Dot(v)-out.Dot(out))<0.0001f);
            assert(std::abs(a.offset(v,b).Dot(b.normal))<0.0001f);
        }
    }
    puts("Passed 35 crossing checks and 49 transform round trips.");
}
