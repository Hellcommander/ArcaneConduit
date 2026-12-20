#pragma once
#include "Input.h"
#include "Essence.h"
#include "SpellForms.h"
#include "SpellCraft.h"
#include <atomic>
#include "Storm.h"
#include "Disaster.h"
#include "RE/N/NiAVObject.h"
#include "RE/A/Actor.h"
#include "Config.h"
#include "SpellDB.h"
#include "VmBridge.h"
#include "Mount.h"
#include "RE/U/UI.h"
#include <array>
#include <cmath>

namespace ARC::GaleForm {
    // Shared ownership prevents the two forms from restoring each other's keys or race.
    inline std::atomic_bool thorn{}, shifted{};
    inline bool masked{};
    inline unsigned shader{};
    struct Slot { const char* uid; float cooldown; unsigned serial{}; float wait{}; };
    inline Slot slots[]{
        {"gale_claw",.46f},{"jetstream",1.6f},{"zephyr_step",1.2f},{"inhale",2.f},
        {"shear_nova",2.5f},{"needling_winds",.8f},{"uplift",1.6f},{"slipstream",5.f},
        {"heart_of_the_gale",4.f},{nullptr,0.f}
    };
    inline void Mask(bool on) {
        if (on==masked) return;
        masked=on;
        for (unsigned i=0;i<10;++i) {
            Input::FormKey(i+2,on);
            slots[i].serial=Input::PressSerial(i+2);
        }
    }
    inline void Leave() {
        if (!shifted) return;
        Mask(false);
        if (auto* p=Essence::PlayerActor(); p && shader) VmBridge::StopShader(shader,p);
        shader=0;
        shifted=false;
    }
    inline void Enter(RE::Actor* p,float duration) {
        Leave();
        shifted=true;
        shader=Config::Get().ConduitVisualShader("mist");
        if (shader) VmBridge::PlayShader(shader,p,duration);
        for (unsigned i=0;i<10;++i) { Input::Watch(i+2); slots[i].wait=0; }
        VmBridge::NotifyHud("Living Gale   1 Claw   2 Jet   3 Draft Step   4 Inhale   5 Nova   6 Needles   7 Uplift   8 Slipstream   9 Heart   0 Revert");
    }
    inline bool Blocked() {
        auto* ui=RE::UI::GetSingleton();
        if (!ui) return true;
        for (auto menu:{"PauseMenu","DialogueMenu","ContainerMenu","DataMenu","LoadingMenu","MessageBoxMenu","WorkshopMenu","MainMenu","SpaceshipEditorMenu","PhotoModeMenu","InventoryMenu","Console","BarterMenu","StarMapMenu","ShipHUDMenu","FavoritesMenu"})
            if (ui->IsMenuOpen(RE::BSFixedString{menu})) return true;
        return false;
    }
    inline bool Tick(RE::Actor* p,float dt) {
        if (!shifted) return true;
        if (!p || p->IsDead() || CMT::IsMounted()) return false;
        if (Blocked()) { Mask(false); return true; }
        Mask(true);
        for (unsigned i=0;i<10;++i) {
            auto& key=slots[i];
            key.wait=std::max(0.f,key.wait-dt);
            const auto serial=Input::PressSerial(i+2);
            if (key.serial==serial) continue;
            key.serial=serial;
            if (!key.uid) return false;
            if (key.wait>0) continue;
            auto raw=SpellDB::DynamicPreset(std::string("d2:arendeth_")+key.uid);
            auto* spell=raw.empty() ? nullptr : SpellForms::Craft(raw,0,p);
            const auto* pat=spell ? Disaster::Find(SpellForms::TuningFor(spell,'v').variant) : nullptr;
            if (!pat || !pat->GaleKit()) continue;
            if (!Essence::Spend(p,float(pat->cost))) { VmBridge::NotifyHud("Living Gale needs more Essence"); continue; }
            if (!Storm::Fire(p,spell)) { Essence::RefillActive(p,float(pat->cost)); continue; }
            SpellForms::NoteCast(spell);
            key.wait=key.cooldown;
        }
        return true;
    }
}
