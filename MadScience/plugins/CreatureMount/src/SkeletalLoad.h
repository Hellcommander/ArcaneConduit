#pragma once
#include "LivingCatalogue.h"
#include <algorithm>
#include <vector>

namespace CMT::Designer::Structure {
    struct Environment {
        const Skeleton* rig{};
        double gravity{1};
        bool changed{};
    };
    using Point=Skeleton::Point;
    struct Load {
        double mass{},ratio{},force{},moment{};
        Point first{};
        int output{100};
        void add(double kg,const Point& center){
            mass+=kg;
            for(int j=0;j<3;j++) first[j]+=kg*center[j];
        }
        void merge(const Load& child){
            mass+=child.mass;
            for(int j=0;j<3;j++) first[j]+=child.first[j];
        }
        // Equivalent shear and bending demand at a joint, in kN and kN m.
        // Innate lift compensates 80% of ambient gravity. Reserve 0.25 g
        // fore/aft manoeuvring acceleration even at zero ambient gravity.
        void assess(const Point& joint,double gravity,double capacity,double span){
            if(!mass) return;
            double x=first[0]-mass*joint[0],y=first[1]-mass*joint[1],z=first[2]-mass*joint[2];
            const double g=.2*gravity,a=.25,k=.00980665;
            force=mass*k*std::hypot(g,a);
            // Maximum of the forward and reverse cross products r x F.
            moment=k*std::hypot(std::abs(y*g)+std::abs(z*a),x*g,x*a);
            ratio=(force+moment/span)/capacity;
            if(ratio>1) output=std::max(1,int(std::round(100/ratio)));
        }
    };
    struct Report {
        std::array<Load,64> branch{};
        std::array<Load,6> root{};
        std::array<Load,16> bone{};
    };
    // All moments are in the skeleton bind frame. Each attachment contributes
    // once, including siblings using different typed outlets on the same graft.
    template<class Plan,class Parts>
    Report solve(Plan& p,const Parts& parts,const Catalogue& cat){
        Report report;
        const auto& rig=*p.environment.rig;
        const auto gravity=p.environment.gravity;
        for(int i=p.count-1;i>=0;--i){
            if(p.offline[i]) continue;
            auto& b=report.branch[i];
            const auto& t=p.poses[i];
            const auto& m=cat.entries.at(moduleId(p.rows[i][0]));
            const auto& socket=rig.sockets[t.root];
            auto body=[&](auto v){
                Point pt=socket.point;
                for(int j=0;j<3;j++) pt[j]+=socket.axes[0][j]*v.x+socket.axes[1][j]*v.y+socket.axes[2][j]*v.z;
                return pt;
            };
            double scale=p.rows[i][8]*.01;
            b.add(m.massKg*scale*scale*scale,body(t.center));
            b.assess(body(t.inlet),gravity,m.ratingKN*scale*scale*parts[i].hp*.01,2*scale);
            int parent=p.parents[i];
            (parent<0?report.root[t.root]:report.branch[parent]).merge(b);
        }
        for(int i=0;i<6;i++){
            auto& s=rig.sockets[i];
            report.root[i].assess(s.point,gravity,.4*rig.ratingKN,4);
            report.bone[s.bone].merge(report.root[i]);
        }
        for(int i=int(rig.bones.size())-1;i>=0;--i){
            auto& bone=rig.bones[i];
            auto& load=report.bone[i];
            load.assess(bone.point,gravity,rig.ratingKN,8);
            if(bone.parent>=0) report.bone[bone.parent].merge(load);
        }
        // Propagate only the tightest bottleneck. HP and mass remain unchanged.
        std::array<int,64> limits{};
        for(int i=0;i<p.count;i++){
            if(p.offline[i]) continue;
            int root=p.poses[i].root;
            int cap=std::min(report.branch[i].output,report.root[root].output);
            for(int j=rig.sockets[root].bone;j>=0;j=rig.bones[j].parent)
                cap=std::min(cap,report.bone[j].output);
            if(p.parents[i]>=0) cap=std::min(cap,limits[p.parents[i]]);
            limits[i]=cap;
            p.efficiency[i]=std::min(p.efficiency[i],cap);
        }
        return report;
    }
}
