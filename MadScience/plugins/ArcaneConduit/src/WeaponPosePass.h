#pragma once
#include "WeaponVisibility.h"
#include "RE/N/NiUpdateData.h"
#include <chrono>
#include "RE/N/NiAVObject.h"
#include "RE/N/NiNode.h"
#include <array>
#include <atomic>
#include <mutex>
#include <utility>

namespace ARC::WeaponVisibility {
// The camera may overwrite the hand pose after gameplay. Publish only the
// current drawn attachment, never the player, and never tick combat here.
struct StrokePose {
    std::array<RE::NiPointer<RE::NiAVObject>,4> joints{};
    std::array<RE::NiMatrix3,4> rotations{};
    RE::NiPoint3 grip{};
};
struct PendingPose {
    RE::NiPointer<RE::NiAVObject> hand,part;
    std::chrono::steady_clock::time_point published{};
    bool segmented{},view{};
    StrokePose stroke{};
};
// Camera and gameplay callbacks can run on different threads. Exchange
// references only. Never update the scene graph or destroy a retained node
// while holding the mailbox lock.
inline std::mutex poseLock;
inline std::array<PendingPose,4> poses{};
inline bool attached(RE::NiAVObject* root,RE::NiAVObject* wanted,unsigned depth=0) {
    if(!root || depth>=6) return false;
    auto* node=root->GetAsNiNode();
    if(!node) return false;
    for(auto& child:node->Children()) {
        if(!child || child->parent!=node) continue;
        if(child.get()==wanted) return true;
        auto key=std::string_view(child->name.c_str()?child->name.c_str():"");
        if(mount(key) &&
            attached(child.get(),wanted,depth+1)) return true;
    }
    return false;
}
inline void apply(const PendingPose& slot,void (*update)(RE::NiAVObject*),bool camera) {
        auto* socket=slot.hand.get();
        auto* part=slot.part.get();
        if(!socket || !socket->parent || !part || !part->parent) return;
        if(camera && !attached(socket,part)) return;
        auto* top=part;
        unsigned depth=0;
        while(top->parent && top->parent!=socket && ++depth<=6) top=top->parent;
        if(top->parent!=socket || depth>6) return;
        auto name=[](auto* p)->std::string_view{return p->name.c_str()?p->name.c_str():"";};
        if(top!=part && !mount(name(top))) {
            static thread_local unsigned rejected{};
            if(!camera && rejected++<6)
                REX::INFO("[WeaponPose] rejected mount={} part={} view={}",name(top),name(part),slot.view);
            return;
        }
        bool valid=false;
        recover(socket,part,true,[](auto*){},&valid);
        if(!valid) return;
        const auto& bones=slot.stroke.joints;
        if(camera && slot.segmented && bones[1]) {
            // Replay only this frame's connected arm on its original chest.
            const unsigned first=bones[0]?0:1;
            auto* parent=socket->parent;
            for(unsigned i=first;i<4;++i) {
                if(!bones[i] || bones[i]->parent!=parent) return;
                parent=bones[i]->GetAsNiNode();
                if(!parent) return;
            }
            const float drift=(socket->local.translate-slot.stroke.grip).Length();
            RE::NiUpdateData data{};
            for(unsigned i=first;i<4;++i) {
                bones[i]->local.rotate=slot.stroke.rotations[i];
                (void)bones[i]->UpdateWorldData(&data);
            }
            socket->local.translate=slot.stroke.grip;
            update(bones[first].get());
            (void)socket->UpdateWorldData(&data);
            update(socket);
            static std::atomic<unsigned> samples{};
            if(samples.fetch_add(1)<12)
                REX::INFO("[WhipCamera] view={} gripCorrection={:.3f}",slot.view,drift);
        }
        // Only an active draw with a verified grip/frame may clear the hand
        // socket's own cull flag. Never unhide a player or camera ancestor.
        socket->flags &= ~std::uint64_t{1};
        if(slot.segmented || name(part)=="ArcStock_frame") {
            auto* group=slot.segmented ? static_cast<RE::NiAVObject*>(part->parent) : part;
            if(auto* n=group->GetAsNiNode()) for(auto& child:n->Children())
                if(child && liveLeaf(name(child.get()),child->local.scale,slot.segmented)) child->flags &= ~std::uint64_t{1};
        }
        // Update just the attached weapon. Segments can be direct geometry
        // children of Weapon; in that case propagate the whole posed chain.
        auto* root=slot.segmented && top==part ? socket : top;
        // A frame with valid aggregate bounds can still have stale geometry.
        update(root);
        static thread_local unsigned reports[8]{};
        if(reports[4u*camera+2u*slot.segmented+slot.view]++<3) {
            REX::INFO("[WeaponPose] camera={} view={} {} socketScale={} world={} radius={} hidden={}",
                camera,slot.view,name(part),socket->world.scale,part->world.scale,part->worldBound.radius,bool(part->flags&1));
        }
}
inline void publish(RE::NiAVObject* hand,RE::NiAVObject* part,bool left,bool view,bool segmented,StrokePose stroke={}) {
    if(!hand || !part) return;
    PendingPose slot{RE::NiPointer<RE::NiAVObject>(hand), RE::NiPointer<RE::NiAVObject>(part),
        std::chrono::steady_clock::now(),segmented,view,std::move(stroke)};
    // Gameplay can follow the camera pass. Always commit visibility here too.
    apply(slot,[](RE::NiAVObject* root){
        RE::NiUpdateData data{};
        (void)root->UpdateWorldData(&data);
        (void)root->UpdateTransformAndBounds(&data);
    },false);
    std::scoped_lock lock(poseLock);
    std::swap(poses[2u*left+view],slot);
}
inline void finish(void (*update)(RE::NiAVObject*),bool drawn) {
    decltype(poses) batch{};
    {
        std::scoped_lock lock(poseLock);
        batch.swap(poses);
    }
    const auto now=std::chrono::steady_clock::now();
    static thread_local unsigned calls{},received{};
    if(calls++<2) REX::INFO("[WeaponCamera] callback drawn={}",drawn);
    for(auto& pending:batch) {
        if(!pending.hand) continue;
        const auto age=now-pending.published;
        if(received++<6) REX::INFO("[WeaponCamera] view={} drawn={} age_ms={}",
            pending.view,drawn,std::chrono::duration_cast<std::chrono::milliseconds>(age).count());
        if(drawn && age<=std::chrono::milliseconds(65))
            apply(pending,update,true);
    }
}
}
