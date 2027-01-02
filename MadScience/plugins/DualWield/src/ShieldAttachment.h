#pragma once
#include "../../CombatShields/Motion.h"

namespace CombatShields::Attachment {
using Bash::V;
using Motion::cross;
using Motion::unit;

// Raw Ni rotation rows are world vectors for the local axes.
struct Frame {
    V origin{}, x{1,0,0}, y{0,1,0}, z{0,0,1};
    float scale{1};
    bool valid() const {
        return Bash::Pose{origin,x,y,z,scale}.valid() && cross(x,y).dot(z)>.975f;
    }
    V rotate(V p) const { return x*p.x+y*p.y+z*p.z; }
    V inverse(V p) const { return {p.dot(x),p.dot(y),p.dot(z)}; }
    V point(V p) const { return origin+rotate(p)*scale; }
    Frame child(Frame b) const {
        return {point(b.origin),rotate(b.x),rotate(b.y),rotate(b.z),scale*b.scale};
    }
    Frame relative(Frame world) const {
        return {inverse(world.origin-origin)*(1.f/scale),inverse(world.x),inverse(world.y),
            inverse(world.z),world.scale/scale};
    }
    Frame invert() const { return relative(Frame{}); }
};

// orient(wrist,front,down) maps wrist X to plate front, Y to down,
// and Z to negative plate right. Preserve the calibrated knuckle offset.
// Calibrated with the exported FP/TP hand skins against CS770_GripPalm.
inline constexpr float knuckleOffset=.043f;
inline Frame grip(Frame wrist, V knuckles, float scale) {
    const V front=unit(wrist.x),right=unit(cross(wrist.y,front));
    const V up=cross(right,front);
    return {knuckles+(right*knuckleOffset-up*.009f)*scale,right,front,up,scale};
}
// CS770_GripPalm has a vertical bar at its local origin. In the central
// 110 mm the rubber extends 15.6 mm sideways and 18.2 mm forward.
// Aim along a tangent from each live joint, rather than aiming a chord
// through the bar. Re-sample the child after each parent rotation.
inline V fingerTangent(const Frame& bar, V joint, float padding, bool thumb=false) {
    const V p=bar.inverse(joint-bar.origin)*(1.f/bar.scale);
    const float rr=p.x*p.x+p.y*p.y;
    if (!(rr>1.e-7f && rr<.16f*.16f)) return {};
    const float radius=.0183f+padding;
    const float inward=std::sqrt((std::max)(0.f,rr-radius*radius));
    const float turn=thumb ? -radius : radius;
    return unit(bar.x*(p.y*turn-p.x*inward)+bar.y*(-p.x*turn-p.y*inward));
}

// Pose the wrist before computing the grip. The knife graph rolls the palm
// almost 90 degrees. Hinging around the handle alone cannot undo that roll.
// Rebuild from camera axes each time so a second camera pass is idempotent.
inline bool upright(Frame& wrist,V& knuckles,const Frame& view,float lift) {
    if(!view.valid() || !wrist.valid()) return false;
    const V local=wrist.inverse(knuckles-wrist.origin);
    const float yaw=.38f*(1.f-Motion::ease(lift*(60.f/16.f)));
    const float c=std::cos(yaw),s=std::sin(yaw);
    wrist.x=view.y*c-view.x*s;
    wrist.y=view.z*(-1.f);
    wrist.z=cross(wrist.x,wrist.y);
    knuckles=wrist.origin+wrist.rotate(local);
    return true;
}
// The authored palm bar is local Z. Rotate the plate about that bar
// without moving the animated knuckles or advancing the gameplay clock.
inline Frame hingePlate(Frame gripPose,float lift,V viewUp={}) {
    const float t=Motion::ease(lift*(60.f/16.f));
    // The knife graph lowers and rolls the wrist after the initial raise.
    // Compensate only while the grip bar runs across the view and the
    // palm has flattened. Preserve the original arc for other poses.
    float compensation=0.f;
    if(t>0 && viewUp.norm2()>.975f && viewUp.norm2()<1.025f) {
        const float across=Motion::ease((-gripPose.x.dot(viewUp)-.60f)/.30f);
        const float flat=Motion::ease((.30f-gripPose.y.dot(viewUp))/.21f);
        compensation=32.f*across*flat;
    }
    const float angle=(-105.f+(85.f+compensation)*t)*.01745329252f;
    const float c=std::cos(angle),s=std::sin(angle);
    return {gripPose.origin,gripPose.x*c+gripPose.y*s,
            gripPose.y*c-gripPose.x*s,gripPose.z,gripPose.scale};
}

// Rotate the forearm about its elbow. The wrist counter-rotates so the
// animated hand and the plate translate together without changing grip.
inline bool sightForearm(Frame& fore,V wrist,Frame plate,Frame view,float lift,bool uprightGrip=false) {
    if(!fore.valid() || !plate.valid() || !view.valid()) return false;
    const float blend=Motion::ease((lift*3.75f-.20f)/.80f);
    if(blend<=0 || plate.y.dot(view.y)<.65f) return false;
    const V arm=wrist-fore.origin;
    const float length2=arm.norm2();
    if(!(length2>.01f && length2<.49f)) return false;
    // With the grip upright on the left, sight through the right crystal.
    const V pane=plate.point({uprightGrip ? .153f : -.153f,.170f,.227f});
    const V offset=view.origin-pane+arm;
    const float along=offset.dot(view.y);
    V transverse=offset-view.y*along;
    // The knife guard can move the elbow beyond exact sighting reach.
    // Keep a forward component and eye clearance. Approach the closest
    // reachable point on the pane instead of snapping back to carry.
    if(uprightGrip) {
        const float depth=(std::max)(.325f*std::sqrt(length2),.221f+along);
        const float lateral2=length2-depth*depth;
        if(!(lateral2>0)) return false;
        // Near extension the sloping upper lining crosses the outer
        // glass. Ease down into the clear area before limiting reach.
        const float fraction=transverse.norm2()/lateral2;
        const V vertical=plate.z-view.y*plate.z.dot(view.y);
        transverse=transverse+vertical*(.025f*plate.scale*Motion::ease((fraction-.72f)/.28f));
        if(transverse.norm2()>lateral2)
            transverse=unit(transverse)*std::sqrt(lateral2);
    }
    const float reach2=length2-transverse.norm2();
    if(!(reach2>0)) return false;
    const float reach=std::sqrt(reach2);
    if(reach-along<.22f || arm.dot(view.y)<=0) return false;
    const V from=unit(arm);
    V goal=unit(transverse+view.y*reach);
    const float alignment=from.dot(goal);
    float weight=blend*Motion::ease((alignment-.52f)/.18f)*
        Motion::ease(reach2/(.16f*length2));
    if(uprightGrip) {
        // Bound the wrist chord below FollowHand's 250 mm reject limit.
        const float chord=(std::min)(.245f*plate.scale,std::sqrt(length2));
        const float cosine=1.f-.5f*chord*chord/length2;
        if(alignment<cosine) {
            const V side=unit(goal-from*alignment);
            if(side.norm2()<.99f) return false;
            goal=from*cosine+side*std::sqrt(1.f-cosine*cosine);
        }
        weight=blend;
    }
    if(!(weight>0)) return false;
    const V to=unit(from+(goal-from)*weight);
    const V axis=cross(from,to);
    if(axis.norm2()<1.e-10f) return false;
    auto turn=[&](V p) {
        const V q=cross(axis,p);
        return p+q+cross(axis,q)*(1.f/(1.f+from.dot(to)));
    };
    fore.x=turn(fore.x); fore.y=turn(fore.y); fore.z=turn(fore.z);
    return fore.valid();
}
inline Frame slotLocal(Frame parent,Frame bind,Frame target,float localScale) {
    target.scale=parent.scale*localScale*bind.scale;
    auto result=parent.relative(target.child(bind.invert()));
    result.scale=localScale;
    return result;
}
struct Fittings {
    V cuff,axis,radial,hinge,mount,rod;
    bool valid() const {
        return axis.norm2()>.99f && radial.norm2()>.99f && rod.norm2()>.0001f &&
            std::isfinite(rod.norm2());
    }
};
inline Fittings fittings(Frame plate,V palm,V elbow) {
    const V axis=unit(elbow-palm);
    const V cuff=palm+(elbow-palm)*.38f;
    const V mount=plate.point({-.086f,.086f,0});
    const V radial=unit((mount-cuff)-axis*axis.dot(mount-cuff));
    const V hinge=cuff+radial*(.064f*plate.scale);
    return {cuff,axis,radial,hinge,mount,mount-hinge};
}
}
