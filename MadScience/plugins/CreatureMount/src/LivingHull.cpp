#include "LivingHull.h"
#include "Mount.h"
#include "RE/A/Actor.h"
#include "RE/N/NiNode.h"
#include "RE/N/NiAVObject.h"
#include "RE/N/NiUpdateData.h"
#include "RE/N/NiMatrix3.h"
#include "RE/P/PlayerCamera.h"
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
        struct Signal {
            ID ship{};
            bool airborne{}, pod{}, bite{};
            int perch{5};
            float occupied{};
            RE::NiPoint3 endpoint{};
            bool valid{};
        };
        // VM callbacks only enqueue state. All graph access runs on the main thread.
        std::mutex gate;
        std::unordered_map<ID,Signal> inputs;
        struct Joint {
            RE::NiPointer<RE::NiAVObject> node;
            RE::NiTransform rest;
        };
        struct Body {
            RE::NiPointer<RE::NiAVObject> root;
            std::unordered_map<std::string,Joint> joints;
            RE::NiPoint3 last{};
            float line{}, yaw{},phase{},bank{},speed{},jaw{},open{};
            bool sampled{};
        };
        std::unordered_map<ID,Body> bodies;
        void scan(Body& b,RE::NiAVObject* node,int depth)
        {
            if (!node || depth>48) return;
            const char* raw=node->name.c_str();
            if (raw) {
                const std::string name(raw);
                if (name.starts_with("Cord_") || name.starts_with("Tail_") || name.starts_with("Fin_Pectoral_") ||
                    name.starts_with("Pod_Petal_") || name=="Jaw" || name=="Head" ||
                    name=="Mount_PilotSeat" || name=="View_Front" || name=="View_Front_Inner") {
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
        void drive(Body& b, RE::Actor* actor, RE::TESObjectREFR* ship, Signal s, float dt)
        {
            const auto p=ship->GetPosition();
            const auto yaw=ship->GetAngleZ();
            const float distance=p.GetDistance(b.last);
            const float turn=std::remainder(yaw-b.yaw,6.2831853f);
            const bool sample=s.airborne && b.sampled && distance<100.f && dt>.0001f;
            const float blend=1.f-std::exp(-6.f*dt);
            b.speed+=blend*((sample ? std::clamp(distance/(dt*35.f),0.f,1.f):0.f)-b.speed);
            b.bank+=blend*((sample ? std::clamp(turn/dt,-1.f,1.f):0.f)-b.bank);
            b.phase=std::fmod(b.phase+dt*(1.7f+4.f*b.speed),6.2831853f);
            b.sampled=true; b.last=p; b.yaw=yaw;
            b.jaw=s.bite ? 1.f : std::max(0.f,b.jaw-dt*3.f);
            tether(b,actor,s,std::clamp(dt,0.f,.1f));
            bool inside=false;
            const auto seat=b.joints.find("Mount_PilotSeat");
            auto* cam=RE::PlayerCamera::GetSingleton();
            if (s.airborne && cam && cam->cameraRoot && seat!=b.joints.end()) {
                inside=cam->cameraRoot->world.translate.GetSquaredDistance(
                    seat->second.node->world.translate)<6.25f;
            }
            for (auto& [name,j]:b.joints) {
                if (name=="Mount_PilotSeat" || name.starts_with("Cord_")) continue;
                auto t=j.rest;
                float z=0.f;
                if (name.starts_with("Tail_")) {
                    const float index=static_cast<float>(name.back()-'0');
                    z=(.015f+.09f*b.speed)*std::sin(b.phase-.52f*index)-.045f*b.bank;
                } else if (name.starts_with("Fin_Pectoral_")) {
                    z=(name.starts_with("Fin_Pectoral_L") ? 1.f:-1.f)*
                        (.14f*b.bank+.05f*b.speed*std::sin(b.phase));
                } else if (name=="Head") z=.08f*b.bank;
                else if (name=="Jaw") z=-.31f*b.jaw-.01f*std::sin(.6f*b.phase);
                else if (name.starts_with("Pod_Petal_")) {
                    const float u=b.open*b.open*(3.f-2.f*b.open);
                    const float a=.55850536f*u;
                    const float c=std::cos(a),sn=std::sin(a);
                    t.rotate=t.rotate*RE::NiMatrix3(c,0,sn,0,0,1,0,0,-sn,0,c,0);
                    t.scale*=1.f-.48f*u;
                } else if (name=="View_Front" || name=="View_Front_Inner") {
                    if ((name=="View_Front")==inside) t.scale=.0001f;
                }
                if (z!=0.f) {
                    const float c=std::cos(z),sn=std::sin(z);
                    t.rotate=t.rotate*RE::NiMatrix3(c,-sn,0,0,sn,c,0,0,0,0,1,0);
                }
                j.node->local=t;
                refresh(j.node.get());
            }
            actor->Set3DUpdateFlag(1u);
        }
    }
    void Track(RE::Actor* a,RE::TESObjectREFR* ship,bool flying)
    {
        if (!a || !ship || a==ship || a==RE::PlayerCharacter::GetSingleton()) return;
        std::scoped_lock lock(gate);
        auto& r=inputs[a->GetFormID()];
        r.ship=ship->GetFormID(); r.airborne=flying;
    }
    void Release(RE::Actor* a)
    {
        std::scoped_lock lock(gate);
        if (a) inputs.erase(a->GetFormID());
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
        std::unordered_map<ID,Signal> requests;
        {
            std::scoped_lock lock(gate);
            if (inputs.empty() && bodies.empty()) return;
            requests=inputs;
            for (auto& [id,s]:inputs) {
                s.bite=false;
                s.occupied=std::max(0.f,s.occupied-dt);
                if (!s.airborne || s.occupied<=0) s.pod=false;
            }
        }
        for (auto it=bodies.begin();it!=bodies.end();) {
            if (requests.contains(it->first)) { ++it; continue; }
            for (auto& entry:it->second.joints) {
                auto& j=entry.second;
                j.node->local=j.rest;
            }
            it=bodies.erase(it);
        }
        for (const auto& [id,s]:requests) {
            auto* f=RE::TESForm::LookupByID(id);
            auto* g=RE::TESForm::LookupByID(s.ship);
            auto* a=f ? f->As<RE::Actor>() : nullptr;
            auto* ship=g ? g->As<RE::TESObjectREFR>() : nullptr;
            if (!a || !ship || a->IsDead() || a->IsDisabled() || ship->IsDeleted()) {
                bodies.erase(id);
                continue;
            }
            RE::NiPointer<RE::NiAVObject> root;
            {
                const auto lock=a->loadedData.LockRead();
                if (auto* data=*lock) root=data->data3D;
            }
            if (!root) { bodies.erase(id); continue; }
            auto& b=bodies[id];
            if (b.root.get()!=root.get()) {
                b=Body{};
                b.root=root;
                scan(b,root.get(),0);
            }
            drive(b,a,ship,s,dt);
        }
    }
    void Reset()
    {
        std::scoped_lock lock(gate);
        inputs.clear();
        bodies.clear();
    }
}
