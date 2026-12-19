// Included once in Plugin.cpp. Dynamic knives use transient refs. Papyrus owns other art. Only the main tick moves 3D.
#include "SpellArt.h"
#include "KnifeCarrier.h"
#include "MorphDrive.h"
#include "DynamicForms.h"
#include "DynamicFormsRefs.h"
#include "RE/T/TESObjectSTAT.h"
#include "RE/A/Actor.h"
#include "RE/B/BSFixedString.h"
#include "RE/B/BSScriptUtil.h"
#include "RE/G/GameVM.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiTransform.h"
#include "RE/T/TESObjectREFR.h"
#include <chrono>
#include <mutex>
#include <unordered_map>
#include <cmath>

namespace ARC::SpellArt
{
    namespace
    {
        struct Slot {
            Kind kind;
            std::uint32_t owner;
            std::uint32_t ref{};
            float idle{}, pending{};
            bool segmentsBound{};
        };
        std::mutex gate;
        std::unordered_map<Ticket, Slot> slots;
        std::uint32_t serial = static_cast<std::uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count());

        bool Check(std::monostate, Ticket ticket, std::int32_t ref, bool bind)
        {
            std::lock_guard lock(gate);
            auto it = slots.find(ticket);
            if (it == slots.end()) return false;
            if (bind && !it->second.ref && ref) it->second.ref = static_cast<std::uint32_t>(ref);
            return it->second.ref == static_cast<std::uint32_t>(ref);
        }

        namespace Forms = SFCF::DynamicForms;
        namespace Refs = SFCF::DynamicForms::Refs;
        constexpr auto knifeOwner = "ArcaneConduit.VoxelKnife";
        std::string KnifeKey(Kind kind) {
            return KnifeCarrier::Key(static_cast<int>(kind)-static_cast<int>(Kind::KnifeFirst)+1);
        }
        bool RestoreKnife(RE::TESForm* form, const nlohmann::json& data) {
            if (!form || form->GetFormType()!=RE::FormType::kSTAT || !data.is_string()) return false;
            const auto key=data.get<std::string>();
            if (!KnifeCarrier::Index(key)) return false;
            const auto path="ArcaneConduit\\voxel_"+key+".nif";
            static_cast<RE::TESObjectSTAT*>(form)->model=RE::BSFixedString{path.c_str()};
            return true;
        }
        void Park(Ticket ticket, const Slot& slot) {
            if (!slot.ref || slot.kind < Kind::KnifeFirst) return;
            auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(slot.ref);
            if (ref && Refs::Data(ref)==ticket && ref->GetBaseObject().get()==Forms::Find(knifeOwner,KnifeKey(slot.kind))) {
                FLP::Morph::ForgetRef(ref);
                (void)Refs::Remove(ref);
            }
        }
        bool PlaceKnife(Ticket ticket, Kind kind, std::uint32_t actor, RE::NiPoint3 pos, float scale) {
            const auto key=KnifeKey(kind);
            Refs::Spot spot;
            spot.at=RE::TESForm::LookupByID<RE::Actor>(actor);
            if (!spot.at || key.empty() || !Forms::Available()) return false;
            auto* base=Forms::Find(knifeOwner,key);
            if (!base) {
                base=Forms::CreateNew(knifeOwner,RE::FormType::kSTAT,key,key);
                if (!RestoreKnife(base,key)) return false;
            }
            if (base->GetFormType()!=RE::FormType::kSTAT) return false;
            Forms::Touch(base);
            spot.usePosition=spot.persistent=true;
            spot.x=pos.x; spot.y=pos.y; spot.z=pos.z; spot.scale=scale;
            return Refs::Place(knifeOwner,base,spot,ticket,[ticket](RE::TESObjectREFR* ref) {
                if (ref && Refs::Data(ref)==ticket &&
                    !Check({},ticket,static_cast<std::int32_t>(ref->GetFormID()),true))
                    (void)Refs::Remove(ref);
            });
        }

        template<class... Args>
        bool Spawn(Args... args)
        {
            auto* game = RE::GameVM::GetSingleton();
            auto* vm = game ? game->GetVM() : nullptr;
            if (!vm) return false;
            const RE::BSFixedString name{"arc_spellart"}, fn{"Spawn"};
            return vm->DispatchStaticCall(name, fn, [&](RE::BSScrapArray<RE::BSScript::Variable>& out) {
                out.clear();
                const auto push = [&](auto value) {
                    RE::BSScript::Variable v;
                    RE::BSScript::PackVariable(v, value);
                    out.push_back(v);
                };
                (push(args), ...);
                return true;
            }, nullptr, 0);
        }

        RE::NiMatrix3 Pose(RE::NiPoint3 forward, RE::NiPoint3 up)
        {
            if (up.Unitize() < 0.001f) up = {0,0,1};
            auto right = forward.Cross(up);
            if (right.Unitize() < 0.001f) {
                right = (std::abs(up.y) < 0.9f ? RE::NiPoint3{0,1,0} : RE::NiPoint3{1,0,0}).Cross(up);
                right.Unitize();
            }
            forward = up.Cross(right);
            return RE::NiMatrix3(right.x,forward.x,up.x,0, right.y,forward.y,up.y,0, right.z,forward.z,up.z,0);
        }
    }

    void Register()
    {
        static const bool knives = [] {
            Forms::RegisterOwner(knifeOwner, RestoreKnife);
            Refs::RegisterTransientOwner(knifeOwner);
            return true;
        }();
        (void)knives;
        static bool registered = false;
        auto* game = RE::GameVM::GetSingleton();
        auto* vm = game ? game->GetVM() : nullptr;
        if (!registered && vm) {
            vm->BindNativeMethod("arc_spellart", "Check", &Check, std::nullopt, false);
            registered = true;
        }
    }

    void Clear() {
        std::lock_guard lock(gate);
        for (const auto& [ticket, slot] : slots) Park(ticket,slot);
        slots.clear();
    }
    void Hide(Ticket& ticket)
    {
        if (!ticket) return;
        std::lock_guard lock(gate);
        if (auto it=slots.find(ticket); it!=slots.end()) Park(ticket,it->second);
        slots.erase(ticket);
        ticket = 0;
    }

    void Tick(float seconds)
    {
        std::lock_guard lock(gate);
        for (auto it = slots.begin(); it != slots.end();) {
            auto& s = it->second;
            s.idle += seconds;
            if (!s.ref) s.pending += seconds;
            if (s.idle > 0.20f || (!s.ref && s.pending > 3.0f)) { Park(it->first,s); it = slots.erase(it); }
            else ++it;
        }
    }

    void Show(Ticket& ticket, Kind kind, std::uint32_t actor, RE::NiPoint3 pos,
              RE::NiPoint3 forward, RE::NiPoint3 up, float scale, float fill)
    {
        if (!actor || !std::isfinite(pos.x+pos.y+pos.z+forward.x+forward.y+forward.z+up.x+up.y+up.z)) return;
        std::uint32_t id{};
        bool start = false, bindSegments = false;
        {
            std::lock_guard lock(gate);
            auto it = slots.find(ticket);
            if (it != slots.end() && (it->second.kind != kind || it->second.owner != actor)) {
                Park(ticket,it->second);
                slots.erase(it);
                it = slots.end();
            }
            if (it == slots.end()) {
                if (slots.size() >= 32) return;
                do { ticket = static_cast<Ticket>(++serial & 0x7fffffff); } while (!ticket || slots.contains(ticket));
                slots.emplace(ticket, Slot{kind, actor});
                start = true;
            } else {
                it->second.idle = 0;
                id = it->second.ref;
                bindSegments = kind >= Kind::KnifeFirst && !it->second.segmentsBound;
            }
        }
        if (start) {
            if (!(kind >= Kind::KnifeFirst ? PlaceKnife(ticket,kind,actor,pos,scale) : Spawn(ticket, static_cast<int>(kind), static_cast<std::int32_t>(actor), pos.x,pos.y,pos.z)))
                Hide(ticket);
            return;
        }
        if (!id) return;
        auto* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
        if (!ref) {
            Hide(ticket);
            return;
        }
        const auto base = ref->GetBaseObject();
        if (!base || (kind >= Kind::KnifeFirst ?
            (base.get()!=Forms::Find(knifeOwner,KnifeKey(kind)) || Refs::Data(ref)!=ticket) :
            (base->GetFormID() >> 24) != 0xfeu ||
            (base->GetFormID() & 0xfff) != static_cast<std::uint32_t>(kind))) {
            Hide(ticket);
            return;
        }
        ref->data.location = pos;
        RE::NiPointer<RE::NiAVObject> root;
        {
            const auto lock = ref->loadedData.LockRead();
            if (const auto* data = *lock) root = data->data3D;
        }
        if (!root) return;
        if (bindSegments && FLP::Morph::Ready()) {
            // Spill is accounted for once by the volley, including split casts.
            FLP::Morph::SetQuiet(ref,true);
            if (!FLP::Morph::HasSegments(ref)) (void)FLP::Morph::Discover(ref);
            if (FLP::Morph::HasSegments(ref)) {
                FLP::Morph::SetFill(ref,fill);
                std::lock_guard lock(gate);
                auto it = slots.find(ticket);
                if (it!=slots.end() && it->second.ref==id) it->second.segmentsBound=true;
            }
        }
        auto world = root->world;
        world.translate = pos;
        world.rotate = Pose(forward,up);
        world.scale = scale;
        root->local = root->parent ? root->parent->world.Inverse() * world : world;
        root->world = world;
        ref->Set3DUpdateFlag(1u);
    }
}
