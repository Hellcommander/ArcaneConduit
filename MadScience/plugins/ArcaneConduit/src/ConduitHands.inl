// Procedural overlays on the current animation. Never write bone lengths,
// twist bones or the character's weapon root. Bind once per equipment scan.
namespace KitHands
{
    using V = RE::NiPoint3;
    using M = RE::NiMatrix3;
    using Obj = RE::NiAVObject;
    struct Bone
    {
        RE::NiPointer<Obj> node;
        M base{}, applied{};
        bool dirty = false;
        void Read()
        {
            if (!node) return;
            if (dirty && node->local.rotate == applied) node->local.rotate = base;
            base = node->local.rotate;
            dirty = false;
        }
        void Write(const M& m)
        {
            if (!node) return;
            applied = m;
            node->local.rotate = m;
            dirty = true;
        }
        void Bind(Obj* root, const std::string& name)
        {
            Read();
            node = RE::NiPointer<Obj>(root ? root->GetObjectByName(RE::BSFixedString{name.c_str()}) : nullptr);
        }
    };
    M Rotation(V axis,float radians)
    {
        RE::NiQuaternion q;
        q.FromAngleAxis(radians,axis);
        M r;
        q.ToMatrix(r);
        return r;
    }
    M Swing(V from,V to)
    {
        (void)from.Unitize();
        (void)to.Unitize();
        V axis = from.Cross(to);
        const float sine = axis.Unitize();
        if (!(sine>1e-5f)) return M::IDENTITY;
        return Rotation(axis,std::atan2(sine,from.Dot(to)));
    }
    // Project unreachable requests onto the arm's reach sphere. Preserve
    // the animated elbow plane and keep a little bend even at full reach.
    bool Solve(V elbow,V wrist,V goal,V pole,V& bend,V& end)
    {
        const float a=elbow.Length(), b=(wrist-elbow).Length();
        const float distance=goal.Unitize();
        if (!(a>.12f && b>.12f && a<.55f && b<.55f && distance>.04f && distance<1.6f)) return false;
        const float d=std::clamp(distance,std::abs(a-b)+.012f,a+b-.004f);
        V side=elbow-goal*elbow.Dot(goal);
        if (side.Unitize()<.025f) {
            side=pole-goal*pole.Dot(goal);
            if (!(side.Unitize()>.001f)) return false;
        }
        const float along=(a*a-b*b+d*d)/(2.f*d);
        const float across=std::sqrt(std::max(0.f,a*a-along*along));
        bend=goal*along+side*across;
        end=goal*d;
        return true;
    }
    struct Arm
    {
        Bone upper,lower,hand;
        Bone fingers[4][2];
        bool right=false;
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
        }
        void Pose(Kit form,Obj* frame,V contact,float draw,float kick,float weight)
        {
            if (!Ready()) return;
            const auto& root=upper.node->parent->world;
            const M shoulder=root.rotate*upper.base;
            const M forearm=shoulder*lower.base;
            const M palm=forearm*hand.base;
            const V origin=root.translate+root.rotate*(upper.node->local.translate*root.scale);
            const V elbow=shoulder*(lower.node->local.translate*upper.node->world.scale);
            const V wrist=elbow+forearm*(hand.node->local.translate*lower.node->world.scale);
            const auto& w=frame->world;
            V desired=w.translate+w.rotate*(contact*w.scale);
            const bool bow=form==Kit::Bow, cuff=form==Kit::Forearm;
            // Palm centre in wrist space. The string is caught further out by two fingers.
            V grasp{.061f,0.f,-.029f};
            if (bow && right) grasp={.102f,.014f,-.028f};
            if (cuff && right) grasp={0,0,0};
            V target=desired-origin-palm*(grasp*hand.node->world.scale);
            const float gap=(target-wrist).Length();
            if (!(gap < (bow?.99f:.68f))) return;
            V bend,end;
            const V pole=w.rotate*V{right?.65f:-.65f,0,-1};
            if (!Solve(elbow,wrist,wrist+(target-wrist)*weight,pole,bend,end)) return;
            const M newUpper=Swing(elbow,bend)*shoulder;
            const M newLower=Swing(wrist-elbow,end-bend)*forearm;
            upper.Write(root.rotate.Transpose()*newUpper);
            lower.Write(newUpper.Transpose()*newLower);
            const float flex=right ? (cuff?-.16f*draw+.14f*kick:.065f*kick) : -.06f*kick;
            hand.Write(newLower.Transpose()*palm*Rotation({0,1,0},weight*flex));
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
        float blend=0;
        void Bind(Obj* root)
        {
            if (!root && !weapon) return;
            static const RE::BSFixedString name{"Weapon"};
            weapon=RE::NiPointer<Obj>(root ? root->GetObjectByName(name) : nullptr);
            if (!weapon) root=nullptr;
            const auto* prior=right.upper.node.get();
            left.Bind(root,false);
            right.Bind(root,true);
            if (!root || prior!=right.upper.node.get()) blend=0;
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
                const V local=w.rotate.Transpose()*(centre-w.translate)*(1.f/w.scale);
                const V shift{std::clamp(local.x,-.22f,.22f),
                    std::clamp(local.y+.385f,-.15f,.45f),std::clamp(local.z+.035f,-.15f,.15f)};
                const V offset=shift*weight;
                group.object->local.translate=group.position+offset;
                rig.moving[1].object->local.translate=rig.tip+offset;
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

