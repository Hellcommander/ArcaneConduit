// Included inside LiveProjectile's private namespace. Never register a weapon
// overlay on an actor: armor, prostheses and the opposite hand share that ref.
namespace ChainDrive {
    using V=RE::NiPoint3;
    using Node=RE::NiAVObject;
    using Contact=ChainDynamics::Contact<V>;
    struct Part {
        FLP::Seg::Record record;
        V center{},base{};
        float scale{};
        RE::NiMatrix3 orientation;
        RE::NiPointer<Node> held,mirror;
        std::string attachment;
        unsigned body{Havok::kInvalidBodyId};
        V probe{},authored{};
        bool sampled{};
    };
    struct Rig {
        ChainMoves::Cast ability;
        AdaptiveWhip::Lash<V> lash;
        ChainDynamics::Reel reel;
        std::string stem;
        RE::TESFormID weapon{};
        std::vector<Part> parts;
        ChainDynamics::Line<V> line;
        RE::NiPointer<RE::TESObjectREFR> round;
        std::vector<Contact> contacts;
        // One ticket per missing held seat, in batches of six. Never place
        // asynchronous references on fast projectiles.
        std::vector<std::shared_ptr<ChainDynamics::Lease>> proxies;
        V previous{},velocity{};
        float age{},scan{},spark{},wear{};
        unsigned material{},coat{};
        bool registered{},ready{},ended{},reported{},diagnosed{},contactLogged{};
        float boundTime{},reelAngle{};
        V grip{},bend{};
        std::uint64_t released{};
        unsigned lastActive{},lastExpected{},peakActive{};
        void restore() {
            for(auto& part:parts) if(part.held) {
                part.held->local.translate=part.base;
                part.held->local.scale=part.scale;
                part.held->local.rotate=part.orientation;
                if(part.mirror) part.mirror->local=part.held->local;
            }
        }
        void close() {
            if(round && lastExpected && !diagnosed && lastActive<lastExpected) {
                static unsigned shortReports{};
                if(shortReports++<12)
                    REX::INFO("[ChainDrive] {} native {}/{} at projectile close after {}s",stem,lastActive,lastExpected,boundTime);
            }
            restore();
            if(registered && round) FLP::Morph::ForgetRef(round.get());
            *this={};
        }
    };
    Rig hands[2];
    std::unordered_map<RE::TESFormID,Rig> flying;

    Node* model(RE::TESObjectREFR* ref) {
        const auto lock=ref->loadedData.LockRead();
        auto* data=*lock;
        return data ? data->data3D.get() : nullptr;
    }
    Node* find(Node* root,const std::string& name) {
        return root?root->GetObjectByName(RE::BSFixedString{name.c_str()}):nullptr;
    }
    bool finite(V p) {return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
    int order(std::string_view n) {
        if(n=="Core" || n=="Seg_Grip" || n=="Seg_00") return 0;
        if(n=="Barrel_00" || n=="Joint_00") return 1;
        if(n=="Swell_Ring") return 2;
        if(n.starts_with("Links_") || n.starts_with("Seg_")) return 3;
        return 4;
    }
    bool bind(Rig& rig,RE::TESObjectREFR* ref,Node* root) {
        const auto& text=StageSidecar(rig.stem+".nif");
        if(text.empty() || !root) return false;
        auto recs=FLP::Seg::ScopedParts(ref,root,text);
        std::erase_if(recs,[](const auto& r){return r.startHidden;});
        std::stable_sort(recs.begin(),recs.end(),[](const auto& a,const auto& b){
            return order(a.nodeName)<order(b.nodeName);
        });
        if(recs.size()<2 || recs.size()>64 || order(recs.front().nodeName)!=0) return false;
        std::vector<Part> parts;
        for(auto& r:recs) {
            auto* node=find(root,r.nodeName);
            if(!node || !node->parent || !(node->parent->world.scale>.001f)) return false;
            const auto& t=node->parent->world;
            auto c=t.rotate.Transpose()*(node->worldBound.center-t.translate)*(1.f/t.scale);
            if(!finite(c) || c.SqrLength()>4) return false;
            Part part{r,c,node->local.translate,node->local.scale,node->local.rotate,{}};
            if(r.nodeName.starts_with("Links_") || r.nodeName.starts_with("Joint_") ||
                (r.nodeName.starts_with("Seg_") && r.nodeName!="Seg_00" && !rig.stem.ends_with("launcher")))
                part.attachment="ARC_NP_"+r.nodeName;
            if(!rig.round) part.held=RE::NiPointer<Node>{node};
            parts.push_back(std::move(part));
        }
        if(rig.round && !rig.registered) {
            if(FLP::Morph::ApplySegmentJson(ref,text)<=0) return false;
            rig.registered=true;
            FLP::Morph::PinRef(ref);
            FLP::Morph::SetQuiet(ref,true);
        }
        rig.parts=std::move(parts);
        const bool fresh=rig.line.joints.empty();
        rig.line.joints.resize(rig.parts.size()+rig.reel.feed.count);
        for(size_t i=0;i<rig.parts.size();++i) {
            auto& joint=rig.line.joints[rig.reel.feed.index(i)];
            if(fresh) joint.hp=rig.parts[i].record.hp;
        }
        rig.previous=ref->GetPosition();
        return true;
    }
    // The game can parent an instance below a new root. Only search
    // the dedicated, single-body ACTI. Never descend into the caster.
    Node* linkSeat(Node* node,void* world,unsigned& id,V& pos,unsigned depth=0) {
        if(!node || depth>8) return nullptr;
        if(Havok::LinkPosition(world,node,id,pos)) return node;
        if(auto* branch=node->GetAsNiNode())
            for(auto& child:branch->Children())
                if(auto* found=linkSeat(child.get(),world,id,pos,depth+1)) return found;
        return nullptr;
    }
    // A published reference can be waiting for its 3D or physics system.
    // Check it every frame, but avoid continuously parking/replacing live refs.
    bool retrySeat(const ChainDynamics::Lease& group,unsigned k,float age) {
        if(age<1.65f) return false;
        const unsigned ref=group.refs[k].load();
        if(!ref || age>=6.f) return true;
        auto* obj=RE::TESForm::LookupByID<RE::TESObjectREFR>(ref);
        return !obj || obj->IsDeleted() || obj->IsDisabled() ||
               !obj->parentCell || obj->parentCell->GetFormID()!=group.cell;
    }
    Node* placedSeat(ChainDynamics::Lease& group,unsigned k,RE::Actor* owner,void* world,
                     RE::NiPointer<Node>& held,unsigned& id,V& p) {
        const unsigned ref=group.refs[k].load();
        if(!ref) return nullptr;
        auto* part=RE::TESForm::LookupByID<RE::TESObjectREFR>(ref);
        if(!part || part->IsDeleted() || part->IsDisabled() || part->parentCell!=owner->parentCell) return nullptr;
        auto* base=part->GetBaseObject().get();
        if(!base || base->GetFormID()!=group.form) return nullptr;
        {
            const auto lock=part->loadedData.LockRead();
            if(auto* data=*lock) held=data->data3D;
        }
        auto* seat=linkSeat(held.get(),world,id,p);
        if(!seat && group.missing[k]>.8f && group.missing[k]<.85f) {
            static unsigned reports{};
            if(++reports<=20) REX::INFO("[ChainSeat] ref={:08X} loaded={} rootBody={:08X} world={}",
                ref,held.get()!=nullptr,Havok::BodyId(part),world!=nullptr);
        }
        return seat;
    }
    // Keep the placed assembly alive briefly after severance, without
    // continuing damage, casting, steering or energy propagation.
    struct Debris {std::shared_ptr<ChainDynamics::Lease> lease;float seconds;};
    std::vector<Debris> fragments;
    // Only keep scene nodes for this update. Never store a raw body pointer.
    struct FeedDrive {
        std::array<ChainDynamics::DriveSeat<V>,7> seats{};
        std::array<RE::NiPointer<Node>,6> roots{};
        std::array<Node*,6> nodes{};
        bool sent{};
        void flush(ChainDynamics::Reel& reel,ChainDynamics::Line<V>& line,void* world,float dt) {
            if(sent || !world || !(dt>0) || !reel.pool || !reel.feed.count) return;
            sent=true;
            auto& pool=*reel.pool;
            auto& js=line.joints;
            ChainDynamics::Native::Plan plan{};
            for(unsigned k=0;k<reel.feed.count;++k) {
                const auto i=reel.feed.slot(k);
                if(js[i].broken || js[i+1].broken) continue;
                plan[k]={seats[k].id,seats[k+1].id,ChainDynamics::length(js[i+1].rest-js[i].rest)};
            }
            ChainDynamics::Native::Submit(world,reel.pool,plan);
            ChainDynamics::couple(seats,reel.feed.count,js,dt);
            unsigned active=0;
            for(unsigned k=0;k<reel.feed.count;++k) {
                auto& seat=seats[k+1];
                if(!nodes[k] || !Havok::DriveLink(world,nodes[k],seat.id,ChainDynamics::limit(seat.velocity,12.f))) continue;
                pool.missing[k]=0;
                ++active;
                auto& j=js[reel.feed.slot(k)];
                if(!seat.pinned) {
                    V drift=ChainDynamics::limit(seat.p-j.p,.05f)*std::min(.5f,dt*24.f);
                    j.p=j.p+drift;
                    j.last=j.last+drift;
                }
            }
            if(active!=reel.active) {
                static unsigned reports{};
                if(reports++<64) REX::INFO("[ChainFeed] ticket {} active {}/{} core {}",pool.base,active,reel.feed.count,seats[0].id);
            }
            reel.active=active;
        }
    };
    void feedLinks(FeedDrive& batch,ChainDynamics::Reel& reel,ChainDynamics::Line<V>& line,
                   std::vector<Contact>& contacts,RE::Actor* owner,float demand,float dt,float hp) {
        using namespace ChainDynamics;
        auto& pool=reel.pool;
        auto& feed=reel.feed;
        auto* world=Havok::NPWorldOf(owner);
        if(!(dt>0)) return;
        if(!world || !owner->parentCell) {reel.retire();return;}
        const auto cell=owner->parentCell->GetFormID();
        if(pool && (pool->owner!=owner->GetFormID() || pool->cell!=cell || !registry.current(pool))) {
            reel.retire();
            contacts.clear();
        }
        auto& js=line.joints;
        static_assert(Lease::count==6);
        for(unsigned k=0;k<Lease::count;++k) if(reel.retiringRefs[k]) {
            auto* old=RE::TESForm::LookupByID<RE::TESObjectREFR>(reel.retiringRefs[k]);
            if(!old || old->parentCell!=owner->parentCell || old->IsDisabled() || old->IsDeleted() || !Has3D(old))
                reel.retiringRefs[k]=0;
        }
        for(unsigned i=1;i<=feed.count;++i) if(js[i].broken) {reel.retire();return;}
        if(reel.active<feed.count || (feed.count<Lease::count && reel.retiringRefs[feed.count]))
            demand=std::min(demand,float(feed.count));
        int change=feed.update(js,contacts,demand,dt,hp);
        if(!feed.count) {reel.retire();return;}
        if(!pool) {
            auto* form=SFCF::Forms::ByEditorID("Arc_ACTI_ChainLink");
            if(!form) return;
            pool=registry.acquire(cell,owner->GetFormID(),form->GetFormID(),true);
            if(!pool) return;
        } else if(change<0) {
            reel.remember(feed.count);
            if(!registry.renew(pool,feed.count)) {reel.retire();return;}
            pool->requested&=~(1u<<feed.count);
        }
        bool sent=false;
        for(unsigned k=0;k<feed.count;++k) {
            const auto i=feed.slot(k);
            auto& j=js[i];
            const unsigned bit=1u<<k;
            pool->ids[k]=Havok::kInvalidBodyId;
            if(!finite(j.p) || std::any_of(js.begin(),js.begin()+i+1,[](const auto& q){return q.broken;})) {
                if(pool->requested&bit) {
                    if(!registry.renew(pool,k)) {pool.reset();return;}
                    pool->requested&=~bit;
                }
                continue;
            }
            auto& missing=pool->missing[k];
            if(!(pool->requested&bit) || retrySeat(*pool,k,missing)) {
                if(sent) continue;
                if((pool->requested&bit) && !registry.renew(pool,k)) {pool.reset();return;}
                pool->requested|=bit;
                sent=true;
                if(!VmBridge::PlaceChainLink(pool->tickets[k],pool->form,owner,j.p)) missing=1.15f;
                continue;
            }
            missing+=dt;
            unsigned id{};
            V p{};
            auto* node=placedSeat(*pool,k,owner,world,batch.roots[k],id,p);
            if(!node || !finite(p)) continue;
            if(std::find(pool->ids.begin(),pool->ids.begin()+k,id)!=pool->ids.begin()+k) continue;
            pool->ids[k]=id;
            V speed=limit((j.p-j.last)*120.f,5.f);
            batch.nodes[k]=node;
            batch.seats[k+1]={id,p,limit(speed+(j.p-p)*std::min(32.f,.75f/dt),12.f),j.contact};
        }
    }
    // The grip and caster/target endpoints have no joint. At either end
    // cut the nearest physical connection, otherwise cut the incoming edge.
    void cutSpan(ChainDynamics::Span& span,RE::Actor* owner,size_t at) {
        auto& group=span.native;
        if(!group || !span.pitch || !span.indexed || !owner) return;
        if(at<=span.reel.feed.count) return;
        unsigned right=unsigned(std::clamp<size_t>(at-span.reel.feed.count,2,6)-1);
        unsigned left=right-1;
        auto* world=Havok::NPWorldOf(owner);
        RE::NiPointer<Node> held;
        V pos{};
        unsigned id{};
        if(!world || !placedSeat(*group,0,owner,world,held,id,pos)) return;
        auto* seat=find(held.get(),"ARC_Span_"+std::to_string(span.reverse?5-right:right));
        auto* prior=find(held.get(),"ARC_Span_"+std::to_string(span.reverse?5-left:left));
        // The per-frame drive may have missed one seat. Re-read both from
        // this exact assembly and reject a generation change since sampling.
        unsigned x{},y{};
        if(!seat || !prior || !Havok::LinkPosition(world,prior,x,pos) ||
           !Havok::LinkPosition(world,seat,y,pos) || x==y) return;
        if((group->ids[left]!=Havok::kInvalidBodyId && group->ids[left]!=x) ||
           (group->ids[right]!=Havok::kInvalidBodyId && group->ids[right]!=y)) return;
        if(Havok::SeverLink(world,seat,y,x)) {
            if(fragments.size()<4) fragments.push_back({group,.42f});
            REX::INFO("[ChainSpan] requested joint removal {} on ticket {}",right,group->base);
        }
    }
    void cutRig(Rig& rig,RE::Actor* actor,Node* root,size_t at) {
        if(!at || at>=rig.parts.size() || rig.parts.size()<3 || at>=64) return;
        const size_t right=std::max<size_t>(2,at);
        const auto mask=std::uint64_t{1}<<right;
        if(rig.released&mask) return;
        auto& a=rig.parts[right-1];
        auto& b=rig.parts[right];
        if(a.attachment.empty() || b.attachment.empty()) return;
        auto* world=Havok::NPWorldOf(actor);
        auto* na=find(root,a.attachment);
        auto* nb=find(root,b.attachment);
        unsigned x{},y{};
        V pos{};
        if(Havok::LinkPosition(world,na,x,pos) && Havok::LinkPosition(world,nb,y,pos) &&
           Havok::SeverLink(world,nb,y,x)) {
            rig.released|=mask;
            REX::INFO("[ChainDrive] {} requested native joint removal {} to {}",rig.stem,x,y);
        }
    }
    // One script-owned reference contains six constrained bodies. Keep the
    // individual placement path for unsupported lengths or failed binding.
    void spanBodies(FeedDrive& batch,ChainDynamics::Span& span,RE::Actor* owner,float dt,float distance) {
        using namespace ChainDynamics;
        const auto offset=span.reel.feed.count;
        auto& native=span.native;
        auto& js=span.line.joints;
        auto* world=Havok::NPWorldOf(owner);
        const unsigned cell=owner->parentCell->GetFormID();
        if(native && (native->owner!=owner->GetFormID() || native->cell!=cell ||
            !registry.current(native))) {
            native.reset();
            span.contacts.clear();
        }
        if(!world || (!native && distance<.62f) || js.size()!=Lease::count+2+offset || !(dt>0)) {
            native.reset();
            return;
        }
        // Keep the authored joints for the lifetime of this cast. The
        // two leads and the feed take up distance outside the fixed pitch.
        if(!native) {
            if((span.retry-=dt)>0) return;
            span.pitch=span.independent?0u:spanPitch(distance/7.f,0);
            span.indexed=span.reverse=false;
            span.retry=.5f;
            auto* form=span.pitch?SFCF::Forms::ByEditorID("Arc_ACTI_ChainJoint"+std::to_string(span.pitch)):nullptr;
            if(!form) {
                span.independent=span.independent || span.pitch!=0;
                span.pitch=0;
                form=SFCF::Forms::ByEditorID("Arc_ACTI_ChainLink");
            }
            if(!form) return;
            native=registry.acquire(cell,owner->GetFormID(),form->GetFormID());
            if(!native) return;
        }
        if(span.pitch) takeUp(js,span.pitch*.01f,&span.bend,offset);
        auto& group=*native;
        group.age+=dt;
        RE::NiPointer<Node> assembly;
        if(span.pitch) {
            for(const auto& j:js) if(j.broken || !finite(j.p)) {native.reset();return;}
            if(!group.requested) {
                group.requested=1;
                if(!VmBridge::PlaceChainLink(group.tickets[0],group.form,owner,(js[offset+3].p+js[offset+4].p)*.5f)) {
                    native.reset();
                    span.independent=true;
                }
                return;
            }
            unsigned id{};
            V pos{};
            (void)placedSeat(group,0,owner,world,assembly,id,pos);
            // Select the nearer end once, before any velocity commands. A
            // reversed spawn would otherwise drive the chain into itself.
            if(assembly && !span.indexed) {
                V first{},last{};
                if(Havok::LinkPosition(world,find(assembly.get(),"ARC_Span_0"),id,first) &&
                   Havok::LinkPosition(world,find(assembly.get(),"ARC_Span_5"),id,last)) {
                    span.reverse=(last-first).Dot(js[offset+6].p-js[offset+1].p)<0;
                    span.indexed=true;
                } else assembly=nullptr;
            }
        }
        unsigned active=0;
        bool dispatched=false;
        for(unsigned k=0;k<Lease::count;++k) {
            auto& j=js[offset+k+1];
            if(j.broken || !finite(j.p)) {native.reset();return;}
            group.ids[k]=Havok::kInvalidBodyId;
            auto& missing=group.missing[k];
            const unsigned bit=1u<<k;
            if(!span.pitch && (!(group.requested&bit) || retrySeat(group,k,missing))) {
                if(dispatched) continue;
                if(group.requested&bit) {
                    if(!registry.renew(native,k)) {native.reset();return;}
                } else group.requested|=bit;
                dispatched=true;
                if(!VmBridge::PlaceChainLink(group.tickets[k],group.form,owner,j.p))
                    missing=1.15f;
                continue;
            }
            missing+=dt;
            RE::NiPointer<Node> held;
            unsigned id{};
            V p{};
            auto* root=span.pitch?find(assembly.get(),"ARC_Span_"+std::to_string(span.reverse?Lease::count-1-k:k)):
                placedSeat(group,k,owner,world,held,id,p);
            if(span.pitch && (!root || !Havok::LinkPosition(world,root,id,p))) continue;
            if(!root) continue;
            bool duplicate=false;
            for(unsigned prev=0;prev<k;++prev) if(group.ids[prev]==id) duplicate=true;
            if(duplicate) continue;
            group.ids[k]=id;
            V error=p-j.p;
            const float allowance=span.pitch?std::max(3.f,span.pitch*.055f):3.f;
            if(!finite(error) || (!group.peak && error.SqrLength()>=allowance*allowance)) continue;
            V speed=limit((j.p-j.last)*120.f,5.f);
            V vel=limit(speed-error*std::min(32.f,.75f/dt),12.f);
            if(!k && offset) {
                batch.seats[0]={id,p,vel,j.contact};
                batch.flush(span.reel,span.line,world,dt);
                vel=limit(batch.seats[0].velocity,12.f);
            }
            if(!Havok::DriveLink(world,root,id,vel)) continue;
            missing=0;
            ++active;
            if(j.contact) continue;
            const V drift=limit(error,.075f)*std::min(.65f,dt*26.f);
            j.p=j.p+drift;
            j.last=j.last+drift;
        }
        if(!span.pitch) {
            Native::Plan plan{};
            for(unsigned k=1;k<Lease::count;++k) {
                const auto i=offset+k;
                plan[k]={group.ids[k-1],group.ids[k],length(js[i+1].rest-js[i].rest)};
            }
            Native::Submit(world,native,plan);
        }
        if(span.pitch && std::ranges::any_of(group.missing,[](float age){return age>=1.65f;})) {
            native.reset();
            span.independent=true;
            return;
        }
        group.peak=std::max(group.peak,active);
        if(!group.logged && (group.age>1.2f || active==Lease::count)) {
            group.logged=true;
            static unsigned reports{};
            if(reports++<32) REX::INFO("[ChainSpan] ticket {} active {}/6 peak {} after {}s pitch={}cm",
                group.base,active,group.peak,group.age,span.pitch);
        }

    }

    // Fairly rotate through long coils. A ray is a collision query only,
    // never a substitute for the original PMIS or a source of hit events.
    void surfaces(ChainDynamics::Line<V>& line,std::vector<Contact>& out,RE::Actor* actor,
                  V travel,bool fixedEnd,Rig* rig=nullptr,const ChainDynamics::Lease* lease=nullptr,const ChainDynamics::Reel* reel=nullptr) {
        const unsigned offset=reel?reel->feed.count:0;
        auto& js=line.joints;
        if(!actor || js.size()<2 || !WorldRay::Ready()) {out.clear();return;}
        size_t end=1;
        while(end<js.size() && !js[end].broken) ++end;
        if(end<2 || js.front().broken) {out.clear();return;}
        const bool missile=rig && rig->round;
        const float reach=fixedEnd?.58f:missile?.05f:
            rig && rig->stem.ends_with("nunchaku")?.085f:.19f;
        auto probe=[&](V start,V finish) {

            // Ignore only this line's known body slots. An incomplete trace
            // must never certify a clear shortcut through another surface.
            auto own=[&](unsigned slot) {
                if(slot>=0xffffffu) return false;
                // The script may need a tick to disable the previous system.
                // Do not hide scenery that has already reused its body slot.
                if(reel && std::ranges::any_of(reel->retiringIDs,
                    [&](unsigned id){return (id&0xffffffu)==slot;})) {
                    unsigned generation{};
                    V point{},basis[3]{};
                    if(Havok::ContactFrame(Havok::NPWorldOf(actor),slot,generation,point,basis) &&
                       generation!=Havok::kInvalidBodyId)
                        for(unsigned k=0;k<reel->retiringRefs.size();++k)
                            if(reel->retiringRefs[k] && reel->retiringIDs[k]==generation) return true;
                }
                if(reel && reel->pool && std::ranges::any_of(reel->pool->ids,[&](unsigned id){return (id&0xffffffu)==slot;})) return true;
                if(lease && std::ranges::any_of(lease->ids,[&](unsigned id){
                    return (id&0xffffffu)==slot;})) return true;
                return rig && std::ranges::any_of(rig->parts,[&](const Part& p){
                    return (p.body&0xffffffu)==slot;});
            };
            return ChainDynamics::tracePastLinks(start,finish,own,
                [&](V a,V b){return WorldRay::CastFor(actor,a,b);});
        };
        auto clear=[&](V start,V finish) {
            const auto result=probe(start,finish);
            return result.queried && !result.hit;
        };
        // Only slow, still-reachable projectiles may carry an existing bend.
        if(missile && travel.SqrLength()>reach*reach) out.clear();
        auto* world=Havok::NPWorldOf(actor);
        auto carry=[&](Contact& c) {
            unsigned id{};
            V origin{},axes[3]{};
            if(!world || !Havok::ContactFrame(world,c.body,id,origin,axes))
                return c.generation==0xffffffffu;
            return c.rotateWith(id,origin,axes,reach);
        };
        for(auto& c:out)
            if(c.radius==0 && c.link<end && (!carry(c) || !line.follow(c,reach,probe,clear))) c.link=end;
        std::erase_if(out,[&](const Contact& c){return c.link>=end;});
        unsigned tries=2;
        const size_t count=std::min<size_t>(end-1,12);
        for(size_t n=0;n<count;++n) {
            const size_t i=1+line.scanEdge++%(end-1);
            const size_t target=fixedEnd && i+1==js.size()?i-1:i;
            if(std::ranges::any_of(out,[&](const Contact& o){return o.link==target && o.radius==0;})) {
                if(rig && i>offset) {rig->parts[i-offset].probe=js[i].p;rig->parts[i-offset].sampled=true;}
                continue;
            }
            if(target==i) std::erase_if(out,[&](const Contact& o){return o.link==target;});
            auto test=[&](V from,V to,size_t at,bool edge){
                const auto d=(to-from).SqrLength();
                if(!(d>1e-6f && d<100.f)) return;
                const auto hit=probe(from,to);
                if(!hit.hit || !finite(hit.point) || hit.body==0xffffffu) return;
                if(rig && std::ranges::any_of(rig->parts,[&](const Part& p){
                    return (p.body&0xffffffu)==hit.body;})) return;
                if(Havok::OwnsBody(actor,hit.body)) return;
                if(rig && !rig->contactLogged) {
                    rig->contactLogged=true;
                    REX::INFO("[ChainDrive] {} segment {} world hit body {:#x}",rig->stem,at,hit.body);
                }
                if(edge && tries && (fixedEnd || rig) && !(rig && rig->lash.count)) {
                    --tries;
                    if(line.detour(out,at,hit.point,hit.body,reach,clear)) {
                        carry(out.back());
                        return;
                    }
                }
                line.surface(out,at,from,hit.point,hit.normal,hit.body,fixedEnd?.038f:.018f);
            };
            if(fixedEnd && i+1==js.size()) test(js[i].p,js[i-1].p,i-1,true);
            else {
                test(js[i-1].p,js[i].p,i,true);
                V start=js[i].last-travel;
                if(rig && i>offset) {
                    auto& part=rig->parts[i-offset];
                    if(part.sampled) start=part.probe;
                    part.probe=js[i].p;
                    part.sampled=true;
                }
                // Sweep only the distance already traveled by the adaptive lash.
                test(start,rig && rig->lash.count ? js[i].p : js[i].p+(js[i].p-js[i].last),i,false);
            }
        }
    }

    // The engine owns allocation and removal with the NIF. Feed actual body
    // displacement back into the constrained line, then steer each seat using
    // the BS world queue. Never drive the owner, projectile root or a stale ID.
    void bodies(FeedDrive& batch,Rig& rig,RE::Actor* actor,Node* root,V velocity,float dt) {
        using namespace ChainDynamics;
        auto* world=Havok::NPWorldOf(actor);
        if(!world || !actor->parentCell || !(dt>0)) {rig.proxies.clear();return;}
        const auto cell=actor->parentCell->GetFormID();
        unsigned active=0,expected=0;
        rig.boundTime+=dt;
        bool dispatched=false,cut=std::any_of(rig.line.joints.begin(),rig.line.joints.begin()+1+rig.reel.feed.count,[](const auto& j){return j.broken;});
        if(!rig.round) rig.proxies.resize((rig.parts.size()-1+Lease::count-1)/Lease::count);
        for(size_t i=1;i<rig.parts.size();++i) {
            auto& j=rig.line.joints[rig.reel.feed.index(i)];
            auto& part=rig.parts[i];
            part.body=Havok::kInvalidBodyId;
            cut=cut || j.broken;
            if(part.attachment.empty()) continue;
            if(!cut) ++expected;
            Node* seat=cut?nullptr:find(root,part.attachment);
            V pos{};
            unsigned id{};
            auto unique=[&] {
                for(size_t n=1;n<i;++n) if(rig.parts[n].body==id) return false;
                return true;
            };
            bool embedded=seat && Havok::LinkPosition(world,seat,id,pos) && unique() &&
                          (pos-j.p).SqrLength()<2.25f;
            RE::NiPointer<Node> held;
            float* missing=nullptr;
            if(!rig.round) {
                auto& pool=rig.proxies[(i-1)/Lease::count];
                const unsigned k=unsigned((i-1)%Lease::count),bit=1u<<k;
                if(pool && (pool->cell!=cell || pool->owner!=actor->GetFormID() ||
                            !registry.current(pool))) pool.reset();
                if(cut || embedded) {
                    if(pool && (pool->requested&bit)) {
                        if(registry.renew(pool,k)) pool->requested&=~bit;
                        else pool.reset();
                    }
                } else {
                    if(rig.boundTime<.25f || !finite(j.p)) continue;
                    if(!pool) {
                        auto* form=SFCF::Forms::ByEditorID("Arc_ACTI_ChainLink");
                        if(!form) continue;
                        pool=registry.acquire(cell,actor->GetFormID(),form->GetFormID());
                        if(!pool) continue;
                    }
                    missing=&pool->missing[k];
                    if(!(pool->requested&bit) || retrySeat(*pool,k,*missing)) {
                        if(dispatched) continue;
                        if((pool->requested&bit) && !registry.renew(pool,k)) continue;
                        dispatched=true;
                        pool->requested|=bit;
                        if(!VmBridge::PlaceChainLink(pool->tickets[k],pool->form,actor,j.p))
                            *missing=1.15f;
                        continue;
                    }
                    *missing+=dt;
                    seat=placedSeat(*pool,k,actor,world,held,id,pos);
                    if(!seat || !unique() || !((pos-j.p).SqrLength()<2.25f)) continue;
                }
            } else if(!embedded) continue;
            if(cut) continue;
            part.body=id;
            if(missing) rig.proxies[(i-1)/Lease::count]->ids[(i-1)%Lease::count]=id;
            const V error=pos-j.p;
            V desired=velocity+ChainDynamics::limit((j.p-j.last)*(rig.lash.count?1.f/dt:120.f),rig.lash.count?16.f:5.f)
                -ChainDynamics::limit(error*std::min(32.f,.75f/dt),9.f);
            if(i==1 && rig.reel.feed.count) {
                batch.seats[0]={id,pos,desired,j.contact};
                batch.flush(rig.reel,rig.line,world,dt);
                desired=ChainDynamics::limit(batch.seats[0].velocity,14.f);
            }
            if(!Havok::DriveLink(world,seat,id,desired)) continue;
            if(missing) *missing=0;
            ++active;
            if(j.contact || rig.lash.count) continue;
            const V drift=ChainDynamics::limit(error,.065f)*std::min(.65f,dt*26.f);
            j.p=j.p+drift;
            j.last=j.last+drift;
        }
        // Every independent proxy owns its incoming edge, including a
        // transition across batches. Never duplicate an authored NIF joint.
        for(size_t slot=0;slot<rig.proxies.size();++slot) {
            auto& pool=rig.proxies[slot];
            if(!pool) continue;
            if(!pool->requested) {pool.reset();continue;}
            Native::Plan plan{};
            for(unsigned k=0;k<Lease::count;++k) {
                const size_t i=slot*Lease::count+k+1;
                if(i<2 || i>=rig.parts.size() || !(pool->requested&(1u<<k)) ||
                   rig.parts[i].body!=pool->ids[k]) continue;
                const auto j=rig.reel.feed.index(i);
                plan[k]={rig.parts[i-1].body,rig.parts[i].body,
                         length(rig.line.joints[j].rest-rig.line.joints[j-1].rest)};
            }
            Native::Submit(world,pool,plan);
        }
        rig.lastActive=active;rig.lastExpected=expected;
        if(!rig.diagnosed && expected && rig.boundTime>.25f && active<expected) {
            rig.diagnosed=true;
            static unsigned warnings{};
            if(warnings++<12)
                REX::INFO("[ChainDrive] {} native {}/{} after 250ms, surface queries remain active",
                          rig.stem,active,expected);
        }
        if(active && (!rig.reported || active>rig.peakActive)) {
            rig.peakActive=active;
            rig.reported=true;
            REX::INFO("[ChainDrive] {} native bodies driven on {}",active,rig.stem);
        }
    }
    namespace aw=ARC::AdaptiveWhip;
    #include "WhipArm.inl"
    // Solver contacts deflect the line. Only a posed mesh intersection can
    // authorize damage, special impulses or an exposed-hand disarm.
    void meshStrikes(Rig& rig,RE::Actor* actor,Node* root,bool active,float dt) {
        auto& w=aw::state;
        auto& cast=rig.ability;
        const auto phase=active?w.window():0u;
        const auto* spec=aw::profile(rig.weapon);
        // Each previous/current transform pair spans one frame. Polling at
        // 20 Hz would skip eleven of twelve sweep intervals at 240 FPS.
        if(!spec || !rig.ready || SFCF::WorldGate::Paused() ||
            (!phase && (!cast.spell || cast.returning))) return;
        if(phase && spec==&aw::profiles[0] && rig.line.joints.size()>=spec->seats) {
            // Log a bounded sample of the physical stroke, independently of hits.
            static unsigned samples=0;
            if(samples<120 && (w.previous<w.startup && w.age>=w.startup)) {
                ++samples;
                const auto tip=rig.line.joints[spec->last()].p;
                const auto hand=rig.grip-actor->GetPosition();
                const auto end=tip-actor->GetPosition();
                REX::INFO("[AdaptiveWhip] stroke={} grip={:.3f},{:.3f},{:.3f} tip={:.3f},{:.3f},{:.3f} span={:.3f}",
                    w.sequence,hand.x,hand.y,hand.z,end.x,end.y,end.z,tip.GetDistance(rig.grip));
            }
        }
        RE::Actor* focus=nullptr;
        if(!phase && cast.arcs()) {
            if(!cast.focus) return;
            focus=RE::TESForm::LookupByID<RE::Actor>(cast.focus);
            if(!focus) return;
        }
        const auto seat=[&](std::string_view name) {
            for(unsigned i=1;i<rig.parts.size();++i)
                if(name==rig.parts[i].record.nodeName) return i;
            if(name.starts_with("AW_") && name.size()>5 && name[name.size()-3]=='_') {
                const auto digits=name.substr(name.size()-2);
                if(digits[0]>='0' && digits[0]<='9' && digits[1]>='0' && digits[1]<='9')
                    return unsigned((digits[0]-'0')*10+digits[1]-'0');
            }
            return 0u;
        };
        const auto accept=[&](std::string_view name) {
            const auto i=seat(name);
            if(!i || i>=rig.parts.size()) return false;
            const auto link=rig.reel.feed.index(i);
            if(link>=rig.line.joints.size() || rig.line.joints[link].broken) return false;
            // A crack can land on a moving link before the tip. Disarm
            // still requires an actual endpoint intersection below.
            if(phase) return w.move!=aw::hook || i==spec->last();
            return rig.line.joints[link].energy>0 &&
                (!(cast.arcs() || cast.family==ChainMoves::flail || cast.family==ChainMoves::whip) || i+2>=spec->seats);
        };
        MeleeMesh::query(actor,focus,root,spec->editor,accept,[&](const MeleeMesh::Hit& hit) {
            auto* foe=hit.actor;
            const auto id=foe->GetFormID();
            const auto i=seat(hit.node);
            if(hit.shield) {
                if(phase) w.accept(phase,id);
                return false;
            }
            if(!phase) {
                if((cast.arcs() && id!=cast.focus) || std::ranges::find(cast.struck,id)!=cast.struck.end()) return false;
                V dir=foe->GetPosition()-actor->GetPosition();
                dir.z=0;
                if(dir.Unitize()<.001f) return false;
                const auto& a=*cast.spell;
                const auto impulse=dir*a.push+V{dir.y,-dir.x,0}*a.sideways+V{0,0,a.lift*3.f};
                if(Havok::Impulse(foe,impulse*rig.line.joints[rig.reel.feed.index(i)].energy)) {
                    cast.struck.push_back(id);
                    if(cast.arcs()) {cast.focus=0;cast.retarget=0;}
                    VisualFx::OverlayBurst(hit.point,rig.material,.12f);
                }
                return false;
            }
            aw::GripHit grip=aw::GripHit::none;
            if(w.canDisarm(phase,i,true) && w.smoothContact(std::lerp(w.previous,w.age,hit.time))) {
                auto* tree=model(foe);
                auto* tip=find(root,"ProjectileNode");
                if(tip && tip->parent && tip->local.scale>.001f) {
                    const V end=(tip->parent->world*tip->local).translate;
                    const V at=tip->world.translate+(end-tip->world.translate)*hit.time;
                    const auto hand=[&](const char* slot,const char* wrist,const char* finger) {
                        auto* held=find(tree,slot);
                        auto* start=find(tree,wrist);
                        auto* palm=find(tree,finger);
                        return held && start && aw::onHand(hit.point,start->world.translate,(palm?palm:held)->world.translate);
                    };
                    if((at-hit.point).SqrLength()<=.018f*.018f) {
                        if(hand("Weapon","R_Wrist","R_Middle")) grip=aw::GripHit::right;
                        else if(hand("WeaponLeft","L_Wrist","L_Middle")) grip=aw::GripHit::left;
                    }
                }
            }
            if(rig.parts.size()!=spec->seats) return false;
            auto materials=hit.materials;
            const auto& record=rig.parts[i].record;
            if(!materials.specified) {
                const float d=FLP::Catalog::Density(record.material);
                if(std::isfinite(d) && d>0) materials.tool.density=std::clamp(d,.05f,30.f);
                if(std::isfinite(record.hardness)) materials.tool.hardness=std::clamp(record.hardness,0.f,1.f);
            }
            const float fraction=MeleeMesh::seatFraction(i,spec->last(),spec->tipMass,
                [&](unsigned j){return FLP::Catalog::Density(rig.parts[j].record.material);});
            if(aw::hit(id,phase,i,grip,hit.point.x,hit.point.y,hit.point.z,hit.normalSpeed,fraction,materials)) {
                const auto* element=w.fittings.material();
                const auto mat=element?FLP::Catalog::Lookup(element).value_or(rig.material):rig.material;
                VisualFx::OverlayBurst(hit.point,mat,phase==2?.09f:.065f);
                if(element) VisualFx::Overlay(hit.point,rig.lash.plane,mat,12,1.6f,.24f);
            }
            return false;
        },true,phase?dt:0.f);
    }
    // Details are children of the weapon root, outside the FLP physics list.
    void details(Rig& rig,Node* root,Node* mirror,bool active) {
        const auto* spec=aw::profile(rig.weapon);
        const bool ornamented=spec && spec->stem==rig.stem && rig.parts.size()==spec->seats &&
            find(root,spec->core.data());
        // Original models have off-centre pivots and two different long axes.
        // Drive their added surfaces from solved centres in weapon-local space.
        const bool retrofit=ornamented && spec!=&aw::profiles[0];
        // The two Weapon bones have different animated bases. Preserve the
        // camera grip, but carry the solved swing in world axes past the guard.
        // Rotate the entire articulated section together, including braids.
        RE::NiMatrix3 cameraBasis;
        V pivot{};
        bool rebase=false;
        if(active && ornamented && !retrofit && aw::state.move && !aw::state.guard &&
           mirror && mirror!=root && rig.parts[1].held && rig.parts[1].held->parent) {
            auto* joint=rig.parts[1].held.get();
            auto* copy=find(mirror,rig.parts[1].record.nodeName);
            if(copy && copy!=joint && copy->parent && copy->parent->world.scale>.001f) {
                const auto basis=copy->parent->world.rotate.Transpose()*joint->parent->world.rotate;
                const auto& w=aw::state;
                const float blend=aw::ramp(w.age/.12f)*aw::ramp((w.duration-w.age)/.12f);
                // Axis-angle interpolation keeps link lengths unchanged.
                const V x=basis*V{1,0,0},y=basis*V{0,1,0},z=basis*V{0,0,1};
                V axis{y.z-z.y,z.x-x.z,x.y-y.x};
                const float sine=axis.Unitize()*.5f;
                const float cosine=(x.x+y.y+z.z-1.f)*.5f;
                if(sine>.0001f && std::isfinite(cosine)) {
                    cameraBasis=WhipArm::Rotation(axis,-blend*std::atan2(sine,cosine));
                    pivot=joint->local.translate;
                    rebase=true;
                }
            }
        }
        const auto mirrorPose=[&](Node* dst,Node* src,size_t index) {
            dst->local=src->local;
            if(!rebase || index<2) return;
            dst->local.translate=pivot+cameraBasis*(src->local.translate-pivot);
            dst->local.rotate=cameraBasis*src->local.rotate;
        };
        const auto center=[&](size_t index) {
            const auto& part=rig.parts[index];
            const auto& frame=part.held->parent->world;
            const auto& joint=rig.line.joints[rig.reel.feed.index(index)];
            return frame.rotate.Transpose()*(joint.p-frame.translate)*(1.f/frame.scale);
        };
        for(size_t i=0;i<rig.parts.size();++i) {
            auto& part=rig.parts[i];
            auto* seat=part.held.get();
            if(!seat) continue;
            auto* counterpart=mirror && mirror!=root ? find(mirror,part.record.nodeName) : nullptr;
            if(counterpart==seat) counterpart=nullptr;
            if(part.mirror.get()!=counterpart) {
                if(part.mirror) {
                    part.mirror->local.translate=part.base;
                    part.mirror->local.rotate=part.orientation;
                    part.mirror->local.scale=part.scale;
                }
                part.mirror=RE::NiPointer<Node>{counterpart};
            }
            if(counterpart) mirrorPose(counterpart,seat,i);
            if(!ornamented || !seat->parent || !(seat->parent->world.scale>.001f)) continue;
            if(retrofit && (!i || !rig.parts[i-1].held || rig.parts[i-1].held->parent!=seat->parent)) continue;
            auto mount=seat->local;
            if(retrofit) {
                mount.translate=center(i);
                const auto d=mount.translate-center(i-1);
                ChainDynamics::Swing<V> align(V{0,1,0},d);
                const auto x=align(V{1,0,0}),y=align(V{0,1,0}),z=align(V{0,0,1});
                mount.rotate=RE::NiMatrix3(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
            }
            const auto pose=active?aw::state.pose(float(i)/spec->last()):aw::Pose{0,0,0,0,0,aw::Tip::crystal};
            const auto update=[&](const char* label,float amount) {
                const auto name=std::format("AW_{}_{:02}",label,i);
                auto* node=find(root,name);
                if(!node) return;
                node->local=mount;
                node->local.scale*=std::max(.0001f,amount);
                if(active && amount>0 && std::string_view(label)=="Edge" && seat->parent) {
                    // Keep the sharpened flanks in the wrist's cutting plane.
                    const V normal=seat->parent->world.rotate.Transpose()*rig.lash.plane;
                    const V y=mount.rotate*V{0,1,0};
                    V x=ChainDynamics::Swing<V>::cross(y,normal);
                    if(x.Unitize()>.001f) {
                        const V z=ChainDynamics::Swing<V>::cross(x,y);
                        node->local.rotate=RE::NiMatrix3(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
                    }
                }
                if(i && std::string_view(label)=="Rune" && active) {
                    const float a=aw::state.age*4.f,c=std::cos(a),s=std::sin(a);
                    node->local.rotate=seat->local.rotate*RE::NiMatrix3(c,0,s,0,0,1,0,0,-s,0,c,0);
                }
                if(i && std::string_view(label)=="Link") {
                    auto* prior=rig.parts[i-1].held.get();
                    if(prior) {
                        const auto start=retrofit?center(i-1):prior->local.translate;
                        const auto d=mount.translate-start;
                        node->local.translate=start+d*.5f;
                        const auto shape=aw::braidTransform(ChainDynamics::length(d));
                        node->local.scale=prior->local.scale>.001f && seat->local.scale>.001f ? shape.bound:.0001f;
                        if(node->local.scale>.001f) {
                            // FLP's local-axis deformation on a render-only leaf.
                            // Always rebuild from rest. Never stretch the Havok seats.
                            ChainDynamics::Swing<V> align(V{0,1,0},d);
                            auto x=align(V{shape.radial,0,0}),y=align(V{0,shape.axial,0}),z=align(V{0,0,shape.radial});
                            node->local.rotate=RE::NiMatrix3(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
                        }
                    }
                }
                if(mirror && mirror!=root)
                    if(auto* other=find(mirror,name)) mirrorPose(other,node,i);
            };
            if(!i) {update("Hilt",1);update("Core",1);continue;}
            update("Link",1);
            if(i<spec->last()) {update("Vein",1);update("Seam",1);update("Edge",pose.edge);}
            else {
                const auto& w=aw::state;
                const auto tip=active?w.terminal(w.age):aw::Terminal{1,0,0};
                if(retrofit) {
                    update("Core",tip.core);
                    update("Edge",pose.edge);
                } else {
                    update("Core",tip.core);
                    update("Rune",pose.tip==aw::Tip::closed?.55f:1.f);
                    update("Hook",tip.hook);
                    update("Point",tip.point);
                }
                if(auto* socket=find(root,"ProjectileNode"); socket && socket->parent==seat->parent) {
                    socket->local=mount;
                    socket->local.translate+=mount.rotate*V{0,retrofit?spec->apex:tip.exit(),0}*mount.scale;
                    if(!active || w.stowed || seat->local.scale<=.001f) socket->local.scale=.0001f;
                    if(mirror && mirror!=root)
                        if(auto* other=find(mirror,"ProjectileNode"); other && part.mirror &&
                            other->parent==part.mirror->parent) mirrorPose(other,socket,i);
                }
            }
        }
    }
    bool shape(Rig& rig,RE::Actor* actor,float dt,bool reset,V travel) {
        const float yaw=actor->GetAngleZ(),pitch=actor->GetAngleX();
        const V flat{std::sin(yaw),std::cos(yaw),0},right{flat.y,-flat.x,0},up{0,0,1};
        V forward=flat*std::cos(pitch)-up*std::sin(pitch);
        const V normal=flat*std::sin(pitch)+up*std::cos(pitch);
        // Converge the overhead stroke onto the sight line. Never steer at
        // an actor. The link solver and swept mesh still decide contact.
        if(aw::state.rig==&aw::profiles[0] && aw::state.move==aw::crack && !aw::state.anchor.active) {
            const V offset=rig.grip-actor->GetPosition();
            forward=forward-right*(offset.Dot(right)/4.35f)
                +normal*std::clamp((1.34f-offset.z)/4.35f,-.16f,.16f);
            (void)forward.Unitize();
        }
        V axis=rig.parts[1].authored-rig.parts[0].authored;
        if(axis.Unitize()<.001f) axis=forward;
        if(WhipArm::body.socket && aw::state.move && WhipArm::body.drive.SqrLength()>.95f) {
            const auto& w=aw::state;
            const float mix=aw::ramp(w.age/.12f)*aw::ramp((w.duration-w.age)/.14f);
            V guided=axis*(1-mix)+WhipArm::body.drive*mix;
            if(guided.Unitize()>.01f) axis=guided;
        }
        const auto& rotation=rig.parts.front().held->parent->world.rotate;
        V across=rotation*V{1,0,0};
        if(std::abs(across.Dot(axis))>.9f) across=rotation*V{0,1,0};
        if(aw::state.guard && !reset)
            for(const auto& hit:aw::state.loads) rig.lash.strikeGuard(rig.line.joints,hit);
        aw::state.loads.clear();
        return rig.lash.advance(rig.line.joints,aw::state,dt,rig.grip,axis,forward,right,normal,across,reset,travel);
    }
    void animate(Rig& rig,RE::Actor* actor,Node* root,float dt,bool powered,bool adaptive=false,bool stow=false) {
        auto& line=rig.line;
        auto& js=line.joints;
        const bool missile=bool(rig.round);
        const V now=missile?rig.round->GetPosition():actor->GetPosition();
        const V travel=now-rig.previous;
        rig.previous=now;
        bool reset=!rig.ready || travel.SqrLength()>(missile?2500.f:4.f);
        for(size_t i=0;i<rig.parts.size();++i) {
            const size_t link=rig.reel.feed.index(i);
            auto& part=rig.parts[i];
            auto* node=missile?find(root,part.record.nodeName):part.held.get();
            auto& j=js[link];
            if(!node || !node->parent) {line.interrupt(link);return;}
            const auto& t=node->parent->world;
            part.authored=j.rest=t.translate+t.rotate*(part.center*t.scale);
            if(!finite(j.rest)) return;
            if(missile) {j.p=j.p+travel;j.last=j.last+travel;}
            if(reset) j.p=j.last=j.rest;
        }
        rig.ready=true;
        auto& cast=rig.ability;
        if(!missile && &rig==&hands[0]) {
            const auto family=ChainMoves::kind(rig.stem);
            auto& route=ChainMoves::route;
            const bool intact=family!=ChainMoves::none && !reset && js.size()>1 &&
                !std::ranges::any_of(js,[](const auto& j){return j.broken;});
            const unsigned key=route.take(rig.weapon);
            route.bound=intact ? rig.weapon : 0;
            if(!intact || route.previous!=rig.weapon) cast={};
            cast.tick(dt);
            // Keep each family's original paid specials, including chain recall.
            // A cast owns the feed until all temporary links have reeled back.
            const bool nativeSpecial=adaptive && family!=ChainMoves::whip && !stow &&
                !aw::state.guard && !aw::state.move &&
                (cast.spell || !(aw::state.tetherHeld && (key==1 || key==4)));
            if(adaptive && !nativeSpecial) {
                cast={};
                if(intact && !stow && key) aw::state.request=key;
                if(stow || std::ranges::any_of(js,[](const auto& j){return j.broken;})) aw::state.bound=false;
            } else if(intact && cast.recall(key)) VmBridge::NotifyHud("Recalling chain");
            else if(intact && key && cast.start(family,key,[&](float cost){
                const bool paid=!Essence::Exhausted() && Essence::SpendSpell(actor,cost);
                if(!paid) VmBridge::NotifyHud("Insufficient Arcane Essence");
                return paid;
            },rig.reel.feed.count)) {
                const auto notice=std::format("{}  |  Combo {}  |  {:.1f} Essence",cast.spell->name,
                    cast.depth,Essence::SpellCost(actor,cast.nominal));
                VmBridge::NotifyHud(notice.c_str());
                rig.scan=rig.spark=0;
                if(!powered) line.front=0; // restart only the move pulse, preserve an imbued weapon
            }
            if(adaptive) {
                if(stow || std::ranges::any_of(js,[](const auto& j){return j.broken;})) aw::state.bound=false;
                aw::state.special=cast.spell || rig.reel.feed.count;
                if(aw::state.special) adaptive=false;
            }
        }

        const bool stiff=rig.stem.ends_with("launcher") || rig.stem.ends_with("cage") || rig.stem.ends_with("shards");
        const float flex=stiff?.008f:missile?.17f:rig.stem.ends_with("nunchaku")?.28f:1.f;
        V force{0,0,-9.81f*flex};
        if(missile) {
            // Cancel uniform translation but retain lateral inertia on a turn.
            const auto velocity=static_cast<RE::Projectile*>(rig.round.get())->velocity;
            if(!reset && dt>.0001f && finite(velocity))
                force=force-ChainDynamics::limit((velocity-rig.velocity)*(.14f/dt),24.f);
            if(finite(velocity)) rig.velocity=velocity;
        }
        if(!stiff) {
            // Reel in at rest, pay out on a swing, wrap or sustained load.
            const float speed=reset || !(dt>.0001f)?0.f:ChainDynamics::length(js.front().rest-rig.grip)/dt;
            rig.grip=js.front().rest;
            const float load=std::clamp(speed*.35f+line.tension+(line.wrapped?1.f:0.f),0.f,1.f);
            const float target=(missile?.075f:flex*.38f)*(1-load);
            rig.reelAngle=reset?0.f:rig.reelAngle+(target-rig.reelAngle)*(1-std::exp(-12.f*std::clamp(dt,0.f,.1f)));
            if(reset) {
                rig.bend=V{};
                rig.reel.retire();
                rig.contacts.clear();
            }
            FeedDrive batch;
            if(!missile) {
                V delta=js[rig.reel.feed.index(1)].rest-js.front().rest;
                float d=ChainDynamics::length(delta);
                if(d<.001f) {delta=js.back().rest-js.front().rest;d=ChainDynamics::length(delta);}
                bool attacking=false;
                static const RE::BSFixedString attackVar{"IsAttacking"};
                const bool retiring=&rig==&hands[0] && rig.weapon==aw::state.weapon && aw::state.special && !cast.spell;
                const bool swing=missile || (!reset && !adaptive && !retiring && !cast.spell && actor &&
                    actor->GetGraphVariableImplBool(attackVar,attacking) && attacking);
                const float demand=reset || adaptive || retiring?0.f:cast.spell?cast.reach():
                    ChainDynamics::payout(load,swing,line.wrapped,rig.stem.ends_with("nunchaku"));
                feedLinks(batch,rig.reel,line,rig.contacts,actor,demand,dt,std::max(1.f,float(rig.parts[1].record.hp)));
                const auto count=rig.reel.feed.count;
                const V step=d>.001f?delta*(.12f/d):V{0,0,-.12f};
                for(unsigned n=1;n<=count;++n) {
                    js[n].rest=js.front().rest+step*float(n);
                    if(reset) js[n].p=js[n].last=js[n].rest;
                }
                for(size_t n=count+1;n<js.size();++n) js[n].rest=js[n].rest+step*float(count);
            }
            ChainDynamics::flexReach(js,rig.reelAngle,&rig.bend);
            if(cast.arcs() && !cast.returning) {
                if((cast.retarget-=dt)<=0) {
                    cast.retarget=.08f;
                    float reach=.45f;
                    for(size_t i=1;i<js.size();++i) reach+=ChainDynamics::length(js[i].rest-js[i-1].rest);
                    unsigned next=0;
                    float best=1.e6f;
                    for(auto* foe:Targeting::HostilesNearPoint(actor,rig.grip,reach+1.5f)) {
                        unsigned id=foe->GetFormID();
                        if(std::ranges::find(cast.struck,id)!=cast.struck.end()) continue;
                        V goal=foe->GetPosition()+V{0,0,1.f};
                        if(ChainDynamics::length(goal-rig.grip)>reach) continue;
                        float score=(goal-js.back().p).SqrLength();
                        if(id==cast.focus) score*=.4f;
                        if(score<best) {next=id;best=score;}
                    }
                    cast.focus=next;
                    if(cast.struck.size()>=3) cast.recall(1);
                }
                auto* foe=cast.focus?RE::TESForm::LookupByID<RE::Actor>(cast.focus):nullptr;
                if(foe && !foe->IsDead() && foe->parentCell==actor->parentCell)
                    cast.guide(js,foe->GetPosition()+V{0,0,1.f});
            } else if(cast.spell) cast.pose(js,actor->GetAngleZ());
            cast.inherit(js);
            if(adaptive) {
                reset=shape(rig,actor,dt,reset,travel);
            } else rig.lash.count=0;
            if(reset) rig.proxies.clear();
            bodies(batch,rig,actor,root,missile?rig.velocity:V{},dt);
            if(!batch.sent && rig.reel.pool) batch.flush(rig.reel,line,Havok::NPWorldOf(actor),dt);
            if(reset) {
                rig.contacts.clear();
                for(auto& part:rig.parts) part.sampled=false;
            }
            if(adaptive) {
                rig.contacts.clear();
                if(!stow && !reset && aw::state.move && !aw::state.anchor.active && !SFCF::WorldGate::Paused()) {
                    surfaces(line,rig.contacts,actor,V{},false,&rig,nullptr,&rig.reel);
                    rig.lash.deflect(js,rig.contacts);
                    const auto offset=js.size()-rig.parts.size();
                    for(size_t i=1;i<rig.parts.size();++i)
                        rig.parts[i].probe=js[offset+i].p;
                }
                else for(auto& part:rig.parts) part.sampled=false;
            } else if(reset || (rig.scan-=dt)<=0) {
                rig.scan=missile?.025f:.032f;
                surfaces(line,rig.contacts,actor,missile && !reset?travel:V{},false,&rig,nullptr,&rig.reel);
            }
            if(!adaptive) line.step(dt,force,rig.contacts,flex);
        }
        else for(auto& j:js) j.p=j.rest;

        // Losing a feed link detaches the authored section without
        // severing an unrelated constraint inside that section.
        const bool detachedCore=std::any_of(js.begin()+1,js.begin()+1+rig.reel.feed.count,
            [](const auto& q){return q.broken;});
        if(detachedCore) rig.reel.retire();
        const bool poll=missile && (rig.wear-=dt)<=0;
        const bool inspect=poll && FLP::Morph::BrokenCount(rig.round.get(),"*")>0;
        if(poll) rig.wear=.1f;
        for(size_t i=0;i<rig.parts.size();++i) {
            const size_t link=rig.reel.feed.index(i);
            auto& j=js[link];auto& part=rig.parts[i];
            auto* node=missile?find(root,part.record.nodeName):part.held.get();
            if(!node || !node->parent) break;
            if(inspect && !j.broken && FLP::Morph::IsBroken(rig.round.get(),part.record.nodeName)) line.interrupt(link);
            if(!missile && !j.broken && !detachedCore && node->local.scale<.001f)
                node->local.scale=part.scale>.001f?part.scale:1.f;
            if(detachedCore && i) {node->local.scale=.0001f;continue;}
            if(j.broken) {
                cutRig(rig,actor,root,i);
                if(!part.record.hp) break;
                if(missile) {
                    if(!FLP::Morph::IsBroken(rig.round.get(),part.record.nodeName))
                        (void)FLP::Morph::Damage(rig.round.get(),part.record.nodeName,part.record.hp+1);
                } else node->local.scale=.0001f;
                // A disconnected tail cannot stay suspended in the grip.
                for(size_t tail=i+1;tail<rig.parts.size();++tail) {
                    auto& detached=rig.parts[tail];
                    if(missile) FLP::Morph::HideSegment(rig.round.get(),detached.record.nodeName);
                    else if(detached.held) detached.held->local.scale=.0001f;
                }
                part.record.hp=0;
                VisualFx::OverlayBurst(j.p,rig.material,.14f);
                break;
            }
            if(!stiff && i) {
                const auto& t=node->parent->world;
                if(!(t.scale>.001f)) continue;
                const auto inv=t.rotate.Transpose();
                const V shift=inv*(j.p-part.authored)*(1.f/t.scale);
                node->local.translate=part.base+shift;
                // Never use an ornamental shell as the last link's tangent.
                if(!missile || part.record.nodeName.starts_with("Links_")) {
                    const size_t next=i+1<rig.parts.size() && !js[link+1].broken &&
                        (!missile || rig.parts[i+1].record.nodeName.starts_with("Links_")) ? i+1:i;
                    const ChainDynamics::Swing<V> swing(inv*(rig.parts[next].authored-rig.parts[i-1].authored),
                                                         inv*(js[rig.reel.feed.index(next)].p-js[link-1].p));
                    const auto x=swing(V{1,0,0}),y=swing(V{0,1,0}),z=swing(V{0,0,1});
                    const RE::NiMatrix3 delta(x.x,y.x,z.x,0,x.y,y.y,z.y,0,x.z,y.z,z.z,0);
                    node->local.rotate=delta*part.orientation;
                    node->local.translate=part.center+shift-swing(part.center-part.base);
                }
            }
        }
        powered=powered || cast.spell || (adaptive && aw::state.anchor.active);
        line.pulse(dt,powered,missile?38.f:7.f);
        // Only a live, energised link in measured contact can affect an actor.
        if(!aw::profile(rig.weapon) && cast.spell && !cast.returning && (cast.scan-=dt)<=0 && !rig.contacts.empty()) {
            cast.scan=.05f;
            for(auto* victim:Targeting::HostilesNearPoint(actor,rig.grip,5.f)) {
                auto id=victim->GetFormID();
                if(std::ranges::find(cast.struck,id)!=cast.struck.end()) continue;
                for(auto& c:rig.contacts) {
                    if(!c.link || c.link>=js.size() || !js[c.link].contact || !js[c.link].energy ||
                       !Havok::OwnsBody(victim,c.body)) continue;
                    if(cast.arcs() && (id!=cast.focus || c.link+2<js.size())) continue;
                    if((cast.family==ChainMoves::flail || cast.family==ChainMoves::whip) &&
                        c.link+2<js.size()) continue;
                    V dir=victim->GetPosition()-actor->GetPosition();
                    dir.z=0;
                    if(dir.Unitize()<.001f) continue;
                    const auto& a=*cast.spell;
                    V impulse=dir*a.push+V{dir.y,-dir.x,0}*a.sideways+V{0,0,a.lift*3.f};
                    if(Havok::Impulse(victim,impulse*js[c.link].energy)) {
                        cast.struck.push_back(id);
                        if(cast.arcs()) {cast.focus=0;cast.retarget=0;}
                        VisualFx::OverlayBurst(js[c.link].p,rig.material,.12f);
                    }
                    break;
                }
            }
        }
        if(powered && (rig.spark-=dt)<=0) {
            rig.spark=missile?.035f:.055f;
            if(js.front().energy>0) {
                // After arrival send trailing waves without resetting gameplay charge.
                const float waveDistance=line.wave();
                VisualFx::Overlay(line.glow(waveDistance),{0,0,1},rig.material,1u,
                    .13f/(1.f+.25f*std::min(waveDistance,line.distance)),.045f);
            }
        }
    }
    void track(RE::Projectile* p,RE::SpellItem* spell,std::string_view recipe) {
        constexpr std::string_view prefix="Arc_Proj_Imported_d2_fx_chm_";
        if(recipe.find(prefix)==recipe.npos || !Stages().enabled || flying.size()>=48) return;
        auto doc=nlohmann::json::parse(recipe,nullptr,false);
        if(!doc.is_array() || doc.size()!=3 || !doc[2].contains("record")) return;
        const auto& row=doc[2]["record"];
        if(!row.is_array() || row.empty() || !row[0].is_string()) return;
        std::string_view key=row[0].get_ref<const std::string&>();
        if(!key.starts_with(prefix)) return;
        key.remove_prefix(prefix.size());
        if(key.empty() || key.size()>16 || key.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=key.npos) return;
        auto& r=flying[p->GetFormID()];
        r.close();
        r.stem="d2_fx_chm_"+std::string(key);
        r.round=RE::NiPointer<RE::TESObjectREFR>{p};
        r.material=FLP::Catalog::Lookup(SpellForms::TraitsFor(spell).impactMaterial).value_or(FLP::Catalog::Lookup("iron").value_or(0u));
    }
    // A very close hit can precede the pulse. Retain only identity and
    // confirmed contact data. Never cast a second projectile or replay MGEFs.
    struct Arrival {
        RE::TESFormID caster,victim;
        RE::TESObjectCELL* cell;
        V point;
        float remaining;
        std::string recipe;
    };
    std::vector<Arrival> pending;
    void deliver(RE::Projectile* p,RE::Actor* caster,RE::Actor* victim,V point,std::string_view recipe) {
        auto it=flying.find(p->GetFormID());
        if(it!=flying.end() && it->second.round.get()==p && it->second.ready) {
            auto& line=it->second.line;
            if(std::ranges::any_of(line.joints,[](const auto& j){return j.broken;})) return;
            if(!line.conducting && pending.size()<48) {
                const float delay=std::clamp((line.distance-line.front)/38.f,0.f,.25f);
                pending.push_back({caster->GetFormID(),victim?victim->GetFormID():0,
                    caster->parentCell,point,delay,std::string(recipe)});
                return;
            }
        }
        ChainMagic::impact(caster,victim,point,recipe);
    }
    void tick(float dt) {
        VmBridge::RetireChainLinks();
        std::erase_if(fragments,[&](Debris& d){return (d.seconds-=dt)<=0;});
        std::vector<Arrival> due;
        std::erase_if(pending,[&](Arrival& a){
            if((a.remaining-=dt)>0) return false;
            due.push_back(std::move(a));
            return true;
        });
        for(const auto& a:due) {
            auto* owner=RE::TESForm::LookupByID<RE::Actor>(a.caster);
            auto* target=a.victim?RE::TESForm::LookupByID<RE::Actor>(a.victim):nullptr;
            if(owner && owner->parentCell==a.cell && !owner->IsDead())
                ChainMagic::impact(owner,target,a.point,a.recipe);
        }
        for(auto it=flying.begin();it!=flying.end();) {
            auto& r=it->second;
            auto* p=static_cast<RE::Projectile*>(r.round.get());
            if(r.ended && r.registered && p && !p->IsDeleted() && !p->IsDisabled() && Has3D(p))
                (void)FLP::Morph::DamageAll(p,Stages().burst);
            if(r.ended || (r.age+=dt)>15 || !p || p->IsDeleted() || p->IsDisabled()) {
                r.close();it=flying.erase(it);continue;
            }
            ++it;
            auto* root=model(p);
            if(!root) continue;
            if(r.parts.empty() && !bind(r,p,root)) {
                if(r.age>.35f) r.ended=true;
                continue;
            }
            auto* ref=ResolveRefrHandle(p->shooterHandle);
            auto* actor=ref?ref->As<RE::Actor>():nullptr;
            if(actor && actor->parentCell==p->parentCell) animate(r,actor,root,dt,true);
        }
    }
    void end(RE::Projectile* p) {
        auto it=flying.find(p->GetFormID());
        if(it!=flying.end() && it->second.round.get()==p) it->second.ended=true;
    }
    float idleScan{};
    void weapons(float dt) {
        WhipArm::clear();
        aw::state.bound=false;
        if(auto* ui=RE::UI::GetSingleton(); ui &&
            (ui->IsMenuOpen(RE::BSFixedString{"WeaponsCraftingMenu"}) ||
             ui->IsMenuOpen(RE::BSFixedString{"WeaponModificationMenu"}) ||
             ui->IsMenuOpen(RE::BSFixedString{"InventoryMenu"}))) return;
        struct ResetRoute {
            bool updated{};
            ~ResetRoute() { if(!updated) ChainMoves::route={}; }
        } mainHand;
        auto* player=Essence::PlayerActor();
        if(!player || player->IsDead() || !player->parentCell || !Stages().enabled) {
            for(auto& r:hands) r.close();
            return;
        }
        // No per-frame inventory walks while no segmented gear is equipped.
        if(!hands[0].weapon && !hands[1].weapon && (idleScan-=dt)>0) return;
        idleScan=.12f;
        for(unsigned h=0;h<2;++h) {
            auto& r=hands[h];
            auto* w=WeaponRunes::Weapon(h!=0);
            if(!w && !r.weapon) continue;
            if(!w || !(w->HasKeywordString(Targeting::kMagitechMeleeKeyword) ||
                       w->HasKeywordString(Targeting::kMagitechLauncherKeyword))) {
                if(r.weapon) r.close();
                continue;
            }
            if(r.weapon!=w->GetFormID()) {
                r.close();
                for(auto name:{"Chain","Flail","Nunchaku","Rope","Whip","Launcher"}) {
                    const auto edid=std::string("Arc_Weap_Magitech")+name;
                    if(SFCF::Forms::ByEditorID<RE::TESObjectWEAP>(edid)==w) {
                        r.stem=std::string("weap_magitech_")+name;
                        std::ranges::transform(r.stem,r.stem.begin(),[](unsigned char c){return char(std::tolower(c));});
                        break;
                    }
                }
                r.weapon=w->GetFormID();
            }
            if(r.stem.empty()) continue;
            const bool drawn=(reinterpret_cast<const std::uint8_t*>(player)[0xFC]&7)>=3;
            const auto* marker=WeaponVisibility::grip(r.stem);
            auto socket=[&](Node* modelRoot)->Node* {
                auto* hand=find(modelRoot,h?"WeaponLeft":"Weapon");
                auto* grip=find(hand,marker);
                if(!grip) return nullptr;
                WeaponVisibility::recover(hand,grip,drawn,[&](Node* dirty){
                    RE::NiUpdateData update{};
                    (void)dirty->UpdateWorldData(&update);
                    (void)dirty->UpdateTransformAndBounds(&update);
                    static unsigned reports{};
                    if(reports++<12) REX::INFO("[WeaponVisibility] {} hand={} restored grip world={} radius={}",
                        r.stem,h,grip->world.scale,grip->worldBound.radius);
                });
                return hand;
            };
            // Keep Havok tickets on the world skeleton across POV switches.
            // FP view-space coordinates cannot anchor world collision bodies.
            auto* worldSocket=socket(model(player));
            auto* viewSocket=socket(Muzzle::ViewModel(player));
            auto* root=worldSocket ? worldSocket : viewSocket;
            auto* alternate=root==worldSocket ? viewSocket : nullptr;
            if(!root) {r.close();continue;}
            if(!r.parts.empty() && find(root,r.parts.front().record.nodeName)!=r.parts.front().held.get()) {
                r.restore();r.released=0;r.proxies.clear();r.parts.clear();r.ready=false;
                r.reported=r.diagnosed=r.contactLogged=false;
                r.boundTime=0;r.peakActive=0;
            }
            if(r.parts.empty() && !bind(r,player,root)) {
                // Some first-person rigs expose an empty Weapon socket before
                // the model attaches. Never bind another hand or the actor root.
                if(!alternate || alternate==root || !bind(r,player,alternate)) continue;
                root=alternate;
                alternate=nullptr;
            }
            const auto coat=ChainDynamics::coating;
            if(r.coat!=coat) {r.line.front=0;r.coat=coat;r.spark=0;}
            r.material=FLP::Catalog::Lookup(ChainDynamics::medium).value_or(FLP::Catalog::Lookup("iron").value_or(0u));
            const auto* spec=aw::profile(r.weapon);
            const bool fitted=!h && root==worldSocket && spec && spec->stem==r.stem && r.parts.size()==spec->seats &&
                find(root,"AW_Edge_01") && find(root,spec->core.data()) &&
                (spec!=&aw::profiles[0] || find(root,"AW_Point_11"));
            const bool adaptive=fitted && (!drawn || r.weapon==aw::state.weapon);
            if(adaptive) {
                aw::state.stowed=!drawn;
                aw::state.rig=spec;
            }
            if(adaptive && drawn) aw::state.bound=true;
            if(adaptive && drawn && aw::state.move) {
                auto* body=model(player);
                auto* view=Muzzle::ViewModel(player);
                WhipArm::body.apply(body,player,false);
                WhipArm::body.trace(false);
                if(view && view!=body) {
                    WhipArm::camera.apply(view,player,true);
                    WhipArm::camera.trace(true);
                }
            }
            animate(r,player,root,dt,Imbue::Count() && ChainDynamics::owner==player->GetFormID(),adaptive,!drawn);
            if(r.ready) details(r,root,alternate,adaptive && !aw::state.special);
            if(drawn && !h && root==worldSocket && (adaptive || r.ability.spell))
                meshStrikes(r,player,root,adaptive && !aw::state.special,dt);
            // The sidecar order is for physics. Resolve the render grip by
            // its marker, independently of any feed or ornament ordering.
            const bool connected=r.ready && !r.parts.empty() && !r.line.joints.empty() && !r.line.joints.front().broken;
            static RE::TESFormID lastDrawn[2]{};
            if(drawn && connected && lastDrawn[h]!=r.weapon) {
                lastDrawn[h]=r.weapon;
                auto* parent=r.parts.front().held->parent;
                REX::INFO("[ChainMount] {} grip={} parent={} view={} hand={}",r.stem,marker,
                    parent && parent->name.c_str()?parent->name.c_str():"",root!=worldSocket,h);
            }
            if(drawn && connected) {
                auto* gripNode=find(root,marker);
                if(gripNode && gripNode->local.scale>.001f)
                    WeaponVisibility::publish(root,gripNode,h!=0,root!=worldSocket,true,WhipArm::body.snapshot(root));
                // Publish the FP mirror without a second set of bodies.
                if(alternate && alternate!=root) {
                    auto* bodyGrip=find(alternate,marker);
                    if(bodyGrip && bodyGrip!=gripNode && bodyGrip->local.scale>.001f)
                        WeaponVisibility::publish(alternate,bodyGrip,h!=0,true,true,WhipArm::camera.snapshot(alternate));
                }
            }
            if(!h && r.ready) mainHand.updated=true;
        }
    }
    void clear() {
        WhipArm::clear();
        for(auto& [id,r]:flying) r.close();
        fragments.clear();
        ChainMoves::route={};
        ChainDynamics::registry.clear();
        VmBridge::RetireChainLinks();
        flying.clear();
        pending.clear();
        for(auto& r:hands) r.close();
    }
}
