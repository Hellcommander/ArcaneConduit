// Pose both render skeletons from the same stroke clock. Only the world
// skeleton feeds collision. Leave the supporting hand and finger tracks alone.
namespace WhipArm {
    #include "ArmSolve.inl"
    struct Pose {
        Bone clavicle, upper, lower, wrist;
        V drive{};
        WeaponVisibility::StrokePose snapshot(Obj* hand) const {
            if(!socket || hand!=socket.get()) return {};
            return {{clavicle.node,upper.node,lower.node,wrist.node},
                    {clavicle.applied,upper.applied,lower.applied,wrist.applied},applied};
        }
        RE::NiPointer<Obj> socket;
        V original{}, applied{};
        void release() {
            if(socket && socket->local.translate==applied)
                socket->local.translate=original;
            socket=nullptr;
            clavicle.Read(); upper.Read(); lower.Read(); wrist.Read();
            clavicle={}; upper={}; lower={}; wrist={}; drive={};
        }
        void apply(Obj* root, RE::Actor* actor, bool view) {
            const auto& w=aw::state;
            if(!root || !w.move || w.guard || w.stowed || w.special || w.rig!=&aw::profiles[0]) return;
            upper.Bind(root,"R_Biceps");
            lower.Bind(root,"R_Forearm");
            wrist.Bind(root,"R_Wrist");
            if(!upper.node || !lower.node || !wrist.node || !upper.node->parent ||
                lower.node->parent!=upper.node.get() || wrist.node->parent!=lower.node.get()) return;
            upper.Read(); lower.Read(); wrist.Read();
            const float yaw=actor->GetAngleZ(), pitch=actor->GetAngleX();
            const V flat{std::sin(yaw),std::cos(yaw),0}, right{flat.y,-flat.x,0}, up{0,0,1};
            const V forward=flat*std::cos(pitch)-up*std::sin(pitch);
            const V normal=flat*std::sin(pitch)+up*std::cos(pitch);
            const float t=w.age/std::max(.01f,w.startup);
            const float weight=aw::ramp(t/.42f)*aw::ramp((w.duration-w.age)/.14f);
            const float snap=aw::ramp((t-.50f)/.54f);
            const auto path=w.sample(.35f,w.age);
            const bool overhead=w.move==aw::crack || w.move==aw::hook;
            // One broad arm arc per pass. The faster oscillations in the
            // segment curve are for the tail, not the shoulder.
            const float pass=w.move==aw::reap ? snap-aw::ramp((w.age/w.duration-.53f)/.21f):snap;
            const float side=overhead?std::lerp(.15f,-.11f,snap):
                std::lerp(.32f,-.38f,w.move==aw::slash?1.f-pass:pass);
            const float height=w.move==aw::crack?std::lerp(.38f,-.18f,snap):
                w.move==aw::hook?std::lerp(-.32f,.37f,snap):path.lift*.40f-.10f;
            RE::NiUpdateData update{};
            clavicle.Bind(root,"R_Clavicle");
            if(clavicle.node && clavicle.node.get()==upper.node->parent && clavicle.node->parent) {
                // Bind restores the old node. Sample the newly bound clavicle
                // before composing the shoulder turn with its animated pose.
                clavicle.Read();
                const auto chest=clavicle.node->parent->world.rotate;
                const float scale=weight*(view?.38f:.78f);
                const auto turn=Rotation(up,scale*(.60f*side-.14f*snap))*Rotation(forward,scale*.65f*height);
                clavicle.Write(chest.Transpose()*turn*chest*clavicle.base);
                (void)clavicle.node->UpdateWorldData(&update);
            } else clavicle={};
            const auto& frame=upper.node->parent->world;
            const auto parent=frame.rotate;
            const auto shoulder=parent*upper.base;
            const auto forearm=shoulder*lower.base;
            const V elbow=shoulder*(lower.node->local.translate*upper.node->world.scale);
            const V hand=elbow+forearm*(wrist.node->local.translate*lower.node->world.scale);
            // Keep the camera hand forward of the near plane during windup.
            // The world arm retains the full backswing and drives contact.
            V target=view ?
                forward*std::lerp(.41f,.56f,snap)+right*(side*.54f-.035f)
                    +normal*std::clamp(.58f*height+.045f,-.065f,.155f) :
                forward*std::lerp(.23f,.48f,snap)+right*side+normal*height;
            const V origin=frame.translate+parent*(upper.node->local.translate*frame.scale);
            // A full-body clip can rotate the shoulder out of the view.
            // Follow the rendered camera through head bob and recoil instead.
            bool framed=false;
            if(view) {
                auto* cam=RE::PlayerCamera::GetSingleton();
                if(cam && cam->cameraRoot && cam->IsInFirstPerson()) {
                    const auto& eye=cam->cameraRoot->world;
                    const V goal=eye.translate-origin+eye.rotate*V{
                        std::clamp(.115f+.32f*side,.025f,.185f),
                        std::lerp(.39f,.48f,snap),
                        std::clamp(-.09f+.21f*height,-.13f,-.035f)};
                    if(finite(goal) && goal.Length()>.12f && goal.Length()<.9f) {
                        target=goal;
                        framed=true;
                    }
                }
            }
            V bend,end;
            if(!Solve(elbow,hand,hand+(target-hand)*weight,right-normal,bend,end)) return;
            // The vanilla arm can roll through a straight elbow. Stabilize
            // the bend in the player's outward/downward plane at full weight.
            V ray=end;
            (void)ray.Unitize();
            const V along=ray*ray.Dot(bend);
            V outward=right-normal;
            outward=outward-ray*ray.Dot(outward);
            if(outward.Unitize()>.01f) {
                const auto radius=(bend-along).Length();
                V pole=(bend-along)*(1-weight)+outward*(weight*radius);
                if(pole.Unitize()>.001f) bend=along+pole*radius;
            }
            const auto arm=Swing(elbow,bend)*shoulder;
            const auto fore=Swing(hand-elbow,end-bend)*forearm;
            upper.Write(parent.Transpose()*arm);
            lower.Write(arm.Transpose()*fore);
            const float flex=overhead?(w.move==aw::hook?1.f:-1.f)*std::lerp(.42f,-.38f,snap):.46f*path.sweep;
            const auto hinge=Rotation(overhead?right:normal,weight*flex);
            wrist.Write(fore.Transpose()*hinge*fore*wrist.base);
            drive=hinge*(end-bend);
            (void)drive.Unitize();
            for(auto* joint:{upper.node.get(),lower.node.get(),wrist.node.get()})
                (void)joint->UpdateWorldData(&update);
            // Weapon is a sibling under C_Chest on both rigs. Transfer the
            // wrist delta to it, retaining the equipped weapon's grip offset.
            auto* mountNode=root->GetObjectByName(RE::BSFixedString{"Weapon"});
            if(!mountNode || !mountNode->parent ||
               mountNode->parent!=root->GetObjectByName(RE::BSFixedString{"C_Chest"})) return;
            const auto& chest=mountNode->parent->world;
            if(!(chest.scale>.001f)) return;
            original=mountNode->local.translate;
            const V mount=chest.translate+chest.rotate*(original*chest.scale);
            const V offset=mount-origin-hand;
            // A hidden world rig may park the Weapon socket at the hip.
            // Blend it into the grasp instead of propagating the parked offset.
            const V grasp=offset.Length()<.16f ? offset*(1-weight)+forward*(.075f*weight) : forward*.075f;
            // World bone caches can still contain the previous animation graph
            // sample here. Use the solved wrist in the same frame as the grip.
            const V wanted=origin+end+hinge*grasp;
            const V move=wanted-mount;
            if(!finite(move) || move.Length()>1.6f) return;
            applied=original+chest.rotate.Transpose()*move*(weight/chest.scale);
            socket=RE::NiPointer<Obj>{mountNode};
            socket->local.translate=applied;
            if(weight>.85f && lastView!=w.sequence) {
                lastView=w.sequence;
                REX::INFO("[WhipView] view={} framed={} sequence={} reach={:.3f} clavicle={} shift={:.3f}",view,framed,w.sequence,end.Length(),clavicle.dirty,move.Length());
            }
            // Keep the animated mount axes. The segment solver already
            // rotates every articulated surface into its stroke plane.
            (void)socket->UpdateWorldData(&update);
            (void)socket->UpdateTransformAndBounds(&update);
        }
        std::uint64_t lastView{},diagnosed{};
        void trace(bool view) {
            const auto& w=aw::state;
            if(w.age<w.startup*.75f || diagnosed==w.sequence) return;
            diagnosed=w.sequence;
            auto name=[](Obj* n){return n && n->name.c_str()?n->name.c_str():"-";};
            REX::INFO("[WhipSolve] view={} sequence={} shoulder={} parent={} solved={} mounted={}",
                view,w.sequence,name(upper.node?upper.node->parent:nullptr),
                name(clavicle.node?clavicle.node->parent:nullptr),wrist.dirty,bool(socket));
        }
    };
    Pose body, camera;
    void clear() {body.release(); camera.release();}
}
