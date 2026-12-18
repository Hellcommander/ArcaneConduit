// Included once in Plugin.cpp. Papyrus owns placement/deletion. Only the main tick moves 3D.
#include "SpellArt.h"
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
        static bool registered = false;
        auto* game = RE::GameVM::GetSingleton();
        auto* vm = game ? game->GetVM() : nullptr;
        if (!registered && vm) {
            vm->BindNativeMethod("arc_spellart", "Check", &Check, std::nullopt, false);
            registered = true;
        }
    }

    void Clear() { std::lock_guard lock(gate); slots.clear(); }
    void Hide(Ticket& ticket)
    {
        if (!ticket) return;
        std::lock_guard lock(gate);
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
            if (s.idle > 0.20f || (!s.ref && s.pending > 3.0f)) it = slots.erase(it);
            else ++it;
        }
    }

    void Show(Ticket& ticket, Kind kind, std::uint32_t actor, RE::NiPoint3 pos,
              RE::NiPoint3 forward, RE::NiPoint3 up, float scale)
    {
        if (!actor || !std::isfinite(pos.x+pos.y+pos.z+forward.x+forward.y+forward.z+up.x+up.y+up.z)) return;
        std::uint32_t id{};
        bool start = false;
        {
            std::lock_guard lock(gate);
            auto it = slots.find(ticket);
            if (it != slots.end() && (it->second.kind != kind || it->second.owner != actor)) {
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
            }
        }
        if (start) {
            if (!Spawn(ticket, static_cast<int>(kind), static_cast<std::int32_t>(actor), pos.x,pos.y,pos.z))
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
        if (!base || (base->GetFormID() >> 24) != 0xfeu ||
            (base->GetFormID() & 0xfff) != static_cast<std::uint32_t>(kind)) {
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
        auto world = root->world;
        world.translate = pos;
        world.rotate = Pose(forward,up);
        world.scale = scale;
        root->local = root->parent ? root->parent->world.Inverse() * world : world;
        root->world = world;
        ref->Set3DUpdateFlag(1u);
    }
}
