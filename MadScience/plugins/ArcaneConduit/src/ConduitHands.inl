// Procedural overlays on the current animation. Never write bone lengths,
// twist bones or the character's weapon root. Bind once per equipment scan.
namespace KitHands
{
    #include "ArmSolve.inl"
    // Native male hand fit measured in ArcStock_frame space. Quaternion values
    // use NiQuaternion's matrix convention and follow the fitted bone list.
    const V supportWristOffset{-0.02288416f, 0.04978914f, -0.09565555f};
    const RE::NiQuaternion supportWrist{-0.37208217f, -0.72863150f, -0.10527824f, -0.56530301f};
    const RE::NiQuaternion supportJoints[] = {
        {0.98369568f, 0.17958198f, 0.00146738f, 0.00953800f}, // L_Cup
        {0.91977497f, 0.08041191f, -0.38071768f, -0.05100954f}, // L_Index
        {0.71814984f, 0.00448591f, -0.69585984f, -0.00444648f}, // L_Index1
        {0.79387495f, -0.00032049f, -0.60804684f, 0.00644241f}, // L_Index2
        {0.97264953f, 0.08304531f, -0.21631397f, 0.01626734f}, // L_Middle
        {0.87738287f, 0.03968768f, -0.47430605f, -0.06048115f}, // L_Middle1
        {0.93472627f, 0.00972227f, -0.35400510f, -0.02954099f}, // L_Middle2
        {0.90594119f, 0.11298112f, -0.02700432f, -0.40715671f}, // L_Ring
        {0.72254522f, 0.05702925f, -0.68644752f, -0.05887162f}, // L_Ring1
        {0.69589366f, 0.03268275f, -0.71673743f, -0.03084332f}, // L_Ring2
        {0.95552223f, -0.04230457f, -0.09406586f, -0.27629549f}, // L_Pinky
        {0.87531938f, 0.09908736f, -0.45338974f, -0.13577714f}, // L_Pinky1
        {0.54935864f, 0.07667668f, -0.83034548f, -0.05340557f}, // L_Pinky2
        {0.87726246f, -0.40517116f, -0.16254796f, 0.19956220f}, // L_Thumb
        {0.89400678f, 0.03306609f, -0.44164541f, -0.06788107f}, // L_Thumb1
        {0.98429692f, -0.00058517f, -0.17651964f, 0.00021313f}, // L_Thumb2
    };

    M BlendRotation(const M& animated, const RE::NiQuaternion& fitted, float weight)
    {
        M out;
        RE::NiQuaternion::Slerp(RE::NiQuaternion(animated), fitted, weight).Normalize().ToMatrix(out);
        return out;
    }

    struct Arm
    {
        Bone upper,lower,hand;
        Bone fingers[4][2];
        Bone supportOnly[8]; // Cup, four distal finger joints and three thumb joints.
        bool right=false;
        bool supportReported=false;
        void Bind(Obj* root,bool isRight)
        {
            right=isRight;
            const std::string prefix=right?"R_":"L_";
            upper.Bind(root,prefix+"Biceps");
            lower.Bind(root,prefix+"Forearm");
            hand.Bind(root,prefix+"Wrist");
            const char* names[]={"Index","Middle","Ring","Pinky"};
            for (int i=0;i<4;++i) {
                const auto key=prefix+names[i];
                fingers[i][0].Bind(root,key);
                fingers[i][1].Bind(root,key+"1");
                if (!right) supportOnly[i+1].Bind(root,key+"2");
            }
            if (!right) {
                supportOnly[0].Bind(root,"L_Cup");
                supportOnly[5].Bind(root,"L_Thumb");
                supportOnly[6].Bind(root,"L_Thumb1");
                supportOnly[7].Bind(root,"L_Thumb2");
            }
        }
        bool Ready() const
        {
            return upper.node && lower.node && hand.node && upper.node->parent &&
                lower.node->parent==upper.node.get() && hand.node->parent==lower.node.get();
        }
        void Read()
        {
            upper.Read(); lower.Read(); hand.Read();
            for (auto& finger:fingers) for (auto& joint:finger) joint.Read();
            if (!right) for (auto& joint : supportOnly) joint.Read();
        }
        void Pose(Kit form,Obj* frame,V contact,float draw,float kick,float weight)
        {
            if (!Ready()) return;
            const auto& root=upper.node->parent->world;
            // Game transforms store local axes in rows. CommonLib matrix-vector
            // multiplication uses columns. Solve in column space end to end.
            const M parent=root.rotate.Transpose();
            const M shoulder=parent*upper.base.Transpose();
            const M forearm=shoulder*lower.base.Transpose();
            const M palm=forearm*hand.base.Transpose();
            const V origin=root.translate+parent*(upper.node->local.translate*root.scale);
            const V elbow=shoulder*(lower.node->local.translate*upper.node->world.scale);
            const V wrist=elbow+forearm*(hand.node->local.translate*lower.node->world.scale);
            const auto& w=frame->world;
            const bool heavySupport = form == Kit::Standard && !right;
            if (heavySupport) {
                for (const auto& finger : fingers) for (const auto& joint : finger) if (!joint.node) return;
                for (const auto& joint : supportOnly) if (!joint.node) return;
            }
            const V wristPoint = heavySupport ? contact + supportWristOffset : contact;
            const V desired=w.translate+w.rotate.Transpose()*(wristPoint*w.scale);
            const bool bow=form==Kit::Bow, cuff=form==Kit::Forearm;
            // Palm centre in wrist space. The string is caught further out by two fingers.
            V grasp{.061f,0.f,-.029f};
            if (bow && right) grasp={.102f,.014f,-.028f};
            if (cuff && right) grasp={0,0,0};
            const V target=heavySupport ? desired-origin : desired-origin-palm*(grasp*hand.node->world.scale);
            const float gap=(target-wrist).Length();
            // Standard uses the stock two-handed grip as its starting point.
            // Decline large corrections during transitions to other poses.
            if (!(gap < (heavySupport ? .15f : bow ? .99f : .68f))) {
                if (heavySupport && !supportReported) {
                    supportReported = true;
                    REX::INFO("[ConduitHeavyGrip] stock hand is {:.1f} mm from support; correction skipped", gap * 1000.f);
                }
                return;
            }
            V bend,end;
            const V pole=w.rotate.Transpose()*V{right?.65f:-.65f,0,-1};
            const V blendedTarget = wrist+(target-wrist)*weight;
            M fittedPalm;
            if (heavySupport) {
                // An unreachable grip or a doubled-back forearm can intersect the bar.
                if (!Solve(elbow,wrist,target,pole,bend,end) ||
                    (target-end).Length() > .0005f*w.scale) return;
                supportWrist.ToMatrix(fittedPalm);
                fittedPalm = w.rotate.Transpose()*fittedPalm;
                V forearmDirection = end-bend;
                (void)forearmDirection.Unitize();
                if (forearmDirection.Dot(fittedPalm*V{1,0,0}) < .25f) return;
                if (weight < 1.f && !Solve(elbow,wrist,blendedTarget,pole,bend,end)) return;
            } else if (!Solve(elbow,wrist,blendedTarget,pole,bend,end)) {
                return;
            }
            if (heavySupport && !supportReported && weight > .99f) {
                supportReported = true;
                REX::INFO("[ConduitHeavyGrip] wrist correction {:.1f} mm, solved wrist target residual {:.1f} mm",
                    gap * 1000.f, (target-end).Length() * 1000.f);
            }
            const M newUpper=Swing(elbow,bend)*shoulder;
            const M newLower=Swing(wrist-elbow,end-bend)*forearm;
            upper.Write(newUpper.Transpose()*parent);
            lower.Write(newLower.Transpose()*newUpper);
            if (heavySupport) {
                const RE::NiQuaternion targetPalm(newLower.Transpose()*fittedPalm);
                hand.Write(BlendRotation(newLower.Transpose()*palm, targetPalm, weight).Transpose());
                auto pose = [&](Bone& joint, const RE::NiQuaternion& fitted) {
                    joint.Write(BlendRotation(joint.base.Transpose(), fitted, weight).Transpose());
                };
                pose(supportOnly[0], supportJoints[0]);
                for (int i=0; i<4; ++i) {
                    pose(fingers[i][0], supportJoints[1+3*i]);
                    pose(fingers[i][1], supportJoints[2+3*i]);
                    pose(supportOnly[i+1], supportJoints[3+3*i]);
                }
                for (int i=0; i<3; ++i) pose(supportOnly[5+i], supportJoints[13+i]);
                return;
            }
            const float flex=right ? (cuff?-.16f*draw+.14f*kick:.065f*kick) : -.06f*kick;
            hand.Write((newLower.Transpose()*palm*Rotation({0,1,0},weight*flex)).Transpose());
            for (int i=0;i<4;i++) {
                float curl=0;
                if (bow) curl=right ? (i<2?.29f*draw-.39f*kick:-.17f) : .07f+.08f*draw;
                else if (cuff) curl=right ? (-.45f*draw-.25f*kick+.035f*i) : .08f*kick;
                else if (right) curl=i==0?.32f*kick:.035f*kick;
                else curl=(form==Kit::Launcher?.13f:.065f)*kick;
                for (int k=0;k<2;k++) {
                    auto& joint=fingers[i][k];
                    if (joint.node) joint.Write(joint.base*Rotation({0,1,0},weight*curl*(k?.9f:.55f)));
                }
            }
        }
    };
    struct Rig
    {
        Arm left,right;
        RE::NiPointer<Obj> weapon;
        RE::NiPointer<Obj> heavyGrip;
        float blend=0;
        void Bind(Obj* root, Obj* heavyFrame = nullptr)
        {
            if (!root && !weapon) return;
            static const RE::BSFixedString name{"Weapon"};
            const auto* priorGrip = heavyGrip.get();
            weapon=RE::NiPointer<Obj>(root ? root->GetObjectByName(name) : nullptr);
            static const RE::BSFixedString supportName{"Inlay_ArcStock_frame"};
            auto* support = weapon && heavyFrame ? heavyFrame->GetObjectByName(supportName) : nullptr;
            heavyGrip = RE::NiPointer<Obj>(support && support->parent == heavyFrame ? support : nullptr);
            if (!weapon) root=nullptr;
            const auto* prior=right.upper.node.get();
            left.Bind(root,false);
            right.Bind(root,true);
            if (!root || prior!=right.upper.node.get() || priorGrip!=heavyGrip.get()) {
                blend = 0;
                left.supportReported = false;
            }
        }
        void TickHeavySupport(const KitRig& rig, float dt, bool activeView)
        {
            if (!heavyGrip) return;
            left.Read();
            auto* frame = rig.frame.get();
            if (!activeView || !frame || heavyGrip->parent != frame ||
                !(frame->world.scale > .1f) || (heavyGrip->flags & 1)) {
                blend = 0;
                return;
            }
            // A rebuild, holster or cull can invalidate a previously bound arm.
            Obj* mount = frame;
            for (int depth = 0; mount && mount != weapon.get() && depth < 24; ++depth, mount = mount->parent) {
                if (mount->flags & 1) break;
            }
            if (!mount || mount != weapon.get() || (mount->flags & 1)) {
                blend = 0;
                return;
            }
            blend = std::min(1.f, blend + dt * 7.f);
            // Midpoint of the authored transverse bar in ArcStock_frame space.
            const V barCenter{-.1725f, .39715f, -.02075f};
            left.Pose(Kit::Standard, frame, barCenter, 0.f, 0.f, KitSmooth(blend));
        }
        void Tick(KitRig& rig,float dt)
        {
            if (rig.moving.empty() || !weapon) return;
            left.Read();right.Read();
            if (!right.Ready() || !left.Ready()) return;
            auto& group=rig.moving[0];
            auto* frame=group.object->parent;
            if (!frame || !frame->parent || !(frame->world.scale>.1f)) return;
            // A holster or workbench transition can reparent the model before
            // the next inventory event. Stop influencing the skeleton immediately.
            Obj* cursor=frame;
            for (int depth=0;cursor && depth<32;++depth) {
                if (cursor->flags & 1) { blend=0; return; }
                if (cursor==weapon.get()) break;
                cursor=cursor->parent;
            }
            if (cursor!=weapon.get()) { blend=0; return; }
            blend=std::min(1.f,blend+dt*7.f);
            const float weight=KitSmooth(blend);
            const float t=g_recoilAge;
            const Kit form=g_visibleKit;
            const float draw=form==Kit::Bow ? g_bowDraw : std::clamp(g_charge,0.f,1.f);
            float pulse=KitStroke(t,.035f,.145f);
            V grip{0,.066f,-.018f},support{0,.232f,-.006f};
            if (form==Kit::Launcher) {
                pulse=KitStroke(t,.067f,.365f);
                support={0,.271f,-.002f};
                support.y-=.014f*pulse;
                grip.y-=.009f*pulse;
            } else if (form==Kit::SMG) {
                support.y-=.006f*pulse;
                grip.z+=.004f*pulse;
            } else if (form==Kit::Forearm) {
                pulse=KitStroke(t,.06f,.31f);
                support={-.041f,-.089f,-.071f};
                support.y+=.024f*draw;
            } else if (form==Kit::Bow) {
                pulse=KitStroke(t,.056f,.23f);
                // Re-centre the bow relative to the shoulder line. The stock
                // receiver origin was authored for a one-handed pistol grip.
                const auto& w=frame->world;
                V centre=(left.upper.node->world.translate+right.upper.node->world.translate)*.5f;
                const V local=w.rotate*(centre-w.translate)*(1.f/w.scale);
                const V shift{std::clamp(local.x,-.22f,.22f),
                    std::clamp(local.y+.385f,-.15f,.45f),std::clamp(local.z+.035f,-.15f,.15f)};
                const V offset=shift*weight;
                group.object->local.translate=group.position+offset;
                if (rig.muzzlePose) rig.muzzlePose->object->local.translate=rig.tip+offset;
                support=grip+offset;
                grip=V{0,-.43128f-.34944f*draw-.038f*pulse,-.018f}+offset;
            }
            right.Pose(form,frame,grip,draw,pulse,weight);
            left.Pose(form,frame,support,draw,pulse,weight);
        }
    };
    Rig body,view;
    bool Enabled()
    {
        static const bool on=SFCF::Ini::FromPluginModule("ArcaneConduit.ini").GetBool("ConduitVisuals","bFormHandPoses",true);
        return on;
    }
    void Clear()
    {
        body.Bind(nullptr);
        view.Bind(nullptr);
    }
}

