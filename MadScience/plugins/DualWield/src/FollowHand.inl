        namespace Attach = CombatShields::Attachment;
        using MountFrame = Attach::Frame;
        using MountVec = CombatShields::Bash::V;

        // No scene node or bind is retained across callbacks.
        MountFrame ReadMount(const RE::NiTransform& t)
        {
            using CombatShields::Motion::worldAxis;
            return {{t.translate.x,t.translate.y,t.translate.z},worldAxis(t.rotate,0),
                worldAxis(t.rotate,1),worldAxis(t.rotate,2),t.scale};
        }

        void WriteMount(RE::NiAVObject* node,const MountFrame& local,bool resize=false)
        {
            node->local.translate={local.origin.x,local.origin.y,local.origin.z};
            int i=0;
            for(auto v:{local.x,local.y,local.z}) {
                E(node->local.rotate,i,0)=v.x;
                E(node->local.rotate,i,1)=v.y;
                E(node->local.rotate,i,2)=v.z;
                ++i;
            }
            if(resize) node->local.scale=local.scale;
            GameUpdate(node);
        }

        bool MountTrace()
        {
            static const bool enabled=SFCF::Ini::FromPluginModule("MadScience.ini")
                .GetUInt("DualWield","bTraceShieldMount",0)!=0;
            return enabled;
        }

        bool MissingMount(const char* name)
        {
            static unsigned warnings{};
            if(MountTrace() && warnings<24) {
                ++warnings;
                REX::WARN("[ShieldMount] frame={} view=first missing or invalid {}",
                    SFCF::MainThread::FrameStamp(),name);
            }
            return false;
        }

        bool InBranch(RE::NiAVObject* node,RE::NiAVObject* ancestor)
        {
            for(int depth=0;node && depth<96;++depth,node=node->parent)
                if(node==ancestor) return true;
            return false;
        }

        // Use the same hide bit as the socket and body checks. Reject a
        // hidden intermediate before the primary pass poses the arm.
        bool MountPathVisible(RE::NiAVObject* body,RE::NiAVObject* slot,RE::NiAVObject* root)
        {
            bool passedSlot=false;
            for(int depth=0;body && depth<96;++depth,body=body->parent) {
                if(body->flags&1) return false;
                if(body==slot) passedSlot=true;
                if(body==root) return passedSlot;
            }
            return false;
        }

        bool FirstView()
        {
            auto* cam=RE::PlayerCamera::GetSingleton();
            return cam && (cam->IsInFirstPerson() || cam->QCameraEquals(RE::CameraState::kIronSights));
        }

        // Both skeletons must align the body itself, including any authored
        // rotation/translation below WeaponLeft. Never reuse a corrected world pose.
        bool BodyBind(RE::NiAVObject* body,RE::NiAVObject* slot,MountFrame& bind)
        {
            bind=MountFrame{};
            auto* child=body;
            for(unsigned depth=0;child && child!=slot && depth<12;++depth) {
                if(child->flags&1) return false;
                const auto local=ReadMount(child->local);
                if(!local.valid()) return false;
                bind=local.child(bind);
                child=child->parent;
            }
            return child==slot && bind.valid();
        }

        // Save only rotations, never owning a scene object. On release, look up
        // fresh nodes and undo only values the animation graph has not replaced.
        struct GripRotation {
            const char* name{};
            std::uintptr_t identity{};
            RE::NiMatrix3 prior{},written{};
        };
        struct GripOverlay {
            GripRotation joints[19]{};
            void remember(int i,const char* label,RE::NiAVObject* bone) {
                auto& entry=joints[i];
                const auto id=reinterpret_cast<std::uintptr_t>(bone);
                if(entry.identity!=id || !(bone->local.rotate==entry.written))
                    entry={label,id,bone->local.rotate,{}};
            }
            void release(RE::NiAVObject* root) {
                auto* wrist=Find(root,"L_Wrist");
                bool dirty=false;
                for(auto& entry:joints) {
                    if(!entry.name) continue;
                    auto* bone=std::string_view(entry.name)=="L_Wrist" ? wrist : Find(root,entry.name);
                    if(bone && reinterpret_cast<std::uintptr_t>(bone)==entry.identity && bone->local.rotate==entry.written) {
                        bone->local.rotate=entry.prior;
                        dirty=true;
                    }
                    entry={};
                }
                if(dirty && wrist) {
                    auto* upper=Find(root,"L_Biceps");
                    GameUpdate(upper ? upper : wrist);
                }
            }
        };
        GripOverlay shieldHands[2];
        // Apply only to the live left wrist of this shield. No retained bones,
        // translations, incremental curl or writes to the weapon hand.
        void CloseShieldHand(RE::NiAVObject* body,RE::NiAVObject* wrist,bool first)
        {
            using namespace CombatShields::Motion;
            auto* handle=Find(body,"CS770_GripPalm");
            if(!shieldRequest.load() || !handle || !InBranch(handle,body) || (handle->flags&1)) return;
            const auto bar=ReadMount(handle->world);
            if(!bar.valid() || !(bar.scale>.5f && bar.scale<1.6f)) return;
            const auto hand=ReadMount(wrist->world);
            if(!hand.valid() || (hand.origin-bar.origin).norm2()>.18f*.18f*bar.scale*bar.scale) return;
            auto& overlay=shieldHands[first];
            auto pose=[&](int i,const char* label,RE::NiAVObject* bone,V direction,V side) {
                if(!(direction.norm2()>.5f)) return false;
                auto local=ReadMount(bone->local);
                auto parent=ReadMount(bone->parent->world);
                if(!parent.valid()) return false;
                local.x=parent.inverse(unit(direction));
                local.z=unit(cross(local.x,parent.inverse(side)));
                local.y=cross(local.z,local.x);
                if(!local.valid()) return false;
                overlay.remember(i,label,bone);
                WriteMount(bone,local);
                overlay.joints[i].written=bone->local.rotate;
                return true;
            };
            auto digit=[&](int i,const char* a,const char* b,const char* c,float pad,bool thumb=false) {
                auto* base=Find(wrist,a);
                auto* mid=base ? Find(base,b) : nullptr;
                auto* tip=mid ? Find(mid,c) : nullptr;
                if(!tip || !base->parent || mid->parent!=base || tip->parent!=mid) return false;
                const V down=bar.z*(-1.f);
                if(thumb) {
                    // Oppose the fingers on the rear of the bar, above the index.
                    const V aim=bar.point({.021f,-.028f,.033f})-ReadMount(base->world).origin;
                    if(!pose(i,a,base,unit(aim),bar.z)) return false;
                } else if(!pose(i,a,base,Attach::fingerTangent(bar,ReadMount(base->world).origin,pad),down)) return false;
                if(!pose(i+1,b,mid,Attach::fingerTangent(bar,ReadMount(mid->world).origin,pad,thumb),thumb?bar.z:down)) return false;
                return pose(i+2,c,tip,Attach::fingerTangent(bar,ReadMount(tip->world).origin,pad-.001f,thumb),thumb?bar.z:down);
            };
            // The knife graph also curls L_Cup. Return the pinky metacarpal
            // to the common FP/TP bind axes before solving its phalanges.
            if(auto* cup=Find(wrist,"L_Cup"); cup && cup->parent==wrist) {
                auto rest=ReadMount(cup->local);
                rest.x={.966259f,.2542234f,-.0414003f};
                rest.y={-.2575081f,.9570478f,-.1332257f};
                rest.z={.005753f,.1393914f,.9902207f};
                overlay.remember(17,"L_Cup",cup);
                WriteMount(cup,rest);
                overlay.joints[17].written=cup->local.rotate;
            }
            unsigned mask=0;
            if(digit(0,"L_Index","L_Index1","L_Index2",.010f)) mask|=1;
            if(digit(3,"L_Middle","L_Middle1","L_Middle2",.0106f)) mask|=2;
            if(digit(6,"L_Ring","L_Ring1","L_Ring2",.0087f)) mask|=4;
            if(digit(9,"L_Pinky","L_Pinky1","L_Pinky2",.0125f)) mask|=8;
            if(digit(12,"L_Thumb","L_Thumb1","L_Thumb2",.0088f,true)) mask|=16;
            static thread_local unsigned previous[2]{~0u,~0u};
            if(previous[first]!=mask) {
                previous[first]=mask;
                REX::INFO("[ShieldGrip] first={} CS770_GripPalm digits={}/31",first,mask);
            }
        }

        bool FollowHand(RE::NiAVObject* root,bool late,int site,float lift)
        {
            using namespace CombatShields::Motion;
            if(!root || !shieldRequest.load() || (root->flags&1)) return false;
            auto* chest=Find(root,"C_Chest");
            if(!chest || !InBranch(chest,root)) return MissingMount("C_Chest");
            auto* slot=Find(root,"WeaponLeft");
            if(!slot || !slot->parent || !InBranch(slot,root)) return MissingMount("WeaponLeft");
            auto* body=Find(slot,"CS770_Body");
            if(!body) return MissingMount("CS770_Body");
            if(!MountPathVisible(body,slot,root)) return false;
            auto* fore=Find(chest,"L_Forearm");
            if(!fore || !InBranch(fore,chest) || InBranch(slot,fore)) return MissingMount("L_Forearm");
            auto* wrist=Find(fore,"L_Wrist");
            if(!wrist || wrist->parent!=fore) return MissingMount("L_Wrist");
            auto point=[](RE::NiAVObject* n){return ReadMount(n->world).origin;};
            V average{};
            for(auto name:{"L_Index","L_Middle","L_Ring"}) {
                auto* bone=Find(wrist,name);
                if(!bone || !InBranch(bone,wrist)) return MissingMount(name);
                average=average+point(bone)*(1.f/3.f);
            }
            auto* cuff=Find(body,"CS770_Cuff");
            auto* strut=Find(body,"CS770_Strut");
            if(!cuff || cuff->parent!=body) return MissingMount("CS770_Cuff");
            if(!strut || strut->parent!=body) return MissingMount("CS770_Strut");
            auto hand=ReadMount(wrist->world);
            const auto parent=ReadMount(slot->parent->world);
            const float scale=chest->world.scale;
            if(!hand.valid() || !parent.valid() || !(scale>.5f && scale<1.6f))
                return MissingMount("wrist or parent transform");
            const float span=(average-hand.origin).norm2()/(scale*scale);
            if(!(span>.0025f && span<.0169f)) return MissingMount("knuckle span");
            MountFrame bind{};
            if(!BodyBind(body,slot,bind)) return MissingMount("WeaponLeft to CS770_Body");
            auto* camera=RE::PlayerCamera::GetSingleton();
            const auto foreWorld=ReadMount(fore->world);
            const bool upright=camera && camera->cameraRoot && foreWorld.valid() &&
                Attach::upright(hand,average,ReadMount(camera->cameraRoot->world),lift);
            auto palm=Attach::grip(hand,average,scale);
            auto target=upright ? palm : Attach::hingePlate(palm,lift);
            target.scale=parent.scale*slot->local.scale*bind.scale;
            if(!target.valid()) return MissingMount("grip frame");
            MountFrame foreLocal{},wristLocal{};
            if(upright) {
                wristLocal=foreWorld.relative(hand);
                if(!wristLocal.valid()) return MissingMount("upright wrist");
            }
            bool adjust=false;
            if(!late && lift>0 && fore->parent && !InBranch(slot,fore->parent)) {
                auto* cam=RE::PlayerCamera::GetSingleton();
                auto next=ReadMount(fore->world);
                const auto upper=ReadMount(fore->parent->world);
                if(cam && cam->cameraRoot && upper.valid() &&
                    Attach::sightForearm(next,hand.origin,target,ReadMount(cam->cameraRoot->world),lift,upright)) {
                    const auto tip=ReadMount(wrist->local).origin;
                    const auto shift=next.point(tip)-hand.origin;
                    if(shift.norm2()<.25f*scale*.25f*scale) {
                        auto held=hand;
                        held.origin=held.origin+shift;
                        const auto nextFore=upper.relative(next);
                        const auto nextWrist=next.relative(held);
                        if(nextFore.valid() && nextWrist.valid()) {
                            foreLocal=nextFore;
                            wristLocal=nextWrist;
                            adjust=true;
                            hand=held;
                            target.origin=target.origin+shift;
                            palm.origin=palm.origin+shift;
                        }
                    }
                }
            }
            const auto slotPose=Attach::slotLocal(parent,bind,target,slot->local.scale);
            const auto fit=Attach::fittings(target,hand.origin,point(fore));
            if(!slotPose.valid() || !fit.valid()) return MissingMount("attachment length");
            auto trace=[&](const char* phase) {
                if(!MountTrace()) return;
                static unsigned samples{};
                static float worstGrip{},worstCuff{};
                // Allow the opt-in trace to cover draw, carry, block and release.
                if(samples>=12000) return;
                ++samples;
                const auto actual=point(body), band=point(cuff), start=point(strut);
                const auto endPoint=ReadMount(strut->world).point({.18f,0,0});
                auto mm=[](V d){return 1000.f*std::sqrt(d.norm2());};
                const auto g=mm(actual-target.origin),c=mm(band-fit.cuff);
                worstGrip=std::max(worstGrip,g);worstCuff=std::max(worstCuff,c);
                auto xyz=[](V p){return std::format("{:.5f},{:.5f},{:.5f}",p.x,p.y,p.z);};
                REX::INFO("[ShieldMount] frame={} site={} phase={} view=first root={:p} state={} wrist={} predicted={} handle={} cuff={} start={} end={} gripMM={} cuffMM={} hingeMM={} tipMM={} peakGripMM={} peakCuffMM={}",
                    SFCF::MainThread::FrameStamp(),site,phase,static_cast<void*>(root),shieldRequest.load(),
                    xyz(hand.origin),xyz(target.origin),xyz(actual),xyz(band),xyz(start),xyz(endPoint),
                    g,c,mm(start-fit.hinge),mm(endPoint-fit.mount),worstGrip,worstCuff);
            };
            if(late) trace("observe");
            const auto& plate=target;
            auto axisFrame=[](V p,V axis,V side,float length) {
                const V x=unit(axis),z=unit(cross(x,side));
                return MountFrame{p,x,cross(z,x),z,length};
            };
            auto band=plate.relative(axisFrame(fit.cuff,fit.axis,fit.radial,plate.scale));
            auto rod=plate.relative(axisFrame(fit.hinge,fit.rod,fit.axis,plate.scale));
            if(!band.valid() || !rod.valid()) return MissingMount("cuff or strut basis");
            rod.scale=std::sqrt(fit.rod.norm2())/(.18f*plate.scale);
            if(!(rod.scale>0 && std::isfinite(rod.scale))) return MissingMount("strut scale");
            auto& overlay=shieldHands[1];
            if(adjust) {
                overlay.remember(15,"L_Forearm",fore);
                WriteMount(fore,foreLocal);
                overlay.joints[15].written=fore->local.rotate;
            }
            if(adjust || upright) {
                overlay.remember(16,"L_Wrist",wrist);
                WriteMount(wrist,wristLocal);
                overlay.joints[16].written=wrist->local.rotate;
            }
            WriteMount(slot,slotPose);
            CloseShieldHand(body,wrist,true);
            WriteMount(cuff,band);
            WriteMount(strut,rod,true);
            trace(late ? "refresh":"place");
            return true;
        }
