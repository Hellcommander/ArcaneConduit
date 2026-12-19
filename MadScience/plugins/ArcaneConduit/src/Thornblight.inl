// Player-only temporary form. Never replaces the player's base record or inventory.
#include "Audio.h"
#include "SpellGrid.h"
#include "WeaponRunes.h"
#include "ThornTuning.h"
#include "Config.h"
#include "Essence.h"
#include "Mount.h"
#include "RatSwarm.h"
#include "SpellForms.h"
#include "Targeting.h"
#include "VmBridge.h"
#include "WorldRay.h"
#include "Util/FormLookup.h"
#include "Util/Ini.h"
#include "RE/A/Actor.h"
#include "RE/A/ActorValues.h"
#include "RE/A/ActorValueInfo.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiSmartPointer.h"
#include "RE/S/SpellItem.h"
#include "RE/U/UI.h"
#include <filesystem>
#include <fstream>
#include <unordered_set>
#include <nlohmann/json.hpp>

namespace ARC::Thornblight {
using P=RE::NiPoint3;
enum Skill { Shift,Volley,Charge,Rush,Wall,Burst,Storm,Fester,Snare,Roar,Pod,Bloom,Pack,Ambush,Total };
struct Binding {
    std::string name,sound,recipe;
    unsigned key{};
    float cost{},delay{},cool{};
    unsigned serial{};
    bool repeating{};
};
struct Trap { Skill id; P pos; float life,wait; Tuning tuning; };
struct Run {
    Skill id{Shift};
    P last{},end{};
    float life{};
    std::unordered_set<unsigned> hit;
    Tuning tuning;
};
static Binding keys[Total];
static bool enabled{},masked{},ready{};
static float duration{},left{},boost{},pulse{},guard{},lastHP{};
static std::vector<Trap> traps;
static Run run;
static RE::TESObjectCELL* cell{};
static RE::NiPointer<RE::NiAVObject> body;
static float rest{};
static unsigned shader{};
static void Mask(bool on) {
    if(masked==on)return;
    masked=on;
    for(int i=Volley;i<=Fester;i++) {
        auto& k=keys[i];
        Input::FormKey(k.key,on);
        k.serial=Input::PressSerial(k.key);
        k.repeating=false;
    }
}
static void Restore() {
    if(body && std::abs(body->local.scale-rest*1.18f)<.0001f)body->local.scale=rest;
    body=nullptr;
}
static void Leave(RE::Actor* p) {
    Mask(false);
    Restore();
    if(p && run.life>0)VmBridge::StopDash(p);
    if(p && shader)VmBridge::StopShader(shader,p);
    shader=0;run={};left=0;guard=0;
    std::erase_if(traps,[](const Trap& t){return t.id==Wall;});
}
static void Clear() {
    Leave(Essence::PlayerActor());
    traps.clear();cell=nullptr;ready=false;boost=pulse=0;
    for(auto& k:keys){k.cool=0;k.repeating=false;}
}
static void Init() {
    Clear();enabled=false;
    auto path=std::filesystem::path(SFCF::Ini::FromPluginModule("ArcaneConduit.ini").Path()).parent_path()/"ArcaneConduit/Thornblight.json";
    std::ifstream file(path);
    if(!file)return;
    try {
        auto d=nlohmann::json::parse(file);
        if(!d.at("enabled").get<bool>() || d.at("form").size()!=7 || d.at("shared").size()!=6)return;
        duration=std::clamp(d.at("seconds").get<float>(),5.f,600.f);
        std::unordered_set<unsigned> used;
        for(int i=0;i<Total;i++){
            const auto& row=i==0?d.at("shift"):i<=Fester?d.at("form").at(i-1):d.at("shared").at(i-Snare);
            auto& k=keys[i];
            k.name=row.at("name");k.sound=row.at("sound");k.key=row.at("key");
            if(!k.key || k.key>281 || !used.insert(k.key).second)throw std::runtime_error("Duplicate or invalid key");
            k.cost=std::clamp(row.at("essence").get<float>(),0.f,500.f);
            k.delay=std::clamp(row.at("cooldown").get<float>(),.2f,120.f);
            k.recipe=(i==Shift||i==Pack||i==Ambush)?"":row.at("recipe").dump();
            Input::Watch(k.key);
        }
        enabled=true;
    } catch(const std::exception& e){REX::WARN("[Thornblight] {}",e.what());}
}
static bool Blocked() {
    auto* ui=RE::UI::GetSingleton();
    if(!ui)return true;
    for(auto menu:{"PauseMenu","DialogueMenu","ContainerMenu","DataMenu","LoadingMenu","MessageBoxMenu","WorkshopMenu","MainMenu","SpaceshipEditorMenu","PhotoModeMenu","InventoryMenu","Console","BarterMenu","StarMapMenu","ShipHUDMenu"})
        if(ui->IsMenuOpen(RE::BSFixedString{menu}))return true;
    return false;
}
static Tuning ReadGrid(){
    auto grid=Grid::Compile();
    if(!grid.valid || grid.branches.empty() || grid.invalidRecipe ||
       (Config::Get().EnforceCapacity() && grid.capacity>WeaponRunes::Capacity()))return {};
    return Tuning::read(grid.branches.front(),left>0);
}
static bool Hit(RE::Actor* p,Skill id,RE::Actor* t,const Tuning& tune){
    if(!t || t==p || t->IsDead() || (id<=Fester && left<=0))return false;
    auto* s=SpellForms::Craft(tune.tune(keys[id].recipe),0,p,tune.power*(boost>0?1.35f:1.f));
    if(!s || !VmBridge::CastSpell(p,s,t))return false;
    SpellForms::NoteCast(s);return true;
}
static float HP(RE::Actor* p){
    auto a=RE::ActorValue::GetSingleton();
    return a && a->health?p->GetActorValue(*a->health):0.f;
}
static void UpdateBody(RE::Actor* p,float dt){
    // Transient third-person scale follows 3D reloads. No saved actor-scale edit.
    const auto lock=p->loadedData.LockRead();
    auto* data=*lock;
    auto* root=data?data->data3D.get():nullptr;
    if(root!=body.get()){
        Restore();
        if(root && root->local.scale>0){
            body=data->data3D;rest=root->local.scale;root->local.scale=rest*1.18f;
        }
    }
    guard-=dt;
}
static P Forward(RE::Actor* p){
    float yaw=p->GetAngleZ();return {std::sin(yaw),std::cos(yaw),0.f};
}
static RE::Actor* Ahead(RE::Actor* p,float range){
    auto f=Forward(p);RE::Actor* best=nullptr;float score=.66f;
    for(auto* t:Targeting::HostilesInRange(p,range)){
        auto d=t->GetPosition()-p->GetPosition();
        if(d.Unitize()<.01f)continue;
        float aim=d.x*f.x+d.y*f.y;
        if(aim>score){score=aim;best=t;}
    }
    return best;
}
static bool Dash(RE::Actor* p,Skill id,const Tuning& tune){
    if(run.life>0 || !WorldRay::Ready())return false;
    auto start=p->GetPosition();P dir=Forward(p);
    float span=tune.stampede?16.f:12.f;
    if(id==Charge){
        auto* t=Ahead(p,tune.stampede?18.f:14.f);
        if(!t)return false;
        dir=t->GetPosition()-start;dir.z=0;
        span=dir.Unitize()-1.1f;
    }
    P side{-dir.y,dir.x,0};
    for(float offset:{-.36f,0.f,.36f})for(float h:{.45f,1.45f}){
        if(span<.6f)return false;
        auto from=start+side*offset+P{0,0,h};
        auto hit=WorldRay::CastFor(p,from,from+dir*(span+.5f));
        if(hit.hit)span=std::min(span,hit.distance-.5f);
    }
    if(span<.6f)return false;
    P end=start+dir*span;
    for(float step=1.f;step<span+1.f;step+=1.f){
        auto point=start+dir*std::min(step,span);
        auto ground=WorldRay::CastFor(p,point+P{0,0,.7f},point-P{0,0,1.f});
        if(!ground.hit || std::abs(ground.point.z-start.z)>.55f)return false;
        end.z=ground.point.z;
    }
    float speed=(boost>0?24.f:18.f)*(tune.stampede?1.25f:1.f);
    if(!VmBridge::DashCaster(p,end,speed))return false;
    run={id,start,end,span/speed+.4f,{},tune};
    return true;
}
static void Move(RE::Actor* p,float dt){
    if(run.life<=0)return;
    auto pos=p->GetPosition();run.life-=dt;
    bool arrived=(pos-run.end).SqrLength()<.49f;
    if(run.id==Rush || run.tuning.stampede || arrived){
        auto line=pos-run.last;
        for(auto* t:Targeting::HostilesInRange(p,4.f)){
            auto d=t->GetPosition()-run.last;
            float u=std::clamp((d.x*line.x+d.y*line.y+d.z*line.z)/std::max(.001f,line.SqrLength()),0.f,1.f);
            if((d-line*u).SqrLength()>4.f || !run.hit.insert(t->GetFormID()).second)continue;
            if(Hit(p,run.id,t,run.tuning) && run.id==Charge && !run.tuning.stampede)break;
        }
    }
    run.last=pos;
    if(arrived || run.life<=0){VmBridge::StopDash(p);run={};}
}
static bool Use(RE::Actor* p,Skill id,const Tuning& tune){
    if(id==Shift){
        left=duration;lastHP=HP(p);Mask(true);
        shader=Config::Get().ConduitVisualShader("gel");
        if(shader)VmBridge::PlayShader(shader,p,left);
        VmBridge::NotifyHud("Thornbear   1 Volley   2 Charge   3 Rush   4 Burst   5 Storm");
        return true;
    }
    if(id==Charge || id==Rush)return Dash(p,id,tune);
    if(id==Ambush){boost=5;return true;}
    if(id==Pod||id==Bloom||id==Pack||id==Wall||id==Snare){
        P pos{};
        if(!WorldRay::Ready()||!WorldRay::AimPoint(p,22.f,pos))return false;
        if((pos-p->GetPosition()).SqrLength()>529.f)return false;
        if(traps.size()>=5)traps.erase(traps.begin());
        traps.push_back({id,pos,id==Wall?16.f:id==Snare?6.f:30.f,id==Snare?0.f:.5f,tune});
        return true;
    }
    if(id==Volley)return Hit(p,id,Ahead(p,40.f),tune);
    unsigned count=0;
    for(auto* t:Targeting::HostilesInRange(p,id==Storm?32.f:id==Burst?8.f:12.f)){
        if(id==Storm){
            auto d=t->GetPosition()-p->GetPosition();d.Unitize();auto f=Forward(p);
            if(d.x*f.x+d.y*f.y<.4f)continue;
        }
        if(Hit(p,id,t,tune)&&++count>=6)break;
    }
    return count!=0;
}
static void Trigger(RE::Actor* p,Skill id){
    auto& k=keys[id];
    if(id==Shift && left>0){Leave(p);VmBridge::NotifyHud("Thornbear ended");return;}
    if(k.cool>0 || (id>=Volley && id<=Fester && left<=0))return;
    k.cool=.35f;
    const auto tune=id==Shift?Tuning{}:ReadGrid();
    const float price=k.cost*tune.cost;
    if(!Essence::Spend(p,price)){VmBridge::NotifyHud("Thornblight needs more Essence");return;}
    if(!Use(p,id,tune)){
        Essence::RefillActive(p,price);
        if(id!=Storm && id!=Volley)VmBridge::NotifyHud("Thornblight needs a clear path or valid target");
        return;
    }
    k.cool=k.delay*(boost>0 && id!=Ambush?.75f:1.f);
    Audio::Play(k.sound.c_str(),p->GetPosition());
}
static void TickTraps(RE::Actor* p,float dt){
    for(auto& trap:traps){
        trap.life-=dt;trap.wait-=dt;
        if(trap.life<=0 || trap.wait>0)continue;
        trap.wait=.2f;
        auto targets=Targeting::HostilesNearPoint(p,trap.pos,trap.id==Wall?2.f:3.5f);
        if(targets.empty())continue;
        bool fired=false;
        if(trap.id==Pack){
            auto* s=SFCF::Forms::ByEditorID<RE::SpellItem>("Arc_Spell_RatSwarm");
            fired=s&&RatSwarm::Fire(p,s,2);
        }else{
            unsigned n=0;
            for(auto* t:targets){fired|=Hit(p,trap.id,t,trap.tuning);if(++n>=6)break;}
        }
        if(fired){
            Audio::Play(trap.id==Pack?"d2_qr_spikecoat_attack_mono":"d2_qr_burst_mono",trap.pos);
            if(trap.id==Wall||trap.id==Snare)trap.wait=1.4f;
            else trap.life=0;
        }
    }
    std::erase_if(traps,[](const Trap& t){return t.life<=0;});
}
static void Update(float dt){
    if(!enabled)return;
    pulse-=dt;
    if(pulse>0 && run.life<=0)return;
    auto* p=Essence::PlayerActor();
    if(!p || !p->parentCell || p->IsDead() || CMT::IsMounted()){
        if(cell)Clear();
        pulse=.15f;return;
    }
    if(p->parentCell!=cell){Clear();cell=p->parentCell;}
    if(pulse<=0){
        float elapsed=.04f-pulse;pulse=.04f;
        if(Blocked()){
            ready=false;Mask(false);pulse=.1f;
            if(run.life>0){VmBridge::StopDash(p);run={};}
            return;
        }
        if(left>0){
            left-=elapsed;
            if(left<=0){Leave(p);VmBridge::NotifyHud("Thornbear expired");}
            else{
                Mask(true);UpdateBody(p,elapsed);
                auto hp=HP(p);
                if(hp>0 && lastHP>hp){
                    const auto tune=ReadGrid();
                    const auto a=RE::ActorValue::GetSingleton();
                    if(a && a->health)p->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*a->health,(lastHP-hp)*(tune.hide?.4f:.25f));
                    if(guard<=0){
                        guard=tune.hide?.55f:1.f;
                        if(auto* attacker=Targeting::NearestHostile(p,2.5f))Hit(p,Burst,attacker,tune);
                    }
                }
                lastHP=HP(p);
            }
        }
        boost=std::max(0.f,boost-elapsed);
        for(int i=0;i<Total;i++){
            auto& k=keys[i];k.cool=std::max(0.f,k.cool-elapsed);
            const bool bound=i>=Volley && i<=Fester;
            if(bound && !masked)continue;
            const auto serial=Input::PressSerial(k.key);
            const bool pressed=ready && serial!=k.serial;
            k.serial=serial;
            k.repeating=ready && (pressed || k.repeating) && (i==Volley || i==Storm) && Input::FormHeld(k.key);
            if(pressed || k.repeating)Trigger(p,static_cast<Skill>(i));
        }
        ready=true;
        if(!traps.empty())TickTraps(p,elapsed);
    }
    Move(p,dt);
}
}

