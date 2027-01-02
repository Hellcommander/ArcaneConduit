// Included by Storm.cpp. Each cast owns its field budget, sampled terrain
// and transient references. A late VM placement cannot attach to a new cast.
#include "Disaster.h"
#include "LiveProjectile.h"
#include "GridSummon.h"
#include "Parts.h"
#include "Sway.h"
#include "RE/T/TESNPC.h"
#include "VenomCalling.h"
#include "DynamicAV.h"
#include "GaleForm.h"
#include "RE/E/Events.h"
#include "RE/T/TESObjectWEAP.h"
#include <mutex>
#include <atomic>
#include "Wetness.h"
#include "Util/FormLookup.h"
#include "RE/A/ActorValueInfo.h"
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
        GridSummon summon{};
        Point previous{}, pos{}, dir{};
        RE::TESFormID ref{};
        bool blocked{};
        std::uint64_t fuse{};
        float cooldown{}, detonateUntil{};
        int pierced{};
        RE::TESFormID prey{};
        float remaining{};
    };
    struct Patch { Point at; float born; };
    struct Mark : WeatherMark { RE::TESFormID cell{}, windCaster{}; };
    static std::unordered_map<RE::TESFormID,Mark> marks;
    struct Cast {
        std::unordered_map<RE::TESFormID,int> volley;
        std::array<int,Passive::Count-Passive::ArcaneBattery> ballisticRanks{};
        int Mod(int i) const { return ballisticRanks[i-Passive::ArcaneBattery]; }
        int On(int i) const { return Mod(i)>0; }
        // Continuous bonuses grow with effective rank. Target counts stay bounded.
        float Amp(int i) const { return Mod(i) ? 1.f+.025f*std::min(40,Mod(i)-1) : 0.f; }
        int links{}, pierces{};
        float area{}, stormDamage{};
        bool allocateBoar{}, hasBodies{};
        int acidRank{};
        float echoDelay{}, width{1.f}, tempo{1.f}, leech{};
        bool repeat{}, endedChain{};
        std::vector<RE::TESFormID> minds;
        float pressure{};
        bool consumed{};
        float proc{};
        int brood{}, rank{}, venomMods{};
        bool spent{};
        Shelter shelter;
        std::vector<RE::TESFormID> nearby;
        Plan plan;
        SpellForms::FieldContact contact;
        std::vector<SpellForms::FieldContact> reactions;
        RE::TESFormID caster{}, cell{};
        std::uint64_t id{};
        Point origin{};
        bool missileContact{};
        float height{};
        std::array<Lane,9> lanes{};
        std::vector<Patch> patches;
        std::unordered_map<RE::TESFormID,float> last;
        Kind Type() const { return plan.pattern->kind; }
    };
    static std::vector<Cast> active;
    static std::uint64_t serial{};

    struct AstralPool {
        RE::TESFormID cell{};
        int fatigue{}, residue{};
        float tired{}, crystal{}, overdraw{};
    };
    struct FrostMark {
        RE::TESFormID cell{};
        int frost{}, corruption{}, reclaim{};
        float cold{}, taint{};
    };
    static std::unordered_map<RE::TESFormID,AstralPool> pools;
    static std::unordered_map<std::uint64_t,FrostMark> frostMarks;
    static bool PrepareAstral(Cast&,RE::Actor*);
    struct Circuit {
        float age{}, expose{}, grounded{};
        int shock{}, support{}, discharge{}, relay{}, converge{};
        std::array<int,4> charge{};
        std::array<float,4> life{};
    };
    static std::unordered_map<std::uint64_t,Circuit> circuits;
    static bool PrepareBallistics(Cast&,RE::Actor*);
    static void InitVenom();
    static void ClearVenom();
    static void AgeVenom(float);
    static bool PrepareVenom(Cast&,RE::Actor*);
    static VenomCalling::Sentries plants;
    static void InitCinder();
    static void ResetCinder();
    static void AgeCinder(float dt);
    static bool PrepareCinder(Cast&,RE::Actor*);
    static void CinderWeapons(const std::vector<struct WindBlow>&);
    static void PrepareAcid(Cast&,RE::Actor*);
    static void AcidHit(Cast&,RE::Actor*,RE::Actor*);
    static float MeltArmor(RE::Actor*);
    static const char* LaneMesh(const Cast& c,const Lane& l) {
        if (c.acidRank && (c.Type()==Kind::HBolt || c.Type()==Kind::HJet ||
            (c.plan.pattern->VenomShot() && &l-c.lanes.data()>=c.brood)))
            return c.Type()==Kind::HJet ? "d2_fx_acd_dart" : "d2_fx_acd_meltglob";
        if (c.plan.pattern->Trap() && &l!=c.lanes.data()) return "d2_body_ab_mine";
        if (c.plan.pattern->VenomShot() && &l-c.lanes.data()>=c.brood)
            return c.plan.pattern->VenomShot();
        if (c.Type()==Kind::CHerd && &l-c.lanes.data()<3) return "d2_body_ctk_spirit_boar";
        return c.plan.pattern->mesh;
    }
    static bool Model(RE::TESForm* form,const nlohmann::json& data) {
        if (!form || form->GetFormType()!=RE::FormType::kSTAT || !data.is_string()) return false;
        for (const auto& p:patterns) if (data=="d2_fx_acd_dart" || data=="d2_fx_acd_meltglob" || data==p.mesh || (p.VenomShot() && data==p.VenomShot())) {
            const auto path=std::string("ArcaneConduit\\ArendethD2\\")+data.get<std::string>()+".nif";
            static_cast<RE::TESObjectSTAT*>(form)->model=RE::BSFixedString{path.c_str()};
            return true;
        }
        return false;
    }
    // Copy weapon events only. Spell dispatch and field mutation stay on the simulation clock.
    struct WindBlow { RE::TESFormID source, victim; float damage; };
    struct WindListener final : RE::BSTEventSink<RE::TESHitEvent> {
        std::mutex mutex;
        std::atomic_bool listening{};
        std::vector<WindBlow> queue;
        RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& event,
                RE::BSTEventSource<RE::TESHitEvent>*) override {
            if (listening.load() && event.usesHitData && event.cause && event.target &&
                event.hitData.healthDamage>0 && event.hitData.weapon.object &&
                event.hitData.weapon.object->As<RE::TESObjectWEAP>()) {
                const std::scoped_lock lock{mutex};
                if (queue.size()<96) queue.push_back({event.cause->GetFormID(),event.target->GetFormID(),event.hitData.healthDamage});
            }
            return RE::BSEventNotifyControl::kContinue;
        }
        void Clear() {
            listening=false;
            const std::scoped_lock lock{mutex};
            queue.clear();
        }
    };
    static WindListener windListener;
    static void Init() {
        static bool registered=false;
        if (!registered) if (auto* source=RE::TESHitEvent::GetEventSource()) {
            source->RegisterSink(&windListener);
            registered=true;
        }
        InitVenom();
        Passive::Init();
        InitCinder();
        Forms::RegisterOwner(owner,Model);
        Refs::RegisterTransientOwner(owner);
        SFCF::SaveSidecar::Register(owner,[]{return Passive::Snapshot();},
            [](const nlohmann::json* saved){GaleForm::Leave(); ResetCinder(); ClearVenom(); Passive::Reset(saved,true); for (auto& c:active) for (auto& l:c.lanes) l.summon.Close(); active.clear(); marks.clear(); circuits.clear(); pools.clear(); frostMarks.clear(); windListener.Clear();});
    }
    static RE::TESObjectREFR* Marker(const Cast& c,const Lane& l) {
        auto* r=l.ref ? RE::TESForm::LookupByID<RE::TESObjectREFR>(l.ref) : nullptr;
        return r && r->GetBaseObject().get()==Forms::Find(owner,LaneMesh(c,l)) &&
            Refs::Data(r)==c.id ? r : nullptr;
    }
    static void Release(const Cast& c) {
        for (const auto& l:c.lanes) l.summon.Close();
        for (auto id:c.minds) Sway::ReleaseMind(id,c.id);
        if (c.plan.pattern->Plant()) plants.Remove(static_cast<unsigned>(c.id));
        if (c.Type()==Kind::BGale && c.caster==0x14) GaleForm::Leave();
        for (const auto& l:c.lanes) if (auto* r=Marker(c,l)) (void)Refs::Remove(r);
    }
    static void Clear() {
        for (const auto& c:active) Release(c);
        ClearVenom();
        Passive::Reset();
        ResetCinder();
        active.clear();
        marks.clear();
        circuits.clear(); pools.clear(); frostMarks.clear();
        windListener.Clear();
    }
    static Point Bearing(float angle);
    static bool Floor(RE::Actor* actor,Point& pos);
    static bool OpenBodies(RE::Actor* a,Cast& c) {
        auto& p=*c.plan.pattern;
        const bool fixed=p.Turret() || p.Trap();
        const bool wisp=c.Type()==Kind::ASSwarm || c.Type()==Kind::ASOmega || c.Type()==Kind::ASCrystal;
        if (!fixed && !wisp && !p.AirPet() && !p.Guardian() && c.Type()!=Kind::CstIfrit) return false;
        for (int i=0;i<c.plan.lanes;++i) {
            auto& lane=c.lanes[i];
            if (lane.blocked) continue;
            auto pos=lane.pos;
            if (p.Guardian() || p.AirPet() || (wisp && p.Aura())) {
                pos=a->GetPosition()+Bearing(a->GetAngleZ()+(c.Type()==Kind::HGiant ? -1.85f : 1.85f))*1.75f;
                const Point up{0,0,.8f};
                if (WorldRay::CastFor(a,a->GetPosition()+up,pos+up).hit) pos=a->GetPosition();
            } else if (wisp) pos=c.origin;
            else if (c.Type()==Kind::CstIfrit) pos.z-=1.f;
            if (!fixed && WorldRay::Ready() && !Floor(a,pos)) continue;
            const char* editor=fixed ? "Arc_NPC_FluxHolographicDecoy" :
                c.Type()==Kind::CstIfrit ? "Arc_NPC_FluxFireElemental" :
                wisp && c.On(Passive::AsmStorm) ? "Arc_NPC_FluxStormWisp" :
                wisp && c.On(Passive::AsmDoll) ? "Arc_NPC_FluxAnimatedConstruct" :
                wisp && c.On(Passive::AsmAir) ? "Arc_NPC_FluxScoutWisp" :
                wisp && c.On(Passive::AsmArmor) ? "Arc_NPC_FluxDeathKnight" :
                wisp && c.On(Passive::AsmIron) ? "Arc_NPC_FluxGraniteGolem" :
                wisp && c.On(Passive::AsmChain) ? "Arc_NPC_FluxSkeletonWarrior" :
                wisp && c.On(Passive::AsmBone) ? "Arc_NPC_FluxBoneGolem" :
                wisp && c.On(Passive::AsmScale) ? "Arc_NPC_FluxCrystalSkeleton" :
                wisp && c.On(Passive::AsmFire) ? "Arc_NPC_FluxFireElemental" :
                wisp && c.On(Passive::AsmEarth) ? "Arc_NPC_FluxStoneGolem" :
                wisp && c.On(Passive::AsmFriend) ? "Arc_NPC_FluxPrismaticWisp" :
                wisp && c.On(Passive::AsmPixie) ? "Arc_NPC_FluxLightningChargedDragonfly" :
                wisp ? "Arc_NPC_FluxPrismaticWisp" :
                p.AirPet() ? "Arc_NPC_FluxStormWisp" : "Arc_NPC_FogWispSporeling";
            const float scale=fixed ? (p.Trap() ? .23f : .42f) : c.Type()==Kind::CstIfrit ? .48f :
                c.Type()==Kind::HGiant || c.Type()==Kind::ASOmega ? .62f : .36f;
            lane.summon.Open(a,editor,pos,scale,c.plan.Life());
        }
        return true;
    }
    static bool UpdateBodies(RE::Actor* a,Cast& c,float dt) {
        const bool fixed=c.plan.pattern->Turret() || c.plan.pattern->Trap();
        bool any=false;
        for (int i=0;i<c.plan.lanes;++i) {
            auto& l=c.lanes[i];
            if (l.blocked || !l.summon.Update(a,l.pos,dt,fixed)) {
                if (!l.blocked) {
                    if (auto* r=Marker(c,l)) (void)Refs::Remove(r);
                    l.ref=0;
                    l.blocked=true;
                }
                l.summon.Close();
                l.summon.ticket=0;
                continue;
            }
            if (l.summon.bound && !fixed) {
                if (c.Type()==Kind::CstIfrit || c.plan.pattern->Astral()) l.pos.z+=.85f;
                l.previous=l.pos;
            }
            any=true;
        }
        return any;
    }
    static void Place(RE::Actor* actor,Cast& c) {
        c.hasBodies=OpenBodies(actor,c);
        if (!Forms::Available() || (c.Type()==Kind::BGale && actor==Essence::PlayerActor())) return;
        for (int i=0;i<c.plan.lanes;++i) {
            const auto& l=c.lanes[i];
            if (l.blocked) continue;
            const auto key=LaneMesh(c,l);
            auto* base=Forms::Find(owner,key);
            if (!base) {
                base=Forms::CreateNew(owner,RE::FormType::kSTAT,key,key);
                if (!Model(base,key)) continue;
            }
            if (base->GetFormType()!=RE::FormType::kSTAT) continue;
            Forms::Touch(base);
            Refs::Spot s;
            s.at=actor;
            s.usePosition=s.persistent=true;
            s.x=l.pos.x; s.y=l.pos.y; s.z=l.pos.z;
            s.rz=std::atan2(l.dir.x,l.dir.y)*360.f/tau;
            s.scale=c.plan.pattern->Venom() ? (i>=c.brood || c.plan.pattern->ToxicAura() ? .36f : 1.f) : c.plan.pattern->Boar() ? (c.Type()==Kind::CDire ? 1.3f : .9f) :
                c.plan.pattern->Blessing() ? .35f : c.Type()==Kind::HPet ? .78f : c.Type()==Kind::HGiant ? 1.35f :
                c.Type()==Kind::HVortex || c.Type()==Kind::HBank ? 4.f :
                c.Type()==Kind::HGeyser || c.Type()==Kind::HFall ? 2.4f :
                c.plan.pattern->WaterAura() ? .46f : c.Type()==Kind::Rain ? .43f : c.Type()==Kind::Sun ? 2.2f : c.Type()==Kind::Rock ? 2.4f : c.Type()==Kind::Flood ? 1.55f : 1.2f;
            (void)Refs::Place(owner,base,s,c.id,[id=c.id,i](RE::TESObjectREFR* r){
                if (!r || Refs::Data(r)!=id) return;
                for (auto& cast:active) if (cast.id==id && !cast.lanes[i].blocked) {
                    cast.lanes[i].ref=r->GetFormID();
                    return;
                }
                (void)Refs::Remove(r);
            });
        }
    }
    static void Draw(Cast& c) {
        const auto& p=c.plan;
        const float t=std::min(1.f,p.elapsed/((c.Type()==Kind::Dust || c.Type()==Kind::Cell) ? p.Due(p.steps) : p.travel));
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
            if (p.pattern->Cinderstorm()) {
                if (p.pattern->Aura()) {
                    auto* caster=RE::TESForm::LookupByID<RE::Actor>(c.caster);
                    if (caster) world.translate=caster->GetPosition()+Point{0,0,1.f};
                }
                RE::NiQuaternion q;
                q.FromAngleAxis(p.elapsed*2.f,Point{0,0,1});
                q.ToMatrix(world.rotate);
                world.scale=c.Type()==Kind::CstEye ? p.reach*.9f : 1.f;
                if (c.Type()==Kind::CstIfrit) world.translate.z+=.18f*std::sin(4.f*p.elapsed+i*3.f);
            } else if (p.pattern->Astral() || p.pattern->Acid()) {
                RE::NiQuaternion q;
                q.FromAngleAxis((p.pattern->AstralRay() || p.pattern->AcidRay()) ? -std::atan2(l.dir.x,l.dir.y) : p.elapsed*2.f+i,Point{0,0,1});
                q.ToMatrix(world.rotate);
                world.scale=l.blocked ? .0001f : p.pattern->AstralRay() ? .75f :
                    c.Type()==Kind::ASCage ? std::min(1.f,p.elapsed*6.f) : .65f+.07f*std::sin(7*p.elapsed+i);
            } else if (p.pattern->Ballistic()) {
                RE::NiQuaternion q;
                q.FromAngleAxis(-std::atan2(l.dir.x,l.dir.y),Point{0,0,1});
                q.ToMatrix(world.rotate);
                world.scale=l.blocked && p.pattern->Trap() ? .0001f : p.pattern->Arrow() ? (l.blocked ? .0001f : .42f) :
                    p.pattern->Infusion() ? .26f : std::min(1.f,p.elapsed*4.f)*(1.f+.035f*std::sin(p.elapsed*8.f));
            } else if (p.pattern->Venom()) {
                RE::NiQuaternion q;
                q.FromAngleAxis(-std::atan2(l.dir.x,l.dir.y),Point{0,0,1});
                q.ToMatrix(world.rotate);
                if (i>=c.brood) world.scale=l.prey ? .5f : .0001f;
                else if (p.pattern->Plant()) {
                    world.scale=std::min(1.f,p.elapsed*3.f)*(1.f+.05f*std::sin(6*p.elapsed));
                } else if (c.Type()==Kind::VToad)
                    world.translate.z+=std::abs(std::sin(p.elapsed*7.f+i))*.32f;
                else if (c.Type()==Kind::VSwarm)
                    world.translate.z+=.9f+.24f*std::sin(p.elapsed*5.f+i);
                else if (!p.pattern->ToxicAura())
                    world.translate.z+=std::min(.1f,l.pos.GetDistance(l.previous)*.2f)*std::abs(std::sin(p.elapsed*12.f+i));
            } else if (p.pattern->Cinder()) {
                RE::NiQuaternion q;
                q.FromAngleAxis(-std::atan2(l.dir.x,l.dir.y),Point{0,0,1});
                q.ToMatrix(world.rotate);
                if (p.pattern->Boar()) {
                    const float stride=std::min(.12f,l.pos.GetDistance(l.previous)*.15f);
                    world.translate.z+=stride*std::abs(std::sin(p.elapsed*14.f+i));
                }
            } else if (p.pattern->WindAura()) {
                if (p.pattern->AirPet()) world.translate.z+=.12f+.09f*std::sin(p.elapsed*4.f);
                else if (auto* caster=RE::TESForm::LookupByID<RE::Actor>(c.caster)) {
                    if (c.Type()==Kind::BGale) {
                        world.scale=1.14f;
                        world.translate=caster->GetPosition()+Point{0,0,.04f+.035f*std::sin(4.f*p.elapsed)};
                        RE::NiQuaternion q;
                        q.FromAngleAxis(-caster->GetAngleZ()+p.elapsed*1.3f,Point{0,0,1});
                        q.ToMatrix(world.rotate);
                    } else {
                        const float phase=p.elapsed*2.4f+int(c.Type())*2.4f;
                        world.translate=caster->GetPosition()+Bearing(phase)*.72f+Point{0,0,1.f+.37f*std::sin(phase)};
                    }
                }
            } else if (p.pattern->WaterAura()) {
                auto* actor=RE::TESForm::LookupByID<RE::Actor>(c.caster);
                if (actor) {
                    const float angle=actor->GetAngleZ()+(c.Type()==Kind::HGiant ? -1.85f : 1.85f);
                    const auto base=actor->GetPosition();
                    if (p.pattern->Guardian()) {
                        world.translate=world.translate+Point{0,0,.08f*std::sin(4.f*p.elapsed)};
                    } else {
                        const float phase=angle+p.elapsed*2.f+int(c.Type())*2.4f;
                        world.translate=base+Point{std::sin(phase)*.78f,std::cos(phase)*.78f,1.f+.33f*std::sin(phase)};
                    }
                }
            } else if (p.pattern->Water()) {
                if (c.Type()==Kind::HGeyser) world.translate.z+=1.4f*std::sin(t*tau*.5f);
                if (c.Type()==Kind::HFall) world.translate.z+=c.height*std::max(0.f,1.f-1.33f*t);
                if (c.Type()==Kind::HStep) {
                    auto* stepper=RE::TESForm::LookupByID<RE::Actor>(c.caster);
                    if (stepper) world.translate=stepper->GetPosition()+Point{0,0,.4f};
                }
                if (c.Type()==Kind::HVortex || c.Type()==Kind::HPull) {
                    RE::NiQuaternion q;
                    q.FromAngleAxis(5.f*p.elapsed,Point{0,0,1});
                    q.ToMatrix(world.rotate);
                }
            } else if (p.pattern->Aura() && !p.pattern->Tempest()) {
                const auto* actor=RE::TESForm::LookupByID<RE::Actor>(c.caster);
                if (actor) world.translate=actor->GetPosition()+Point{0,0,1.35f}+
                    Point{std::sin(p.elapsed*3.f),std::cos(p.elapsed*3.f),.15f*std::sin(p.elapsed*5.f)}*.74f;
            }
            if (p.pattern->Tempest()) {
                auto* actor=RE::TESForm::LookupByID<RE::Actor>(c.caster);
                if (actor) {
                    const float phase=p.elapsed*tau;
                    auto offset=Point{std::sin(phase),std::cos(phase),0.f};
                    if (c.Type()==Kind::Shadow) offset=Point{0,0,2.05f+.07f*std::sin(phase)};
                    else if (c.Type()==Kind::Eye) offset=offset*1.45f+Point{0,0,1.15f+.42f*std::sin(phase)};
                    else if (c.Type()==Kind::Heart) offset=offset*.7f+Point{0,0,1.2f+.14f*std::sin(phase*2)};
                    else offset=offset*.84f+Point{0,0,1.6f};
                    world.translate=actor->GetPosition()+offset;
                }
            }
            if (c.Type()==Kind::Cell || c.Type()==Kind::Dog) world.translate.z+=.12f*std::sin(6.f*p.elapsed);
            if (c.Type()==Kind::Rain) {
                const float fall=std::fmod(p.elapsed*1.65f+.31f*i,1.f);
                world.translate.z+=c.height*(1.f-fall*fall);
            }
            if (c.Type()==Kind::Fog) world.translate.z+=.15f*std::sin(p.elapsed*5.f+i);
            if (c.Type()==Kind::Sun) world.translate.z+=.1f*std::sin(p.elapsed*4.f);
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
            if (p.pattern->Wind() && !p.pattern->AirPet() && c.Type()!=Kind::BGale) {
                RE::NiQuaternion q;
                q.FromAngleAxis(p.pattern->Aimed() ? p.elapsed*6.f : -std::atan2(l.dir.x,l.dir.y),Point{0,0,1});
                q.ToMatrix(world.rotate);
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
        return k==Kind::Cell ? 1.25f : k==Kind::Dust ? 1.1f : k==Kind::Rod ? .9f : k==Kind::Slide ? .42f : k==Kind::Flood || k==Kind::Deluge ? .26f : .04f;
    }
    // Preview one sample for interpolation. Collision and effects are
    // committed only when the fixed simulation clock reaches that sample.
    static void Preview(Cast& c,RE::Actor* actor) {
        const auto& p=c.plan;
        if (p.pattern->Acid() || p.pattern->Astral() || p.pattern->Ballistic() || p.pattern->Venom() || p.pattern->Cinder() || p.pattern->Wind() || p.pattern->Water() || p.pattern->Overhead() || (p.pattern->Weather() && c.Type()!=Kind::Dust && c.Type()!=Kind::Cell)) return;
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
    static bool Start(RE::Actor* actor,RE::SpellItem* spell,const Pattern& pattern,Point pos,int attached=-1,int rank=1,bool missile=false) {
        if (!SteelRain::Cell(actor) || actor->IsDead()) return false;
        if (pattern.kind==Kind::BGale && actor==Essence::PlayerActor() && (GaleForm::thorn || CMT::IsMounted())) return false;
        Cast c;
        if (attached<0) c.contact.Bind(spell);
        else {
            const auto& r=Passive::rules[attached];
            c.contact.Reaction(r.effect,int(std::round(r.magnitude*(1.f+.05f*(rank-1)))),r.seconds,false);
            c.contact.duration=Passive::Lifetime(rank);
        }
        c.contact.elemental=pattern.Weather() || pattern.kind==Kind::Slick ||
            pattern.kind==Kind::Fire || pattern.kind==Kind::Thunder;
        if (!c.contact.Bound()) return false;
        const bool hot=pattern.Weather() && !pattern.Aura() &&
            std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.caster==actor->GetFormID() && old.cell==SteelRain::Cell(actor) && old.Type()==Kind::Heat;
            });
        // Let the initiating cast benefit before the aura is committed.
        const auto mask=attached<0 ? SpellForms::TraitsFor(spell).passives : 0;
        const auto selected=[&](int i){return Passive::Rank(actor,mask,i)>0;};
        const bool wise=selected(Passive::Wise) || (pattern.kind!=Kind::Wise && (pattern.Weather() || pattern.kind==Kind::Slick) &&
            std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.caster==actor->GetFormID() && old.cell==SteelRain::Cell(actor) && old.Type()==Kind::Wise;
            }));
        const auto boosted=[&](Kind k) {
            return pattern.Water() && !pattern.WaterAura() && std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.caster==actor->GetFormID() && old.cell==SteelRain::Cell(actor) && old.Type()==k;
            });
        };
        const bool mastery=selected(Passive::HMastery) || boosted(Kind::HMastery);
        const auto windBuff=[&](Kind k) {
            return pattern.Wind() && std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.Type()==k && old.caster==actor->GetFormID() && old.cell==SteelRain::Cell(actor);
            });
        };
        const bool form=windBuff(Kind::BGale);
        const bool swift=selected(Passive::BInstinct) || windBuff(Kind::BSlip) || windBuff(Kind::BInstinct);
        const bool skilled=selected(Passive::BMaster) || windBuff(Kind::BMaster);
        float deployment=1.f, ballisticPower=1.f;
        if (pattern.Astral()) {
            auto& pool=pools[actor->GetFormID()];
            if (pool.cell!=SteelRain::Cell(actor)) pool={SteelRain::Cell(actor)};
            if ((pattern.kind==Kind::ASCage || pattern.kind==Kind::ASCrystal || pattern.kind==Kind::ASOmega) && !pool.residue) return false;
            if (pattern.kind==Kind::ASDischarge && !pool.fatigue) return false;
            for (int i=Passive::AstralAcuity;i<Passive::PiercingRoundsAmp;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            for (int i=Passive::AsmAnalysis;i<=Passive::AsmStone;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            c.rank=pool.fatigue;
            c.width+=std::min(2.f,.4f*(c.Mod(Passive::AstralAoEExpansionAmp)>0)+
                .2f*(c.Mod(Passive::FrostbiteConvergenceAmp)>0)+.2f*(c.Mod(Passive::FrostburnNovaAmp)>0)+
                .01f*c.Mod(Passive::AstralAoEExpansionAmp));
            if (int r=c.Mod(Passive::AstralTempoBreakAmp)) {
                c.tempo+=std::min(1.f,.45f+.02f*r);
                if (!pattern.AstralRay()) deployment+=std::min(1.f,.3f+.02f*r);
            }
            if (c.Mod(Passive::AstralClaritySurgeAmp)) c.tempo+=.25f;
            if (pattern.AstralRay()) deployment/=c.tempo;
            deployment+=std::min(2.f,.04f*c.Mod(Passive::AstralCommand));
            if (pattern.AstralRay()) deployment/=Passive::Speed(c.Mod(Passive::AstralMomentum));
            const bool mantle=std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.caster==actor->GetFormID() && old.cell==pool.cell && old.Type()==Kind::ASMantle && !old.consumed;
            });
            ballisticPower=(mantle ? 1.18f : 1.f)*(pool.overdraw>0 ? .75f : 1.f)*
                (1.f+.04f*c.Mod(Passive::AstralAcuity)+.03f*c.Mod(Passive::AstralMagicMastery)+.04f*c.Mod(Passive::AstralCommand));
            if (c.On(Passive::AsmInsight)) ballisticPower*=1.5f;
            if (c.On(Passive::AsmEmpower)) {
                int sparks=0;
                for (auto& w:active) if (w.caster==actor->GetFormID() && w.cell==pool.cell && !w.consumed &&
                    w.echoDelay<=0 && (w.Type()==Kind::ASSwarm || w.Type()==Kind::ASCrystal || w.Type()==Kind::ASOmega)) ++sparks;
                ballisticPower*=1.f+.1f*std::min(5,sparks);
            }
            if (actor==Essence::PlayerActor() && (pattern.AstralRay() || pattern.kind==Kind::ASCharge))
                ballisticPower*=std::clamp(Parts::Get().throughput,.7f,1.5f);
        }
        if (pattern.Ballistic()) {
            for (int i=Passive::ABArcaneCharge;i<=Passive::ABAstralCharge;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            for (int i=Passive::ArcaneBattery;i<Passive::AstralAcuity;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            for (int i=Passive::PiercingRoundsAmp;i<Passive::HydroPinprickBleedAmp;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            if (c.Mod(Passive::ReinforcedMountsAmp)) deployment+=10.f/pattern.seconds;
            if (pattern.Arrow()) deployment+=.1f*((c.Mod(Passive::OverchargedCoilsAmp)>0)-
                (c.Mod(Passive::QuickDrawAmp)>0))/pattern.seconds;
            deployment+=std::min(2.f,.05f*c.Mod(Passive::RapidDeployment)+.025f*c.Mod(Passive::HardenedChassis));
            int coils=0, nearby=0;
            for (const auto& other:active)
                if (other.caster==actor->GetFormID() && other.cell==SteelRain::Cell(actor) && other.plan.pattern->Turret() && !other.consumed) {
                    coils+=other.plan.lanes;
                    if (other.Type()==Kind::ABCoil || other.Type()==Kind::ABTwin || other.Type()==Kind::ABTri)
                        for (int j=0;j<other.plan.lanes;++j)
                            if (other.lanes[j].pos.GetDistance(actor->GetPosition())<=10.f) ++nearby;
                }
            auto bonus=[&](int id,float base) {
                int rank=c.Mod(id);
                return rank ? base*(1.f+.05f*(rank-1)) : 0.f;
            };
            ballisticPower+=bonus(Passive::OverchargedCoilsAmp,.08f)+bonus(Passive::LongBarrelAmp,.02f)
                +bonus(Passive::PiercingRoundsAmp,.03f)+bonus(Passive::OverloadChargeAmp,.03f)
                +bonus(Passive::QuickDrawAmp,.03f)+std::min(8,nearby)*bonus(Passive::BatteryNetworkAmp,.05f)
                +std::min(8,coils)*(bonus(Passive::TurretFeedbackAmp,.05f)+bonus(Passive::TrapMatrixAmp,.10f));
            if (c.Mod(Passive::ArcaneConversionAmp))
                ballisticPower+=bonus(Passive::ArcaneConversionAmp,.15f)*(actor==Essence::PlayerActor() ?
                    std::clamp(Parts::Get().throughput,.7f,1.5f) : 1.f);
            // Parts throughput includes the fitted weapon's attack damage and range.
            if (actor==Essence::PlayerActor())
                ballisticPower*=std::clamp(Parts::Get().throughput,.7f,1.5f);
            ballisticPower*=1.f+.02f*std::min(coils,8)+.03f*c.Mod(Passive::ArcaneBattery)
                +.04f*c.Mod(Passive::TurretFieldAmplifier)+.02f*c.Mod(Passive::ArcaneBallisticsMastery)
                +.025f*c.Mod(Passive::ConductiveSpecialization)+.02f*c.Mod(Passive::CorrosiveRounds);
        }
        float rangeBonus=0;
        if (pattern.Water() || pattern.Wind()) {
            for (int i=Passive::WindMomentumOverflow;i<=Passive::WindMomentumSurge;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            for (int i=Passive::HydroPinprickBleedAmp;i<Passive::TuskFarChargeAmp;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            c.links=2*c.On(Passive::HydroFlowSwapAmp)+c.On(Passive::HydroEddyAmp);
            c.pierces=c.On(Passive::HydroHydraulicLacerationAmp)+c.On(Passive::BaroLightPierceAmp)
                +2*c.On(Passive::BaroPierceWindsAmp);
            c.area=float(c.On(Passive::HydroTidalExpansionAmp)+c.On(Passive::HydroMaelstromSocketAmp));
            rangeBonus=float(c.On(Passive::HydroRivuletAmp)+2*c.On(Passive::BaroGaleReachAmp)
                +c.On(Passive::BaroDraftReachAmp));
            if (pattern.kind!=Kind::HBolt && pattern.kind!=Kind::HGiant) rangeBonus+=c.area;
            const float seconds=2.f*c.On(Passive::BaroSustainedCellAmp)+c.On(Passive::BaroLingerDraftAmp)
                +c.On(Passive::HydroHydrostaticSustainAmp)+c.On(Passive::HydroSoakLingerAmp)*int(pattern.WaterAura() ||
                  pattern.kind==Kind::HVortex || pattern.kind==Kind::HBank)
                -.1f*(c.On(Passive::BaroQuickCutAmp)+c.On(Passive::HydroSlowCurrentAmp));
            deployment=std::max(.25f,deployment+seconds/(pattern.seconds*std::max(.1f,c.contact.duration)));
        }
        if (pattern.Acid() || pattern.Cinder() || pattern.Weather() || pattern.kind==Kind::Slick || pattern.Venom() ||
            pattern.kind==Kind::HBolt || pattern.kind==Kind::HJet) {
            for (int i=Passive::TuskFarChargeAmp;i<Passive::Count;++i)
                c.ballisticRanks[i-Passive::ArcaneBattery]=Passive::Rank(actor,mask,i);
            for (int i=Passive::AcidCorrosiveCoatingAmp;i<=Passive::AcidWeakUnleashAmp;++i)
                c.acidRank=std::max(c.acidRank,c.Mod(i));
            rangeBonus+=2.f*c.On(Passive::TuskFarChargeAmp)+2.f*c.On(Passive::StormCinderReachAmp)
                +c.On(Passive::StormWiderStormAmp)+c.On(Passive::AcidEtchReachAmp)+c.On(Passive::AcidAquaRegiaAmp);
            const float extra=2.f*c.On(Passive::StormLingeringStormAmp)+c.On(Passive::AcidDripAmp)
                +3.f*c.On(Passive::AcidOleumAmp);
            if (extra>0 && (pattern.Venom() || pattern.kind==Kind::ACPool || pattern.kind==Kind::ACAura)) deployment+=extra/std::max(.1f,pattern.seconds*c.contact.duration);
            if (extra>0 && pattern.Weather() && pattern.seconds>=1.f) deployment+=extra/std::max(.1f,pattern.seconds*c.contact.duration);
            if ((pattern.Water() || (pattern.Acid() && pattern.kind!=Kind::ACPool && pattern.kind!=Kind::ACAura)) && c.Mod(Passive::AcidQuickPourAmp)) deployment*=.85f;
        }
        if (pattern.Acid()) {
            const float bonus=.10f*c.Amp(Passive::AcidMagicMastery);
            rangeBonus+=pattern.reach*bonus;
            c.width*=1.f+bonus;
            if (pattern.kind==Kind::ACWard || pattern.kind==Kind::ACPool || pattern.kind==Kind::ACAura)
                deployment*=1.f+c.Amp(Passive::AcidLingeringCorrosion);
        }
        c.plan.Set(pattern,(rangeBonus>0 ? rangeBonus/pattern.reach : 0.f)+c.contact.radius*((mastery || skilled) ? 1.1f : 1.f),
            c.contact.duration*deployment*((swift && !pattern.WindAura()) ? .85f : 1.f),hot);
        if ((pattern.kind==Kind::ACPool || pattern.kind==Kind::ACAura) && c.Mod(Passive::AcidQuickPourAmp))
            c.plan.cadence*=.85f; // Same pulse budget, delivered sooner.
        if (c.Mod(Passive::StormQuickenedStormAmp) && c.plan.cadence>0 && pattern.seconds>=1.f) {
            c.plan.cadence*=.8f;
            c.plan.steps=std::max(1,int(c.plan.travel/c.plan.cadence));
        }
        if (pattern.Ballistic()) {
            if (c.Mod(Passive::LongBarrelAmp)) c.plan.reach+=2.f;
            if (c.Mod(Passive::AstralLensAmp)) c.plan.reach+=2.f;
            if (c.Mod(Passive::WideFootingAmp)) c.plan.reach+=1.f;
            if (c.Mod(Passive::TwinEmplacementAmp)) ++c.plan.lanes;
            if (c.Mod(Passive::ScatterMinesAmp)) c.plan.lanes+=2;
        }
        if (pattern.Astral()) {
            if (pattern.AstralRay() && c.Mod(Passive::AstralAoEExpansionAmp)) c.plan.reach*=.75f;
            if (!pattern.AstralRay() && pattern.kind!=Kind::ASCharge) c.plan.reach*=c.width;
            if (pattern.kind==Kind::ASRend) {
                c.plan.travel+=6.f;
                c.plan.steps=int(c.plan.travel/c.plan.cadence);
            }
            if (c.Mod(Passive::FrostbiteConvergenceAmp)) ballisticPower*=.8f;
            if (c.Mod(Passive::FrostburnNovaAmp)) ballisticPower*=.5f;
            if (c.Mod(Passive::AstralClaritySurgeAmp))
                ballisticPower*=1.f+.025f*std::min(16.f,pos.GetDistance(actor->GetPosition()));
        }
        const auto power=ballisticPower*Power(hot,wise)*(mastery ? 1.1 : 1.)*((selected(Passive::HPressure) || boosted(Kind::HPressure)) ? 1.04 : 1.);
        if (pattern.Cinder() && pattern.kind!=Kind::CBellow && pattern.kind!=Kind::CBlast && pattern.kind!=Kind::CQuake)
            c.pressure=float(c.contact.TakePressure());
        if (pattern.Acid()) {
            c.acidRank=std::max({1,c.acidRank,Passive::Effective(actor,SFCF::DynamicAV::Find("ArcAcidRank"),5,100)});
            c.contact.selfPayload=pattern.AcidSelf();
            if (!pattern.AcidSelf()) c.pressure=float(c.contact.TakePressure()*power/c.plan.Hits());
        }
        if (pattern.Water() || pattern.Wind()) c.pressure=float(c.contact.TakePressure()*power*
            (skilled ? 1.1 : 1.)*(form && pattern.GaleKit() && !pattern.WindAura() ? 1.2 : 1.)/c.plan.Hits());
        if (pattern.Water()) {
            c.pressure+=(.5f*c.Mod(Passive::HydroWaterPowerAmp)+.15f*c.Mod(Passive::HydroTricklePowerAmp))/c.plan.Hits();
            if (c.Mod(Passive::HydroPinprickBleedAmp)) c.pressure*=.67f;
            if (c.Mod(Passive::HydroRiptideDetonationAmp)) {
                c.reactions.resize(12);
                for (int i=0;i<12;++i) c.reactions[i].Reaction("Arc_MGEF_Dazzle",std::min(100,18+i*8),1);
            }
        }
        if (pattern.Wind()) c.pressure*=1.f+.2f*c.Amp(Passive::BaroOverpressureAmp);
        if (pattern.Weather() || pattern.kind==Kind::Slick)
            c.stormDamage=float(c.contact.StormDamage(pattern.Converts() || c.Mod(Passive::StormSmolderingAmp)>0)*power/c.plan.Hits());
        if (pattern.Cinderstorm()) {
            c.reactions.resize(2);
            c.reactions[0].Reaction("Arc_MGEF_Slow",35,2);
            c.reactions[1].Reaction("Arc_MGEF_Dazzle",75,1);
        }
        c.contact.Prepare(float(c.plan.Hits()),1.f,pattern.Repeats(),power);
        if (pattern.Wind()) {
            c.reactions.resize(7);
            if (c.On(Passive::WindTurbulenceField)) c.reactions[6].Reaction("Arc_MGEF_Slow",10,2);
            if (pattern.kind==Kind::BHeart) c.reactions[5].Reaction("Arc_MGEF_Slow",100,1);
            for (int i=0;i<5;++i) c.reactions[i].Reaction("Arc_MGEF_Slow",6*(i+1),4);
        }
        if (pattern.kind==Kind::Breaking) {
            c.reactions.resize(3);
            c.reactions[0].Reaction("Arc_MGEF_Arc",12,0);
            c.reactions[1].Reaction("Arc_MGEF_Dazzle",70,1);
            c.reactions[2].Reaction("Arc_MGEF_Slow",100,2);
        }
        if (pattern.Boar() && std::any_of(active.begin(),active.end(),[&](const Cast& old){
            return old.caster==actor->GetFormID() && old.Type()==pattern.kind &&
                std::any_of(old.lanes.begin(),old.lanes.end(),[](const Lane& l){return l.fuse!=0;});
        })) return false;
        if (pattern.Aura() && !(pattern.kind==Kind::CSpirit && attached==Passive::CImpact)) {
            pos=actor->GetPosition();
            std::erase_if(active,[&](const Cast& old){
                if (old.caster!=actor->GetFormID() || (old.Type()!=pattern.kind && !(pattern.AirPet() && old.plan.pattern->AirPet()))) return false;
                Release(old);
                return true;
            });
        }
        c.caster=actor->GetFormID();
        c.cell=SteelRain::Cell(actor);
        c.id=++serial;
        if (!Floor(actor,pos)) pos.z+=.08f;
        c.missileContact=missile;
        c.origin=pos;
        if (pattern.kind==Kind::Shadow || pattern.kind==Kind::HFluid || pattern.kind==Kind::HBrine) {
            const auto* av=RE::ActorValue::GetSingleton();
            if (av && av->health) c.shelter.previous=actor->GetActorValue(*av->health);
        }
        if (pattern.kind==Kind::Heart)
            for (auto* v:Targeting::HostilesInRange(actor,c.plan.reach))
                if (SteelRain::Cell(v)==c.cell) c.nearby.push_back(v->GetFormID());
        const auto& p=c.plan;
        // Impact-triggered fans continue away from the caster even if they
        // turned after firing. Direct casts use their current heading.
        const auto offsetFromCaster=pos-actor->GetPosition();
        const float yaw=std::hypot(offsetFromCaster.x,offsetFromCaster.y)>.5f ?
            std::atan2(offsetFromCaster.x,offsetFromCaster.y) : actor->GetAngleZ();
        if (c.Type()==Kind::BStep || c.Type()==Kind::BJet) {
            auto dir=c.Type()==Kind::BJet ? Bearing(yaw) : pos-actor->GetPosition();
            dir.z=0;
            const float dist=dir.Unitize();
            int stacks=0;
            if (c.On(Passive::WindMomentumSurge))
                for (const auto& [_,m]:marks) if (m.cell==c.cell && m.windCaster==c.caster)
                    stacks=std::max(stacks,int(m.wind.momentum));
            const float speed=(form ? 1.33f : 1.f)*(swift ? 1.15f : 1.f)*
                (1.f+.02f*stacks+.05f*c.On(Passive::WindCycloneHeart));
            const auto chest=actor->GetPosition()+Point{0,0,.9f};
            if (dist>.05f && Open(actor,chest,chest+dir*std::min(1.f,dist)))
                (void)Motion::Push(actor,dir*(speed*(c.Type()==Kind::BJet ? 13.f : std::min(10.f,dist*2.f))));
            pos=c.origin=actor->GetPosition();
        }
        if (c.Type()==Kind::HStep) {
            auto dir=pos-actor->GetPosition();
            const float length=dir.Unitize();
            if (length>.1f) (void)Motion::Push(actor,dir*std::min(11.f,length*1.8f));
        }
        if (pattern.StormPatch() || c.Type()==Kind::Dog || c.Type()==Kind::HFall) {
            const auto roof=WorldRay::CastFor(actor,pos+Point{0,0,.2f},pos+Point{0,0,5.f});
            c.height=roof.hit ? std::clamp(roof.point.z-pos.z-.35f,.1f,5.f) : 5.f;
            if (c.Type()==Kind::Sun || c.Type()==Kind::Dog) pos.z+=c.height;
        }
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
            l.dir=Bearing(yaw+((pattern.Ring() || pattern.Spokes() || c.Type()==Kind::HSurge || c.Type()==Kind::BTwist) ? tau*i/p.lanes : front ? 0.f : offset*.19f));
            l.pos=pos;
            if (pattern.Cinderstorm() && p.lanes>1) {
                const Point up{0,0,.6f};
                const float radius=c.Type()==Kind::CstPitch ? p.reach : c.Type()==Kind::CstIfrit ? .85f : p.reach*.55f;
                l.pos=pos+Bearing(tau*i/p.lanes)*radius;
                if (!Open(actor,pos+up,l.pos+up) || (WorldRay::Ready() && !Floor(actor,l.pos))) l.blocked=true;
                if (c.Type()==Kind::CstIfrit) l.pos.z+=.85f;
            }
            if (pattern.StormPatch() && p.lanes>1) {
                const Point up{0,0,.6f};
                l.pos=pos+Bearing(i*2.39996323f)*(p.reach*.76f*std::sqrt((i+.5f)/p.lanes));
                if (!Open(actor,pos+up,l.pos+up) || (WorldRay::Ready() && !Floor(actor,l.pos)))
                    l.blocked=true;
                if (!l.blocked && c.Type()==Kind::Rain) {
                    const auto roof=WorldRay::CastFor(actor,l.pos+up,l.pos+Point{0,0,c.height+.35f});
                    if (roof.hit) c.height=std::min(c.height,std::max(.1f,roof.point.z-l.pos.z-.35f));
                }
            }
            if (front) {
                l.pos=l.pos+Bearing(yaw+tau*.25f)*(offset*1.15f);
                const Point up{0,0,.4f};
                if (!Open(actor,pos+up,l.pos+up)) l.blocked=true;
            }
            if (pattern.AirPet() || pattern.kind==Kind::BGale) l.pos=actor->GetPosition();
            else if (pattern.Wind() || c.Type()==Kind::HSplash || c.Type()==Kind::HBolt || c.Type()==Kind::HJet) l.pos.z+=.9f;
            else if (!pattern.Overhead()) l.pos.z+=Lift(c.Type());
            l.previous=l.pos;
        }
        if (pattern.Acid()) PrepareAcid(c,actor);
        if (pattern.Astral() && !PrepareAstral(c,actor)) return false;
        if (pattern.Ballistic() && !PrepareBallistics(c,actor)) return false;
        if (pattern.Venom() && !PrepareVenom(c,actor)) return false;
        if (pattern.Cinder() && !PrepareCinder(c,actor)) return false;
        if (pattern.Wind()) {
            const auto sound=std::string("d2_brm_")+pattern.key;
            Audio::Play(sound.c_str(),c.origin,false);
        } else if (pattern.Water()) {
            const auto sound=std::string("d2_hyd_")+pattern.key;
            Audio::Play(sound.c_str(),c.origin,false);
        } else if (pattern.Weather()) {
            const char* cue=c.Type()==Kind::Wise ? "d2_wm_weatherwise" : c.Type()==Kind::Eye ? "d2_wm_eye" :
                c.Type()==Kind::Shadow ? "d2_wm_rainshadow" : c.Type()==Kind::Heart ? "d2_wm_heart" :
                c.Type()==Kind::Cell ? "d2_wm_stormcell" : c.Type()==Kind::Dog ? "d2_wm_sundog" :
                c.Type()==Kind::Breaking ? "d2_wm_breaking" : c.Type()==Kind::White ? "d2_wm_whiteout" :
                c.Type()==Kind::Heat ? "d2_wm_heatstroke" : c.Type()==Kind::Rain ? "d2_wm_rainfront" :
                c.Type()==Kind::Fog ? "d2_wm_freezingfog" : c.Type()==Kind::Sun ? "d2_wm_highsun" :
                c.Type()==Kind::Flare ? "d2_wm_flare" : c.Type()==Kind::Freeze ? "d2_wm_freeze" :
                c.Type()==Kind::Dust ? "d2_wm_diamonddust" :
                c.Type()==Kind::Rod ? "d2_wm_rod" : "d2_wm_sheet";
            Audio::Play(cue,c.origin,false);
        }
        if (pattern.kind==Kind::BGale && actor==Essence::PlayerActor()) GaleForm::Enter(actor,c.plan.Life());
        if (attached<0)
            for (auto& prior:active) if (prior.caster==c.caster && prior.plan.pattern->Astral() &&
                prior.Mod(Passive::AstralOverdrawnAmp)) prior.consumed=true;
        if (c.repeat) {
            Cast copy=c;
            copy.id=++serial;
            copy.repeat=false;
            copy.echoDelay=.4f;
            active.push_back(std::move(copy));
        }
        active.push_back(std::move(c));
        if (pattern.kind==Kind::CstWard) {
            auto it=marks.find(actor->GetFormID());
            if (it!=marks.end() && it->second.cell==active.back().cell) it->second.ConsumeBurn();
            Passive::Shroud(actor,Passive::CinderWard,active.back().plan.Life());
        }
        Place(actor,active.back());
        Preview(active.back(),actor);
        if (pattern.Ballistic()) {
            const int oxygen=3*int(active.back().Mod(Passive::TwinEmplacementAmp)>0)
                +2*int(active.back().Mod(Passive::ReinforcedMountsAmp)>0)
                +3*int(active.back().Mod(Passive::ScatterMinesAmp)>0)
                -int(active.back().Mod(Passive::CheapBatteryAmp)>0);
            auto* av=RE::ActorValue::GetSingleton();
            if (av && av->oxygen && oxygen>0)
                actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,-float(oxygen));
            if (av && av->oxygen && oxygen<0) actor->RestoreActorValue(*av->oxygen,1.f);
        }
        if (active.back().Mod(Passive::AcidChemicalRecycling))
            Essence::RefillActive(actor,.1f*pattern.cost);
        const int refund=2*active.back().On(Passive::StormBankedCoalsAmp)+active.back().On(Passive::AcidDiluteAmp);
        if (refund) if (auto* av=RE::ActorValue::GetSingleton(); av && av->oxygen)
            actor->RestoreActorValue(*av->oxygen,float(refund));
        if (attached<0) Attach(actor,spell);
        return true;
    }

    // Attach only after successful placement. Preserve existing custom aura
    // payloads and pulse clocks, including standalone versions of these skills.
    static void Attach(RE::Actor* actor,RE::SpellItem* spell) {
        const auto mask=SpellForms::TraitsFor(spell).passives;
        if (!mask) return;
        Passive::Protect(actor,mask);
        for (int i=0;i<Passive::Weathered;++i) {
            const int rank=Passive::Rank(actor,mask,i);
            if (!rank) continue;
            auto* p=Find(Passive::rules[i].id);
            if (!p || !p->Aura()) continue;
            if (std::any_of(active.begin(),active.end(),[&](const Cast& old){
                return old.caster==actor->GetFormID() && old.cell==SteelRain::Cell(actor) && old.Type()==p->kind;
            })) continue;
            Start(actor,nullptr,*p,actor->GetPosition(),i,rank);
        }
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
    static void Scatter(Cast& c,RE::Actor* actor,int n) {
        const auto& p=c.plan;
        const bool rain=c.Type()==Kind::Rain, sun=c.Type()==Kind::Sun;
        // Low-discrepancy disk samples keep the storm moving without a grid.
        for (int j=0;j<((rain || c.Type()==Kind::White) ? 8 : 4);++j) {
            const float index=float(n*8+j)+float(c.id%89);
            const auto dir=Bearing(index*2.39996323f);
            auto at=c.origin+dir*(p.reach*std::sqrt(std::fmod(index*.75487766f,1.f)));
            const Point up{0,0,.65f};
            if (!Open(actor,c.origin+up,at+up) || (WorldRay::Ready() && !Floor(actor,at))) continue;
            if (rain) {
                const auto top=Sky(actor,at+up);
                Spray(at+(top-at)*.65f,{.06f,0,-1},Mat::Water,9.f,6);
                Spray(at,dir*.5f+up,Mat::Mist,1.4f,4);
            } else if (sun) {
                const auto source=c.lanes[0].pos;
                if (!Open(actor,source,at+up)) continue;
                for (int k=1;k<=6;++k)
                    Spray(source+(at-source)*(k/6.f),at-source,Mat::Ember,1.8f,2);
            } else {
                if (c.Type()==Kind::White) {
                    const auto wind=Bearing(n*.33f);
                    const auto top=Sky(actor,at+up);
                    Spray(at+(top-at)*.45f,wind-Point{0,0,1},Mat::Ice,6.f,10);
                    Spray(at+up,wind,Mat::Mist,4.f,16);
                }
                Spray(at+up,dir,Mat::Mist,1.6f,16);
                Spray(at,up,Mat::Ice,1.25f,5);
            }
        }
    }
    static void Kindle(RE::Actor* v,RE::TESFormID cell,int stacks,float duration) {
        auto& m=marks[v->GetFormID()];
        if (m.cell!=cell) m={};
        m.cell=cell;
        const bool erupt=m.embers<20 && m.embers+stacks>=20;
        m.Kindle(stacks,duration);
        const auto at=v->GetPosition()+Point{0,0,.8f};
        Spray(at,{0,0,1},Mat::Ember,3.f,6);
        if (erupt) {
            VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Ember),1.2f);
            Kinetics::ApplyDamage(v,20.f);
        }
    }
    static void StormContact(Cast& c,RE::Actor* a,RE::Actor* v,int base=0) {
        auto it=marks.find(v->GetFormID());
        const bool burning=it!=marks.end() && it->second.cell==c.cell && it->second.embers>0;
        if (c.Mod(Passive::CstFlesh)) Passive::Shroud(a,Passive::Cauterized,5);
        auto* values=RE::ActorValue::GetSingleton();
        const bool heal=burning && c.Mod(Passive::CstHeart) && values && values->health;
        const float before=heal?v->GetActorValue(*values->health):0.f;
        float extra=.1f*c.stormDamage*c.On(Passive::CstMastery)+.5f*c.Mod(Passive::StormPyroclasmAmp)/c.plan.Hits();
        if (burning) {
            extra+=.2f*c.stormDamage*c.Amp(Passive::StormEmberFuryAmp);
            if (c.Mod(Passive::StormAshtoBreathAmp)) {
                const auto* av=RE::ActorValue::GetSingleton();
                if (av && av->health) a->RestoreActorValue(*av->health,float(it->second.ConsumeBurn()));
            }
        }
        int stacks=base+c.On(Passive::StormSearingHeatAmp);
        if (c.plan.pattern->Converts()) {
            stacks+=int(std::clamp(std::ceil(extra+c.stormDamage),0.f,20.f));
            extra=0;
        } else if (c.Mod(Passive::StormSmolderingAmp)) {
            stacks+=int(std::clamp(std::ceil((extra+c.stormDamage)*.5f),0.f,20.f));
            extra=(extra+c.stormDamage)*.5f;
        }
        if (c.stormDamage>0 && c.Mod(Passive::CstSpread)) ++stacks;
        if (c.Mod(Passive::CstKindling)) stacks+=int(std::ceil(.1f*c.stormDamage));
        if (c.Mod(Passive::CstFeed)) stacks=int(std::ceil(1.2f*stacks));
        const int prior=burning?it->second.embers:0;
        if (prior<20 && prior+stacks>=20 && c.Mod(Passive::CstMeteor)) {
            constexpr auto meteor=R"(["Meteoric Cinders",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",8,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_cm_meteor_molten",36,14,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
            for (int i=-1;i<=1;++i)
                LiveProjectile::LaunchSpore(a,v,v->GetPosition()+Point{float(i),0,5.f},meteor);
        }
        if (stacks) Kindle(v,c.cell,stacks,5.f+2.f*c.On(Passive::StormSearingHeatAmp));
        if (extra>0 && !v->IsDead()) Kinetics::ApplyDamage(v,extra);
        if (!v->IsDead()) c.contact.Apply(a,v);
        if (heal) {
            float loss=before-std::max(0.f,v->GetActorValue(*values->health));
            if (loss>0) a->RestoreActorValue(*values->health,.2f*loss);
        }
    }
    #include "Cinderstorm.inl"
    static void StormPulse(Cast& c,RE::Actor* actor,int n) {
        Scatter(c,actor,n);
        if (!(n%2)) return;
        const Point up{0,0,.85f};
        const auto from=c.Type()==Kind::Sun ? c.lanes[0].pos : c.origin+up;
        for (auto* v:Targeting::HostilesNearPoint(actor,c.origin,c.plan.reach+1.f)) {
            if (SteelRain::Cell(v)!=c.cell) continue;
            const auto pos=v->GetPosition();
            if (pos.GetDistance(c.origin)>c.plan.reach || !Open(actor,from,pos+up,.5f)) continue;
            auto& mark=marks[v->GetFormID()];
            mark.cell=c.cell;
            if (c.Type()==Kind::Rain) {
                mark.AddWater(1);
                Wetness::Splash(v,static_cast<unsigned>(Mat::Water),.08f);
            } else if (c.Type()==Kind::White) {
                mark.AddRime(1);
                if (n%6==1) (void)Motion::Push(v,Bearing(n*.33f)*1.4f+Point{0,0,.22f});
            } else if (c.Type()==Kind::Fog) mark.AddRime(1);
            else mark.AddHeat(1);
            StormContact(c,actor,v);
        }
    }
    static void Burst(Kind kind,Point at,int n) {
        const bool hot=kind==Kind::Flare;
        const auto mat=hot ? Mat::Ember : Mat::Ice;
        VisualFx::OverlayBurst(at,static_cast<unsigned>(mat),hot ? .9f : .62f);
        for (int i=0;i<10;++i) {
            auto dir=Bearing(i*tau/10.f+.42f*n);
            if (hot) Spray(at,dir+Point{0,0,.2f},mat,4.f,4);
            else Spray(at+dir*.5f-Point{0,0,.75f},Point{0,0,1}-dir*.3f,mat,3.f,4);
        }
    }
    static void HeartPulse(Cast& c,RE::Actor* actor,const Point& center) {
        // Remember only living hostiles from the preceding sample. A missing
        // reference, a cell transition or a corpse already present earns nothing.
        const auto living=Targeting::HostilesInRange(actor,c.plan.reach);
        const Point up{0,0,.85f};
        for (auto id:c.nearby) {
            auto* fallen=RE::TESForm::LookupByID<RE::Actor>(id);
            if (!fallen || !fallen->IsDead() || SteelRain::Cell(fallen)!=c.cell) continue;
            const auto at=fallen->GetPosition();
            if (at.GetDistance(center)>c.plan.reach) continue;
            const auto* av=RE::ActorValue::GetSingleton();
            if (av && av->health) actor->RestoreActorValue(*av->health,4.f);
            Essence::RefillActive(actor,2.f);
            const auto delta=center-at;
            for (int i=0;i<12;++i) {
                const float t=i/12.f;
                Spray(at+delta*t+up*(1.f+std::sin(t*tau*.5f)),delta,Mat::Mist,2.f,4);
            }
            VisualFx::OverlayBurst(at+up,static_cast<unsigned>(Mat::Plasma),.65f);
            for (auto* v:living) {
                if (SteelRain::Cell(v)!=c.cell || v->GetPosition().GetDistance(at)>5.f ||
                    !Open(actor,at+up,v->GetPosition()+up,.5f)) continue;
                StormContact(c,actor,v);
            }
        }
        c.nearby.clear();
        for (auto* v:living)
            if (!v->IsDead() && SteelRain::Cell(v)==c.cell) c.nearby.push_back(v->GetFormID());
    }
    static void TempestPulse(Cast& c,RE::Actor* actor,int n) {
        const auto center=actor->GetPosition();
        if (c.Type()==Kind::Heart) { HeartPulse(c,actor,center); return; }
        const Point up{0,0,.85f};
        const auto from=center+up;
        const auto phase=c.Type()==Kind::Eye ? EyePhase(n) : c.Type();
        if (phase==Kind::Shadow) {
            const auto* av=RE::ActorValue::GetSingleton();
            if (av && av->health) {
                const auto refund=c.shelter.Refund(actor->GetActorValue(*av->health));
                actor->RestoreActorValue(*av->health,1.5f+refund);
                c.shelter.previous=actor->GetActorValue(*av->health);
            }
        }
        const auto mat=phase==Kind::Sun ? Mat::Ember : phase==Kind::Fog ? Mat::Ice :
            phase==Kind::Wise ? Mat::Plasma : Mat::Water;
        for (int i=0;i<12;++i) {
            const auto dir=Bearing(n*.41f+i*tau/12.f);
            const float radius=phase==Kind::Shadow ? 1.05f : phase==Kind::Wise ? 1.5f :
                c.plan.reach*(.25f+.14f*((i+n)%6));
            auto at=from+dir*radius;
            if (!Open(actor,from,at)) continue;
            if (phase==Kind::Rain || phase==Kind::Shadow) {
                const auto top=Sky(actor,at);
                Spray(at+(top-at)*.4f,Point{0,0,-1},mat,5.f,6);
            } else if (phase==Kind::Fog) {
                Spray(at,dir,Mat::Mist,2.f,12);
                Spray(at,Point{0,0,1},mat,1.6f,5);
            } else Spray(at,Point{dir.y,-dir.x,.3f},mat,3.f,6);
        }
        for (auto* v:Targeting::HostilesInRange(actor,c.plan.reach)) {
            if (SteelRain::Cell(v)!=c.cell) continue;
            const auto id=v->GetFormID();
            const auto at=v->GetPosition()+up;
            if (!Open(actor,from,at,.5f)) continue;
            if (phase==Kind::Wise) {
                const auto it=marks.find(id);
                if (it==marks.end() || it->second.cell!=c.cell ||
                    !(it->second.soaked || it->second.rimed || it->second.parched)) continue;
                Flash(from,at,unsigned(c.id+n+id),false);
            } else if (c.Type()==Kind::Eye) {
                auto& mark=marks[id];
                mark.cell=c.cell;
                if (phase==Kind::Rain) {
                    mark.AddWater(1);
                    Wetness::Splash(v,static_cast<unsigned>(Mat::Water),.08f);
                } else if (phase==Kind::Fog) mark.AddRime(1);
                else mark.AddHeat(1);
                Spray(at,Point{0,0,1},mat,2.f,6);
            }
            StormContact(c,actor,v);
        }
    }
    static void AuraPulse(Cast& c,RE::Actor* actor,int n) {
        const bool heat=c.Type()==Kind::Heat;
        const Point up{0,0,.9f};
        const auto from=actor->GetPosition()+up;
        if (heat) {
            const auto* av=RE::ActorValue::GetSingleton();
            if (av && av->health) {
                const float payment=std::clamp(actor->GetActorValue(*av->health)-1.f,0.f,2.f);
                if (payment>0.f) actor->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->health,-payment);
            }
            Spray(from,Bearing(n*.9f),Mat::Ember,2.f,8);
        } else if (marks.empty()) return;
        for (auto* v:Targeting::HostilesNearPoint(actor,actor->GetPosition(),c.plan.reach)) {
            if (SteelRain::Cell(v)!=c.cell) continue;
            const auto at=v->GetPosition()+up;
            if (heat) {
                if (!Open(actor,from,at,.5f)) continue;
                auto& mark=marks[v->GetFormID()];
                mark.cell=c.cell;
                mark.AddHeat(1);
                StormContact(c,actor,v);
                continue;
            }
            auto it=marks.find(v->GetFormID());
            if (it==marks.end() || it->second.cell!=c.cell) continue;
            auto& m=it->second;
            if (std::max({m.soaked,m.rimed,m.parched})<10 || !Open(actor,from,at,.5f)) continue;
            for (auto k:{Kind::Sheet,Kind::Flare,Kind::Freeze}) {
                if (!m.Break(k)) continue;
                if (k==Kind::Sheet) {
                    Flash(Sky(actor,at),at,unsigned(c.id+n),true);
                    auto& shock=c.reactions[0];
                    for (auto* other:Targeting::HostilesNearPoint(actor,v->GetPosition(),4.f)) {
                        if (SteelRain::Cell(other)!=c.cell || !Open(actor,at,other->GetPosition()+up,.5f)) continue;
                        shock.Rearm(other->GetFormID());
                        shock.Apply(actor,other);
                    }
                } else {
                    Burst(k,at,n);
                    auto& control=c.reactions[k==Kind::Flare ? 1 : 2];
                    control.Rearm(v->GetFormID());
                    control.Apply(actor,v);
                }
                StormContact(c,actor,v);
            }
        }
    }
    static void Beacon(Cast& c,RE::Actor* actor,int n) {
        const bool cell=c.Type()==Kind::Cell;
        const auto& l=c.lanes[0];
        if (l.blocked) return;
        const auto from=l.pos;
        const Point up{0,0,.85f};
        Spray(from,{0,0,.4f},cell ? Mat::Mist : Mat::Ember,1.35f,10);
        auto targets=Targeting::HostilesNearPoint(actor,from,c.plan.reach+1.f);
        auto distance=[&](RE::Actor* v){return (v->GetPosition()+up-from).SqrLength();};
        std::sort(targets.begin(),targets.end(),[&](auto* a,auto* b){return distance(a)<distance(b);});
        int left=cell ? 2 : 1;
        for (auto* v:targets) {
            const auto at=v->GetPosition()+up;
            if (SteelRain::Cell(v)!=c.cell || from.GetDistance(at)>c.plan.reach || !Open(actor,from,at,.5f)) continue;
            const auto it=marks.find(v->GetFormID());
            const WeatherMark empty{};
            const WeatherMark& m=it==marks.end() ? empty : it->second;
            const bool twice=cell ? (m.Charge(Wetness::Of(v))>0 || m.wind.shear>=3) : m.parched>0;
            for (int j=0;j<(twice ? 2 : 1);++j) {
                if (cell) Flash(from,at,unsigned(c.id*7919+n*17+left*3+j),left==2 && j==0 && n%3==1);
                else {
                    const auto delta=at-from;
                    const Point bend{-.07f*delta.y,.07f*delta.x,.35f};
                    for (int i=0;i<=10;++i) {
                        const float t=i*.1f;
                        Spray(from+delta*t+bend*((j ? -1.f : 1.f)*std::sin(t*tau*.5f)),delta,Mat::Ember,2.f,3);
                    }
                }
                StormContact(c,actor,v);
            }
            if (!--left) break;
        }
        if (cell) Preview(c,actor);
    }
    static void WeatherStrike(Cast& c,RE::Actor* actor,int n) {
        const auto& p=c.plan;
        if (p.pattern->Tempest()) { TempestPulse(c,actor,n); return; }
        if (p.pattern->Aura()) { AuraPulse(c,actor,n); return; }
        if (c.Type()==Kind::Cell || c.Type()==Kind::Dog) { Beacon(c,actor,n); return; }
        if (p.pattern->StormPatch()) { StormPulse(c,actor,n); return; }
        const bool dust=c.Type()==Kind::Dust;
        const Point up{0,0,.9f};
        auto targets=Targeting::HostilesNearPoint(actor,c.origin,p.reach*(dust ? 2.f : 1.f)+2.f);
        std::erase_if(targets,[&](auto* v){return SteelRain::Cell(v)!=c.cell;});
        unsigned seed=static_cast<unsigned>(c.id*7919+n*127);
        if (p.pattern->Finisher()) {
            bool sound=true;
            for (auto* v:targets) {
                const auto at=v->GetPosition()+up;
                const auto id=v->GetFormID();
                if (at.GetDistance(c.origin+up)>p.reach || !Open(actor,c.origin+up,at,.5f)) continue;
                if (n==1) {
                    const float wet=c.Type()==Kind::Sheet ? Wetness::Of(v) : 0.f;
                    if (wet<.2f && !marks.contains(id)) continue;
                    auto& mark=marks[id];
                    mark.cell=c.cell;
                    const int hits=mark.Harvest(c.Type(),wet);
                    if (hits) c.volley.emplace(id,hits);
                }
                auto it=c.volley.find(id);
                if (it==c.volley.end() || it->second<n) continue;
                if (c.Type()==Kind::Sheet) Flash(Sky(actor,at),at,++seed,sound);
                else {
                    if (sound) {
                        auto& l=c.lanes[0];
                        l.previous=l.pos=c.Type()==Kind::Freeze ? v->GetPosition()+Point{0,0,.22f} : at;
                    }
                    Burst(c.Type(),at,n);
                }
                sound=false;
                StormContact(c,actor,v);
            }
            if (c.Type()==Kind::Sheet) Spray(c.origin,{0,0,1},Mat::Plasma,3.f,8);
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
                StormContact(c,actor,nearest);
            }
        }
        if (dust) Preview(c,actor);
    }

    #include "HydroFields.inl"
    #include "Cindertusk.inl"
    #include "VenomFields.inl"
    #include "Ballistics.inl"
    #include "Astral.inl"
    #include "AcidFields.inl"
    #include "GaleKit.inl"
    #include "BaroFields.inl"

    static void Strike(Cast& c,RE::Actor* actor,int n) {
        const auto& p=c.plan;
        const auto k=c.Type();
        if (p.pattern->Cinderstorm()) { CinderstormPulse(c,actor,n); return; }
        if (p.pattern->Acid()) { AcidPulse(c,actor,n); return; }
        if (p.pattern->Astral()) { AstralPulse(c,actor,n); return; }
        if (p.pattern->Ballistic()) { BallisticPulse(c,actor,n); return; }
        if (p.pattern->Venom()) { VenomPulse(c,actor,n); return; }
        if (p.pattern->Cinder()) { CinderPulse(c,actor,n); return; }
        if (p.pattern->GaleKit()) { GalePulse(c,actor,n); return; }
        if (p.pattern->Wind()) { WindPulse(c,actor,n); return; }
        if (p.pattern->Water()) { WaterPulse(c,actor,n); return; }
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
                else mark.AddRime(1);
            }
            if (k==Kind::Slick) StormContact(c,actor,v);
            else c.contact.Apply(actor,v);
            if (water || k==Kind::Slide || k==Kind::Rock)
                (void)Motion::Push(v,dir*(water ? 3.2f : 4.5f)+Point{0,0,.65f});
        }
        Preview(c,actor);
    }
    static void Update(float dt) {
        if (GaleForm::shifted) {
            auto* player=Essence::PlayerActor();
            const bool valid=player && std::any_of(active.begin(),active.end(),[&](const Cast& b) {
                return b.Type()==Kind::BGale && b.caster==player->GetFormID() && b.cell==SteelRain::Cell(player);
            });
            if (!valid || !GaleForm::Tick(player,dt)) {
                GaleForm::Leave();
                std::erase_if(active,[](const Cast& b) {
                    if (b.Type()!=Kind::BGale || b.caster!=0x14) return false;
                    Release(b);
                    return true;
                });
            }
        }
        AgeVenom(dt);
        AgeCircuits(dt);
        AgeAstral(dt);
        Passive::Age(dt);
        AgeCinder(dt);
        WindWeaponEvents();
        for (auto it=marks.begin();it!=marks.end();) {
            auto* v=RE::TESForm::LookupByID<RE::Actor>(it->first);
            if (v && !v->IsDead() && SteelRain::Cell(v)==it->second.cell) {
                if (int poison=it->second.PoisonTick(dt)) Kinetics::ApplyDamage(v,float(poison));
                if (int damage=it->second.Burn(dt); damage && !v->IsDead()) {
                    Kinetics::ApplyDamage(v,float(damage));
                    Spray(v->GetPosition(),{0,0,1},Mat::Ember,2.f,5);
                }
                auto& h=it->second.hydraulic;
                if (int amount=h.Bleed(dt)) PressureHit(v,float(amount)*.35f,h.cracked>0);
            }
            if (!v || v->IsDead() || SteelRain::Cell(v)!=it->second.cell || !it->second.Age(dt))
                it=marks.erase(it);
            else ++it;
        }
        std::vector<std::pair<RE::TESFormID,Point>> recruits;
        // Passive lookups must see stable casts until every simulation has ticked.
        for (auto& c:active) {
            auto* actor=RE::TESForm::LookupByID<RE::Actor>(c.caster);
            float step=dt;
            if (c.echoDelay>0 && !c.consumed && actor && !actor->IsDead() && SteelRain::Cell(actor)==c.cell) {
                c.echoDelay-=dt;
                if (c.echoDelay>0) continue;
                step=-c.echoDelay;
                Place(actor,c);
                AstralSound(c);
            }
            if (!c.consumed && actor && !actor->IsDead() && SteelRain::Cell(actor)==c.cell &&
                (!c.hasBodies || UpdateBodies(actor,c,step)) &&
                c.plan.Advance(step,[&](int n){if (!c.consumed) Strike(c,actor,n);}) && !c.consumed) {
                if (c.allocateBoar) { recruits.emplace_back(c.caster,c.origin); c.allocateBoar=false; }
                Draw(c);
                continue;
            }
            if (c.allocateBoar) recruits.emplace_back(c.caster,c.origin);
            Release(c);
            c.plan.elapsed=c.plan.Life();
        }
        std::erase_if(active,[](const Cast& c){return c.plan.elapsed>=c.plan.Life();});
        for (const auto& [id,where]:recruits) {
            auto* a=RE::TESForm::LookupByID<RE::Actor>(id);
            auto* boar=Find("CinderSpiritBoar");
            if (a && boar && std::count_if(active.begin(),active.end(),[&](const Cast& b){
                return b.caster==id && b.Type()==Kind::CSpirit;
            })<4) Start(a,nullptr,*boar,where,Passive::CImpact,1);
        }
    }
}
