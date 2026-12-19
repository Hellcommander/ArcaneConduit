#pragma once
// Included after Bash::V. Static preorder hierarchy, no allocations in physics callbacks.
namespace CombatShields::Bash::Plate {
struct Node {short x,y,z,X,Y,Z; unsigned short skip,first,count;};
#include "PlateData.inl"
constexpr float unit=.000025f;
inline V point(unsigned i) {
    const auto& p=points[i];
    return {p[0]*unit,p[1]*unit,p[2]*unit};
}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline bool slab(float s,float d,float lo,float hi,float& a,float& b){
    if(std::abs(d)<1e-9f)return s>=lo && s<=hi;
    float u=(lo-s)/d,v=(hi-s)/d;
    if(u>v)std::swap(u,v);
    a=(std::max)(a,u);b=(std::min)(b,v);
    return a<=b;
}
// First intersection of the moving centre with a sphere, or with an edge
// cylinder when p and d have been projected perpendicular to that edge.
inline float root(V p,V d,float r){
    double c=double(p.dot(p))-double(r)*r;
    if(c<=0)return 0;
    double b=p.dot(d),a=d.dot(d);
    if(b>=0 || a<1.e-20)return 2;
    double disc=b*b-a*c;
    return disc<0 ? 2.f : float(c/(-b+std::sqrt(disc)));
}
inline void triangle(V s,V d,float r,V a,V b,V c,float& best){
    const V n=cross(b-a,c-a);
    const float len=std::sqrt(n.norm2());
    if(len<1e-12f)return;
    const V normal=n*(1.f/len);
    const float height=(s-a).dot(normal), rate=d.dot(normal);
    const float gap=height-std::clamp(height,-r,r);
    float t=0;
    if(std::abs(gap)>1e-6f){
        if(gap*rate>=0)return;
        t=-gap/rate;
        if(t>1 || t>=best)return;
    }
    const V p=s+d*t;
    const auto side=[&](V u,V v){return cross(v-u,p-u).dot(normal)>=-2e-8f;};
    if(side(a,b)&&side(b,c)&&side(c,a)){best=t;return;}
    if(r<=0)return;
    auto edge=[&](V u,V v){
        const V e=v-u,rel=s-u;
        const float cap=root(rel,d,r);
        if(cap<=1 && cap<best)best=cap;
        const float inv=1.f/e.norm2();
        const float h=rel.dot(e)*inv,k=d.dot(e)*inv;
        const float q=root(rel-e*h,d-e*k,r);
        if(q<=1 && q<best && h+k*q>=0 && h+k*q<=1)best=q;
    };
    edge(a,b);edge(b,c);edge(c,a);
}
inline float sweep(V s,V d,float radius){
    if(!(radius>=0 && std::isfinite(radius) && std::isfinite(s.norm2()) && std::isfinite(d.norm2())))return 2;
    float best=2;
    const float pad=radius+.00001f;
    for(unsigned i=0;i<std::size(tree) && best>0;){
        const auto& n=tree[i];
        float a=0,b=(std::min)(1.f,best);
        if(!slab(s.x,d.x,n.x*unit-pad,n.X*unit+pad,a,b) ||
           !slab(s.y,d.y,n.y*unit-pad,n.Y*unit+pad,a,b) ||
           !slab(s.z,d.z,n.z*unit-pad,n.Z*unit+pad,a,b)){i=n.skip;continue;}
        ++i;
        for(unsigned j=n.first;j<unsigned(n.first)+n.count;++j){
            const auto& f=faces[j];
            triangle(s,d,radius,point(f[0]),point(f[1]),point(f[2]),best);
        }
    }
    return best;
}
// Both skins share the same projected silhouette and enclose y=.169.
inline bool inside(V p){
    return p.y>=.106f && p.y<=.242f &&
        sweep(p,{0,.15f,0},0)<=1 && sweep(p,{0,-.15f,0},0)<=1;
}
inline float contactTime(V start,V delta,float radius){
    if(inside(start))return 0;
    return sweep(start,delta,radius);
}
}
