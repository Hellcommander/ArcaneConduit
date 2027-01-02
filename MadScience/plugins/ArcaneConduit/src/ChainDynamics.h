#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

#include <string>
#include <cstdint>
namespace ARC::LiveProjectile { bool ChainDelivery(std::uint32_t source); }
namespace ARC::ChainDynamics {
// Camera/locomotion motion may bend the weapon but must not spawn extra
// invisible spans between the visible links of a resting weapon.
inline float payout(float load,bool attack,bool wrapped,bool shortChain) {
    return attack || wrapped ? std::clamp(load,0.f,1.f)*(shortChain?2.f:6.f) : 0.f;
}
inline unsigned coating{},owner{};
inline std::string medium;
template<class V> float length(V v) { return std::sqrt(v.Dot(v)); }
template<class V> V limit(V v,float maxLen) {
    const float d=length(v);
    return d>maxLen ? v*(maxLen/d) : v;
}
// A blocked or exhausted self-filter returns an unknown query, never a clear path.
template<class V,class Own,class Cast>
auto tracePastLinks(V start,V finish,Own own,Cast cast) {
    auto hit=cast(start,finish);
    for(unsigned n=0;n<12 && hit.hit && own(hit.body);++n) {
        V tail=finish-hit.point;
        float len=length(tail);
        if(!(len>.012f && len<=length(finish-start)+.001f)) return decltype(hit){};
        start=hit.point+tail*(.012f/len);
        hit=cast(start,finish);
    }
    if(hit.hit && own(hit.body)) return decltype(hit){};
    return hit;
}
// Minimal swing in parent space preserves the authored alternating link roll.
// Degenerate tangents keep the rest pose. At a reversal choose a stable axis.
template<class V> struct Swing {
    V axis{};
    float sine{}, cosine{1};
    static V cross(V a,V b) {
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    Swing(V a,V b) {
        const float u=length(a),v=length(b);
        if(!(u>1e-5f && v>1e-5f)) return;
        a=a*(1/u); b=b*(1/v);
        axis=cross(a,b);
        sine=length(axis);
        cosine=std::clamp(a.Dot(b),-1.f,1.f);
        if(sine>1e-5f) axis=axis*(1/sine);
        else {
            sine=0;
            cosine=cosine<0?-1.f:1.f;
            axis=cross(a,std::abs(a.z)<.9f?V{0,0,1}:V{1,0,0});
            axis=axis*(1/length(axis));
        }
    }
    V operator()(V offset) const {
        return offset*cosine+cross(axis,offset)*sine+axis*((1-cosine)*axis.Dot(offset));
    }
};
template<class V> struct Link {
    V rest{},p{},last{};
    float hp{20}, tension{}, energy{};
    bool broken{}, contact{};
};
// Joint pitch is fixed in each native physics system. Keep the existing
// selection through small range changes to avoid replacing a loaded span.
inline unsigned spanPitch(float gap,unsigned held) {
    if(!(gap>=.09f && gap<=2.600001f)) return 0;
    if(held && gap>=held*.007f && gap<=held*.0106f) return held;
    for(unsigned cm:{12u,16u,22u,30u,41u,55u,74u,100u,135u,182u,246u})
        if(gap<=cm*.0101f) return cm;
    return 246;
}
// Carry the bend plane through vertical aim instead of flipping axes at a pole.
template<class V> V bendSide(V axis,V& previous) {
    V side=previous-axis*axis.Dot(previous);
    if(!(length(side)>.001f)) {
        V down=std::abs(axis.z)<.995f?V{0,0,-1}:V{0,1,0};
        side=down-axis*axis.Dot(down);
    }
    previous=side*(1/length(side));
    return previous;
}
// The two unjointed leads absorb extension beyond the installed pitch.
// Neither the caster nor the target moves while a replacement is pending.
// Five equal native edges form a symmetric arc. Projection on the
// chord is L*(1+2*cos(theta)+2*cos(2*theta)); invert without iteration.
template<class V> bool takeUp(std::vector<Link<V>>& js,float pitch,V* plane=nullptr,size_t offset=0) {
    if(js.size()!=8+offset || !(pitch>0)) return false;
    V chord=js[offset+6].rest-js[offset+1].rest;
    float distance=length(chord);
    if(!(distance>.001f)) return false;
    V forward=chord*(1/distance);
    V initial{};
    V side=bendSide(forward,plane?*plane:initial);
    if(distance>=5*pitch) {
        if(distance>5*pitch) {
            const V mid=(js[offset+1].rest+js[offset+6].rest)*.5f;
            for(int k=1;k<=6;++k) js[offset+k].rest=mid+forward*((float(k)-3.5f)*pitch);
        }
        return false; // no slack
    }
    float u=(std::sqrt(5.f+4*distance/pitch)-1)*.25f;
    float v=std::sqrt(std::max(0.f,1-u*u));
    V outer=(forward*(2*u*u-1)+side*(2*u*v))*pitch;
    V inner=(forward*u+side*v)*pitch;
    js[offset+2].rest=js[offset+1].rest+outer;
    js[offset+3].rest=js[offset+2].rest+inner;
    js[offset+5].rest=js[offset+6].rest+outer-forward*(2*outer.Dot(forward));
    js[offset+4].rest=js[offset+5].rest+inner-forward*(2*inner.Dot(forward));
    return true;
}
// Shorten effective reach by flexing the authored links, preserving each
// center distance. Operates on freshly reconstructed rest positions only.
template<class V> void flexReach(std::vector<Link<V>>& js,float angle,V* plane=nullptr) {
    if(js.size()<3 || !(angle>0)) return;
    V chord=js.back().rest-js.front().rest;
    float d=length(chord);
    if(!(d>.001f)) return;
    V initial{},forward=chord*(1/d);
    V axis=Swing<V>::cross(forward,bendSide(forward,plane?*plane:initial));
    V prev=js.front().rest;
    for(size_t i=1;i<js.size() && !js[i].broken;++i) {
        V delta=js[i].rest-prev;
        prev=js[i].rest;
        float t=angle*(1-2*float(i-1)/float(js.size()-2));
        float c=std::cos(t);
        js[i].rest=js[i-1].rest+delta*c+Swing<V>::cross(axis,delta)*std::sin(t)+axis*(axis.Dot(delta)*(1-c));
    }
}
template<class V> struct Contact {
    V center{},normal{};
    float radius{};
    bool plane{};
    size_t link{}; // 0 is a shared fallback collider
    std::uint32_t body{0xffffffu};
    V witness{};
    bool tracked{};
    std::uint32_t generation{0xffffffffu};
    V origin{};
    V localPoint{},localNormal{};
    bool oriented{};
    bool rotateWith(std::uint32_t id,V current,const V* axes,float reach) {
        if(!axes || (id&0xffffffu)!=body || id==0xffffffffu ||
            !std::isfinite(current.Dot(current))) return false;
        for(int i=0;i<3;++i)
            if(!(std::abs(axes[i].Dot(axes[i])-1.f)<.002f)) return false;
        if(!(Swing<V>::cross(axes[0],axes[1]).Dot(axes[2])>.999f)) return false;
        auto project=[&](V v){return V{v.Dot(axes[0]),v.Dot(axes[1]),v.Dot(axes[2])};};
        auto apply=[&](V v){return axes[0]*v.x+axes[1]*v.y+axes[2]*v.z;};
        if(generation!=0xffffffffu && generation!=id) return false;
        if(!oriented) {
            localPoint=project(center-current);
            localNormal=project(normal);
            oriented=true;
        } else {
            V moved=current+apply(localPoint);
            if(!(length(moved-center)<=reach && length(current-origin)<=reach)) return false;
            center=moved;
            normal=apply(localNormal);
        }
        origin=current;
        generation=id;
        return true;
    }
    bool carry(std::uint32_t id,V current,float reach) {
        if((id&0xffffffu)!=body || id==0xffffffffu) return false;
        if(generation!=0xffffffffu) {
            if(generation!=id || !(length(current-origin)<=reach)) return false;
            center=center+(current-origin);
        }
        origin=current;
        generation=id;
        return true;
    }
};
// New links enter next to the grip. Slot zero stays beside the original
// chain. Solver indices and contacts survive native assembly replacement.
struct Feed {
    unsigned count{};
    float cooldown{};
    template<class V> int update(std::vector<Link<V>>& js,std::vector<Contact<V>>& contacts,
                                 float demand,float dt,float hp) {
        if(!(dt>0) || !std::isfinite(demand) || js.size()<count+2 ||
           std::any_of(js.begin(),js.end(),[](const auto& j){return j.broken;})) return 0;
        cooldown=std::max(0.f,cooldown-dt);
        if(cooldown>0) return 0;
        if(count<6 && demand>float(count)+.65f) {
            Link<V> add{};
            add.hp=hp;
            const float fraction=std::min(.5f,.12f/std::max(.001f,length(js[1].p-js.front().p)));
            add.p=js.front().p+(js[1].p-js.front().p)*fraction;
            add.last=js.front().last+(js[1].last-js.front().last)*fraction;
            add.rest=(js.front().rest+js[1].rest)*.5f;
            js.insert(js.begin()+1,add);
            for(auto& c:contacts) if(c.link) ++c.link;
            ++count;
            cooldown=.14f;
            return 1;
        }
        if(count && demand<float(count)-.65f) {
            if(js[1].contact || std::any_of(contacts.begin(),contacts.end(),
                [](const auto& c){return c.link==1;})) return 0;
            js.erase(js.begin()+1);
            for(auto& c:contacts) if(c.link) --c.link;
            --count;
            cooldown=.14f;
            return -1;
        }
        return 0;
    }
    size_t index(size_t original) const {return original?count+original:0;}
    size_t slot(unsigned k) const {return count-k;}
    // Solver order is grip to tip. NIF order may be the opposite.
    unsigned seat(unsigned link,bool reverse) const {
        if(!link || link>count) return 0xffffffffu;
        return reverse?count-link:link-1;
    }
    unsigned cutRight(unsigned link) const {
        return count>=2 && link && link<=count?std::max(2u,link):0;
    }
    std::string form() const {
        if(count==1) return "Arc_ACTI_ChainLink";
        if(count==6) return "Arc_ACTI_ChainJoint12";
        if(count>=2 && count<=5) return "Arc_ACTI_ChainFeed"+std::to_string(count);
        return {};
    }
};
template<class V> struct Line {
    std::vector<Link<V>> joints;
    size_t scanEdge{};
    // Project a surface hit only onto the struck link. Adjacent links are
    // free to go around another face of the same object.
    bool surface(std::vector<Contact<V>>& out,size_t i,V from,V point,V normal,
                 std::uint32_t body,float radius) const {
        const float len=length(normal);
        if(!i || i>=joints.size() || joints[i].broken || !(len>.5f && len<1.5f)
           || !std::isfinite(length(point-from))) return false;
        normal=normal*(1.f/len);
        if(normal.Dot(from-point)<0) normal=normal*(-1.f);
        out.push_back({point,normal,radius,true,i,body});
        return true;
    }
    // Try a local bend only if both legs were queried and found clear.
    // Keep the side already occupied by the link when sliding around a post.
    template<class Clear>
    bool detour(std::vector<Contact<V>>& out,size_t i,V point,std::uint32_t body,
                float reach,Clear clear) const {
        if(!i || i+1>=joints.size() || joints[i+1].broken) return false;
        const auto a=joints[i-1].p,b=joints[i+1].p;
        const float d=length(b-a);
        if(!(d>.01f)) return false;
        const V dir=(b-a)*(1/d);
        V side=Swing<V>::cross(dir,std::abs(dir.z)<.9f?V{0,0,1}:V{1,0,0});
        side=side*(1/length(side));
        if(side.Dot(joints[i].p-point)<0) side=side*(-1.f);
        const V up=Swing<V>::cross(side,dir);
        // Also test a path over the middle of thick obstacles.
        for(V base:{point,(a+b)*.5f}) for(float r:{reach*.45f,reach*.8f,reach}) {
            // Corners and oblique gaps can block all four cardinal paths.
            constexpr float diag=.70710678f;
            for(V axis:{side,side*(-1.f),up,up*(-1.f),
                        (side+up)*diag,(side-up)*diag,(up-side)*diag,(side+up)*(-diag)}) {
                V bend=base+axis*r;
                if(length(bend-joints[i].rest)>reach || !clear(a,bend) || !clear(bend,b)) continue;
                out.push_back({bend,axis,0,true,i,body});
                return true;
            }
        }
        return false;
    }
    // A clear bent path is expected. Release only when the shortcut opens,
    // its blocker changes, or the two legs cease to be safe.
    template<class Blocked,class Clear>
    bool retain(const Contact<V>& c,float reach,Blocked blocked,Clear clear) const {
        const size_t i=c.link;
        if(!c.plane || c.radius!=0 || !i || i>=joints.size() || i+1>=joints.size() ||
           joints[i].broken || joints[i+1].broken ||
           !(length(c.center-joints[i].rest)<=reach)) return false;
        const V a=joints[i-1].p,b=joints[i+1].p;
        return blocked(a,b,c.body) && clear(a,c.center) && clear(c.center,b);
    }
    // Follow displacement measured on the shortcut, without reading pointers
    // from another body's world slot. Reject discontinuities or obstructed legs.
    template<class Probe,class Clear>
    bool follow(Contact<V>& c,float reach,Probe probe,Clear clear) const {
        size_t i=c.link;
        if(!i || i>=joints.size() || i+1>=joints.size() || joints[i+1].broken) return false;
        const auto hit=probe(joints[i-1].p,joints[i+1].p);
        if(!hit.queried || !hit.hit || hit.body!=c.body || !std::isfinite(length(hit.point))) return false;
        auto next=c;
        if(c.tracked && c.generation==0xffffffffu) {
            V shift=hit.point-c.witness;
            if(length(shift)>reach) return false;
            next.center=c.center+shift;
        }
        next.witness=hit.point;
        next.tracked=true;
        if(!retain(next,reach,[](V,V,unsigned){return true;},clear)) return false;
        c=next;
        return true;
    }
    float clock{},front{},distance{},tension{},contactHold{};
    bool conducting{},wrapped{};
    void interrupt(size_t i) {
        joints[i].broken=true;
        for(;i<joints.size();++i) joints[i].energy=0;
        conducting=false;
    }
    void pulse(float dt,bool powered,float speed) {
        distance=0;
        if (!powered) front=0;
        else front+=dt*speed;
        bool live=powered;
        for(size_t i=0;i<joints.size();++i) {
            auto& j=joints[i];
            if(i) distance+=length(j.p-joints[i-1].p);
            live=live && !j.broken && distance<=front;
            j.energy=live ? 1.f/(1.f+distance*.25f) : 0.f;
        }
        conducting=live && !joints.empty();
    }
    // Sample only the electrically connected prefix, even after a mid-pulse break.
    V glow(float travel) const { return sample(std::clamp(travel,0.f,front)); }
    V sample(float travel) const {
        if(joints.empty()) return {};
        V p=joints.front().p;
        float left=std::max(0.f,travel);
        for(size_t i=1;i<joints.size() && !joints[i].broken;++i) {
            const V delta=joints[i].p-p;
            const float span=length(delta);
            if(span>left) return p+delta*(left/span);
            left-=span;
            p=joints[i].p;
        }
        return p;
    }
    float wave() const {
        return conducting && distance>.001f ? std::fmod(front,distance+.12f) : front;
    }
    // World space Verlet with an authored shape spring. A missile translates
    // the reference frame, a swung handle transfers its velocity to the line.
    void step(float dt,V gravity,const std::vector<Contact<V>>& obstacles,float compliance,bool fixedEnd=false) {
        constexpr float h=1.f/120;
        if(joints.size()<2 || !(dt>0)) return;
        clock=std::min(clock+dt,8*h);
        while(clock>=h) {
            clock-=h;
            tension=0; wrapped=false;
            size_t end=0;
            while(end<joints.size() && !joints[end].broken) ++end;
            for(size_t i=0;i<end;++i) {
                auto& j=joints[i];
                j.contact=false;
                const V vel=limit(j.p-j.last,.045f)*.94f;
                j.last=j.p;
                if(!i || (fixedEnd && i+1==joints.size())) j.p=j.rest;
                else j.p=j.p+vel+(gravity+(j.rest-j.p)*(100.f/compliance))*(h*h);
                j.tension=0;
            }
            for(int pass=0;pass<6;++pass) {
                for(size_t i=1;i<end;++i) {
                    auto& a=joints[i-1]; auto& b=joints[i];
                    V d=b.p-a.p;
                    const float span=std::max(.006f,length(b.rest-a.rest)),actual=length(d);
                    if(actual>.0001f) {
                        const float stretch=actual-span;
                        b.tension=std::max(b.tension,std::clamp(stretch/span,0.f,3.f));
                        V delta=d*(stretch/actual);
                        if(i>1) a.p=a.p+delta*.5f;
                        b.p=b.p-delta*(i>1?.5f:1.f);
                    }
                    if(fixedEnd && i+1==joints.size()) b.p=b.rest;
                }
                // Finish each pass with contacts. The next length constraint
                // otherwise displaces the preceding link through its surface.
                for(size_t i=1;i<end;++i) {
                    if(fixedEnd && i+1==joints.size()) continue;
                    auto& b=joints[i];
                    for(const auto& o:obstacles) {
                        if(o.link && o.link!=i) continue;
                        if(o.link && o.radius==0 && o.plane) {
                            b.p=o.center;
                            b.contact=true;
                            break;
                        }
                        V away=b.p-o.center;
                        if(o.link && away.Dot(away)>.49f) continue;
                        float r=o.plane?away.Dot(o.normal):length(away);
                        if(r>=o.radius || (!o.link && r<-.12f)) continue;
                        V dir=o.plane?o.normal:(r>.0001f?away*(1.f/r):V{0,0,1});
                        b.p=b.p+dir*(o.radius-r);
                        b.contact=true;
                    }
                    b.p=b.rest+limit(b.p-b.rest,fixedEnd && b.contact ? .60f : compliance*.32f);
                }
            }
            int touches=0;
            for(size_t i=1;i<end;++i) {
                auto& j=joints[i];
                if(j.contact) {++touches;j.last=j.last+(j.p-j.last)*.38f;}
                tension=std::max(tension,j.tension);
                // Sustained overload rather than ordinary rest curvature.
                j.hp-=h*std::max(0.f,j.tension-.38f)*(j.contact?34.f:9.f);
                if(j.hp<=0) {interrupt(i);break;}
            }
            // Suppress one-substep chatter while adjacent points slide round a bend.
            contactHold=touches>=2?.06f:std::max(0.f,contactHold-h);
            wrapped=contactHold>0 && !obstacles.empty();
            if(touches && !wrapped) {
                for(const auto& o:obstacles)
                    if(o.link && o.plane && o.radius==0) { wrapped=true; break; }
            }
        }
    }
};
}
