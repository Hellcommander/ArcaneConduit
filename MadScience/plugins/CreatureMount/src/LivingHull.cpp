#include "LivingHull.h"
#include "../../ArcaneConduit/src/Aetherguard.h"
#include "RE/B/BSPointerHandle.h"
#include "Util/PrimaryVtable.h"
#include "RE/IDs_VTABLE.h"
#include "RE/T/TESObjectCELL.h"
#include "REX/LOG.h"
#include "../../FluidProbe/src/OccupancyVolume.h"
#include "../../ShipWeaponPowers/src/ShipEntity.h"
#include "../../ShipWeaponPowers/src/LivingVitals.h"
#include "../../ArcaneConduit/src/Spells.h"
#include <chrono>
#include "LivingDesigner.h"
#include "Mount.h"
#include "../../ArcaneConduit/src/WorldRay.h"
#include <array>
#include "RE/A/Actor.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiUpdateData.h"
#include "RE/N/NiMatrix3.h"
#include "RE/P/PlayerCamera.h"
#include "RE/M/Main.h"
#include "RE/N/NiCamera.h"
#include "RE/S/SceneGraph.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESForm.h"
#include "RE/T/TESObjectREFR.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <string>
#include <vector>

namespace CMT::Living
{
    namespace
    {
        using ID = std::uint32_t;
        constexpr int kSpineCapacity=24; // workshop plus 23 growing vertebrae
        constexpr float AdvanceSpine(float length,int level,float dt)
        {
            if (!level) return -1.f;
            const float goal=float(std::clamp(level,1,kSpineCapacity)-1);
            if (length<0 || goal<length) return goal;
            return std::min(goal,length+std::clamp(dt,0.f,.1f)*1.25f);
        }
        static_assert(AdvanceSpine(-1,0,.1f)==-1);
        static_assert(AdvanceSpine(-1,20,.1f)==19);
        static_assert(AdvanceSpine(4,6,.1f)==4.125f);
        static_assert(AdvanceSpine(19,1,.1f)==0);
        static_assert(AdvanceSpine(-1,100,.1f)==23);
        struct Signal {
            TailFrame tail{};
            RE::NiPoint3 flukeL{},flukeR{};
            bool flukes{};
            float stroke{};
            int spineLevel{}; // zero while waiting for the restored ship record
            bool articulated{};
            ID ship{}, target{};
            float stamina{1}, hit{}, pulse{1}, left{1}, right{1}, fresh{}, feeding{};
            Feedback feedback{};
            bool airborne{}, pod{}, bite{}, surface{};
            std::chrono::steady_clock::time_point helmUntil{}, chaseUntil{};
            int perch{5};
            float occupied{};
            RE::NiPoint3 endpoint{};
            bool valid{};
        };
        // VM callbacks only enqueue state. All graph access runs on the main thread.
        std::mutex gate;
        std::unordered_map<ID,Signal> inputs;
        // Surface movement does not move the parked SpaceshipReference. Use
        // the live hull as the orbit centre, preserving the game's look input.
        struct Chase {
            RE::NiPoint3 focus{};
            float distance{};
            std::chrono::steady_clock::time_point expires{};
        };
        Chase chaseView;
        using CameraUpdate = void (*)(void*,void*);
        CameraUpdate previousCamera{};
        // Starfield 1.16.244. FlightCameraState::Begin asks the player for
        // their occupied ship and forces third person if they're on foot.
        // Only for our synchronous surface transition, supply the bonded
        // target and use the same flight initialization routine directly.
        using CameraEdge=void(*)(void*);
        using CameraSwitch=void(*)(RE::PlayerCamera*,void*);
        using CameraTarget=void(*)(RE::PlayerCamera*,RE::TESObjectREFR*);
        CameraEdge beginFlight{},initFlight{},endFlight{};
        CameraUpdate updateFlight{};
        CameraSwitch switchState{};
        CameraTarget setTarget{};
        struct SurfaceFlight {
            ID body{},ship{};
            void* state{};
            bool failed{};
        };
        SurfaceFlight flight;
        thread_local RE::TESObjectREFR* enteringShip{};
        bool usable(const RE::NiTransform&);
        bool loadedShip(RE::TESObjectREFR* ship){
            if(!ship || ship->IsDeleted() || ship->IsDisabled())return false;
            const auto lock=ship->loadedData.LockRead();
            return *lock && (*lock)->data3D;
        }
        bool targeting(RE::PlayerCamera* cam,ID ship){
            RE::BSPointerHandle<RE::TESObjectREFR> handle{};
            static_assert(sizeof(handle)==4);
            std::memcpy(&handle,reinterpret_cast<const char*>(cam)+0xb0,sizeof(handle));
            auto target=handle.get();
            return target && target->GetFormID()==ship;
        }
        void flightBegin(void* state){
            if(!enteringShip || state!=flight.state){beginFlight(state);return;}
            auto* cam=RE::PlayerCamera::GetSingleton();
            setTarget(cam,enteringShip);
            if(!targeting(cam,flight.ship)){flight.failed=true;return;}
            auto* bytes=static_cast<unsigned char*>(state);
            std::memset(bytes+0x170,0,8); // orbit angles
            bytes[0x178]=1; // external ship view
            std::memset(bytes+0x184,0,4); // free look and view transition flags
            initFlight(state);
            REX::INFO("[LivingHull] native surface flight camera body={:08X} ship={:08X}",flight.body,flight.ship);
        }
        void flightEnd(void* state){
            if(state==flight.state){
                const auto ship=flight.ship;
                flight={};
                auto* cam=RE::PlayerCamera::GetSingleton();
                auto* player=RE::PlayerCharacter::GetSingleton();
                if(cam && player && targeting(cam,ship))setTarget(cam,player);
            }
            endFlight(state);
        }
        void flightUpdate(void* state,void* next){
            if(state!=flight.state){updateFlight(state,next);return;}
            auto* cam=RE::PlayerCamera::GetSingleton();
            auto* root=cam ? cam->cameraRoot.get():nullptr;
            auto* a=RE::TESForm::LookupByID(flight.body);
            auto* v=RE::TESForm::LookupByID(flight.ship);
            auto* body=a?a->As<RE::Actor>():nullptr;
            auto* ship=v?v->As<RE::TESObjectREFR>():nullptr;
            if(!root || !body || !ship || body->IsDisabled() || body->IsDead() ||
               !loadedShip(ship) || flight.failed || !targeting(cam,flight.ship)){
                flight.failed=true;return;
            }
            const auto saved=root->local;
            updateFlight(state,next);
            if(state!=flight.state || cam->currentState!=state || cam->cameraRoot.get()!=root)return;
            // Without flight data the engine can return without writing a
            // pose. Never add the body displacement to a previously moved pose.
            if(root->local.translate==saved.translate && root->local.rotate==saved.rotate &&
               body->GetPosition().GetSquaredDistance(ship->GetPosition())>1.f){
                flight.failed=true;
                return;
            }
            // Carry the native orbit, rotation, and zoom from the landed
            // ship's coordinate frame to the moving creature's frame.
            const auto delta=body->GetAngleZ()-ship->GetAngleZ();
            const float c=std::cos(delta),s=std::sin(delta);
            const RE::NiMatrix3 turn(c,s,0,0,-s,c,0,0,0,0,1,0);
            const auto offset=root->world.translate-ship->GetPosition();
            auto pose=root->world;
            pose.translate=body->GetPosition()+turn*offset;
            pose.rotate=pose.rotate*turn.Transpose();
            if(auto* parent=root->parent){
                const auto& p=parent->world;
                if(usable(p)){
                    pose.translate=(p.rotate*(pose.translate-p.translate))/p.scale;
                    pose.rotate=pose.rotate*p.rotate.Transpose();
                    pose.scale/=p.scale;
                }else flight.failed=true;
            }
            if(!(offset.SqrLength()>.01f && offset.SqrLength()<40000.f) || !usable(pose))
                flight.failed=true;
            root->local=flight.failed?saved:pose;
            RE::NiUpdateData update{};
            (void)root->Update(&update);
        }
        void surfaceView(RE::Actor* body,RE::TESObjectREFR* ship,bool cockpit=false){
            if(!switchState)return;
            auto* cam=RE::PlayerCamera::GetSingleton();
            if(!cam)return;
            auto* state=cam->cameraStates[RE::CameraState::kFlight];
            auto* third=cam->cameraStates[RE::CameraState::kThirdPerson];
            if(!state || !third)return;
            static ID blocked{};
            if(!body)blocked=0;
            if(flight.state){
                if(cam->currentState!=flight.state){flight={};return;}
                if(body && flight.body==body->GetFormID() && ship->GetFormID()==flight.ship && !flight.failed)return;
                if(flight.failed){
                    blocked=flight.body;
                    REX::WARN("[LivingHull] native surface view unavailable for {:08X}, using hull chase",blocked);
                }
                switchState(cam,third);
                if(cockpit && cam->IsInThirdPerson())cam->ForceFirstPerson();
                else if(body)setTarget(cam,body);
                return;
            }
            if(!body || blocked==body->GetFormID() || !cam->IsInThirdPerson() || !cam->cameraRoot)return;
            // Only take over a view already directed to this mount by
            // arc_livingshell. Ignore remote observation and unrelated actors.
            if(!loadedShip(ship) || !targeting(cam,body->GetFormID()))return;
            if(*reinterpret_cast<std::uintptr_t*>(state)!=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr))+0x4d053c0)return;
            flight={body->GetFormID(),ship->GetFormID(),state,false};
            enteringShip=ship;
            switchState(cam,state);
            enteringShip=nullptr;
            if(cam->currentState!=state){flight={};blocked=body->GetFormID();setTarget(cam,body);}
        }
        void installFlight(){
            const auto base=reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
            const auto vt=SFCF::PrimaryVtable::Find(RE::VTABLE::FlightCameraState,"FlightCameraState");
            if(vt!=base+0x4d053c0)return;
            const auto* slots=reinterpret_cast<const std::uintptr_t*>(vt);
            if(slots[10]!=base+0xfa1400 || slots[11]!=base+0xfa1a00 || slots[12]!=base+0xfa1b80 ||
               REL::ID(73322).address()!=base+0xf142b0 || REL::ID(113429).address()!=base+0x1e90300 ||
               REL::ID(74587).address()!=base+0xfa1630)return;
            // TESCamera's state transition runs End/Begin and owns the state
            // references without pushing a menu return state on every toggle.
            switchState=reinterpret_cast<CameraSwitch>(base+0xf142b0);
            setTarget=reinterpret_cast<CameraTarget>(base+0x1e90300);
            initFlight=reinterpret_cast<CameraEdge>(base+0xfa1630);
            REL::Relocation<std::uintptr_t> table{vt};
            beginFlight=reinterpret_cast<CameraEdge>(table.write_vfunc(10,&flightBegin));
            endFlight=reinterpret_cast<CameraEdge>(table.write_vfunc(11,&flightEnd));
            updateFlight=reinterpret_cast<CameraUpdate>(table.write_vfunc(12,&flightUpdate));
        }
        void chaseUpdate(void* state,void* next){
            previousCamera(state,next);
            Chase view;
            {std::scoped_lock lock(gate);view=chaseView;}
            if(std::chrono::steady_clock::now()>=view.expires) {
                ARC::Aetherguard::ApplySpinCamera(state);
                return;
            }
            auto* cam=RE::PlayerCamera::GetSingleton();
            if(!cam || !cam->cameraRoot || cam->currentState!=state || !cam->IsInThirdPerson())return;
            auto* root=cam->cameraRoot.get();
            // Perspective clip W increases along the optical axis. The
            // player camera root may have a differently oriented child.
            auto* scene=RE::Main::GetWorldRoot();
            if(!scene || !scene->camera)return;
            const auto& w=scene->camera->worldToCam[3];
            RE::NiPoint3 forward{w[0],w[1],w[2]};
            const auto length=std::sqrt(forward.SqrLength());
            if(!(length>.0001f && std::isfinite(length)))return;
            forward=forward/length;
            const auto target=view.focus-forward*view.distance;
            if(!(target.GetSquaredDistance(root->world.translate)<40000.f))return;
            auto local=target;
            if(auto* parent=root->parent){
                if(!(parent->world.scale>.0001f))return;
                local=(parent->world.rotate*(target-parent->world.translate))/parent->world.scale;
            }
            root->local.translate=local;
            RE::NiUpdateData update{};
            (void)root->Update(&update);
        }
        struct Joint {
            RE::NiPointer<RE::NiAVObject> node;
            RE::NiTransform rest;
        };
        struct Reflex {
            float hold{}, yaw{}, pitch{}, yawGoal{}, pitchGoal{};
        };
        struct Body {
            RE::NiPointer<RE::NiAVObject> root;
            std::unordered_map<std::string,Joint> joints;
            RE::NiPoint3 last{};
            float line{}, yaw{},phase{},bank{},speed{},jaw{},open{}, breath{},heart{}, look{}, nod{}, fold{};
            bool sampled{}, scythe{};
            float stride{}, walking{};
            RE::NiPointer<RE::NiAVObject> rigRoot;
            std::unordered_map<std::string,RE::NiPointer<RE::NiAVObject>> skinNodes;
            std::vector<std::string> skin;
            std::string species;
            float captureDelay{},lastBank{},lastShock{};
            int lastKind{-1};
            bool wasFlying{};
            float designDelay{},finGrowth{},hornGrowth{},heartGrowth{};
            float extension{-1.f};
            std::vector<Joint*> spine;
            std::array<Reflex,kSpineCapacity-1> reflex{};
            std::size_t nextProbe{};
            float probeClock{}, contactLeft{};
        };
        std::unordered_map<ID,Body> bodies;
        // Read the driven skeleton only on the game thread. The designer receives
        // value copies, never scene graph pointers. All access to history uses gate.
        struct Snapshot {
            std::uint64_t serial{};
            int kind{},shock{},fold{},walk{},bank{},left{},right{};
            std::vector<int> transforms;
        };
        struct History {
            ID ship{};
            std::string species;
            std::vector<std::string> names;
            std::vector<Snapshot> frames;
        };
        std::unordered_map<ID,History> history;
        std::uint64_t serial{};
        bool skinJoint(std::string_view n){
            for(auto prefix:{"Leg_","Elytra_","Wing_","Mid_Fin_","Fin_","Flipper_","Fluke_","Rear_Fluke_","Growth_","Core_","Spine_","Mid_Core_","Mid_Spine_","Rear_Spine_","Rear_Tail_","Tail_","Neck_","Organ_","Cephalic_","Mandible_","Pincer_","Throat_","Gill_","Pod_Petal_","Vertebra_"})
                if(n.starts_with(prefix))return true;
            return n=="Head" || n=="Jaw" || n=="Horn";
        }
        void record(Body& b,ID actor,const Signal& s,float dt,float shock){
            if(!b.rigRoot || !s.ship || b.skin.empty())return;
            const float left=s.fresh>0?s.left:1.f,right=s.fresh>0?s.right:1.f;
            const bool hit=shock>.001f;
            const bool changing=(b.fold>.005f&&b.fold<.995f)||(b.walking>.005f&&b.walking<.995f)
                || std::abs(b.bank-b.lastBank)>.08f || b.wasFlying!=s.airborne;
            const int kind=hit?2:changing?1:0;
            b.captureDelay-=dt;
            if(b.captureDelay>0 && kind==b.lastKind && std::abs(shock-b.lastShock)<.15f)return;
            b.captureDelay=kind?.09f:.22f;
            b.lastBank=b.bank;b.wasFlying=s.airborne;b.lastKind=kind;b.lastShock=shock;
            const auto& root=b.rigRoot->world;
            if(!(root.scale>.00001f))return;
            // CommonLib's inverse translation uses the reciprocal scale twice.
            auto inverse=root.Inverse();
            inverse.translate=inverse.rotate*(-root.translate/root.scale);
            Snapshot snap;
            const auto percent=[](float v){return int(std::round(100*std::clamp(std::isfinite(v)?v:0.f,-1.f,1.f)));};
            snap.kind=kind;snap.shock=percent(shock);snap.fold=percent(b.fold);snap.walk=percent(b.walking);
            snap.bank=percent(b.bank);snap.left=percent(left);snap.right=percent(right);
            snap.transforms.reserve(12*b.skin.size());
            for(const auto& name:b.skin){
                const auto& node=b.skinNodes.at(name);
                const auto t=inverse*node->world;
                // mrRigRoot already removes the half turn used by the asset exporter.
                // Ship-space origin in mm, basis columns including growth scale in 1e-5.
                auto put=[&](RE::NiPoint3 v,float k){
                    if(!std::isfinite(v.SqrLength())||v.SqrLength()>1000000.f)return false;
                    for(float a:{v.x,v.y,v.z})snap.transforms.push_back(int(std::round(a*k)));
                    return true;
                };
                if(!(t.scale>0.f&&t.scale<100.f)||!put(t.translate,1000.f))return;
                for(auto a:{RE::NiPoint3{1,0,0},RE::NiPoint3{0,1,0},RE::NiPoint3{0,0,1}})
                    if(!put(t.rotate*a,100000.f*t.scale))return;
            }
            std::scoped_lock lock(gate);
            auto it=inputs.find(actor);
            if(it==inputs.end()||it->second.ship!=s.ship)return;
            auto& h=history[actor];
            if(h.ship!=s.ship||h.species!=b.species||h.names!=b.skin)h={s.ship,b.species,b.skin,{}};
            snap.serial=++serial;
            std::array<float,12> cameraInput{};
            int k=0;
            for(auto axis:{RE::NiPoint3{1,0,0},RE::NiPoint3{0,1,0},RE::NiPoint3{0,0,1}}){
                const auto v=root.rotate*axis;
                for(auto a:{v.x,v.y,v.z})cameraInput[k++]=a*root.scale;
            }
            for(float a:{root.translate.x,root.translate.y,root.translate.z})cameraInput[k++]=a;
            FLP::Occupancy::RequestSurface(snap.serial,cameraInput);
            auto& frames=h.frames;
            auto same=[&](const Snapshot& f){return f.kind==kind;};
            if(std::count_if(frames.begin(),frames.end(),same)>=(kind?4:2))
                frames.erase(std::find_if(frames.begin(),frames.end(),same));
            frames.push_back(std::move(snap));
        }
        void scan(Body& b,RE::NiAVObject* node,int depth)
        {
            if (!node || depth>48) return;
            const char* raw=node->name.c_str();
            if (raw) {
                // BSFixedString may return the interned uppercase actor node.
                const std::string name(std::string_view(raw)=="HEAD" ? "Head" : raw);
                if(name.starts_with("Living")&&name.ends_with("_mrRigRoot")){
                    b.rigRoot=RE::NiPointer<RE::NiAVObject>(node);
                    b.species=name.substr(6,name.size()-16);
                }
                if(skinJoint(name)&&b.skinNodes.emplace(name,RE::NiPointer<RE::NiAVObject>(node)).second)
                    b.skin.push_back(name);
                if (name=="LivingHornScythe_mrRigRoot" || name=="scHornScythe") b.scythe=true;
                if (name.starts_with("Vertebra_") || name.starts_with("Cephalic_") || name.starts_with("Pincer_") || name.starts_with("Mandible_") ||
                    name.starts_with("Leg_") || name.starts_with("Elytra_") || name=="Horn" ||
                    name.starts_with("Throat_") || name.starts_with("Flipper_") ||
                    name.starts_with("Fluke_") || name.starts_with("Rear_Fluke_") ||
                    name.starts_with("Section_") || name.starts_with("Rear_Tail_") || name.starts_with("Mid_Fin_") ||
                    name.starts_with("Cord_") || name.starts_with("Tail_") || name.starts_with("Fin_") ||
                    name.starts_with("Wing_") || name.starts_with("Gill_") || name.starts_with("Neck_") ||
                    name.starts_with("Organ_Lung_") || name=="Organ_Heart" || name=="Core_05" || name=="Core_06" ||
                    name.starts_with("Pod_Petal_") || name=="Jaw" || name=="Head" ||
                    name=="Boarding_Tendril" || name=="Mount_PilotSeat" || name=="Cabin_Deck" || name.starts_with("View_Front")) {
                    b.joints.emplace(name,Joint{RE::NiPointer<RE::NiAVObject>(node),node->local});
                }
            }
            if (auto* n=node->GetAsNiNode()) {
                for (auto& c:n->Children()) scan(b,c.get(),depth+1);
            }
        }
        void refresh(RE::NiAVObject* obj)
        {
            RE::NiUpdateData d;
            d.delta=0;
            (void)obj->Update(&d);
            (void)obj->UpdateWorldData(&d);
            (void)obj->UpdateTransformAndBounds(&d);
        }
        // A streamed rig can already have correct locals while its descendants
        // still contain uninitialised world data. Never replace animation locals
        // or expand deliberately folded links. Rebuild parent first.
        bool usable(const RE::NiTransform& t){
            if(!(t.scale>0 && t.scale<1000 && t.translate.SqrLength()<1.e16f))return false;
            for(auto axis:{RE::NiPoint3{1,0,0},RE::NiPoint3{0,1,0},RE::NiPoint3{0,0,1}})
                if(!(std::abs((t.rotate*axis).SqrLength()-1.f)<.02f))return false;
            return true;
        }
        void rebuildWorld(RE::NiAVObject* obj, int depth){
            if(!obj || depth>48 || !obj->parent || !usable(obj->local))return;
            RE::NiUpdateData d{};
            (void)obj->UpdateWorldData(&d);
            if(!usable(obj->world))obj->world=obj->parent->world*obj->local;
            if(!usable(obj->world))return;
            obj->previousWorld=obj->world;
            if(auto* node=obj->GetAsNiNode())
                for(auto& c:node->Children())rebuildWorld(c.get(),depth+1);
        }
        bool repairRig(RE::NiAVObject* root){
            if(!root || !root->name.c_str())return false;
            const std::string_view name(root->name.c_str());
            if(!name.starts_with("Living") || !name.ends_with("_mrRigRoot") || !usable(root->world))return false;
            auto* rig=root->GetAsNiNode();
            if(!rig)return false;
            for(auto& child:rig->Children()){
                if(!child || !child->name.c_str() || std::string_view(child->name.c_str())!="Root")continue;
                if(!usable(child->world)){
                    // The exported Root is an identity node on every living rig.
                    if(!usable(child->local))child->local.MakeIdentity();
                    rebuildWorld(child.get(),0);
                    refresh(root);
                    if(!usable(child->world))rebuildWorld(child.get(),0);
                    REX::INFO("[LivingHull] {} world transform recovery valid={}",name,usable(child->world));
                }
                return usable(child->world);
            }
            return false;
        }
        void tether(Body& b,RE::Actor* actor,const Signal& s,float dt)
        {
            const bool out=s.pod && s.airborne && s.occupied>0;
            RE::NiPoint3 anchor{},end{};
            const char* seat=b.line>0 || out || s.perch==4 ? "Mount_KittenPod" :
                s.perch==6 ? "Mount_KittenPerch_01" : s.perch==7 ? "Mount_KittenPerch_02" :
                "Mount_KittenPerch_Cockpit";
            const bool seated=s.occupied>0 && NodeWorld(actor,seat,end);
            const bool linked=seated && (out || b.line>0) && NodeWorld(actor,"Kitten_Tether_Anchor",anchor);
            b.open=std::clamp(b.open+((out || b.line>0) ? dt:-dt)*2.5f,0.f,1.f);
            if (!linked) b.line=0;
            else if (out && b.open>=1) b.line=std::min(39.f,b.line+20.f*dt);
            else if (!out) b.line=std::max(0.f,b.line-8.f*dt);
            if (b.line>0) {
                // Clear the dorsal pod before following the ship heading.
                const float forward=.92f*std::max(0.f,b.line-2.f);
                end.x+=forward*std::sin(b.yaw);
                end.y+=forward*std::cos(b.yaw);
                end.z+=std::min(2.f,b.line)+.38f*std::max(0.f,b.line-2.f);
            }
            {
                std::scoped_lock lock(gate);
                if (auto it=inputs.find(actor->GetFormID());it!=inputs.end()) {
                    it->second.valid=seated;
                    it->second.endpoint=end;
                }
            }
            for (auto& [name,j]:b.joints) {
                if (!name.starts_with("Cord_") || name.size()!=7) continue;
                auto t=j.rest;
                t.scale=.0001f;
                if (b.line>0) {
                    const int i=(name[5]-'0')*10+name[6]-'0';
                    auto at=[&](float u) {
                        auto p=anchor+(end-anchor)*u;
                        p.z-=.018f*b.line*4.f*u*(1.f-u);
                        return p;
                    };
                    RE::NiTransform w;
                    w.translate=at(i/24.f);
                    auto z=at((i+1)/24.f)-w.translate;
                    const float len=std::max(.0001f,z.Length());
                    z=z*(1.f/len);
                    const RE::NiPoint3 up=std::abs(z.z)<.95f ? RE::NiPoint3{0,0,1}:RE::NiPoint3{1,0,0};
                    auto x=up.UnitCross(z);
                    auto y=z.UnitCross(x);
                    z=z*(len*6.02f);
                    w.rotate=RE::NiMatrix3(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
                    w.scale=1;
                    t=j.node->parent ? j.node->parent->world.Inverse()*w:w;
                }
                j.node->local=t;
                refresh(j.node.get());
            }
        }
        // Probe the actual post-animation chain, including the tip. The rig's
        // local +X runs down each link. Limit physics work to four casts per pass.
        void senseSpine(Body& b,RE::Actor* actor,float dt)
        {
            b.contactLeft=std::max(0.f,b.contactLeft-dt);
            b.probeClock-=dt;
            if (b.probeClock>0.f || b.extension<.5f || !ARC::WorldRay::Ready()) return;
            b.probeClock=1.f/30.f;
            const auto count=std::min(b.spine.size(),std::size_t(b.extension+.5f));
            for (std::size_t j=0;j<std::min(count,std::size_t(4));++j) {
                const auto i=b.nextProbe++%count;
                const auto& w=b.spine[i]->node->world;
                const float reach=std::min(2.f,b.extension-float(i))*2.8f*w.scale;
                if (!(reach>.1f && reach<50.f)) continue;
                const auto direction=w.rotate*RE::NiPoint3{1.f,0.f,0.f};
                // Probe just outside the solid link instead of hitting its own shell.
                const float side=((b.nextProbe/count)&1) ? 1.85f:-1.85f;
                const auto origin=w.translate+w.rotate*RE::NiPoint3{0.f,side,0.f};
                const auto hit=ARC::WorldRay::CastFor(actor,origin,origin+direction*reach);
                if (!hit.hit || !(hit.distance>.01f && hit.distance<=reach)) continue;
                const auto n=w.rotate.Transpose()*hit.normal;
                if (!(n.SqrLength()>.5f) || n.x>=0.f) continue;
                auto& bend=b.reflex[i];
                const float lateral=std::hypot(n.y,n.z);
                const float strength=.11f+.23f*(1.f-hit.distance/reach);
                // At a square impact the surface normal supplies no tangent.
                // Keep the previous side so the tip does not chatter.
                bend.yawGoal=lateral>.1f ? strength*n.y/lateral : std::copysign(strength,bend.yaw);
                bend.pitchGoal=lateral>.1f ? -strength*n.z/lateral : 0.f;
                bend.hold=.24f;
                b.contactLeft=.48f;
            }
        }
        void drive(Body& b, RE::Actor* actor, RE::TESObjectREFR* ship, Signal s, float dt)
        {
            if ((b.designDelay-=dt)<=0.f) {
                b.designDelay=.5f;
                b.finGrowth=.06f*Designer::Bonus(ship,2);
                b.hornGrowth=.08f*Designer::Bonus(ship,3);
                b.heartGrowth=.08f*Designer::Bonus(ship,5);
            }
            const auto p=s.surface ? actor->GetPosition() : ship->GetPosition();
            const auto yaw=s.surface ? actor->GetAngleZ() : ship->GetAngleZ();
            const float distance=p.GetDistance(b.last);
            const float turn=std::remainder(yaw-b.yaw,6.2831853f);
            const bool sample=s.airborne && b.sampled && distance<100.f && dt>.0001f;
            const float blend=1.f-std::exp(-6.f*dt);
            // Integrate actual travel rather than advancing the feet on idle ticks.
            const bool grounded=s.surface && !s.airborne && b.sampled && distance<2.f;
            if (grounded && distance>.001f) {
                const auto delta=p-b.last;
                const float forward=delta.x*std::sin(yaw)+delta.y*std::cos(yaw);
                b.stride=std::remainder(b.stride+std::copysign(distance*1.1f,forward),6.2831853f);
                b.walking=std::min(1.f,b.walking+distance*.9f);
            } else b.walking*=std::exp(-6.f*dt);
            b.speed+=blend*((sample ? std::clamp(distance/(dt*35.f),0.f,1.f):0.f)-b.speed);
            b.bank+=blend*((sample ? std::clamp(turn/dt,-1.f,1.f):0.f)-b.bank);
            b.phase=std::fmod(b.phase+dt*(1.7f+4.f*b.speed),6.2831853f);
            const bool active=s.fresh>0;
            const float effort=active ? 1.f-s.stamina : 0.f;
            const float shock=active ? s.hit : 0.f;
            b.breath=std::fmod(b.breath+dt*(1.15f+1.1f*b.speed+1.8f*effort),6.2831853f);
            b.heart=std::fmod(b.heart+dt*6.2831853f*(active ? std::clamp(s.pulse,.4f,4.f):1.f),6.2831853f);
            float look=0, nod=0;
            bool tracking=false;
            if (active && s.airborne && s.target && s.target!=s.ship) {
                auto* prey=RE::TESForm::LookupByID<RE::TESObjectREFR>(s.target);
                if (prey && !prey->IsDeleted() && !prey->IsDisabled() && prey->parentCell==ship->parentCell) {
                    const auto v=prey->GetPosition()-p;
                    if (v.SqrLength()>1.f && v.SqrLength()<16000000.f) {
                        const auto local=b.root->world.rotate.Transpose()*v;
                        look=std::clamp(-std::atan2(local.x,local.y),-.42f,.42f);
                        nod=std::clamp(std::atan2(local.z,std::hypot(local.x,local.y)),-.20f,.20f);
                        tracking=true;
                    }
                }
            }
            b.look+=blend*(look-b.look);
            b.nod+=blend*(nod-b.nod);
            b.sampled=true; b.last=p; b.yaw=yaw;
            const bool manta=b.joints.contains("Cephalic_L");
            const bool whale=b.joints.contains("Throat_01");
            const bool leviathan=b.joints.contains("Fin_Spike_01");
            const bool titan=b.joints.contains("Pincer_L");
            const bool horn=!titan && b.joints.contains("Horn");
            b.fold+=blend*((s.airborne ? 1.f:0.f)-b.fold);
            if (b.fold<.001f) b.fold=0;
            const float elapsed=1.6f-s.feeding;
            const auto gulp=[&](float start,float duration) {
                if (!active || s.feeding<=0 || elapsed<=start || elapsed>=start+duration) return 0.f;
                return std::sin(3.14159265f*(elapsed-start)/duration);
            };
            b.jaw=s.bite ? 1.f : std::max(0.f,b.jaw-dt*3.f);
            tether(b,actor,s,std::clamp(dt,0.f,.1f));
            bool inside=false;
            const auto seat=b.joints.find("Mount_PilotSeat");
            auto* cam=RE::PlayerCamera::GetSingleton();
            if (cam && cam->cameraRoot && b.species=="Shark" && b.rigRoot && usable(b.rigRoot->world)) {
                // Inverse transform into the 24 m authored rig, including
                // the scaled crew deck, irrespective of landed/flight state.
                const auto& rig=b.rigRoot->world;
                auto eye=(rig.rotate*(cam->cameraRoot->world.translate-rig.translate))/rig.scale;
                // Follow the stepped footprint in crew_deck.PANELS. A
                // bounding box alone admits exterior views beside the nose.
                constexpr float panels[][4]={{-2.65f,1,-3,-.9f},{-2.65f,.7f,-.9f,0},
                    {-3.4f,.7f,0,.9f},{-3.4f,-.22f,.9f,2.4f},
                    {-2.35f,-.65f,2.4f,3.4f},{-2.1f,-.8f,3.4f,4.45f}};
                for(const auto& panel:panels)
                    if(eye.x>=panel[0] && eye.x<=panel[1] && eye.y>=panel[2] &&
                       eye.y<=panel[3] && eye.z>4.55f && eye.z<7.5f){inside=true;break;}
            } else if (s.airborne && cam && cam->cameraRoot && seat!=b.joints.end()) {
                inside=cam->cameraRoot->world.translate.GetSquaredDistance(
                    seat->second.node->world.translate)<6.25f;
            }
            if(s.surface && s.chaseUntil>std::chrono::steady_clock::now() && b.rigRoot){
                const float unit=std::clamp(b.rigRoot->world.scale,.5f,5.f);
                const float radius=std::clamp(b.root->worldBound.radius,10.f*unit,35.f*unit);
                if(std::isfinite(radius)){
                    std::scoped_lock lock(gate);
                    chaseView={p+RE::NiPoint3{0,0,.58f*radius},2.25f*radius,s.chaseUntil};
                }
                inside=false;
            }
            for (auto& [name,j]:b.joints) {
                if (name.starts_with("Vertebra_") || name=="Mount_PilotSeat" || name.starts_with("Cord_")) continue;
                auto t=j.rest;
                // Only the proximal joint of each chain, never the deck, pilot or body root.
                if (name=="Horn" || name.starts_with("Mandible_") || name.starts_with("Pincer_"))
                    t.scale*=1.f+b.hornGrowth;
                if (name=="Organ_Heart") t.scale*=1.f+b.heartGrowth;
                if ((name.starts_with("Wing_") || name.starts_with("Fin_") || name.starts_with("Flipper_"))
                    && name.ends_with("_01")) t.scale*=1.f+b.finGrowth;
                float z=0.f, x=0.f, y=0.f;
                const float index=name.back()>='0' && name.back()<='9' ? float(name.back()-'0'):1.f;
                const float side=name.find("_L")!=std::string::npos ? 1.f:-1.f;
                const float strength=active ? .35f+.65f*(side>0?s.left:s.right) : 1.f;
                if (name.starts_with("Cephalic_")) {
                    z=side*(.04f*std::sin(b.breath)-.23f*b.jaw-.12f*gulp(.1f,.75f));
                    x=.08f*shock;
                } else if (manta && name.starts_with("Wing_")) {
                    const float wave=std::sin(b.phase-.52f*index);
                    x=side*strength*((.018f+.11f*b.speed)*wave+.09f*b.bank-.08f*shock);
                } else if (horn && name=="Horn") {
                    const float strike=.065f*b.jaw-.045f*shock;
                    if (b.scythe) z=strike+.02f*b.bank;
                    else x=strike;
                } else if (horn && name.starts_with("Mandible_")) {
                    z=side*(.01f*std::sin(b.phase)-.07f*b.jaw-.035f*gulp(.05f,.5f));
                } else if (horn && name.starts_with("Elytra_")) {
                    y=side*strength*(.009f*(1.f+std::sin(b.breath))+.04f*b.fold+.025f*shock);
                } else if (titan && name.starts_with("Pincer_")) {
                    // Keep the opposing tips separate even on a full bite.
                    z=side*(.015f*std::sin(b.breath)+.045f*shock-.115f*b.jaw);
                } else if (titan && name.starts_with("Mandible_")) {
                    z=side*(.025f*std::sin(b.phase)-.16f*b.jaw);
                } else if (titan && name.starts_with("Elytra_")) {
                    y=side*strength*(.018f*(1.f+std::sin(b.breath))+.09f*b.fold+.07f*shock);
                } else if (titan && name=="Horn") {
                    x=.045f*b.jaw-.06f*shock;
                } else if ((titan || horn) && name.starts_with("Leg_") && name.size()==10) {
                    const float row=float(name[6]-'2');
                    const float tuck=index==1 ? -.21f : index==2 ? .48f : -.33f;
                    const float fold=b.fold*(horn?.16f:1.f);
                    y=side*fold*tuck;
                    z=side*fold*(row*.10f+.04f*strength*std::sin(b.phase+row));
                    if (horn && s.surface && !s.airborne) {
                        // Alternating tripods, opposite middle leg in each support group.
                        const float phase=side*(row==0.f ? -1.f : 1.f);
                        const float lift=std::max(0.f,phase*std::sin(b.stride))*b.walking;
                        z+=side*phase*std::cos(b.stride)*b.walking*(index==1?.19f:.04f);
                        y+=side*lift*(index==1?-.12f:index==2?.26f:-.14f);
                    }
                } else if (name.starts_with("Throat_")) {
                    const float wave=gulp(.28f+.23f*index,.78f);
                    t.scale*=1.f+.12f*wave+.012f*std::sin(b.breath);
                    x=-.095f*wave;
                } else if (name.starts_with("Fluke_") || name.starts_with("Rear_Fluke_")) {
                    x=(.045f+.14f*b.speed)*std::sin(b.phase-2.5f)
                        +.12f*std::sin(3.14159265f*s.stroke/.45f);
                    z=-side*.065f*b.bank;
                } else if (name.starts_with("Flipper_")) {
                    z=side*strength*((.05f+.1f*b.speed)*std::sin(b.phase-.42f*index)+.14f*b.bank-.1f*shock);
                } else if (name.starts_with("Section_")) {
                    // The Leviathan's landed workshop shares this pivot with its benches.
                    if (!leviathan || s.airborne) {
                        const float wave=(.018f+.065f*b.speed)*std::sin(b.phase-.85f*index);
                        if (whale) x=wave;
                        z=(whale ? 0.f : wave)-.08f*b.bank;
                    }
                } else if (name.starts_with("Rear_Tail_") || name.starts_with("Tail_")) {
                    const float wave=(.015f+.09f*b.speed)*std::sin(b.phase-.52f*index);
                    if (whale) x=wave;
                    z=(whale ? 0.f : wave)-.045f*b.bank+.04f*shock;
                } else if (name=="Core_05" || name=="Core_06") {
                    // Only flex aft of Core_04, the occupied cabin and socket parent.
                    if (s.airborne) z=.023f*b.speed*std::sin(b.phase-.4f*(index-4.f))-.025f*b.bank;
                } else if (name.starts_with("Mid_Fin_") || name.starts_with("Fin_") || name.starts_with("Wing_")) {
                    if (name.starts_with("Fin_Spike_")) {
                        x=(.035f+.065f*b.speed)*std::sin(b.phase-.44f*index)+.18f*shock+.1f*b.jaw;
                    } else if (name.starts_with("Fin_Caudal")) z=.06f*std::sin(b.phase-2.f);
                    else if (name.starts_with("Fin_Dorsal")) z=-.045f*b.bank;
                    else z=side*strength*(.10f*b.bank+(.025f+.08f*b.speed)*std::sin(b.phase-.35f*index)-.14f*shock);
                } else if (name.starts_with("Gill_")) {
                    z=side*(.04f+.035f*std::sin(b.breath-.24f*index)+.05f*effort);
                } else if (name.starts_with("Organ_Lung_")) t.scale*=1.f+.045f*std::sin(b.breath);
                else if (name=="Organ_Heart") t.scale*=1.f+.055f*std::max(0.f,std::sin(b.heart));
                else if (name.starts_with("Neck_")) { z=.14f*b.look; x=.14f*b.nod; }
                else if (name=="Head") { z=(.08f*b.bank+b.look)*(manta?.06f:horn?.15f:titan?.32f:1.f); x=(b.nod-.14f*shock)*(manta?.08f:horn?.18f:titan?.42f:1.f); }
                else if (name=="Jaw") x=-.31f*std::max(b.jaw,gulp(0.f,.85f))-.02f*(1.f+std::sin(b.breath))-.08f*shock;
                else if (name.starts_with("Pod_Petal_")) {
                    const float u=b.open*b.open*(3.f-2.f*b.open);
                    const float a=.55850536f*u;
                    const float c=std::cos(a),sn=std::sin(a);
                    t.rotate=t.rotate*RE::NiMatrix3(c,0,sn,0,0,1,0,0,-sn,0,c,0);
                    t.scale*=1.f-.48f*u;
                } else if (name=="Boarding_Tendril") {
                    if (s.airborne) t.scale=.0001f;
                } else if (name.starts_with("View_Front") || (b.species=="Shark" && name=="Cabin_Deck")) {
                    const bool hide=(name=="Cabin_Deck" || name.starts_with("View_Front_Inner"))!=inside;
                    if(b.species=="Shark"){
                        // Skinned triangles follow their bones even if the
                        // geometry node is scaled down. Cull the inactive layer.
                        if(hide)j.node->flags|=1ull;
                        else j.node->flags&=~1ull;
                    }else if(hide)t.scale=.0001f;
                }
                if (x!=0.f) {
                    const float c=std::cos(x),sn=std::sin(x);
                    t.rotate=t.rotate*RE::NiMatrix3(1,0,0,0,0,c,-sn,0,0,sn,c,0);
                }
                if (y!=0.f) {
                    const float c=std::cos(y),sn=std::sin(y);
                    t.rotate=t.rotate*RE::NiMatrix3(c,0,sn,0,0,1,0,0,-sn,0,c,0);
                }
                if (z!=0.f) {
                    const float c=std::cos(z),sn=std::sin(z);
                    t.rotate=t.rotate*RE::NiMatrix3(c,-sn,0,0,sn,c,0,0,0,0,1,0);
                }
                j.node->local=t;
                refresh(j.node.get());
            }
            if (!b.spine.empty()) {
                // Restore the saved length immediately on load. During play unfold
                // only the newest joint, without scaling the two occupied decks.
                b.extension=AdvanceSpine(b.extension,s.spineLevel,dt);
                bool hidden=false;
                float remaining=1.15f;
                const float response=1.f-std::exp(-14.f*dt);
                if (distance>100.f || dt>.25f) {
                    b.reflex={};
                    b.contactLeft=0.f;
                }
                for (std::size_t i=0;i<b.spine.size();++i) {
                    auto& joint=*b.spine[i];
                    auto t=joint.rest;
                    const float part=std::clamp(b.extension-float(i),0.f,1.f);
                    // One collapsed parent hides every subsequent link. Repeated
                    // tiny scales would underflow the transform down a long chain.
                    auto& bend=b.reflex[i];
                    if (part<=0.f) bend={};
                    if (!hidden) {
                        bend.hold=std::max(0.f,bend.hold-dt);
                        bend.yaw+=response*((bend.hold>0 ? bend.yawGoal:0.f)-bend.yaw);
                        bend.pitch+=response*((bend.hold>0 ? bend.pitchGoal:0.f)-bend.pitch);
                        // Cap the total deflection when several links see one wall.
                        const float magnitude=std::hypot(bend.yaw,bend.pitch);
                        const float weight=std::min(1.f,remaining/std::max(.0001f,magnitude));
                        remaining=std::max(0.f,remaining-weight*magnitude);
                        t.scale*=std::max(.0001f,part);
                        hidden=part<=0.f;
                        const float phase=b.phase-.48f*float(i);
                        const float angle=weight*bend.yaw+(.018f+.075f*b.speed)*std::sin(phase)
                            -.045f*b.bank+.035f*shock*std::cos(phase);
                        const float c=std::cos(angle),sn=std::sin(angle);
                        t.rotate=t.rotate*RE::NiMatrix3(c,-sn,0,0,sn,c,0,0,0,0,1,0);
                        if (std::abs(bend.pitch)>.0001f) {
                            const float cp=std::cos(weight*bend.pitch),sp=std::sin(weight*bend.pitch);
                            t.rotate=t.rotate*RE::NiMatrix3(cp,0,sp,0,0,1,0,0,-sp,0,cp,0);
                        }
                    }
                    joint.node->local=t;
                }
                refresh(b.spine.front()->node.get());
                senseSpine(b,actor,dt);
            }
            {
                std::scoped_lock lock(gate);
                auto it=inputs.find(actor->GetFormID());
                if (it!=inputs.end() && it->second.ship==s.ship) {
                    auto& state=it->second;
                    state.articulated=b.spine.size()==kSpineCapacity-1;
                    const float length=state.articulated ? std::max(0.f,b.extension):0.f;
                    state.flukes=false;
                    if (whale && s.airborne && b.joints.contains("Rear_Fluke_L") && b.joints.contains("Rear_Fluke_R")) {
                        state.flukeL=b.joints.at("Rear_Fluke_L").node->world.translate;
                        state.flukeR=b.joints.at("Rear_Fluke_R").node->world.translate;
                        state.flukes=true;
                    }
                    state.tail.count=0;
                    state.tail.airborne=s.airborne;
                    for (int i=0;i<int(length);++i) {
                        const auto& w=b.spine[i]->node->world;
                        const auto center=w.translate+w.rotate*RE::NiPoint3{1.4f*w.scale,0.f,0.f};
                        if (!std::isfinite(center.SqrLength()) || center.GetSquaredDistance(actor->GetPosition())>180.f*180.f) break;
                        state.tail.centers[state.tail.count++]=center;
                    }
                    state.feedback={static_cast<int>(b.joints.size()),s.occupied>0 && state.valid,
                        tracking,b.bank,b.speed,2.8f*length,state.articulated ? 1+int(length):0,b.contactLeft>0};
                }
            }
            record(b,actor->GetFormID(),s,dt,shock);
            actor->Set3DUpdateFlag(1u);
        }
    }
    std::string AnimationSamples(ID ship){
        History copy;
        {
            std::scoped_lock lock(gate);
            for(const auto& [id,h]:history){
                auto input=inputs.find(id);
                if(h.ship!=ship || input==inputs.end() || input->second.ship!=ship || h.frames.empty())continue;
                if(copy.frames.empty()||copy.frames.back().serial<h.frames.back().serial)copy=h;
            }
        }
        if(copy.frames.empty())return {};
        auto rows=nlohmann::json::array();
        for(auto& f:copy.frames)
            rows.push_back({f.kind,f.shock,f.fold,f.walk,f.bank,f.left,f.right,f.transforms});
        nlohmann::json result={{"species",copy.species},{"names",copy.names},{"frames",rows}};
        // Retain earlier views of surfaces which have rotated out of sight.
        // Apply each depth map only to its own pose. Bound bridge traffic.
        std::size_t remaining=200000;
        auto views=nlohmann::json::array();
        for(int i=int(copy.frames.size())-1;i>=0;--i){
            auto surface=FLP::Occupancy::ReadSurface(copy.frames[i].serial);
            if(surface.depth.empty())continue;
            const auto& clip=surface.clip;
            if(clip[11]<-50.f||clip[11]>230.f)continue;
            std::string packed;
            constexpr char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            unsigned bits=0,n=0;
            auto emit=[&](unsigned value){
                bits=(bits<<16)|value;n+=16;
                while(n>=6){n-=6;packed+=alphabet[(bits>>n)&63];}
            };
            unsigned gap=0,valid=0;
            for(unsigned v:surface.depth){
                if(!v||std::abs(v*.005f-clip[11])>48.f){++gap;continue;}
                if(gap){emit(0);emit(gap);gap=0;}
                emit(v);++valid;
            }
            if(valid<4)continue;
            if(gap){emit(0);emit(gap);}
            if(n)packed+=alphabet[(bits<<(6-n))&63];
            while(packed.size()%4)packed+='=';
            if(packed.size()>remaining)continue;
            remaining-=packed.size();
            views.push_back({{"index",i},{"clip",clip},{"data",packed}});
            if(views.size()==4)break;
        }
        if(!views.empty())result["views"]=std::move(views);
        return result.dump();
    }
    Feedback Stimulate(ID ship, ID target, float stamina, float hit, float pulse, float left, float right, float feeding)
    {
        std::scoped_lock lock(gate);
        Feedback result{};
        for (auto& [id,s]:inputs) if (s.ship==ship) {
            s.target=target; s.stamina=stamina; s.hit=hit; s.pulse=pulse;
            s.left=left; s.right=right; s.feeding=feeding; s.fresh=.8f;
            if (s.feedback.joints>result.joints) result=s.feedback;
            s.feedback={};
        }
        return result;
    }
    void Track(RE::Actor* a,RE::TESObjectREFR* ship,bool flying)
    {
        if (!a || !ship || a==ship || a==RE::PlayerCharacter::GetSingleton()) return;
        std::scoped_lock lock(gate);
        auto& r=inputs[a->GetFormID()];
        if (r.ship!=ship->GetFormID()) r=Signal{};
        if (r.airborne!=flying) r.tail={};
        r.ship=ship->GetFormID(); r.airborne=flying;
        r.surface=false;
        r.helmUntil={};
    }
    void InstallSurfaceCamera(){
        if(previousCamera)return;
        const auto address=SFCF::PrimaryVtable::Find(RE::VTABLE::ThirdPersonState,"ThirdPersonState");
        if(!address)return;
        REL::Relocation<std::uintptr_t> table{address};
        previousCamera=reinterpret_cast<CameraUpdate>(table.write_vfunc(12,&chaseUpdate));
        installFlight();
    }
    bool SurfaceMotion(RE::Actor* a, RE::TESObjectREFR* home,bool helm,bool chase)
    {
        std::scoped_lock lock(gate);
        auto it=inputs.find(a->GetFormID());
        if (it==inputs.end() || it->second.ship!=home->GetFormID()) return false;
        it->second.surface=true;
        using Clock=std::chrono::steady_clock;
        it->second.chaseUntil=chase ? Clock::now()+std::chrono::milliseconds(250) : Clock::time_point{};
        if(!chase && helm)chaseView={};
        it->second.helmUntil=helm ? Clock::now()+std::chrono::milliseconds(450) : Clock::time_point{};
        return true;
    }
    ID SurfacePilotBody(ID ship){
        std::scoped_lock guard(gate);
        const auto now=std::chrono::steady_clock::now();
        for(const auto& [id,s]:inputs)
            if(s.ship==ship && s.surface && s.helmUntil>now) return id;
        return 0;
    }
    ID VesselFor(ID actor){
        std::scoped_lock guard(gate);
        auto it=inputs.find(actor);
        return it==inputs.end()?0:it->second.ship;
    }
    bool CastMouth(float dt,bool pressed,bool down){
        auto* player=RE::PlayerCharacter::GetSingleton();
        if(!player || player->IsDead()) return false;
        auto* vessel=player->GetSpaceship();
        const bool space=player->IsInSpace(true);
        if(space && (!vessel || vessel->GetSpaceshipPilot()!=player)) return false;
        const auto now=std::chrono::steady_clock::now();
        ID actorId{},shipId{};
        {
            std::scoped_lock guard(gate);
            for(const auto& [id,s]:inputs){
                if(space ? (!s.surface && s.airborne && s.ship==vessel->GetFormID())
                         : (s.surface && s.helmUntil>now)){
                    actorId=id;
                    shipId=s.ship;
                    break;
                }
            }
        }
        if(!actorId) return false;
        auto* a=RE::TESForm::LookupByID(actorId);
        auto* v=RE::TESForm::LookupByID(shipId);
        auto* body=a?a->As<RE::Actor>():nullptr;
        auto* ship=v?v->As<RE::TESObjectREFR>():nullptr;
        if(!body || !ship || body->IsDead() || body->IsDisabled() || body->IsDeleted() ||
            ship->IsDeleted() || !body->parentCell || (!space && body->GetPosition().GetDistance(player->GetPosition())>100.f)) return false;
        if(ARC::Spells::CastMouth(body,ship,dt,pressed,down)){
            Pulse(body,1);
            SWP::ShipEntity::GrantGrowth(ship,SWP::Animal::mouthXp);
        }
        return true;
    }
    void Release(RE::Actor* a)
    {
        std::scoped_lock lock(gate);
        if (a) {inputs.erase(a->GetFormID());history.erase(a->GetFormID());}
    }
    void Pulse(RE::Actor* a,int cmd)
    {
        if (!a) return;
        std::scoped_lock lock(gate);
        auto it=inputs.find(a->GetFormID());
        if (it==inputs.end()) return;
        if (cmd==1) it->second.bite=true;
        if (cmd>=2 && cmd<=7) {
            it->second.pod=cmd==2 && it->second.airborne;
            it->second.perch=std::max(cmd,4);
        }
    }
    bool WhaleStroke(ID ship,RE::NiPoint3& left,RE::NiPoint3& right)
    {
        std::scoped_lock lock(gate);
        for (auto& [id,s]:inputs) if (s.ship==ship && s.airborne && s.flukes) {
            left=s.flukeL;
            right=s.flukeR;
            s.stroke=.45f;
            return true;
        }
        return false;
    }
    TailFrame ShipTail(ID ship)
    {
        std::scoped_lock lock(gate);
        for (auto& [id,s]:inputs) if (s.ship==ship && s.articulated) return s.tail;
        return {};
    }
    std::vector<float> TailPose(RE::Actor* actor)
    {
        std::vector<float> xyz;
        if (!actor) return xyz;
        std::scoped_lock lock(gate);
        if (auto it=inputs.find(actor->GetFormID());it!=inputs.end()) {
            const auto& frame=it->second.tail;
            xyz.reserve(frame.count*3);
            for (int i=0;i<frame.count;++i) {
                const auto& p=frame.centers[i];
                xyz.insert(xyz.end(),{p.x,p.y,p.z});
            }
        }
        return xyz;
    }
    int SetSpineLevel(ID ship,int level)
    {
        std::scoped_lock lock(gate);
        int count=0;
        for (auto& [id,s]:inputs) if (s.ship==ship) {
            s.spineLevel=std::clamp(level,1,kSpineCapacity);
            if (s.articulated) count=s.spineLevel;
        }
        return count;
    }
    void Fire(ID ship)
    {
        std::scoped_lock lock(gate);
        for (auto& [id,s]:inputs) if (s.ship==ship) s.bite=true;
    }
    void KittenSeat(RE::Actor* a,RE::NiPoint3& seat)
    {
        std::scoped_lock lock(gate);
        if (auto it=inputs.find(a->GetFormID());it!=inputs.end()) {
            auto& s=it->second;
            if (s.occupied>0 && s.valid) seat=s.endpoint;
            s.occupied=.3f;
        }
    }
    bool Bound(RE::Actor* a)
    {
        std::scoped_lock lock(gate);
        return a && inputs.contains(a->GetFormID());
    }
    void Tick(float dt)
    {
        // Check unbonded actors too, before a vessel or designer exists.
        static float scanDelay{};
        scanDelay-=dt;
        if(scanDelay<=0.f){
            scanDelay=1.f;
            auto* player=RE::PlayerCharacter::GetSingleton();
            std::vector<RE::NiPointer<RE::NiAVObject>> nearby;
            if(player && player->parentCell){
                const auto p=player->GetPosition();
                player->parentCell->ForEachReferenceInRange(RE::NiPoint3A(p.x,p.y,p.z),100.f,
                    [&](const RE::NiPointer<RE::TESObjectREFR>& ref){
                    auto* a=ref ? ref->As<RE::Actor>() : nullptr;
                    if(a && !a->IsDead() && !a->IsDisabled()){
                        const auto lock=a->loadedData.LockRead();
                        if(auto* data=*lock;data && data->data3D && data->data3D->name.c_str() &&
                            std::string_view(data->data3D->name.c_str()).starts_with("Living"))
                            nearby.push_back(data->data3D);
                    }
                    return RE::BSContainer::ForEachResult::kContinue;
                });
            }
            for(auto& root:nearby)repairRig(root.get());

        }
        std::unordered_map<ID,Signal> requests;
        {
            std::scoped_lock lock(gate);
            if (inputs.empty() && bodies.empty() && !flight.state) return;
            requests=inputs;
            for (auto& [id,s]:inputs) {
                s.bite=false;
                s.stroke=std::max(0.f,s.stroke-dt);
                s.fresh=std::max(0.f,s.fresh-dt);
                s.feeding=std::max(0.f,s.feeding-dt);
                s.occupied=std::max(0.f,s.occupied-dt);
                if (!s.airborne || s.occupied<=0) s.pod=false;
            }
        }
        for (auto it=bodies.begin();it!=bodies.end();) {
            if (requests.contains(it->first)) { ++it; continue; }
            for (auto& entry:it->second.joints) {
                auto& j=entry.second;
                if(it->second.species=="Shark" && (entry.first=="Cabin_Deck" || entry.first.starts_with("View_Front"))){
                    if(entry.first=="Cabin_Deck" || entry.first.starts_with("View_Front_Inner"))j.node->flags|=1ull;
                    else j.node->flags&=~1ull;
                }
                j.node->local=j.rest;
            }
            it=bodies.erase(it);
        }
        bool cockpit=false;
        RE::Actor* pilotBody=nullptr;
        RE::TESObjectREFR* pilotShip=nullptr;
        for (const auto& [id,s]:requests) {
            auto* f=RE::TESForm::LookupByID(id);
            auto* g=RE::TESForm::LookupByID(s.ship);
            auto* a=f ? f->As<RE::Actor>() : nullptr;
            auto* ship=g ? g->As<RE::TESObjectREFR>() : nullptr;
            if (!a || !ship || a->IsDead() || a->IsDisabled() || ship->IsDeleted()) {
                bodies.erase(id);
                std::scoped_lock lock(gate);history.erase(id);
                continue;
            }
            RE::NiPointer<RE::NiAVObject> root;
            {
                const auto lock=a->loadedData.LockRead();
                if (auto* data=*lock) root=data->data3D;
            }
            if (!root) { bodies.erase(id); std::scoped_lock lock(gate);history.erase(id);continue; }
            auto& b=bodies[id];
            if (b.root.get()!=root.get()) {
                b=Body{};
                b.root=root;
                {std::scoped_lock lock(gate);history.erase(id);}
                scan(b,root.get(),0);
                std::sort(b.skin.begin(),b.skin.end());
                for (int i=1;i<kSpineCapacity;++i) {
                    auto link=b.joints.find(std::string(i<10 ? "Vertebra_0" : "Vertebra_")+std::to_string(i));
                    if (link==b.joints.end()) break;
                    b.spine.push_back(&link->second);
                }
            }
            if(b.rigRoot && !repairRig(b.rigRoot.get())){
                bodies.erase(id);
                std::scoped_lock lock(gate);
                history.erase(id);
                continue;
            }
            drive(b,a,ship,s,dt);
            const auto now=std::chrono::steady_clock::now();
            if(s.surface && s.helmUntil>now && s.chaseUntil==std::chrono::steady_clock::time_point{} &&
               flight.body==id)cockpit=true;
            if(s.surface && s.chaseUntil>now && (s.helmUntil>now || flight.body==id) && b.rigRoot){
                pilotBody=a;
                pilotShip=ship;
            }
        }
        surfaceView(pilotBody,pilotShip,cockpit);
    }
    void Reset()
    {
        ARC::Spells::CancelMouth();
        surfaceView(nullptr,nullptr);
        std::scoped_lock lock(gate);
        inputs.clear();history.clear();chaseView={};
        bodies.clear();
    }
}
