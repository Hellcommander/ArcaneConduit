#pragma once
#include "SegmentedSolver.h"
#include "ImpactMaterial.h"
#include "GestureMap.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace ARC::AdaptiveWhip {
// Resolve all local workbench records before touching the original weapon.
// Its other attachments (including third-party sockets) must survive rebinds.
template<class Weapon,class Keyword>
bool bindWorkbench(Weapon& weapon,const std::array<Keyword*,6>& sockets,
                   const std::array<Keyword*,2>& families) {
    for(auto* kw:sockets) if(!kw) return false;
    for(auto* kw:families) if(!kw) return false;
    auto& list=weapon.attachParents;
    for(auto* kw:sockets)
        if(!list.HasKeyword(kw) && !list.AddKeyword(kw)) return false;
    for(auto* kw:families)
        if(!weapon.HasKeyword(kw) && !weapon.AddKeyword(kw)) return false;
    return true;
}
// Measure mouse-driven look in degrees. Do not consume camera input or depend
// on an undocumented MouseMoveEvent payload. Positive pitch looks down.
struct Gesture {
    float yaw{},pitch{},x{},y{},grace{},age{};
    std::uint32_t serial{};
    Move choice{}, confirmed{};
    unsigned sector{};
    bool ready{},tracking{},modified{},finished{};
    std::uint32_t modifierPress{};
    void sample(float az,float el,std::uint32_t motion,float dt,bool press,float threshold,
                bool heldModifier,std::uint32_t generation=0,const GestureMap& map=defaults) {
        const float dx=std::remainder(az-yaw,6.28318531f)*57.29578f;
        const float dy=(el-pitch)*57.29578f;
        // Only integrate intervals entirely inside one modifier hold. Keep
        // updating the camera baseline even during ordinary unmodified look.
        const bool continuous=heldModifier && modified && generation==modifierPress;
        modified=heldModifier;
        modifierPress=generation;
        grace=!continuous ? 0.f : motion!=serial ? .05f : std::max(0.f,grace-dt);
        serial=motion; yaw=az; pitch=el;
        if(press) { tracking=true; finished=false; choice=idle; x=y=age=0; }
        if(!continuous) {
            x=y=0;
            if(choice) finished=true; // never join two strokes across release
        }
        const bool valid=ready && grace>0 && threshold>0 && std::abs(dx)<75 && std::abs(dy)<75;
        ready=true;
        if(!tracking) return;
        age+=dt;
        if(!valid || finished || (choice && (sector!=2 || choice!=crack))) return;
        x+=dx; y+=dy;
        if(choice==crack) {
            // A distinct second leg, never a single diagonal sample.
            if(x<=-threshold && -x>std::abs(y)*1.25f) choice=reap;
            if(std::abs(y)>threshold || x>threshold) x=y=0;
            return;
        }
        if(x*x+y*y<threshold*threshold) return;
        sector=GestureMap::sector(x,y);
        choice=map.segment[sector];
        x=y=0;
    }
    Move resolve(bool held,bool follow) const {
        if(tracking && confirmed) return confirmed;
        if(!tracking || (held && age<.32f)) return idle;
        if(choice) return choice;
        return age>=.32f ? reap : follow ? slash : crack;
    }
};
// Share a camera sample across input contexts, keeping each stroke separate.
struct Look {
    float yaw{},pitch{},dt{},threshold{};
    std::uint32_t motion{},generation{};
    bool modified{};
    const GestureMap* map=&defaults;
    bool enabled() const {return modified && threshold>0 && dt<=.18f;}
    void sample(Gesture& g,bool start,bool active=true) const {
        g.sample(yaw,pitch,motion,dt,start,threshold,enabled() && active,generation,*map);
    }
    // Only the segmented weapon uses the click-to-confirm controller.
    static inline bool (*selector)(const Look&,Gesture&){};
    void feed(Gesture& g,bool start) const {
        if(selector && selector(*this,g)) return;
        g.confirmed=idle;
        sample(g,start);
    }
};
// Selection has its own clock. Neither releasing Alt nor passing the ordinary
// heavy-attack threshold commits a move. A second press is the only commit.
struct WhipCombo {
    bool active{};
    Gesture stroke{};
    Move selected{},previous{};
    Move update(const Look& look,bool press,Move hotkey=idle) {
        const bool opening=!active;
        if(opening) {
            if(!press || !look.modified) return idle;
            active=true;
        }
        auto sample=look;
        sample.modified=true;
        sample.generation=0;
        sample.sample(stroke,!stroke.ready);
        if(stroke.choice) {
            selected=stroke.choice;
            if(selected!=crack) stroke={};
        }
        if(hotkey) {
            selected=hotkey;
            stroke={};
        }
        if(opening || !press) return idle;
        const auto result=selected?selected:(previous==cut || previous==crack ? slash : crack);
        *this={};
        return result;
    }
};
struct Command {
    bool fire{},kick{},low{};
    Move direction{};
    bool reverse(bool automatic) const {
        return direction==idle ? automatic : direction==slash || direction==hook;
    }
};
struct DirectGesture {
    Gesture stroke{};
    bool kick{},low{};
    Command update(const Look& look,bool press,bool down,bool foot=false,bool lower=false) {
        if(press) {kick=foot; low=lower;}
        look.sample(stroke,press);
        if(!stroke.tracking) return {};
        if(!stroke.choice && down && look.enabled() && stroke.age<.32f) return {};
        stroke.tracking=false;
        if(!stroke.choice) return {true,kick,low,idle};
        switch(look.map->limb[stroke.sector]) {
        case Limb::punch: kick=false; break;
        case Limb::kick: kick=true; break;
        case Limb::high: low=false; break;
        case Limb::low: low=true; break;
        case Limb::highPunch: kick=false; low=false; break;
        case Limb::lowPunch: kick=false; low=true; break;
        case Limb::highKick: kick=true; low=false; break;
        case Limb::lowKick: kick=true; low=true; break;
        }
        return {true,kick,low,look.map->blade[stroke.sector]};
    }
};
struct GuardGesture {
    Gesture stroke{};
    bool lower{};
    bool update(const Look& look,bool guarding,bool manual) {
        const bool active=guarding && look.enabled();
        if(!active || !stroke.modified || look.generation!=stroke.modifierPress) lower=manual;
        look.sample(stroke,active && !stroke.tracking,active);
        if(!active) {stroke={}; return manual;}
        if(stroke.choice) {
            const auto lane=look.map->guard[stroke.sector];
            lower=lane==Lane::manual ? manual : lane==Lane::low;
            stroke.tracking=false;
        }
        return lower;
    }
};
enum class Tip { closed, crystal, blade, barb, reaper };
// Axis lengths in link-local space. Keep the uniform bound conservative
// while changing the axial length independently of the braid's gauge.
struct BraidTransform { float bound{}, radial{}, axial{}; };
inline BraidTransform braidTransform(float span) {
    if(!std::isfinite(span) || span<.0001f || span>1.f) return {.0001f,1,1};
    const float axial=span/.086f;
    const float width=std::clamp(std::pow(axial,-.16f),.78f,1.08f);
    const float bound=std::max(width,axial);
    return {bound,width/bound,axial/bound};
}
struct Terminal {
    float core,point,hook;
    float exit() const {return std::max(.074f*core,.133f*point);}
};
inline bool validSocket(float feet,float fromTip) {
    return feet>.001f && feet<=5.75f && fromTip>=.02f && fromTip<=.16f;
}
enum class GripHit { none, right, left };
// Closest approach of the actual terminal sweep to a finite capsule.
// The two segments may be parallel, and the closest point can be an end cap.
template<class V> float sweepCapsule(V start,V end,V a,V b,float radius) {
    const auto d=end-start,v=b-a,r=start-a;
    const float dd=d.Dot(d),vv=v.Dot(v),dv=d.Dot(v),dr=d.Dot(r),vr=v.Dot(r);
    if(!(dd>1.e-8f && dd<=4.f && vv>.0004f && vv<=2.25f && radius>0)) return -1;
    const float det=dd*vv-dv*dv;
    float t=det>1.e-6f*dd*vv ? std::clamp((dv*vr-vv*dr)/det,0.f,1.f):0.f;
    const float u=std::clamp((vr+t*dv)/vv,0.f,1.f);
    t=std::clamp((u*dv-dr)/dd,0.f,1.f);
    const auto gap=r+d*t-v*u;
    return gap.Dot(gap)<=radius*radius?t:-1.f;
}

// Only classify an actual world impact. A nearby moving link is insufficient.
template<class V> bool onHand(V point,V wrist,V palm) {
    const auto axis=palm-wrist;
    const float len2=axis.Dot(axis);
    if(!(len2>.0004f && len2<=.24f*.24f)) return false;
    const auto delta=point-wrist;
    const auto offset=delta-axis*std::clamp(delta.Dot(axis)/len2,0.f,1.f);
    return offset.Dot(offset)<=.073f*.073f;
}
inline constexpr std::array<std::string_view,7> ids{"","ag_whip:cut","ag_whip:slash",
    "ag_whip:crack","ag_whip:wave","ag_whip:hook","ag_whip:reap"};
inline constexpr std::array tips{Tip::blade,Tip::blade,Tip::blade,Tip::crystal,Tip::blade,Tip::barb,Tip::reaper};
inline float ramp(float x) { x=std::clamp(x,0.f,1.f); return x*x*(3-2*x); }
struct Pose {
    float extension{}, bend{}, edge{}, sweep{}, lift{};
    Tip tip{Tip::blade};
};
struct Anchor {
    static constexpr float reach=5.f, standOff=1.05f, latch=.28f, release=.52f;
    bool active{};
    unsigned body{};
    std::array<float,3> point{};
    float weight(float time,float u=1.f) const {
        const float windup=.04f+.083f*u;
        const float retract=.60f-.038f*u;
        return active ? ramp((time-windup)/(latch-windup))*ramp((retract-time)/(retract-release)) : 0;
    }
    float distance(float from,float to,float range) const {
        const float dt=std::min(to,release)-std::max(from,latch);
        return active && dt>0 && range<=reach+.25f && range>standOff ?
            std::min(range-standOff,17.f*dt) : 0.f;
    }
};
struct BlockLoad { float x,y,z,strength; };
enum class Element { none, ember, rime, arc };
enum class Hinges { stock, breaker, crescent };
enum class Braid { stock, snare, snap };
struct Fittings {
    Element core{},blade{},handle{};
    Hinges joints{};
    Braid braid{};
    Element element() const {
        return core!=Element::none ? core : blade!=Element::none ? blade : handle;
    }
    const char* material() const {
        switch(element()) {
        case Element::ember: return "ember";
        case Element::rime: return "ice";
        case Element::arc: return "plasma";
        default: return nullptr;
        }
    }
    float bonus() const {
        switch(element()) {
        case Element::ember: return 6;
        case Element::rime: return 2;
        case Element::arc: return 3;
        default: return 0;
        }
    }
    void read(std::string_view id) {
        // Unique instance keywords and their fallback attachment EditorIDs.
        if(id.starts_with("mod_Arc_Whip_")) id.remove_prefix(4);
        if(id=="Arc_Whip_Ember") core=Element::ember;
        else if(id=="Arc_Whip_Rime") core=Element::rime;
        else if(id=="Arc_Whip_Arc") core=Element::arc;
        else if(id=="Arc_Whip_Breaker") joints=Hinges::breaker;
        else if(id=="Arc_Whip_Crescent") joints=Hinges::crescent;
        else if(id=="Arc_Whip_Snare") braid=Braid::snare;
        else if(id=="Arc_Whip_Snap") braid=Braid::snap;
        else {
            // Only Blacksite families with unconditional elemental damage.
            // Preserve the original chance rolls on burn/freeze/stun recipes.
            const bool edge=id.starts_with("atbb_omod_mod_Tanto_Blade_");
            if(!edge && !id.starts_with("atbb_omod_mod_Tanto_Handle_")) return;
            auto end=id.rfind('_');
            auto begin=id.rfind('_',end-1);
            auto family=id.substr(begin+1,end-begin-1);
            auto& slot=edge?blade:handle;
            if(family=="Flamefang" || family=="Cinderedge" || family=="Moltenedge" ||
               family=="Pyrocleave" || family=="Firesurge" || family=="Hellgrasp" ||
               family=="Ignicore" || family=="Pyrogrip") slot=Element::ember;
            else if(family=="Iceshard") slot=Element::rime;
            else if(family=="Cloudcleaver" || family=="Skylacer" || family=="Stormrend" ||
                    family=="Thundralash") slot=Element::arc;
        }
    }
    float multiplier(bool edged,bool tip,unsigned phase) const {
        if(edged) return joints==Hinges::crescent && phase==2 ? 1.30f:1.f;
        return tip && braid==Braid::snap ? 1.25f:1.f;
    }
};
struct State {
    const Profile* rig=&profiles[0];
    Fittings fittings{};
    Anchor anchor{};
    std::vector<BlockLoad> loads;
    static constexpr float contactTail=.12f, flexibleReturn=.12f, recoveryInput=.135f;
    unsigned weapon{},request{};
    bool guard{},bound{},landed{},stowed{},bladePaid{},special{},tetherHeld{};
    bool blades{};
    float shiftAt{-1};
    std::array<float,12> shiftFrom{};
    Move move{};
    float age{},duration{},startup{},previous{};
    std::uint64_t sequence{};
    std::array<std::vector<unsigned>,2> hits;
    void stop() {
        anchor={};
        move=idle; request=0; age=previous=0; landed=bladePaid=false;
        blades=false; shiftAt=-1;
        for(auto& list:hits) list.clear();
    }
    void begin(Move m,float contact,float total) {
        stop(); ++sequence; move=m; startup=contact; duration=total; blades=m==reap;
    }
    // Called after graph acceptance or mesh-only fallback. Pay once for both passes.
    template<class Debit> bool deploy(float cost,Debit debit) {
        if(!blades || bladePaid) return true;
        bladePaid=cost==0 || debit(cost);
        return bladePaid;
    }
    // Keep the graph, sweep history and hit ledger intact. Capture each seat
    // before reversing a partially deployed wave, even on rapid double taps.
    template<class Debit> bool shift(float cost,Debit debit) {
        if(!move || anchor.active || guard || stowed || !bound || !weapon || duration-age<recoveryInput) return true;
        if(!blades && !bladePaid) {
            if(cost!=0 && !debit(cost)) return false;
            bladePaid=true;
        }
        std::array<float,12> current{};
        for(unsigned i=0;i<rig->seats;++i) current[i]=pose(float(i)/rig->last()).edge;
        shiftFrom=current;
        shiftAt=age;
        blades=!blades;
        return true;
    }
    unsigned window() const {
        if(!move || anchor.active || guard || stowed || !weapon || !bound) return 0;
        if(age>=startup-.085f && age<startup+contactTail) return 1;
        if(move==reap && blades && age>=duration*.60f && age<duration*.84f && pose(1).edge>.5f) return 2;
        return 0;
    }
    bool accept(unsigned phase,unsigned target) {
        if(!phase || phase!=window() || !target) return false;
        auto& seen=hits[phase-1];
        if(std::find(seen.begin(),seen.end(),target)!=seen.end()) return false;
        seen.push_back(target);
        return true;
    }
    Pose pose(float u) const { return sample(u,age); }
    Terminal terminal(float time) const {
        const auto p=sample(1,time);
        if(p.tip==Tip::closed) return {.4f,0,0};
        if(!move) return {1,1,0};
        const float open=ramp(time/.12f)*ramp((duration-time)/.12f);
        const float blade=p.tip==Tip::blade ? 1.f:p.edge;
        return {1,std::lerp(1.f,blade,open),p.tip==Tip::barb?open*(1-blade):0.f};
    }
    float exit(float time) const {
        return rig==&profiles[0] ? terminal(time).exit() : rig->apex;
    }
    bool smoothContact(float time) const {
        // Wait for a reversal to finish folding, including the last edge at
        // the guard. A fully folded Reap may qualify only on its outward pass.
        if(blades || move==cut || time<startup-.085f || time>=startup+contactTail) return false;
        const auto tip=sample(1,time);
        return tip.extension>.90f && tip.edge==0 && sample(1.f/rig->last(),time).edge==0;
    }
    bool canDisarm(unsigned phase,unsigned seat,bool endpoint) const {
        return rig->disarm && endpoint && seat==rig->last() && phase==1 && window()==phase && smoothContact(age);
    }
    template<class V> bool tipContact(V start,V end,V point,bool swept) const {
        if(!canDisarm(window(),rig->last(),true)) return false;
        const auto gap=point-end;
        if(!swept) return gap.Dot(gap)<=.018f*.018f;
        // A fast tip may cross the target before this frame's form has
        // finished folding. Test the time of impact along its actual path.
        const auto path=end-start;
        const float span=path.Dot(path);
        if(!(span>1.e-6f)) return false;
        const float t=(point-start).Dot(path)/span;
        return t>=0 && t<=1 && smoothContact(std::lerp(previous,age,t));
    }
    Pose sample(float u,float time) const {
        if(stowed) return {0,0,0,0,0,Tip::closed};
        if(guard) return {0,.83f,0,0,0,Tip::closed};
        if(!move) return {0,.08f,0,0,0,Tip::blade};
        const float t=time/duration;
        const float hit=time-startup;
        // Let the longer whip unroll into the active frames. An early tip
        // crossing can otherwise fall entirely before the damage window.
        const float delay=rig==&profiles[0] ? .068f : .050f;
        const float deploy=move==reap ? ramp((t-.075f*u)/.25f) :
            ramp((time-delay*u)/std::max(.05f,startup-.138f));
        // Only the stiff body attacks on the way back. Keep flexible tips
        // extended through contact and snap them home on a fixed clock.
        const float recovery=std::clamp(duration-startup-contactTail,.001f,
            fittings.braid==Braid::snap && !blades ? .085f : flexibleReturn);
        const float reach=deploy*(move==reap ? ramp((.92f-t)/.33f) :
            1.f-ramp((time-(startup+contactTail))/recovery));
        const float load=ramp(time/.11f)*ramp((duration-time)/.10f);
        // Travel from the guard to the head before impact. Positive yaw is right.
        const float lag=hit+.095f-.098f*u;
        const float swing=2*ramp(.5f+lag/.225f)-1;
        float yaw=0,bend=0,lift=0,edge=0;
        switch(move) {
        case cut: yaw=-.61f*swing; lift=-.36f*swing; bend=.13f*u; break;
        case slash: yaw=.85f*swing; lift=.45f*swing; bend=-.31f*u; break;
        case crack:
            // The loop narrows and accelerates as it clears the last link.
            lift=.93f-1.35f*ramp(.5f+(hit+(rig==&profiles[0]?.118f:.155f)-.145f*u)/(.19f-.09f*u));
            bend=(rig==&profiles[0]?.045f:.26f)*std::sin(17.f*lag); break;
        case wave:
            yaw=-1.07f*swing;
            bend=.53f*std::sin(16.f*hit-5.7f*u);
            lift=.19f*std::cos(15.f*hit-4.8f*u); break;
        case hook:
            lift=.64f*swing-.42f*ramp((hit-.04f)/.13f);
            yaw=.33f*(1-swing);
            bend=-.81f*u*u*ramp((hit+.08f)/.14f); break;
        case reap: {
            const float outgoing=ramp(.5f+(hit+.10f-.135f*u)/.34f);
            const float returning=ramp(.5f+(t-.655f-.114f*u)/.265f);
            yaw=1.02f-2.10f*outgoing+2.04f*returning;
            bend=.41f*u*(1-2*ramp((t-.49f)/.13f));
            lift=.07f*std::sin(6.283185f*t);
            edge=ramp((t-.14f*u)/.15f)*ramp((1-t-.05f*(1-u))/.1f);
            break;
        }
        default: break;
        }
        if(shiftAt>=0) {
            float seat=std::clamp(u,0.f,1.f)*rig->last();
            unsigned lo=std::min(rig->last()-1,unsigned(seat));
            float from=std::lerp(shiftFrom[lo],shiftFrom[lo+1],seat-lo);
            float wave=ramp((time-shiftAt-.052f*(blades?u:1-u))/.066f);
            edge=(from+((blades?1.f:0.f)-from)*wave)*ramp((duration-time)/.095f);
        }
        if(!anchor.active) {
            const float smooth=fittings.braid==Braid::snare?1.28f:fittings.braid==Braid::snap?.70f:1.f;
            const float lined=fittings.joints==Hinges::breaker?.68f:fittings.joints==Hinges::crescent?1.2f:1.f;
            bend*=std::lerp(smooth,lined,edge);
            yaw*=std::lerp(1.f,lined,edge);
        }
        return {move==cut?0.f:reach,bend*load+.08f*(1-load),edge,yaw*load,lift*load,tips[move]};
    }
};

// Use the existing ChainDynamics joints and world contacts. Store velocities
// separately because the renderer needs last to mean the previous display frame.
template<class V> struct Lash : SegmentedSolver<V> {
    using SegmentedSolver<V>::velocity;
    using SegmentedSolver<V>::len;
    using SegmentedSolver<V>::unit;
    using SegmentedSolver<V>::limit;
    // Transverse displacement and velocity of the packed shells. Seat zero
    // is the grip boundary. Each shared spring acts equally on its neighbours.
    std::array<float,18> deflection{},rate{};
    std::array<V,18> incoming{};
    bool guarding{};
    template<class Joints> void strikeGuard(const Joints& js,const BlockLoad& hit) {
        if(count!=js.size() || count<2 || brace<=0) return;
        unsigned seat=1;
        float best=1.e8f;
        for(unsigned i=1;i<count;++i) {
            const auto d=js[i].p-V{hit.x,hit.y,hit.z};
            if(d.Dot(d)<best) { best=d.Dot(d); seat=i; }
        }
        rate[seat]=std::min(4.f,rate[seat]+hit.strength*brace);
    }
    void settle(float h) {
        if(brace<=0) { deflection={}; rate={}; return; }
        for(unsigned i=1;i<count;++i) {
            const float d=deflection[i];
            const float laplace=deflection[i-1]-d+(i+1<count ? deflection[i+1]-d : 0.f);
            rate[i]+=(12500.f*laplace-1050.f*d-37.f*rate[i])*h;
        }
        for(unsigned i=1;i<count;++i)
            deflection[i]=std::clamp(deflection[i]+h*rate[i],-.018f,.035f);
    }
    unsigned count{};
    V plane{},wrist{};
    float coil{},brace{};
    // A loaded edge resists displacement normal to the cut much more than
    // deflection along it. Rotate that plane with the wielder's aim.
    static V spring(V offset,V normal,float edge,float flex) {
        const float side=92.f-61.f*flex+edge*9.f;
        const float vertical=side+edge*57.f;
        return offset*(side*side)+normal*(offset.Dot(normal)*(vertical*vertical-side*side));
    }
    template<class Joints> bool advance(Joints& js,const State& w,float dt,V grip,V axis,
                                        V forward,V right,V normal,V across,bool reset,V travel={}) {
        const auto& rig=*w.rig;
        if(js.size()!=rig.seats || js.size()>velocity.size()) { count=0; return true; }
        reset=reset || count!=js.size() || !(dt>0 && dt<=.1f) || len(grip-js[0].p)>.85f;
        count=unsigned(js.size());
        if(reset) { velocity={}; coil=w.stowed?1.f:0.f; brace=w.guard?1.f:0.f; }
        const unsigned steps=reset?1u:unsigned(std::ceil(dt*240.f));
        const float h=reset?0.f:dt/steps;
        const V root=js.front().p;
        // Measure the stroke relative to the actor. A lateral sweep stays
        // near the aim plane even if the wrist dips on the follow-through.
        if(reset) { wrist={}; deflection={}; rate={}; }
        else wrist=wrist+(limit((grip-root-travel)*(1.f/dt),9.f)-wrist)*(1-std::exp(-30.f*dt));
        const float side=wrist.Dot(right), rise=wrist.Dot(normal);
        const bool overhead=w.move==crack || w.move==hook;
        const float bias=w.move==reap || w.move==wave ? .20f:.75f;
        const float slope=std::clamp(side*rise/(1.f+(overhead?rise*rise:side*side)),-bias,bias);
        plane=overhead?unit(right-normal*slope,right):unit(normal-right*slope,normal);
        const V handle=unit(axis-plane*axis.Dot(plane),forward);
        const V lead=limit(wrist-plane*wrist.Dot(plane),5.f);
        if(w.guard && (!guarding || reset))
            for(unsigned i=1;i<count;++i) incoming[i]=js[i].p-js[i-1].p;
        guarding=w.guard;
        for(auto& j:js) { j.last=j.p; j.contact=false; }
        for(unsigned step=1;step<=steps;++step) {
            const float f=float(step)/steps;
            const float time=std::max(0.f,w.age-dt*(1-f));
            const float attack=w.move?ramp(time/.12f)*ramp((w.duration-time)/.12f):0;
            coil=std::clamp(coil+(w.stowed?1.f:-1.f)*h*4.6f,0.f,1.f);
            brace=std::clamp(brace+(w.guard?1.f:-1.f)*h*8.f,0.f,1.f);
            if(w.move) coil=brace=0;
            settle(h);
            unsigned end=1;
            const float lock=ramp(brace);
            const float edge=w.sample(1,time).edge;
            const bool free=!w.anchor.active && !w.guard && !w.stowed && w.move!=cut &&
                edge<.999f && lock<.999f;
            V target=js[0].rest=js[0].p=root+(grip-root)*f;
            for(unsigned i=1;i<count;++i) {
                auto& j=js[i];
                if(j.broken) break;
                end=i+1;
                const float u=float(i)/(count-1);
                const auto pose=w.sample(u,time);
                const float a=pose.sweep+pose.bend;
                V aim=forward*std::cos(a)+right*std::sin(a)+normal*pose.lift;
                if(pose.edge>0) {
                    V flat=unit(aim-plane*aim.Dot(plane),forward);
                    // Root follows the handle. Allow the distal links to trail
                    // and overtake the wrist as the authored swing reverses.
                    V driven=unit(flat+limit(handle-flat,1.18f)*(.10f+.78f*(1-u)*(1-u))
                        +lead*(.052f*(1-u)),flat);
                    aim=aim+(driven-aim)*pose.edge;
                }
                // Carry wrist motion into the first seats, leaving the tip free.
                // The overhead crack already uses the rising handle in ready
                // and must release the loop as soon as the stroke starts.
                if(w.move && w.move!=crack && w.rig==&profiles[0] && !w.anchor.active && i<=4) {
                    const float follow=(5.f-i)*.21f*(1.f-pose.edge);
                    aim=unit(aim*(1-follow)+axis*follow+limit(wrist,4.f)*(.035f*follow),aim);
                }
                const float turn=(3.06f*u*u+4.6f*u)*ramp(coil);
                V ready=axis*std::cos(turn)+across*(std::sin(turn)+.08f*u);
                // Pack the shells shoulder to shoulder across the blocking arm.
                const float yieldAngle=(deflection[i]-deflection[i-1])/(i==1?rig.grip:rig.packed);
                const V shield=unit(right*(-.92f)+normal*.38f+forward*(.30f-.60f*u-yieldAngle),axis);
                if(w.guard) ready=unit(incoming[i],ready);
                ready=ready+(shield-ready)*lock;
                const V guide=unit(ready*(1-attack)+aim*attack,forward);
                // A free hook pays out toward the head just before contact.
                // The rigid ferrule, guard and ordinary cracks keep their pitch.
                const float hookStretch=w.move==hook && !w.anchor.active && rig.tether ?
                    .075f*u*ramp((time-w.startup+.21f-.065f*u)/.125f)*
                    ramp((w.startup+.126f-time)/.09f)*(1-pose.edge):0.f;
                const float pitch=w.guard ? std::lerp(len(incoming[i]),i==1?rig.grip:rig.packed,lock) :
                    rig.span(i,pose.extension,coil,lock)+(i>1?hookStretch*pose.extension:0.f);
                this->direction[i]=guide;
                this->pitch[i]=pitch;
                target=target+guide*pitch;
                if(w.anchor.active) {
                    const auto& pin=w.anchor.point;
                    const V delta=V{pin[0],pin[1],pin[2]}-js[0].p;
                    const V toward=unit(delta,forward);
                    // Lock the crystal apex, not the hub behind it. Only the
                    // ten flexible spans absorb the changing grip-to-wall gap.
                    const float available=std::max(.01f,len(delta)-rig.grip-w.exit(time));
                    const float span=i==1?rig.grip:available/float(count-2);
                    // A travelling tension front reaches the tip at latch.
                    // Release in reverse, beginning at the hook.
                    const float weight=w.anchor.weight(time,u);
                    const V dir=unit(guide*(1-weight)+toward*weight,toward);
                    j.rest=j.p=js[i-1].p+dir*std::lerp(pitch,span,weight);
                    if(reset) j.last=j.p;
                    velocity[i]={};
                    continue;
                }
                j.rest=target;
                if(reset) {j.p=j.last=target; continue;}
                if(free) continue;
                const float flex=pose.extension*(.16f+.84f*u);
                const V offset=target-j.p;
                V v=velocity[i]+(spring(offset,plane,pose.edge,flex)+V{0,0,-9.81f*flex})*h;
                const float damping=std::exp(-(98.f-65.f*flex)*h);
                v=v*damping-plane*(v.Dot(plane)*damping*(1-std::exp(-78.f*pose.edge*h)));
                // Project each moving link to its deployed length. Limit local
                // folding near the guard so the tip can lag without tangling.
                V d=unit(j.p+v*h-js[i-1].p,guide);
                const float compliance=w.fittings.joints==Hinges::breaker?.44f:
                    w.fittings.joints==Hinges::crescent?.86f:.72f;
                const float bendLimit=.11f-.106f*lock+flex*std::lerp(1.06f,compliance,pose.edge);
                d=unit(guide+limit(d-guide,bendLimit),guide);
                const V next=js[i-1].p+d*pitch;
                velocity[i]=limit((next-j.p)*(1.f/h),68.f);
                j.p=next;
            }
            if(free && !reset)
                this->solve(js,rig,end,h,std::max({attack,edge,lock,coil}),1-edge,travel*(1.f/steps));
        }
        return reset;
    }
    template<class Joints,class Contacts> void deflect(Joints& js,const Contacts& contacts) {
        for(const auto& c:contacts) {
            if(!c.link || c.link>=count || !c.plane) continue;
            auto& j=js[c.link];
            const V n=c.normal;
            float depth=c.radius-(j.p-c.center).Dot(n);
            if(depth<0) continue;
            auto& v=velocity[c.link];
            v=v-n*(1.24f*std::min(0.f,v.Dot(n)));
            j.contact=true;
            j.p=j.p+n*depth;
        }
        // Propagate the length constraint toward the tip even on unblocked links.
        if(contacts.empty()) return;
        for(unsigned i=1;i<count;++i) {
            auto& j=js[i];
            const auto& prev=js[i-1];
            j.p=prev.p+limit(j.p-prev.p,len(j.rest-prev.rest));
        }
    }
};
inline State state;
inline float returnScale=.65f;
bool hit(unsigned target,unsigned phase,unsigned seat,GripHit grip,float x,float y,float z,float speed,float fraction,const MeleeMesh::Interface& materials);
}
