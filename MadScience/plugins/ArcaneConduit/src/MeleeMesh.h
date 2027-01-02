#pragma once
#include "WeaveSkin.h"
#include "ImpactMaterial.h"

namespace ARC::MeleeMesh {
using WeaveSkin::Part;
using WeaveSpatial::Point;
using WeaveContact::Box;
struct Impact {
    Point at{};
    double time{2};
    explicit operator bool() const { return time<=1; }
};
// Extract only triangles whose three vertices are predominantly carried by
// the striking foot or hand. Reuse both poses for the velocity estimate.
inline Part limbSurface(const Part& skin,bool left,bool hand=false) {
    Part foot{};
    if(!skin.shape || !skin.shape->width || skin.points.empty()) return foot;
    const auto& s=*skin.shape;
    std::vector<bool> bone;
    for(const auto& b:s.bones) {
        const std::string_view name=b.name;
        const bool side=name.starts_with(left?"L_":"R_");
        const auto joint=side?name.substr(2):std::string_view{};
        bone.push_back(hand ? joint=="Hand" || joint.starts_with("Index") || joint.starts_with("Middle") ||
            joint.starts_with("Ring") || joint.starts_with("Pinky") || joint.starts_with("Thumb") :
            joint=="Foot" || joint.starts_with("Toe"));
    }
    if(std::find(bone.begin(),bone.end(),true)==bone.end() ||
       s.weights.size()/s.width<skin.points.size()) return foot;
    std::vector<int> map(skin.points.size(),-2);
    foot.shape=std::make_shared<WeaveSkin::Shape>();
    foot.surfaceName=skin.surfaceName;
    const auto vertex=[&](unsigned i) {
        if(i>=map.size()) return -1;
        if(map[i]!=-2) return map[i];
        unsigned total=0,owned=0;
        for(unsigned j=0;j<s.width;++j) {
            const auto w=s.weights[i*s.width+j];
            total+=w.value;
            if(w.bone<bone.size() && bone[w.bone]) owned+=w.value;
        }
        if(!total || 2*owned<total) return map[i]=-1;
        map[i]=int(foot.points.size());
        foot.points.push_back(skin.points[i]);
        foot.points.back().Bound(foot.bounds);
        return map[i];
    };
    for(size_t i=0;i+2<s.indices.size();i+=3) {
        int a=vertex(s.indices[i]);
        if(a<0) continue;
        int b=vertex(s.indices[i+1]),c=vertex(s.indices[i+2]);
        if(b>=0 && c>=0) for(int id:{a,b,c}) foot.shape->indices.push_back(std::uint16_t(id));
    }
    foot.Refit();
    return foot;
}

// Estimate local surface velocity at contact from the nearest posed face.
struct SurfaceMotion { Point displacement{},normal{}; };
inline SurfaceMotion travel(const Part& mesh,Impact hit) {
    SurfaceMotion result{};
    double closest=1e30;
    Box box;
    const Point epsilon{.0001,.0001,.0001};
    box.Add(hit.at-epsilon);
    box.Add(hit.at+epsilon);
    const double t0=std::max(0.,hit.time-.125),t1=std::min(1.,hit.time+.125);
    mesh.Visit(box,[&](auto first,auto last) {
        for(auto i=first;i<last;i+=3) {
            Point p[3],delta[3];
            for(int k=0;k<3;++k) {
                const auto& v=mesh.points[mesh.shape->indices[i+k]];
                p[k]=v.At(hit.time)-hit.at;
                delta[k]=(v.At(t1)-v.At(t0))*(1./(t1-t0));
            }
            const auto gap=WeaveSkin::Nearest(p[0],p[1],p[2]);
            if(gap.Dot(gap)<closest) {
                const auto ab=p[1]-p[0],ac=p[2]-p[0],r=gap-p[0];
                const auto n=WeaveMesh::Cross(ab,ac);
                const double n2=n.Dot(n);
                if(n2<1e-24) continue;
                // Barycentric interpolation captures rotation around the ankle.
                const double u=WeaveMesh::Cross(r,ac).Dot(n)/n2;
                const double v=WeaveMesh::Cross(ab,r).Dot(n)/n2;
                closest=gap.Dot(gap);
                result={delta[0]*(1-u-v)+delta[1]*u+delta[2]*v,n*(1/std::sqrt(n2))};
            }
        }
    });
    return result;
}
inline constexpr double whipMinNormalSpeed=2.;
inline float impactSpeed(Point striker,Point target,Point normal,double seconds,double limit=14.,double minimum=0.) {
    if(!(seconds>0 && seconds<=.15)) return 0;
    const double speed=std::sqrt(striker.Dot(striker))/seconds;
    if(!(speed>.5 && speed<std::max(32.,limit*2))) return 0;
    // Use the normal component of relative velocity, independent of mesh
    // winding. Sliding parallel to a surface transfers no normal energy.
    const double approach=striker.Dot(normal)/seconds;
    const double closing=(striker-target).Dot(normal)/seconds;
    if(!(approach*closing>0)) return 0;
    // Require both an active strike and actual closure. A charging target
    // cannot turn a slowly moving braid into a qualifying strike.
    if(std::min(std::abs(approach),std::abs(closing))<minimum) return 0;
    return float(std::min({std::abs(closing),std::abs(approach)*1.5,limit}));
}

// Reference energies tune the nominal animation for each class. Never add
// a second damage packet, and reject discontinuities before applying a cap.
inline float energyScale(float kg,float speed,float referenceJ,float hardness=.5f) {
    if(!(kg>0 && speed>=1 && referenceJ>0) || !std::isfinite(kg+speed+referenceJ)) return 0;
    const float transfer=std::isfinite(hardness) ? .75f+.5f*std::clamp(hardness,0.f,1.f) : 1.f;
    return std::min(1.6f,transfer*.5f*kg*speed*speed/referenceJ);
}

// Sample a 3 mm ring in the contact plane. A blade flat covers the ring,
// while the bevel recedes from it. Only authored/inferred cutting parts qualify.
inline float edgeExposure(const Part& part,Impact hit,Point n) {
    if(n.Dot(n)<.99) return 0;
    auto u=WeaveMesh::Cross(n,std::abs(n.z)<.9?Point{0,0,1}:Point{1,0,0});
    u=u*(.003/std::sqrt(u.Dot(u)));
    const auto v=WeaveMesh::Cross(n,u);
    const Point probes[]{u,v,u*(-1),v*(-1),(u+v)*.7071,(u-v)*.7071,(v-u)*.7071,(u+v)*(-.7071)};
    Box box;
    const Point r{.004,.004,.004};
    box.Add(hit.at-r); box.Add(hit.at+r);
    bool covered[8]{};
    part.Visit(box,[&](auto begin,auto end) {
        const auto at=[&](size_t i){return part.points[part.shape->indices[i]].At(hit.time)-hit.at;};
        for(auto i=begin;i<end;i+=3) {
            const auto a=at(i),b=at(i+1),c=at(i+2);
            for(int j=0;j<8;++j) if(!covered[j]) {
                const auto p=probes[j];
                const auto d=WeaveSkin::Nearest(a-p,b-p,c-p);
                covered[j]=d.Dot(d)<.00045*.00045;
            }
        }
    });
    return std::min(1.f,float(std::count(covered,covered+8,false))/6.f);
}

// Density-weighted shell approximation. Integrate triangle moments about
// a nearby origin to avoid loss of precision in large world coordinates.
struct MassMoments {
    Point origin{},sum{};
    double area{},second[3][3]{};
    void add(Point a,Point b,Point c,double density=1) {
        const auto cross=WeaveMesh::Cross(b-a,c-a);
        const double weight=density*std::sqrt(cross.Dot(cross));
        if(!(weight>1e-14)) return;
        if(!area) origin=a;
        a=a-origin; b=b-origin; c=c-origin;
        const auto total=a+b+c;
        area+=weight;
        sum=sum+total*(weight/3.);
        for(auto p:{a,b,c,total}) {
            const double v[]{p.x,p.y,p.z};
            for(int i=0;i<3;++i) for(int j=0;j<3;++j)
                second[i][j]+=weight*v[i]*v[j]/12.;
        }
    }
    void add(const Part& part,double time,double density=1) {
        const auto& idx=part.shape->indices;
        const auto at=[&](size_t i){return part.points[idx[i]].At(time);};
        for(size_t i=0;i+2<idx.size();i+=3) add(at(i),at(i+1),at(i+2),density);
    }
    float fraction(Point at,Point normal) const {
        if(!(area>0)) return 0;
        const auto center=sum*(1./area);
        const auto axis=WeaveMesh::Cross(at-origin-center,normal);
        const double lever2=axis.Dot(axis);
        if(lever2<1e-12) return 1;
        const double u[]{axis.x,axis.y,axis.z},m[]{center.x,center.y,center.z};
        double inertia=0;
        for(int i=0;i<3;++i) for(int j=0;j<3;++j)
            inertia+=((i==j?1.:0.)-u[i]*u[j]/lever2)*(second[i][j]/area-m[i]*m[j]);
        return inertia>0 ? float(inertia/(inertia+lever2)) : 0.f;
    }
};
// Test the two sets of real triangle edges. A paired leaf traversal avoids
// walking an entire suit hierarchy for every edge of a dense blade.
inline Impact pierce(const Point* edge,const Point* face) {
    const auto e=face[1]-face[0],f=face[2]-face[0];
    const auto normal=WeaveMesh::Cross(e,f);
    const auto area2=normal.Dot(normal);
    if(area2<1e-28) return {};
    for(unsigned j=0;j<3;++j) {
        const auto d=edge[(j+1)%3]-edge[j],v=edge[j]-face[0];
        const auto det=-normal.Dot(d);
        if(std::abs(det)<1e-15) {
            // Clip a coplanar edge against all three inward half-planes.
            const double height=normal.Dot(v);
            if(height*height>area2*1e-18 || det*det>area2*1e-18) continue;
            double lo=0,hi=1;
            for(unsigned k=0;k<3 && lo<=hi;++k) {
                const auto inward=WeaveMesh::Cross(normal,face[(k+1)%3]-face[k]);
                const auto a=inward.Dot(edge[j]-face[k]),b=inward.Dot(edge[(j+1)%3]-face[k]);
                if(a<0 && b<0) {lo=2;break;}
                if(a<0) lo=std::max(lo,a/(a-b));
                if(b<0) hi=std::min(hi,a/(a-b));
            }
            if(lo<=hi) return {edge[j]+d*lo,1};
            continue;
        }
        const auto t=normal.Dot(v)/det;
        if(t<0 || t>1) continue;
        const auto h=WeaveMesh::Cross(d,f);
        const auto u=v.Dot(h)/det;
        if(u<0 || u>1) continue;
        const auto w=d.Dot(WeaveMesh::Cross(v,e))/det;
        if(w>=0 && u+w<=1) return {edge[j]+d*t,1};
    }
    return {};
}
inline Impact edges(const Part& a,const Part& b,bool previous=false) {
    Impact hit;
    const auto load=[previous](const Part& mesh,size_t start,Point* p) {
        Box box;
        for(unsigned k=0;k<3;++k) {
            const auto& vertex=mesh.points[mesh.shape->indices[start+k]];
            p[k]=previous?vertex.a:vertex.b;
            box.Add(p[k]);
        }
        return box;
    };
    a.Visit(b.bounds,[&](auto begin,auto end) {
        if(hit) return;
        const auto& leaf=a.leaves.empty()?a.bounds:a.leaves[begin/Part::block];
        b.Visit(leaf,[&](auto first,auto last) {
            if(hit) return;
            const auto& other=b.leaves.empty()?b.bounds:b.leaves[first/Part::block];
            Point p[3],q[3];
            for(auto i=begin;i<end;i+=3) {
                const auto tri=load(a,i,p);
                if(!tri.Overlaps(other)) continue;
                for(auto j=first;j<last;j+=3) {
                    if(!tri.Overlaps(load(b,j,q))) continue;
                    if((hit=pierce(p,q)) || (hit=pierce(q,p))) return;
                }
            }
        });
    });
    return hit;
}
// Continuous tests use actual referenced vertices. Limit the moving samples on
// dense decorative surfaces, while testing all indexed faces at the endpoint.
inline Impact contact(const Part& weapon,const Part& body,bool firstContact=false) {
    if(!weapon.bounds.Overlaps(body.bounds)) return {};
    if(!firstContact) if(auto hit=edges(weapon,body)) return hit;
    Impact hit;
    const auto& index=weapon.shape->indices;
    const auto stride=(index.size()+23)/24;
    for(size_t i=0;i<index.size();i+=stride) {
        const auto& v=weapon.points[index[i]];
        const auto delta=v.b-v.a;
        // A target can move through a stationary point on the weapon.
        WeaveSkin::Ball test(v.a,v.b,0);
        body.SweepBall(test);
        if(test.first<hit.time) hit={v.a+delta*test.first,test.first};
    }
    if(firstContact && !hit) return edges(weapon,body);
    return hit;
}
}
