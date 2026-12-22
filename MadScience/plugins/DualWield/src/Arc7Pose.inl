// Included in Akimbo.cpp. Raw matrices here use row vectors, just like MirrorTree.
namespace Sling
{
    using V = RE::NiPoint3;
    using M = RE::NiMatrix3;
    using Node = RE::NiAVObject;
    struct Change {
        RE::NiPointer<Node> bone;
        RE::NiTransform before, after;
    };
    std::vector<Change> changes;
    float elapsed[2][2]{};
    bool reported[2][2][2]{};

    // Remove our last delta before the engine pose is mirrored or cached.
    // Animation may already have replaced one or both channels.
    void Restore()
    {
        for (auto& c : changes) {
            auto& local = c.bone->local;
            if (Diff(local.rotate,c.after.rotate)==0.f) local.rotate=c.before.rotate;
            if (local.translate==c.after.translate) local.translate=c.before.translate;
        }
        changes.clear();
    }
    void Write(Node* bone, const M& rotation, V offset={0,0,0})
    {
        auto& t=bone->local;
        auto next=t;
        next.rotate=rotation;
        next.translate=t.translate+offset;
        changes.push_back({RE::NiPointer<Node>(bone),t,next});
        t=next;
    }

    M Turn(V axis,float angle)
    {
        if (!(axis.Unitize()>.00001f)) return M::IDENTITY;
        const float x=axis.x,y=axis.y,z=axis.z;
        const float c=std::cos(angle),s=std::sin(angle),k=1.f-c;
        M q{};
        E(q,0,0)=c+x*x*k; E(q,0,1)=x*y*k+z*s; E(q,0,2)=x*z*k-y*s;
        E(q,1,0)=y*x*k-z*s; E(q,1,1)=c+y*y*k; E(q,1,2)=y*z*k+x*s;
        E(q,2,0)=z*x*k+y*s; E(q,2,1)=z*y*k-x*s; E(q,2,2)=c+z*z*k;
        return q;
    }
    M Swing(V a,V b)
    {
        (void)a.Unitize(); (void)b.Unitize();
        const V n=a.Cross(b);
        return Turn(n,std::atan2(n.Length(),a.Dot(b)));
    }

    // Reconstruct the elbow in the animated bend plane, then swivel around
    // the reach axis. Preserve segment lengths and the hand's grip orientation.
    bool Arm(Node* root,bool left,bool support,V& delta,const M& turn,const ARC::Arc7::Gesture& g)
    {
        auto* upper=Find(root,left?"L_Biceps":"R_Biceps");
        auto* lower=Find(root,left?"L_Forearm":"R_Forearm");
        auto* hand=Find(root,left?"L_Wrist":"R_Wrist");
        if (!upper || !lower || !hand || !upper->parent || lower->parent!=upper || hand->parent!=lower) return false;
        const V elbow=lower->world.translate-upper->world.translate;
        const V wrist=hand->world.translate-upper->world.translate;
        V axis=wrist+delta;
        const auto tri=ARC::Arc7::Triangle(elbow.Length(),(wrist-elbow).Length(),axis.Unitize());
        if (!tri.reach) return false;
        V side=elbow-axis*elbow.Dot(axis);
        if (!(side.Unitize()>.0001f)) return false;
        const V bend=axis*tri.along+RowMul(side,Turn(axis,support?-g.elbow:g.elbow))*tri.across;
        const V end=axis*tri.reach;
        delta=end-wrist;
        const M shoulder=Mul(upper->world.rotate,Swing(elbow,bend));
        const M forearm=Mul(lower->world.rotate,Swing(wrist-elbow,end-bend));
        Write(upper,Mul(shoulder,Transpose(upper->parent->world.rotate)));
        Write(lower,Mul(forearm,Transpose(shoulder)));
        Write(hand,Mul(Mul(hand->world.rotate,turn),Transpose(forearm)));
        const char* digits[]{"Index","Middle","Ring","Pinky"};
        for (int i=0;i<4;++i) {
            const std::string name=std::string(left?"L_":"R_")+digits[i];
            auto* finger=Find(hand,name.c_str());
            if (!finger) continue;
            const float curl=(!support && !i) ? g.trigger : g.grip*(support?1.4f:1.f);
            Write(finger,Mul(Turn({0,1,0},curl*.55f),finger->local.rotate));
            if (auto* joint=Find(finger,(name+"1").c_str()))
                Write(joint,Mul(Turn({0,1,0},curl*.9f),joint->local.rotate));
        }
        if (auto* thumb=Find(hand,left?"L_Thumb":"R_Thumb"))
            Write(thumb,Mul(Turn({0,0,1},(left?-1.f:1.f)*g.grip*.5f),thumb->local.rotate));
        GameUpdate(upper);
        return true;
    }

    void View(Node* root,bool first,unsigned mask,bool paired,bool sight,float dt)
    {
        for (unsigned h=0;h<2;++h) {
            auto& time=elapsed[first][h];
            const bool left=h!=0;
            if (!root || !(mask & (1u<<h))) { time=0; continue; }
            auto* gun=Find(root,left?"WeaponLeft":"WEAPON");
            auto* kit=Find(gun,"ArcKit_sling");
            auto* wrist=Find(root,left?"L_Wrist":"R_Wrist");
            if (!kit || !wrist || !gun->parent || !(gun->parent->world.scale>.1f)) { time=0; continue; }
            auto* cursor=kit;
            while (cursor && cursor!=gun && !(cursor->flags&1)) cursor=cursor->parent;
            if (cursor!=gun || (gun->flags&1)) { time=0; continue; }
            // A paused graph may leave last frame's world matrices intact
            // after Restore put the local transforms back. Refresh live roots only.
            if (auto* upper=Find(root,left?"L_Biceps":"R_Biceps")) GameUpdate(upper);
            GameUpdate(gun);
            time=std::min(1.f,time+dt);
            const auto g=ARC::Arc7::GestureAt(ARC::Arc7::shotAge[h].load(),time,
                left?0.f:ARC::Arc7::windup.load(),first,paired,left,sight);
            const auto& basis=kit->world.rotate;
            const M turn=Mul(Mul(Transpose(basis),Mul(Turn({1,0,0},g.pitch),Turn({0,1,0},g.cant))),basis);
            V move=RowMul({0,-g.back,g.lift},basis);
            const V pivot=wrist->world.translate;
            if (!Arm(root,left,false,move,turn,g)) continue;
            bool braced=false;
            if (!paired && !left && !ARC::Arc7::occupiedLeft.load()) {
                if (auto* upper=Find(root,"L_Biceps")) GameUpdate(upper);
                if (auto* brace=Find(root,"L_Wrist")) {
                    const V gap=brace->world.translate-pivot;
                    if (gap.Length()<.35f) {
                        V follow=move+RowMul(gap,turn)-gap;
                        braced=Arm(root,true,true,follow,turn,g);
                    }
                }
            }
            const V lever=gun->world.translate-pivot;
            const auto& parent=gun->parent->world;
            Write(gun,Mul(Mul(gun->world.rotate,turn),Transpose(parent.rotate)),
                Apply(parent.rotate,move+RowMul(lever,turn)-lever)*(1.f/parent.scale));
            GameUpdate(gun);
            if (!reported[first][paired][h]) {
                reported[first][paired][h]=true;
                REX::INFO("[ARC-7] arms applied, view={} hand={} paired={} braced={}",
                    first?"first":"third",left?"left":"right",paired,braced);
            }
        }
    }
    void Animate(RE::PlayerCharacter* player,bool paired,float dt)
    {
        const auto mask=ARC::Arc7::visible.load();
        if (!mask || !ARC::Arc7::drawn.load()) {
            for (auto& view:elapsed) for (float& t:view) t=0;
            return;
        }
        auto* body=Root(player,false);
        auto* view=Root(player,true);
        const bool sight=Sighted(player);
        View(body,false,mask,paired,sight,dt);
        View(view==body?nullptr:view,true,mask,paired,sight,dt);
    }
}
