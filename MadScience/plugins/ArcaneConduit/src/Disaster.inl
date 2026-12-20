// Included by Storm.cpp. Each cast owns its field budget, sampled terrain
// and transient references. A late VM placement cannot attach to a new cast.
#include "Disaster.h"
#include "Wetness.h"
#include "RE/N/NiQuaternion.h"
#include <array>

namespace ARC::Disaster {
    using Point = RE::NiPoint3;
    using Mat = FLP::Emit::Material;
    namespace Forms = SFCF::DynamicForms;
    namespace Refs = SFCF::DynamicForms::Refs;
    constexpr auto owner = "ArcaneConduit.Disasters";
    constexpr float tau = 6.28318531f;
    struct Lane {
        Point previous{}, pos{}, dir{};
        RE::TESFormID ref{};
        bool blocked{};
    };
    struct Patch { Point at; float born; };
    struct Mark : WeatherMark { RE::TESFormID cell{}; };
    static std::unordered_map<RE::TESFormID,Mark> marks;
    struct Cast {
        std::unordered_map<RE::TESFormID,int> volley;
        Plan plan;
        SpellForms::FieldContact contact;
        RE::TESFormID caster{}, cell{};
        std::uint64_t id{};
        Point origin{};
        float height{};
        std::array<Lane,9> lanes{};
        std::vector<Patch> patches;
        std::unordered_map<RE::TESFormID,float> last;
        Kind Type() const { return plan.pattern->kind; }
    };
    static std::vector<Cast> active;
    static std::uint64_t serial{};

    static bool Model(RE::TESForm* form,const nlohmann::json& data) {
        if (!form || form->GetFormType()!=RE::FormType::kSTAT || !data.is_string()) return false;
        for (const auto& p:patterns) if (data==p.mesh) {
            const auto path=std::string("ArcaneConduit\\ArendethD2\\")+p.mesh+".nif";
            static_cast<RE::TESObjectSTAT*>(form)->model=RE::BSFixedString{path.c_str()};
            return true;
        }
        return false;
    }
    static void Init() {
        Forms::RegisterOwner(owner,Model);
        Refs::RegisterTransientOwner(owner);
        SFCF::SaveSidecar::Register(owner,[]{return nlohmann::json{};},
            [](const nlohmann::json*){active.clear(); marks.clear();});
    }
    static RE::TESObjectREFR* Marker(const Cast& c,const Lane& l) {
        auto* r=l.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(l.ref) : nullptr;
        return r && r->GetBaseObject().get()==Forms::Find(owner,c.plan.pattern->mesh) &&
            Refs::Data(r)==c.id ? r : nullptr;
    }
    static void Release(const Cast& c) {
        for (const auto& l:c.lanes) if (auto* r=Marker(c,l)) (void)Refs::Remove(r);
    }
    static void Clear() {
        for (const auto& c:active) Release(c);
        active.clear();
        marks.clear();
    }
    static void Place(RE::Actor* actor,const Cast& c) {
        if (!Forms::Available()) return;
        const auto key=c.plan.pattern->mesh;
        auto* base=Forms::Find(owner,key);
        if (!base) {
            base=Forms::CreateNew(owner,RE::FormType::kSTAT,key,key);
            if (!Model(base,key)) return;
        }
        if (base->GetFormType()!=RE::FormType::kSTAT) return;
        Forms::Touch(base);
        for (int i=0;i<c.plan.lanes;++i) {
            const auto& l=c.lanes[i];
            if (l.blocked) continue;
            Refs::Spot s;
            s.at=actor;
            s.usePosition=s.persistent=true;
            s.x=l.pos.x; s.y=l.pos.y; s.z=l.pos.z;
            s.rz=std::atan2(l.dir.x,l.dir.y)*360.f/tau;
            s.scale=c.Type()==Kind::Rock ? 2.4f : c.Type()==Kind::Flood ? 1.55f : 1.2f;
            (void)Refs::Place(owner,base,s,c.id,[id=c.id,i](RE::TESObjectREFR* r){
                if (!r || Refs::Data(r)!=id) return;
                for (auto& cast:active) if (cast.id==id) {
                    cast.lanes[i].ref=r->GetFormID();
                    return;
                }
                (void)Refs::Remove(r);
            });
        }
    }
    static void Draw(const Cast& c) {
        const auto& p=c.plan;
        const float t=std::min(1.f,p.elapsed/(c.Type()==Kind::Dust ? p.Due(p.steps) : p.travel));
        const float a=p.done>=p.steps ? 1.f : std::clamp(t*p.steps-p.done,0.f,1.f);
        for (int i=0;i<p.lanes;++i) {
            const auto& l=c.lanes[i];
            auto* r=Marker(c,l);
            if (!r) continue;
            const auto lock=r->loadedData.LockRead();
            const auto* data=*lock;
            if (!data || !data->data3D) continue;
            auto* root=data->data3D.get();
            auto world=root->world;
            world.translate=l.previous+(l.pos-l.previous)*a;
            if (c.Type()==Kind::Dust) world.translate.z+=.12f*std::sin(p.elapsed*6.f+i);
            if (c.Type()==Kind::Rod) world.translate.z-=.49f; // 0.82 m centred model at scale 1.2
            if (c.Type()==Kind::Sheet) world.translate.z+=.32f;
            if (c.Type()==Kind::Rock) world.translate.z-=c.height*t*t;
            if (c.Type()==Kind::Thunder) world.translate.z+=.18f*std::sin(12.f*p.elapsed);
            if (p.pattern->Spokes()) {
                const float age=std::max(0.f,p.elapsed-p.travel);
                const float rise=std::min(1.f,p.elapsed/.14f);
                const float sink=std::clamp((age-p.linger+.28f)/.28f,0.f,1.f);
                world.translate.z+=.55f*(rise-1.f-sink);
                if (c.Type()==Kind::Shards) world.translate.z+=.7f*std::sin(t*tau*.5f);
                if (c.Type()==Kind::Jagged) world.translate.z+=.18f*std::sin(p.elapsed*tau/.6f+i*.3f);
            }
            if (c.Type()==Kind::Slide) {
                RE::NiQuaternion q;
                q.FromAngleAxis(-l.pos.GetDistance(c.origin)/.48f,Point{l.dir.y,-l.dir.x,0.f});
                q.ToMatrix(world.rotate);
            }
            if (c.Type()==Kind::Quake || c.Type()==Kind::Tremor)
                world.translate.z+=.24f*std::abs(std::sin(t*19.f));
            if (auto* parent=root->parent) root->local=parent->world.Inverse()*world;
            else root->local=world;
            root->world=world;
            r->Set3DUpdateFlag(1u);
        }
    }

    static bool Floor(RE::Actor* actor,Point& pos) {
        const auto hit=WorldRay::CastFor(actor,pos+Point{0,0,.85f},pos-Point{0,0,2.5f});
        if (!hit.hit || hit.normal.z<.42f) return false;
        pos=hit.point+Point{0,0,.08f};
        return true;
    }
    static bool Open(RE::Actor* actor,Point a,Point b,float slack=.1f) {
        if ((a-b).SqrLength()<=slack*slack) return true;
        const auto ray=WorldRay::CastFor(actor,a,b);
        return !ray.hit || (ray.point-b).SqrLength()<=slack*slack;
    }
    static void Spray(Point p,Point dir,Mat mat,float speed,int count=4) {
        if (!FrameBudget::SkipCosmetic())
            (void)FLP::Emit::EmitAt(p.x,p.y,p.z,dir.x,dir.y,dir.z,
                static_cast<std::uint32_t>(mat),count,speed,.23f);
    }
    static Point Bearing(float angle) { return {std::sin(angle),std::cos(angle),0.f}; }
    static float Lift(Kind k) {
        return k==Kind::Dust ? 1.1f : k==Kind::Rod ? .9f : k==Kind::Slide ? .42f : k==Kind::Flood || k==Kind::Deluge ? .26f : .04f;
    }
    // Preview one sample for interpolation. Collision and effects are
    // committed only when the fixed simulation clock reaches that sample.
    static void Preview(Cast& c,RE::Actor* actor) {
        const auto& p=c.plan;
        if (p.pattern->Overhead() || c.Type()==Kind::Rod || c.Type()==Kind::Sheet) return;
        for (int i=0;i<p.lanes;++i) {
            auto& l=c.lanes[i];
            l.previous=l.pos;
            if (l.blocked || p.done>=p.steps) continue;
            auto next=l.pos+l.dir*(p.reach/p.steps);
            next.z-=Lift(c.Type());
            if (WorldRay::Ready() && !Floor(actor,next)) { l.blocked=true; continue; }
            next.z+=Lift(c.Type());
            const Point up{0,0,.22f};
            if (!Open(actor,l.pos+up,next+up)) { l.blocked=true; continue; }
            l.pos=next;
        }
    }
    static bool Start(RE::Actor* actor,RE::SpellItem* spell,const Pattern& pattern,Point pos) {
        if (!SteelRain::Cell(actor) || actor->IsDead()) return false;
        Cast c;
        c.contact.Bind(spell);
        if (!c.contact.Bound()) return false;
        c.plan.Set(pattern,c.contact.radius,c.contact.duration);
        c.contact.Prepare(float(c.plan.Hits()),1.f,pattern.Repeats());
        c.caster=actor->GetFormID();
        c.cell=SteelRain::Cell(actor);
        c.id=++serial;
        if (!Floor(actor,pos)) pos.z+=.08f;
        c.origin=pos;
        const auto& p=c.plan;
        // Impact-triggered fans continue away from the caster even if they
        // turned after firing. Direct casts use their current heading.
        const auto offsetFromCaster=pos-actor->GetPosition();
        const float yaw=std::hypot(offsetFromCaster.x,offsetFromCaster.y)>.5f ?
            std::atan2(offsetFromCaster.x,offsetFromCaster.y) : actor->GetAngleZ();
        if (pattern.Overhead()) {
            const auto roof=WorldRay::CastFor(actor,pos+Point{0,0,.25f},pos+Point{0,0,8.f});
            const float gap=roof.hit ? roof.point.z-pos.z : 8.f;
            const float radius=c.Type()==Kind::Rock ? .98f : .5f;
            if (gap<2*radius+.1f) return false;
            c.height=gap-2*radius;
            pos.z+=gap-radius;
        }
        for (int i=0;i<p.lanes;++i) {
            auto& l=c.lanes[i];
            const float offset=i-(p.lanes-1)*.5f;
            const bool front=c.Type()==Kind::Flood;
            l.dir=Bearing(yaw+((pattern.Ring() || pattern.Spokes()) ? tau*i/p.lanes : front ? 0.f : offset*.19f));
            l.pos=pos;
            if (front) {
                l.pos=l.pos+Bearing(yaw+tau*.25f)*(offset*1.15f);
                const Point up{0,0,.4f};
                if (!Open(actor,pos+up,l.pos+up)) l.blocked=true;
            }
            if (!pattern.Overhead()) l.pos.z+=Lift(c.Type());
            l.previous=l.pos;
        }
        if (pattern.Weather()) {
            const char* cue=c.Type()==Kind::Dust ? "d2_wm_diamonddust" :
                c.Type()==Kind::Rod ? "d2_wm_rod" : "d2_wm_sheet";
            Audio::Play(cue,c.origin,false);
        }
        active.push_back(std::move(c));
        Place(actor,active.back());
        Preview(active.back(),actor);
        return true;
    }

    static void Flash(Point from,Point to,unsigned seed,bool sound) {
        ArcPath::Spec bolt;
        bolt.from=from;
        bolt.to=to;
        bolt.material=static_cast<unsigned>(Mat::Plasma);
        bolt.segments=8;
        bolt.seed=seed;
        if (ArcPath::DrawBolt(bolt) && sound) Audio::Play("lightning_arc",to,false);
    }
    static Point Sky(RE::Actor* actor,Point pos) {
        const auto top=pos+Point{0,0,8.f};
        const auto roof=WorldRay::CastFor(actor,pos,top);
        return roof.hit ? roof.point : top;
    }
    static void Needle(Point from,Point to,int side) {
        auto delta=to-from;
        const Point drift{-.03f*delta.y,.03f*delta.x,.12f};
        for (int j=0;j<8;++j) {
            const float t=j*.125f;
            Spray(from+delta*t+drift*(side*std::sin(t*tau*.5f)),delta,Mat::Ice,5.f,2);
        }
        Spray(to,{0,0,1},Mat::Slush,2.f);
    }
    static void WeatherStrike(Cast& c,RE::Actor* actor,int n) {
        const auto& p=c.plan;
        const bool dust=c.Type()==Kind::Dust;
        const Point up{0,0,.9f};
        auto targets=Targeting::HostilesNearPoint(actor,c.origin,p.reach*(dust ? 2.f : 1.f)+2.f);
        std::erase_if(targets,[&](auto* v){return SteelRain::Cell(v)!=c.cell;});
        unsigned seed=static_cast<unsigned>(c.id*7919+n*127);
        if (c.Type()==Kind::Sheet) {
            bool sound=true;
            for (auto* v:targets) {
                const auto at=v->GetPosition()+up;
                const auto id=v->GetFormID();
                if (at.GetDistance(c.origin+up)>p.reach || !Open(actor,c.origin+up,at,.5f)) continue;
                if (n==1) {
                    const float wet=Wetness::Of(v);
                    if (wet<.2f && !marks.contains(id)) continue;
                    auto& mark=marks[id];
                    mark.cell=c.cell;
                    const int hits=mark.Spend(wet);
                    if (hits) c.volley.emplace(id,hits);
                }
                auto it=c.volley.find(id);
                if (it==c.volley.end() || it->second<n) continue;
                Flash(Sky(actor,at),at,++seed,sound);
                sound=false;
                c.contact.Apply(actor,v);
            }
            Spray(c.origin,{0,0,1},Mat::Plasma,3.f,8);
            return;
        }
        // Distribute clouds among enemies. A single actor gets at most one
        // volley per tick even when several clouds converge at a doorway.
        std::array<RE::TESFormID,9> selected{};
        for (int i=0;i<p.lanes;++i) {
            const auto& lane=c.lanes[i];
            if (lane.blocked) continue;
            const Point from=lane.pos;
            if (dust) {
                Spray(from,lane.dir,Mat::Mist,1.4f,12);
                Spray(from,{0,0,-1},Mat::Ice,1.1f,5);
            } else Flash(Sky(actor,from),from,++seed,false);
            RE::Actor* nearest=nullptr;
            float best=p.reach;
            for (auto* v:targets) {
                if (std::find(selected.begin(),selected.begin()+i,v->GetFormID())!=selected.begin()+i) continue;
                const auto at=v->GetPosition()+up;
                const float d=from.GetDistance(at);
                if (d<=best && Open(actor,from,at,.5f)) { best=d; nearest=v; }
            }
            if (!nearest) continue;
            const auto id=selected[i]=nearest->GetFormID();
            const auto at=nearest->GetPosition()+up;
            const auto it=marks.find(id);
            const WeatherMark empty{};
            const WeatherMark& mark=it==marks.end() ? empty : it->second;
            const int hits=dust ? (mark.rimeTime>0 ? 2 : 1) : (mark.Charge(Wetness::Of(nearest)) ? 3 : 1);
            for (int j=0;j<hits;++j) {
                if (dust) Needle(from,at,j ? -1 : 1);
                else Flash(from,at,++seed,j==0);
                c.contact.Apply(actor,nearest);
            }
        }
        if (dust) Preview(c,actor);
    }

    static void Strike(Cast& c,RE::Actor* actor,int n) {
        const auto& p=c.plan;
        const auto k=c.Type();
        if (p.pattern->Weather()) { WeatherStrike(c,actor,n); return; }
        const float now=p.Due(n);
        const Point up{0,0,.35f};
        const bool water=k==Kind::Flood || k==Kind::Deluge;
        const auto mat=k==Kind::Slick ? Mat::Slush : k==Kind::Shards ? Mat::Ice : water ? Mat::Water : k==Kind::Fire ? Mat::Ember : Mat::Sand;
        if (p.pattern->Trail()) {
            std::erase_if(c.patches,[&](const Patch& b){return now-b.born>p.linger+.0001f;});
            // Stagger residual embers and grit across the trail.
            for (size_t i=n%4;i<c.patches.size();i+=4)
                Spray(c.patches[i].at,{0,0,1},mat,k==Kind::Fire ? 2.6f : .8f,3);
        }
        if (k==Kind::Rock) {
            for (int i=0;i<16;++i)
                Spray(c.origin,Bearing(i*tau/16.f)*.8f+Point{0,0,.6f},Mat::Sand,5.f,6);
            VisualFx::OverlayBurst(c.origin,static_cast<unsigned>(Mat::Iron),1.1f);
        } else if (!p.pattern->Overhead() && n<=p.steps) {
            for (int i=0;i<p.lanes;++i) {
                auto& l=c.lanes[i];
                if (l.blocked) continue;
                if (p.pattern->Trail() && (k!=Kind::Shards || n==p.steps))
                    c.patches.push_back({l.pos,now});
                if (k==Kind::Slick) Spray(l.pos,l.dir*(-.65f)+Point{0,0,.3f},Mat::Mist,1.5f);
                if (k==Kind::Jagged) Spray(l.pos,{0,0,1},Mat::Iron,4.f,5);
                Spray(l.pos,l.dir*.6f+Point{0,0,.8f},mat,water ? 3.8f : 2.2f);
                if (water) Spray(l.pos,l.dir*(-.8f)+Point{0,0,.6f},Mat::Mist,1.7f);
                if (p.pattern->Ring()) {
                    const float angle=std::atan2(l.dir.x,l.dir.y);
                    for (int j=1;j<4;++j) {
                        auto dir=Bearing(angle+tau*j/(4*p.lanes));
                        auto at=c.origin+dir*(p.reach*p.Fraction(n));
                        at.z=l.pos.z;
                        Spray(at,dir*.8f+Point{0,0,.6f},mat,3.f);
                    }
                }
            }
        }

        auto targets=Targeting::HostilesNearPoint(actor,c.origin,p.reach+4.f);
        std::erase_if(targets,[&](auto* v){return SteelRain::Cell(v)!=c.cell;});
        if (k==Kind::Thunder) {
            ArcPath::Spec bolt;
            bolt.from=c.lanes[0].pos;
            bolt.material=static_cast<unsigned>(Mat::Plasma);
            bolt.seed=static_cast<unsigned>(c.id*7919+n);
            bolt.segments=7;
            bolt.to=c.origin+Bearing(n*2.39996323f)*(p.reach*.65f);
            // Alternate among exposed targets. An empty strike is cosmetic.
            for (size_t j=0;j<targets.size();++j) {
                auto* v=targets[(n-1+j)%targets.size()];
                const auto chest=v->GetPosition()+Point{0,0,.9f};
                if (v->GetPosition().GetDistance(c.origin)>p.reach || !Open(actor,bolt.from,chest,.5f)) continue;
                bolt.to=chest;
                c.contact.Apply(actor,v);
                break;
            }
            if (ArcPath::DrawBolt(bolt)) Audio::Play("lightning_arc",bolt.to,false);
            return;
        }
        for (auto* v:targets) {
            const auto id=v->GetFormID();
            const auto last=c.last.find(id);
            if (last!=c.last.end() && (!p.pattern->Trail() || now-last->second+.00001f<p.pattern->Interval())) continue;
            const auto pos=v->GetPosition();
            Point dir=pos-c.origin;
            dir.z=0;
            const float dist=dir.Unitize();
            Point source=c.origin;
            if (p.pattern->Ring()) {
                if (dist<p.reach*p.Fraction(n-1)-.35f || dist>p.reach*p.Fraction(n)+.35f) continue;
                // Test the continuous wave, including gaps between the visual crests.
                bool connected=false;
                for (int i=0;i<p.lanes;++i) {
                    const auto& l=c.lanes[i];
                    if (!l.blocked && std::abs(l.pos.z-pos.z)<1.8f &&
                        (dist<.5f || (dir-l.dir).SqrLength()<.16f)) { connected=true; break; }
                }
                if (!connected) continue;
            } else if (k==Kind::Rock) {
                if (dist>p.reach || std::abs(pos.z-c.origin.z)>1.8f) continue;
            } else if (p.pattern->Trail()) {
                const auto patch=std::find_if(c.patches.rbegin(),c.patches.rend(),
                    [&](const Patch& b){return (pos-b.at).SqrLength()<1.21f;});
                if (patch!=c.patches.rend()) source=patch->at;
                else {
                    if (k!=Kind::Shards || n>p.steps) continue;
                    const auto end=c.lanes.begin()+p.lanes;
                    auto lane=std::find_if(c.lanes.begin(),end,[&](const Lane& l){
                        return !l.blocked && (l.pos-pos).SqrLength()<1.21f;
                    });
                    if (lane==end) continue;
                    source=lane->pos;
                }
            } else {
                const auto lane=std::find_if(c.lanes.begin(),c.lanes.begin()+p.lanes,
                    [&](const Lane& l){return !l.blocked && (l.pos-pos).SqrLength()<1.44f;});
                if (lane==c.lanes.begin()+p.lanes) continue;
                source=lane->pos;
                dir=lane->dir;
            }
            if (!Open(actor,source+up,pos+Point{0,0,.85f},.5f)) continue;
            // Piercing shards seed a growth only on the moving front.
            if (k==Kind::Shards && n<p.steps && last==c.last.end())
                c.patches.push_back({source,now});
            c.last[id]=now;
            if (water || k==Kind::Slick) {
                auto& mark=marks[id];
                mark.cell=c.cell;
                if (water) mark.AddWater(k==Kind::Deluge ? 4 : 2);
                else mark.rimeTime=5.f;
            }
            c.contact.Apply(actor,v);
            if (water || k==Kind::Slide || k==Kind::Rock)
                (void)Motion::Push(v,dir*(water ? 3.2f : 4.5f)+Point{0,0,.65f});
        }
        Preview(c,actor);
    }
    static void Update(float dt) {
        for (auto it=marks.begin();it!=marks.end();) {
            auto* v=RE::TESForm::LookupByID<RE::Actor>(it->first);
            if (!v || v->IsDead() || SteelRain::Cell(v)!=it->second.cell || !it->second.Age(dt))
                it=marks.erase(it);
            else ++it;
        }
        std::erase_if(active,[dt](Cast& c){
            auto* actor=RE::TESForm::LookupByID<RE::Actor>(c.caster);
            if (actor && !actor->IsDead() && SteelRain::Cell(actor)==c.cell &&
                c.plan.Advance(dt,[&](int n){Strike(c,actor,n);})) {
                Draw(c);
                return false;
            }
            Release(c);
            return true;
        });
    }
}
