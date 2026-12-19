// Included once by Storm.cpp. The Storm keyword routes the impact only.
// Each field has its own contact budget and one reusable visual reference.
#include "SteelRain.h"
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
    struct Rain {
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
        if (!form || form->GetFormType()!=RE::FormType::kSTAT || data!=key) return false;
        static_cast<RE::TESObjectSTAT*>(form)->model =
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
        return ref && ref->GetBaseObject().get()==Forms::Find(owner,key) &&
            Refs::Data(ref)==rain.serial ? ref : nullptr;
    }

    static void Place(RE::Actor* caster, const Rain& rain) {
        if (!Forms::Available()) return;
        auto* base = Forms::Find(owner,key);
        if (!base) {
            base = Forms::CreateNew(owner,RE::FormType::kSTAT,key,key);
            if (!Apply(base,key)) return;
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
        spot.scale=.7f;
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
        if (floor.hit && floor.normal.z>.45f) point=floor.point;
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

    static void Draw(const Rain& r) {
        auto pos=r.point;
        const float t=r.sequence.Progress();
        pos.z+=.29f+(r.height-.29f)*(1.f-t*t);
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
                      std::uint32_t material) {
        if (!Cell(caster) || caster->IsDead()) return false;
        Rain r;
        r.contact.Bind(spell);
        if (!r.contact.Bound()) return false;
        r.caster=caster->GetFormID();
        r.cell=Cell(caster);
        r.serial=++serial;
        r.center=pos;
        r.material=material;
        r.radius=3.5f*r.contact.radius;
        r.sequence=Sequence(r.contact.duration);
        // Exact integer ratio avoids rounding up one extra tick.
        r.contact.Prepare(static_cast<float>(r.sequence.count),1.f);
        Aim(r,caster);
        active.push_back(std::move(r));
        Place(caster,active.back());
        Audio::Play("d2_akn_rain",pos,false);
        return true;
    }

    static void Update(float dt) {
        std::erase_if(active,[dt](Rain& r){
            auto* caster=RE::TESForm::LookupByID<RE::Actor>(r.caster);
            if (caster && !caster->IsDead() && Cell(caster)==r.cell &&
                r.sequence.Advance(dt,[&](int n){
                    for (auto* victim:Targeting::HostilesNearPoint(caster,r.point,.90f))
                        if (Cell(victim)==r.cell && victim->GetPosition().GetDistance(r.center)<=r.radius)
                            r.contact.Apply(caster,victim);
                    Audio::Play("d2_akn_impact",r.point,false);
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
