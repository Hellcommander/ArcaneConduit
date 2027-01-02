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
    // Private post-graph layer. Sample only the firing hand's decoded AF.
    // Save the pre-fire graph locals, so the stock fire/akimbo mirror cannot
    // contribute another recoil. Each write is restored before the next graph pass.
    namespace Bank=ARC::Arc7::Graph;
    struct Base {
        Node* node{};
        RE::NiTransform rest{};
        void Save(Node* n){node=n;if(n)rest=n->local;}
    };
    struct Chain {
        Base bones[18]{};
        bool Bind(Node* root,bool left,bool hold){
            static constexpr const char* suffix[]{"Biceps","Forearm","Wrist",
                "Index","Index1","Index2","Middle","Middle1","Middle2",
                "Ring","Ring1","Ring2","Pinky","Pinky1","Pinky2","Thumb","Thumb1","Thumb2"};
            for(int i=0;i<18;++i){
                char name[32]={'R','_',0};
                if(left)name[0]='L';
                ::strcpy_s(name+2,30,suffix[i]);
                auto* node=Find(i<3?root:bones[2].node,name);
                if((i<3 && !node) || (hold && node!=bones[i].node))return false;
                if(!hold)bones[i].Save(node);
            }
            return bones[0].node->parent && bones[1].node->parent==bones[0].node && bones[2].node->parent==bones[1].node;
        }
        void ApplyKeys(const Bank::Pose& pose,bool left){
            for(int i=0;i<18;++i){
                auto& b=bones[i];if(!b.node)continue;
                auto k=pose.channels[2+18*int(left)+i];
                V axis{k.x,k.y,k.z};
                Write(b.node,Mul(Turn(axis,axis.Length()),b.rest.rotate),b.rest.translate-b.node->local.translate);
            }
            GameUpdate(bones[0].node);
        }
    };
    struct Lane {
        Bank::Track track;
        Base weapon;
        Chain arm,brace;
        Node* root{};
        Node* kit{};
        bool support{},dual{};
        bool ready{};
    };
    Lane lanes[2][2]{};
    void View(Node* root,bool first,unsigned mask,bool paired,bool sight,float)
    {
        auto& view=lanes[first];
        unsigned tickets[2]{};float ages[2]{};
        bool playing=false;
        for(int h=0;h<2;++h){
            auto clock=ARC::Arc7::graphClock[h].load();
            tickets[h]=unsigned(clock>>32);
            ages[h]=std::bit_cast<float>(unsigned(clock));
            if((mask&(1u<<h)) && ages[h]<.30f)playing=true;
        }
        for(unsigned h=0;h<2;++h){
            auto& lane=view[h];
            const bool left=h!=0;
            auto reset=[&]{lane={};lane.track.Reset(tickets[h]);};
            if(!root || !(mask&(1u<<h))){reset();continue;}
            auto* gun=Find(root,left?"WeaponLeft":"WEAPON");
            auto* kit=Find(gun,"ArcKit_sling");
            if(!kit || !gun || !gun->parent || !(gun->parent->world.scale>.1f)){reset();continue;}
            auto* cursor=kit;
            while(cursor && cursor!=gun && !(cursor->flags&1))cursor=cursor->parent;
            if(cursor!=gun || (gun->flags&1)){reset();continue;}
            const bool dual=paired || left || ARC::Arc7::occupiedLeft.load();
            if(lane.root!=root || lane.weapon.node!=gun || lane.kit!=kit || lane.dual!=dual)reset();
            // Never use stale neutral transforms after changing root, hand or kit.
            if(!playing){
                lane.track.Reset(tickets[h]);
                lane.root=root;lane.kit=kit;lane.dual=dual;lane.weapon.Save(gun);
                lane.ready=lane.arm.Bind(root,left,false);
                lane.support=!dual && lane.brace.Bind(root,true,false);
                continue;
            }
            if(!lane.ready || !lane.arm.Bind(root,left,true) ||
               (lane.support && !lane.brace.Bind(root,true,true))){reset();continue;}
            auto pose=lane.track.Tick(tickets[h],ages[h],Bank::Clip(first,dual,left,sight));
            lane.arm.ApplyKeys(pose,left);
            if(lane.support)lane.brace.ApplyKeys(pose,true);
            const auto& rest=lane.weapon.rest;
            // Reorient the decoded weapon delta into the live kit's local axes.
            GameUpdate(gun);
            const M basis=Mul(kit->world.rotate,Transpose(gun->parent->world.rotate));
            const M neutral=Mul(Mul(basis,Transpose(gun->local.rotate)),rest.rotate);
            const auto a=pose.channels[1],t=pose.channels[0];
            const V axis{a.x,a.y,a.z};
            const auto turn=Mul(Mul(Transpose(neutral),Turn(axis,axis.Length())),neutral);
            Write(gun,Mul(rest.rotate,turn),rest.translate-gun->local.translate+RowMul({t.x,t.y,t.z},neutral));
            GameUpdate(gun);
            if(lane.track.active && !reported[first][dual][h]){
                reported[first][dual][h]=true;
                REX::INFO("[ARC-7] native post-graph view={} paired={} hand={} clip={} ticket={}",first,dual,h,lane.track.clip,tickets[h]);
            }
        }
    }
    void Animate(RE::PlayerCharacter* player,bool paired,float dt)
    {
        const auto mask=ARC::Arc7::visible.load();
        if (!mask || !ARC::Arc7::drawn.load()) {
            for(auto& view:lanes) for(auto& lane:view) lane={};
            return;
        }
        auto* body=Root(player,false);
        auto* view=Root(player,true);
        const bool sight=Sighted(player);
        View(body,false,mask,paired,sight,dt);
        View(view==body?nullptr:view,true,mask,paired,sight,dt);
    }
}
