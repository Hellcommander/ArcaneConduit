// Included once by Storm.cpp. The Storm keyword routes the impact only.
// Each field has its own contact budget and one reusable visual reference.
#include "SteelRain.h"
#include "EmitQueue.h"
#include "FrameBudget.h"
#include "DynamicForms.h"
#include "DynamicFormsRefs.h"
#include "SaveSidecar.h"
#include "SpellCraft.h"
#include "SpellForms.h"
#include "WorldRay.h"
#include "RE/T/TESObjectSTAT.h"
#include "RE/T/TESObjectCELL.h"
#include "RE/T/TESObjectREFR.h"

namespace ARC::SteelRain {
    namespace Forms = SFCF::DynamicForms;
    namespace Refs = SFCF::DynamicForms::Refs;
    constexpr auto owner = "ArcaneConduit.SteelRain";
    constexpr auto key = "d2_fx_akn_rain_knife";
    constexpr auto hailKey = "d2_fx_drd_hail_c";
    constexpr auto ice = static_cast<std::uint32_t>(FLP::Emit::Material::Ice);
    struct Rain {
        bool hail{};
        RE::NiPoint3 normal{0.f,0.f,1.f};
        int trailStep{-1};
        const char* Model() const { return hail ? hailKey : key; }
        RE::TESFormID caster{}, cell{}, marker{};
        std::uint64_t serial{};
        RE::NiPoint3 center{}, point{};
        float radius{}, height{};
        std::uint32_t material{};
        Sequence sequence;
        SpellForms::FieldContact contact;
    };
    static std::vector<Rain> active;
    static std::uint64_t serial{};

    static RE::TESFormID Cell(RE::Actor* actor) {
        return actor && actor->parentCell ? actor->parentCell->GetFormID() : 0;
    }

    static bool Apply(RE::TESForm* form, const nlohmann::json& data) {
        if (!form || form->GetFormType()!=RE::FormType::kSTAT || (data!=key && data!=hailKey)) return false;
        static_cast<RE::TESObjectSTAT*>(form)->model =
            data==hailKey ? RE::BSFixedString{"ArcaneConduit\\ArendethD2\\d2_fx_drd_hail_c.nif"} :
            RE::BSFixedString{"ArcaneConduit\\ArendethD2\\d2_fx_akn_rain_knife.nif"};
        return true;
    }

    static void Init() {
        Forms::RegisterOwner(owner, Apply);
        Refs::RegisterTransientOwner(owner);
        SFCF::SaveSidecar::Register(owner, [] { return nlohmann::json{}; },
            [](const nlohmann::json*) { active.clear(); });
    }

    static RE::TESObjectREFR* Marker(const Rain& rain) {
        auto* ref = rain.marker ? RE::TESForm::LookupByID<RE::TESObjectREFR>(rain.marker) : nullptr;
        return ref && ref->GetBaseObject().get()==Forms::Find(owner,rain.Model()) &&
            Refs::Data(ref)==rain.serial ? ref : nullptr;
    }

    static void Place(RE::Actor* caster, const Rain& rain) {
        if (!Forms::Available()) return;
        const auto model = rain.Model();
        auto* base = Forms::Find(owner,model);
        if (!base) {
            base = Forms::CreateNew(owner,RE::FormType::kSTAT,model,model);
            if (!Apply(base,model)) return;
        }
        if (base->GetFormType()!=RE::FormType::kSTAT) return;
        Forms::Touch(base);
        Refs::Spot spot;
        spot.at=caster;
        spot.usePosition=true;
        spot.persistent=true;
        spot.x=rain.point.x;
        spot.y=rain.point.y;
        spot.z=rain.point.z+rain.height;
        spot.rx=90.f;
        spot.scale=rain.hail ? 1.f : .7f;
        const auto id=rain.serial;
        (void)Refs::Place(owner,base,spot,id,[id](RE::TESObjectREFR* ref){
            if (!ref) return;
            for (auto& r:active) if (r.serial==id) {
                r.marker=ref->GetFormID();
                return;
            }
            if (Refs::Data(ref)==id) (void)Refs::Remove(ref);
        });
    }

    static void Aim(Rain& r, RE::Actor* caster) {
        r.trailStep=-1;
        const int i=r.sequence.landed;
        auto point=r.center;
        // Lock a ground point at the start of the fall. A moving target can dodge.
        auto actors=Targeting::HostilesNearPoint(caster,r.center,r.radius);
        std::erase_if(actors,[&](auto* a){return Cell(a)!=r.cell;});
        if (!actors.empty()) point=actors[i%actors.size()]->GetPosition();
        else {
            const float a=i*2.39996323f;
            const float d=r.radius*std::sqrt((i+.5f)/r.sequence.count);
            point.x+=std::cos(a)*d;
            point.y+=std::sin(a)*d;
        }
        auto top=point, bottom=point;
        top.z+=.5f;
        bottom.z-=3.f;
        auto floor=WorldRay::CastFor(caster,top,bottom);
        r.normal={0.f,0.f,1.f};
        if (floor.hit && floor.normal.z>.45f) {
            point=floor.point;
            r.normal=floor.normal;
        }
        else if (actors.empty()) point=r.center;
        point.z+=.06f;
        r.point=point;
        top=point;
        top.z+=.35f;
        auto sky=point;
        sky.z+=5.f;
        const auto roof=WorldRay::CastFor(caster,top,sky);
        r.height=roof.hit ? std::clamp(roof.point.z-point.z-.32f,.30f,4.6f) : 4.6f;
    }

    // Sample the accelerating path in fixed phases. Skip missed cosmetic
    // samples after a hitch rather than flooding the shared FLP queue.
    static void Trail(Rain& r, const RE::NiPoint3& pos, float t) {
        const int step=static_cast<int>(t*6.f);
        if (step==r.trailStep) return;
        r.trailStep=step;
        if (FrameBudget::SkipCosmetic()) return;
        const float angle=2.39996323f*(r.sequence.landed+step) + float(r.serial%31);
        const float spread=.09f+.15f*t;
        const float x=std::cos(angle)*spread, y=std::sin(angle)*spread;
        for (float side : {-1.f,1.f})
            (void)FLP::Emit::EmitAt(pos.x+side*x,pos.y+side*y,pos.z,
                -side*x,-side*y,-1.f,ice,2,1.5f+5.f*t,.09f);
    }

    static void Shatter(const Rain& r) {
        if (FrameBudget::SkipCosmetic()) return;
        const auto& p=r.point;
        for (int i=0;i<5;++i) {
            const float angle=1.25663706f*i+2.39996323f*r.sequence.landed;
            // Project the fan onto the local slope before adding lift.
            RE::NiPoint3 dir{std::cos(angle),std::sin(angle),0.f};
            const auto& n=r.normal;
            dir=dir-n*(dir.x*n.x+dir.y*n.y);
            if (dir.Unitize()<=0.f) continue;
            dir=dir*.8f+n*.6f;
            (void)FLP::Emit::EmitAt(p.x,p.y,p.z,dir.x,dir.y,dir.z,ice,3,2.8f,.18f);
        }
    }

    static void Draw(Rain& r) {
        auto pos=r.point;
        const float t=r.sequence.Progress();
        pos.z+=.29f+(r.height-.29f)*(1.f-t*t);
        if (r.hail) Trail(r,pos,t);
        auto* ref=Marker(r);
        if (!ref) return;
        // Move the loaded visual as in Cograil, without VM MoveTo per frame.
        const auto lock=ref->loadedData.LockRead();
        const auto* data=*lock;
        if (!data || !data->data3D) return;
        auto* root=data->data3D.get();
        if (auto* parent=root->parent) {
            auto world=root->world;
            world.translate=pos;
            root->local=parent->world.Inverse()*world;
        } else root->local.translate=pos;
        root->world.translate=pos;
        ref->Set3DUpdateFlag(1u);
    }

    static bool Start(RE::Actor* caster, RE::SpellItem* spell, const RE::NiPoint3& pos,
                      std::uint32_t material, bool hail) {
        if (!Cell(caster) || caster->IsDead()) return false;
        Rain r;
        r.contact.Bind(spell);
        if (!r.contact.Bound()) return false;
        r.caster=caster->GetFormID();
        r.cell=Cell(caster);
        r.serial=++serial;
        r.center=pos;
        r.hail=hail;
        r.material=hail ? ice : material;
        r.radius=3.5f*r.contact.radius;
        r.sequence=Sequence(r.contact.duration,hail);
        r.contact.elemental=hail;
        if (!hail) {
            int rank=Passive::Rank(caster,SpellForms::TraitsFor(spell).passives,Passive::KnifeJuggler);
            r.sequence.duration/=Passive::Speed(rank);
            if (Passive::Catch(rank)) ++r.sequence.count;
        }
        // Exact integer ratio avoids rounding up one extra tick.
        const bool wise=hail && Passive::Rank(caster,SpellForms::TraitsFor(spell).passives,Passive::Wise);
        r.contact.Prepare(static_cast<float>(r.sequence.count),1.f,1,wise ? 1.2 : 1.);
        Aim(r,caster);
        active.push_back(std::move(r));
        Place(caster,active.back());
        if (!hail) Audio::Play("d2_akn_rain",pos,false);
        else Disaster::Attach(caster,spell);
        return true;
    }

    static void Update(float dt) {
        std::erase_if(active,[dt](Rain& r){
            auto* caster=RE::TESForm::LookupByID<RE::Actor>(r.caster);
            if (caster && !caster->IsDead() && Cell(caster)==r.cell &&
                r.sequence.Advance(dt,[&](int n){
                    for (auto* victim:Targeting::HostilesNearPoint(caster,r.point,r.hail ? 1.35f : .90f)) {
                        if (Cell(victim)!=r.cell || victim->GetPosition().GetDistance(r.center)>r.radius) continue;
                        if (r.hail) {
                            const auto chest=victim->GetPosition()+RE::NiPoint3{0,0,.9f};
                            const auto block=WorldRay::CastFor(caster,r.point+r.normal*.15f,chest);
                            if (block.hit && (block.point-chest).SqrLength()>.25f) continue;
                        }
                        r.contact.Apply(caster,victim);
                    }
                    if (r.hail) Shatter(r);
                    else Audio::Play("d2_akn_impact",r.point,false);
                    VisualFx::OverlayBurst(r.point,r.material,.32f);
                    if (n<r.sequence.count) Aim(r,caster);
                })) {
                Draw(r);
                return false;
            }
            if (auto* ref=Marker(r)) (void)Refs::Remove(ref);
            return true;
        });
    }

    static void Clear() {
        for (const auto& r:active) if (auto* ref=Marker(r)) (void)Refs::Remove(ref);
        active.clear();
    }
}
