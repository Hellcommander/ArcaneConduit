// Player-only temporary form. Never replaces the player's base record or inventory.
#include "PassiveStats.h"
#include "Audio.h"
#include "DynamicAV.h"
#include "RE/N/NiNode.h"
#include <array>
#include "SpellGrid.h"
#include "WeaponRunes.h"
#include "ThornTuning.h"
#include "GaleForm.h"
#include "Config.h"
#include "Essence.h"
#include "Mount.h"
#include "SummonActors.h"
#include "Motion.h"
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
struct Trap { Skill id; P pos; float life,wait; Tuning tuning; std::vector<std::uint64_t> props; bool burst{}; float bindLeft{3.f}; };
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
static unsigned shader{};
using Contact=std::shared_ptr<SpellForms::FieldContact>;
std::uint64_t Prop(RE::Actor*,int,P);
void RemoveProp(std::uint64_t);
int WallState(std::uint64_t);
void StressWall(std::uint64_t,float);
bool Ground(RE::Actor*,P&);
bool ClearShot(RE::Actor*,P,P);
void Thorns(P,int,bool);
void Dart(P,P);
// Both imported rigs use unit-scale leaf bones. Resolve on the current model
// each time so a reload or race swap never leaves us with stale node pointers.
struct QuillGrowth {
    std::array<float,24> remaining{};
    unsigned cursor{};
    bool active{};
    void Fire(unsigned n,unsigned count,float interval){
        for(unsigned i=0;i<n;i++){
            remaining[cursor]=interval+.09f+i*.035f;
            cursor=(cursor+7)%count;
        }
        active=true;
    }
    void Tick(RE::Actor* actor,float dt,unsigned count,bool restore=false){
        if(!active||!actor)return;
        RE::NiPointer<RE::NiAVObject> root;
        {const auto lock=actor->loadedData.LockRead();if(auto* data=*lock)root=data->data3D;}
        if(!root)return;
        static const auto boneNames=[](){
            std::array<RE::BSFixedString,24> names{};
            for(int i=0;i<24;i++){
                char key[]="qr_quill_00";key[9]=char('0'+i/10);key[10]=char('0'+i%10);
                names[i]=RE::BSFixedString{key};
            }
            return names;
        }();
        bool changed=false;
        active=false;
        for(unsigned i=0;i<count;i++){
            auto& seconds=remaining[i];
            if(seconds<=0)continue;
            seconds=restore?0.f:std::max(0.f,seconds-dt);
            active|=seconds>0;
            auto* node=root->GetObjectByName(boneNames[i]);
            if(!node)continue;
            float x=1.f-std::min(1.f,seconds/.48f);
            float scale=.045f+.955f*x*x*(3.f-2.f*x);
            node->local.scale=scale;
            node->world.scale=scale*(node->parent?node->parent->world.scale:1.f);
            changed=true;
        }
        if(changed)actor->Set3DUpdateFlag(1u);
    }
};
static QuillGrowth bearGrowth;
struct Member { int ticket; float life,shot,bind; Tuning tuning; QuillGrowth growth; };
static std::vector<Member> pack;
enum Extra { Hide=Total,Tactics,Alpha,Wait,Flank,Hold,Split,Stampede,End };
struct Buff {float life{};Contact contact;};
static Buff buffs[End];
static int order{};
static P rally{};
static float decision{},regrow{};
namespace DAV=SFCF::DynamicAV;
static DAV::Handle reserve{},rate{},wallStrength{},packPower{};
static float fallbackQuills=24.f;
static void DeclareStats(){
    auto stat=[](const char* name,float initial,float low,float high,bool persist){
        if(auto h=DAV::Find(name))return h;
        DAV::Declaration a;
        a.name=name;a.source="ArcaneConduit";a.defaultValue=initial;
        a.minValue=low;a.maxValue=high;a.persist=persist;
        return DAV::Declare(a)?DAV::Find(name):DAV::kNone;
    };
    reserve=stat("ArcThornQuills",0,0,24,false);
    rate=stat("ArcThornRegrowth",9,0,120,true);
    wallStrength=stat("ArcDrivingSpineStrength",1,.1f,20,true);
    packPower=stat("ArcSpikecoatPower",1,.1f,10,true);
}
static float Quills(RE::Actor* p){return reserve?DAV::Get(p,reserve):fallbackQuills;}
static void SetQuills(RE::Actor* p,float n){
    fallbackQuills=std::clamp(n,0.f,24.f);
    if(p && reserve)DAV::Set(p,reserve,fallbackQuills);
}
static std::unordered_map<unsigned,float> infected;
static void Apply(const Contact& fx,RE::Actor* p,RE::Actor* t){
    if(fx && t && !t->IsDead()){fx->Rearm(t->GetFormID());fx->Apply(p,t);}
}
static void Forget(Trap& trap){
    for(auto prop:trap.props)RemoveProp(prop);
    trap.props.clear();
}
static void ResetPack(){
    for(auto& m:pack)SummonActors::live.Close(m.ticket);
    pack.clear();order=0;decision=0;
    for(auto& b:buffs)b={};
    infected.clear();
}
static bool SpawnPack(RE::Actor* p,const Trap& trap){
    auto* base=SFCF::Forms::ByEditorID("Arc_NPC_ACSpikecoat");
    if(!base)return false;
    const size_t limit=buffs[Alpha].life>0?10:6;
    bool spawned=false;
    for(int i=0;i<3;i++){
        float a=i*2.0943951f;
        auto pos=trap.pos+P{std::sin(a),std::cos(a),0}*1.1f;
        if(!Ground(p,pos)||!ClearShot(p,trap.pos+P{0,0,.4f},pos+P{0,0,.4f}))pos=trap.pos;
        pos.z+=.12f;
        auto token=SummonActors::live.Open();
        if(!token)break;
        const float life=45.f*trap.tuning.duration;
        if(!VmBridge::SpawnSummon(p,base->GetFormID(),token,pos,1.f,life)){
            SummonActors::live.Close(token);continue;
        }
        while(pack.size()>=limit){
            SummonActors::live.Close(pack.front().ticket);pack.erase(pack.begin());
        }
        pack.push_back({token,life,.18f*i,3.f,trap.tuning});
        spawned=true;
    }
    return spawned;
}
static void Animate(RE::Actor* actor,const char* name){
    (void)actor->NotifyAnimationGraphImpl(RE::BSFixedString{name});
}
static void TickPack(RE::Actor* p,float dt){
    for(auto& m:pack)if(m.growth.active){
        auto id=SummonActors::live.Actor(m.ticket);
        if(id)m.growth.Tick(RE::TESForm::LookupByID<RE::Actor>(id),dt,16);
    }
    decision-=dt;
    if(decision>0 || pack.empty())return;
    const float elapsed=.25f-decision;decision=.25f;
    if(order==Wait && !Targeting::HostilesNearPoint(p,rally,6.f).empty()){
        Thorns(rally,9,false);order=Flank;buffs[Flank]=buffs[Wait];buffs[Wait]={};
    }
    auto* focus=order==Wait?nullptr:Targeting::NearestHostile(p,24.f);
    unsigned index=0;
    std::erase_if(pack,[&](Member& m){
        auto& live=SummonActors::live;
        auto id=live.Actor(m.ticket);
        auto* body=id?RE::TESForm::LookupByID<RE::Actor>(id):nullptr;
        if((m.life-=elapsed)<=0 || (!body && (m.bind-=elapsed)<=0) ||
           (body && (body->IsDead() || body->parentCell!=p->parentCell))){
            live.Close(m.ticket);return true;
        }
        if(!body)return false;
        auto here=body->GetPosition();
        auto* prey=focus;
        if(!order || order==Hold){
            float best=22.f;
            for(auto* t:Targeting::HostilesNearPoint(p,here,best)){
                float dist=here.GetDistance(t->GetPosition());
                if(t!=body && dist<best){prey=t;best=dist;}
            }
        }
        // A self order suppresses Papyrus Follow without targeting the owner or a teammate.
        live.Target(m.ticket,order?id:prey?prey->GetFormID():0);
        const float a=6.2831853f*index/std::max(1.f,float(pack.size()));
        P offset{std::sin(a),std::cos(a),0};
        P goal=order==Wait?rally+offset*2.8f:p->GetPosition()+offset*2.f;
        if(prey){
            auto pos=prey->GetPosition();
            auto dir=pos-p->GetPosition();dir.z=0;dir.Unitize();
            if(order==Flank)goal=pos+P{dir.y,-dir.x,0}*(index%2?3.f:-3.f)+offset;
            else if(order==Hold){
                auto away=here-pos;away.z=0;
                float dist=away.Unitize();
                if(here.GetDistance(p->GetPosition())<14.f)goal=dist<4.f?pos+away*6.f:dist>12.f?pos+away*10.f:here;
            }else goal=pos+offset*3.f;
        }
        ++index;
        P step=goal-here;step.z=0;
        if(step.Unitize()>(order?1.f:4.f)){
            auto next=here+step*1.f;
            if(Ground(body,next)&&ClearShot(body,here+P{0,0,.45f},next+P{0,0,.45f}))
                (void)Motion::Push(body,step*3.f);
        }
        m.shot-=elapsed;
        if(!prey || m.shot>0 || !prey->IsHostileToActor(p))return false;
        auto from=here+P{0,0,.55f},to=prey->GetPosition()+P{0,0,.8f};
        if(from.GetDistance(to)>(order==Hold?12.f:18.f)*m.tuning.radius || !ClearShot(body,from,to))return false;
        m.shot=(buffs[Alpha].life>0?.95f:1.25f)*(boost>0?.75f:1.f);
        Animate(body,"FireSingleStart_Mouth1");
        Dart(from,to);
        Audio::Play("d2_qr_spikecoat_attack_mono",here);
        auto raw=m.tuning.tune(keys[Storm].recipe);
        if(m.tuning.contact)raw=m.tuning.contact->EffectsOn(raw);
        auto* dart=SpellForms::Craft(raw,0,p,m.tuning.power*(buffs[Alpha].life>0?.65f:.42f)*(packPower?DAV::Get(p,packPower):1.f));
        if(dart && VmBridge::CastSpell(body,dart,prey)){
            SpellForms::NoteCast(dart);
            m.growth.Fire(3,16,.53f);
        }

        for(int i:{int(Alpha),order,int(Ambush),int(Tactics)})if(i)Apply(buffs[i].contact,p,prey);
        return false;
    });
    if(pack.empty())order=0;
}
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
static void Leave(RE::Actor* p) {
    bearGrowth.Tick(p,0.f,24,true);bearGrowth={};
    if(left>0 || GaleForm::thorn)SetQuills(p,0);
    GaleForm::thorn=false;
    Mask(false);
    if(p && run.life>0)VmBridge::StopDash(p);
    if(p && shader)VmBridge::StopShader(shader,p);
    shader=0;run={};left=0;guard=0;
    for(int i:{int(Shift),int(Hide),int(Split),int(Stampede)})buffs[i]={};
    infected.clear();
    std::erase_if(traps,[](Trap& t){if(t.id!=Wall)return false;Forget(t);return true;});
}
static void Clear() {
    Leave(Essence::PlayerActor());
    ResetPack();for(auto& trap:traps)Forget(trap);
    traps.clear();cell=nullptr;ready=false;boost=pulse=0;
    for(auto& k:keys){k.cool=0;k.repeating=false;}
}
static void Init() {
    DeclareStats();Clear();enabled=false;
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
    Tuning result;
    if(grid.valid && !grid.branches.empty() && !grid.invalidRecipe &&
       (!Config::Get().EnforceCapacity() || grid.capacity<=WeaponRunes::Capacity()))
        result=Tuning::read(grid.branches.front(),left>0);
    result.split|=buffs[Split].life>0;
    result.hide|=buffs[Hide].life>0;
    result.stampede|=buffs[Stampede].life>0;
    return result;
}
static P Forward(RE::Actor*);
static bool Hit(RE::Actor* p,Skill id,RE::Actor* t,const Tuning& tune){
    if(!t || t==p || t->IsDead() || (id<=Fester && left<=0))return false;
    if(id==Fester)infected[t->GetFormID()]=8.f*tune.duration;
    auto raw=tune.tune(keys[id].recipe);
    if(tune.contact)raw=tune.contact->EffectsOn(raw);
    if(id!=Fester && infected.contains(t->GetFormID())){
        auto doc=nlohmann::json::parse(raw);
        for(auto& e:doc[2]["effects"])if(e[0]=="Arc_MGEF_Decay"){
            e[1]=std::min(double(SpellLimits::magnitude),e[1].get<double>()*1.35);
            e[2]=std::min(60,e[2].get<int>()*2);
        }
        raw=doc.dump();
    }
    static unsigned critical{};
    const bool crit=buffs[Tactics].life>0 && ++critical%4==0;
    auto* s=SpellForms::Craft(raw,0,p,tune.power*(boost>0?1.35f:1.f)*(crit?1.6f:1.f));
    if(!s || !VmBridge::CastSpell(p,s,t))return false;
    SpellForms::NoteCast(s);
    if(id==Rush||id==Burst||id==Volley){
        auto dir=t->GetPosition()-p->GetPosition();dir.z=0;dir.Unitize();
        if(id==Rush){auto f=Forward(p);P side{f.y,-f.x,0};dir=side*((dir.x*side.x+dir.y*side.y)<0?-1.f:1.f);}
        (void)Motion::Push(t,dir*(id==Rush?6.f:id==Volley?1.f:3.f));
    }
    for(int i:{int(Tactics),int(Ambush)})Apply(buffs[i].contact,p,t);
    if(id==Rush||id==Charge)Apply(buffs[Stampede].contact,p,t);
    if(id==Storm||id==Burst||id==Volley||id==Wall)Apply(buffs[Split].contact,p,t);
    return true;
}
static float HP(RE::Actor* p){
    auto a=RE::ActorValue::GetSingleton();
    return a && a->health?p->GetActorValue(*a->health):0.f;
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
static bool Use(RE::Actor* p,Skill id,const Tuning& tune,const P* origin=nullptr){
    if(id==Shift){
        if(GaleForm::shifted)return false;
        GaleForm::thorn=true;
        left=duration*tune.duration;lastHP=HP(p);Mask(true);
        SetQuills(p,24);regrow=0;
        buffs[Shift]={left,tune.contact};
        shader=Config::Get().ConduitVisualShader("gel");
        if(shader)VmBridge::PlayShader(shader,p,left);
        Thorns(p->GetPosition(),12,false);
        VmBridge::NotifyHud("Thornbear   1 Volley   2 Charge   3 Rush   4 Burst   5 Storm");
        return true;
    }
    if(id==Charge || id==Rush){
        if(!Dash(p,id,tune))return false;
        Animate(p,"MeleeAttackPowerStart_Head01");
        Thorns(p->GetPosition(),6,false);
        return true;
    }
    if(id==Ambush){
        boost=5*tune.duration;buffs[Ambush]={boost,tune.contact};
        Thorns(p->GetPosition(),9,true);return true;
    }
    if(id==Pod||id==Bloom||id==Pack||id==Wall||id==Snare||id==Fester||id==Roar){
        P pos{};
        if(origin)pos=*origin;
        else if(!WorldRay::Ready()||!WorldRay::AimPoint(p,22.f*tune.radius,pos))return false;
        if(pos.GetDistance(p->GetPosition())>23.f*tune.radius)return false;
        if(id==Fester||id==Roar){
            bool cast=false;
            for(auto* v:Targeting::HostilesNearPoint(p,pos,6.f*tune.radius))cast|=Hit(p,id,v,tune);
            if(cast)Thorns(pos,10,true);
            return cast;
        }
        if(!Ground(p,pos))return false;
        if(id==Wall){
            if(p->GetPosition().GetDistance(pos)<1.5f)return false;
            for(auto* actor:Targeting::ActorsNearPoint(p,pos,1.3f,p))
                if(actor && !actor->IsDead())return false;
            for(auto& old:traps)if(old.id==Wall && old.pos.GetDistance(pos)<1.6f)return false;
        }
        if(id==Pack && std::count_if(traps.begin(),traps.end(),[](const Trap& t){return t.id==Pack;})>=4)return false;
        if(id==Pod)for(auto& t:traps)if(t.id==Wall && t.pos.GetDistance(pos)<=4.f){
            t.burst=true;t.wait=0;
        }
        Trap trap{id,pos,(id==Wall?16.f:id==Snare?6.f:30.f)*tune.duration,id==Snare?0.f:.5f,tune};
        if(id==Snare){
            for(int i=0;i<6;i++){
                P point=pos+P{std::sin(i*1.0472f),std::cos(i*1.0472f),0}*(2.f*tune.radius);
                if(Ground(p,point))trap.props.push_back(Prop(p,id,point));
            }
        }else {
            auto prop=Prop(p,id,pos);
            if(id==Wall && !prop)return false;
            trap.props.push_back(prop);
        }
        if(traps.size()>=8){Forget(traps.front());traps.erase(traps.begin());}
        traps.push_back(std::move(trap));
        Thorns(pos,6,id==Pod);
        return true;
    }
    const int spent=id==Volley?1:6;
    if(Quills(p)<spent)return false;
    unsigned count=0;
    if(id==Volley)count=Hit(p,id,Ahead(p,40.f*tune.radius),tune)?1:0;
    else for(auto* t:Targeting::HostilesInRange(p,(id==Storm?32.f:8.f)*tune.radius)){
        if(id==Storm){
            auto d=t->GetPosition()-p->GetPosition();d.Unitize();auto f=Forward(p);
            if(d.x*f.x+d.y*f.y<.4f)continue;
        }
        if(Hit(p,id,t,tune)&&++count>=6+tune.extra)break;
    }
    if(count){
        SetQuills(p,Quills(p)-spent);
        bearGrowth.Fire(spent,24,boost>0?.39f:.55f);
        Animate(p,id==Burst?"FireSingleStart_Tail":"FireSingleStart_Mouth1");
        if(id==Burst)Thorns(p->GetPosition()+P{0,0,.8f},12,false);
    }
    return count!=0;
}
bool Component(RE::Actor* p,RE::SpellItem* spell,int id,const P* origin){
    if(!enabled||!p||p!=Essence::PlayerActor()||p->IsDead()||CMT::IsMounted()||
       Blocked()||id<0||id>=End||!p->parentCell)return false;
    if(p->parentCell!=cell){Clear();cell=p->parentCell;}
    if(((id>=Volley&&id<=Fester)||id==Hide||id==Split||id==Stampede)&&left<=0)return false;
    auto tune=ReadGrid();
    auto fx=std::make_shared<SpellForms::FieldContact>();
    fx->Bind(spell);
    if(!fx->Bound())return false;
    fx->Prepare(1,1);
    tune.contact=fx;tune.radius=fx->radius;tune.duration=fx->duration;
    if(id<Total){
        if(id==Shift&&left>0){Leave(p);return true;}
        auto& k=keys[id];
        if(k.cool>0||!Use(p,static_cast<Skill>(id),tune,origin))return false;
        auto mask=SpellForms::TraitsFor(spell).passives;
        for(int i=Passive::Q14;i<=Passive::Q16;++i){
            int rank=Passive::Rank(p,mask,i);
            int slot=Hide+i-Passive::Q14;
            if(!rank || buffs[slot].life>0)continue;
            const auto& r=Passive::rules[i];
            auto extra=std::make_shared<SpellForms::FieldContact>();
            extra->Reaction(r.effect,int(std::round(r.magnitude*(1.f+.05f*(rank-1)))),r.seconds);
            float scale=Passive::Lifetime(rank);
            if(slot==Hide){left+=20.f*scale;buffs[Shift].life=left;}
            buffs[slot]={30.f*scale,extra};
        }
        k.cool=k.delay*(boost>0&&id!=Ambush?.75f:1.f);
        Audio::Play(k.sound.c_str(),p->GetPosition());return true;
    }
    if(id>=Wait&&id<=Hold){
        if(pack.empty())return false;
        if(order==id){order=0;buffs[id]={};return true;}
        if(id==Wait){
            if(origin)rally=*origin;
            else if(!WorldRay::AimPoint(p,22.f,rally))return false;
            if(!Ground(p,rally)||rally.GetDistance(p->GetPosition())>23.f)return false;
        }
        if(order)buffs[order]={};
        order=id;
    }
    if(id==Hide && buffs[id].life<=0){left+=20.f*tune.duration;buffs[Shift].life=left;}
    buffs[id]={30.f*tune.duration,fx};
    Thorns(p->GetPosition(),8,true);
    return true;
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
        if(trap.id==Wall){
            auto state=WallState(trap.props.front());
            if(state<0 || (!state && (trap.bindLeft-=dt)<=0)){trap.life=0;continue;}
            if(state==2){trap.burst=true;trap.wait=0;}
            if(!state && !trap.burst)continue;
            if(trap.burst){Forget(trap);trap.life=.01f;}
        }
        if(trap.life<=0 || trap.wait>0)continue;
        trap.wait=.2f;
        auto targets=Targeting::HostilesNearPoint(p,trap.pos,(trap.burst?5.f:trap.id==Wall?2.f:3.5f)*trap.tuning.radius);
        if(targets.empty()&&!trap.burst)continue;
        bool fired=false;
        if(trap.id==Pack){
            fired=SpawnPack(p,trap);
            if(!fired)trap.wait=2.f;
        }else{
            if(trap.id==Wall && !trap.burst){
                unsigned pressing=0;
                for(auto* t:targets)if(t && t->GetPosition().GetDistance(trap.pos)<1.6f)++pressing;
                if(pressing)StressWall(trap.props.front(),std::min(3u,pressing)*(trap.tuning.hide?18.f:24.f)/std::max(.1f,wallStrength?DAV::Get(p,wallStrength):1.f));
                trap.wait=1.4f;
            }
            unsigned n=0;
            for(auto* t:targets){fired|=Hit(p,trap.id,t,trap.tuning);if(++n>=6)break;}
        }
        if(fired||trap.burst){
            Thorns(trap.pos,trap.burst?18:10,trap.id==Pod);
            Audio::Play(trap.id==Pack?"d2_qr_spikecoat_attack_mono":"d2_qr_burst_mono",trap.pos);
            if(!trap.burst&&(trap.id==Wall||trap.id==Snare))trap.wait=1.4f;
            else trap.life=0;
        }
    }
    std::erase_if(traps,[](Trap& t){if(t.life>0)return false;Forget(t);return true;});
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
        for(auto& b:buffs)if(b.life>0 && (b.life-=elapsed)<=0)b={};
        if(order && buffs[order].life<=0)order=0;
        std::erase_if(infected,[elapsed](auto& entry){return (entry.second-=elapsed)<=0;});
        if(left>0){
            float growth=rate?DAV::Get(p,rate):9.f;
            bearGrowth.Tick(p,elapsed*growth/9.f,24);
            regrow+=elapsed*growth*(boost>0?14.f/9.f:1.f);
            if(regrow>=1.f){
                if(Quills(p)<24)SetQuills(p,Quills(p)+int(regrow));
                regrow-=int(regrow);
            }
            left-=elapsed;
            if(left<=0){Leave(p);VmBridge::NotifyHud("Thornbear expired");}
            else{
                Mask(true);guard-=elapsed;
                auto hp=HP(p);
                if(hp>0 && lastHP>hp){
                    const auto tune=ReadGrid();
                    const auto a=RE::ActorValue::GetSingleton();
                    if(a && a->health)p->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*a->health,(lastHP-hp)*(tune.hide?.4f:.25f));
                    if(guard<=0){
                        guard=tune.hide?.55f:1.f;
                        if(auto* attacker=Targeting::NearestHostile(p,2.5f)){
                            Hit(p,Burst,attacker,tune);
                            Apply(buffs[Shift].contact,p,attacker);
                            Apply(buffs[Hide].contact,p,attacker);
                        }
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
        if(!pack.empty())TickPack(p,elapsed);
    }
    Move(p,dt);
}
}

