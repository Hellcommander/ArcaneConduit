static void AstralSound(const Cast& c) {
    if (c.Type()>Kind::ASRend) {
        Audio::Play(c.Type()==Kind::ASChill ? "d2_asm_astral_frost_aura" :
            c.Type()==Kind::ASBacklash ? "d2_asm_corruption_burst" :
            c.Type()==Kind::ASBurst || c.Type()==Kind::ASShove ? "d2_asm_rupture_spark_chain" :
            "d2_asm_astral_frostline",c.origin,false);
        return;
    }
    static constexpr const char* cues[]={"d2_asm_astral_frostline","d2_asm_astral_riftchain","d2_asm_astral_collapse","d2_asm_summon_astral_wisp_swarm","d2_asm_wisp_powered_swap","d2_asm_astral_mantle","d2_asm_astral_recrystallization","d2_asm_astral_discharge","d2_asm_astral_frost_charge","d2_asm_astral_crystal_cage","d2_asm_astral_windstorm_barrier","d2_asm_astral_wisp_ambush","d2_asm_astral_soul_rend"};
    static_assert(std::size(cues)==int(Kind::ASRend)-int(Kind::ASFrostline)+1);
    Audio::Play(cues[int(c.Type())-int(Kind::ASFrostline)],c.origin,false);
}
static bool AstralVisible(const Cast& c,RE::Actor* a,Point at,RE::Actor* v) {
    // Frenzy may broaden the engine's branch query. Astral attacks always exclude allies.
    return v && v!=a && !v->IsPlayerRef() && v->IsHostileToActor(a) && VenomVisible(c,a,at,v);
}
// Shared by direct casts and impact fields. No wisp or mark survives a cell change.
static void AgeAstral(float dt) {
    std::erase_if(pools,[&](auto& e) {
        auto& p=e.second;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(e.first);
        if ((p.tired-=dt)<=0) p.fatigue=0;
        if ((p.crystal-=dt)<=0) p.residue=0;
        p.overdraw-=dt;
        return !a || a->IsDead() || SteelRain::Cell(a)!=p.cell || (!p.fatigue && !p.residue && p.overdraw<=0);
    });
    std::erase_if(frostMarks,[&](auto& e) {
        auto& m=e.second;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(RE::TESFormID(e.first>>32));
        auto* v=RE::TESForm::LookupByID<RE::Actor>(RE::TESFormID(e.first));
        if (!v || !a || a->IsDead() || SteelRain::Cell(v)!=m.cell || SteelRain::Cell(a)!=m.cell) return true;
        if (v->IsDead()) {
            auto* av=RE::ActorValue::GetSingleton();
            if (m.frost && m.reclaim && av && av->oxygen)
                a->RestoreActorValue(*av->oxygen,float(std::min(30,5+m.reclaim)));
            return true;
        }
        if ((m.cold-=dt)<=0) m.frost=m.reclaim=0;
        if ((m.taint-=dt)<=0) m.corruption=0;
        return !m.frost && !m.corruption;
    });
}
static RE::Actor* AstralTarget(Cast& c,RE::Actor* a,Point at,float range) {
    RE::Actor* result=nullptr;
    for (auto* v:Targeting::HostilesNearPoint(a,at,range+1.f)) {
        float distance=at.GetDistance(v->GetPosition()+Point{0,0,.8f});
        if (distance<=range && !c.volley.contains(v->GetFormID()) && AstralVisible(c,a,at,v)) {
            result=v; range=distance;
        }
    }
    return result;
}
static bool PrepareAstral(Cast& c,RE::Actor* a) {
    auto& p=c.plan;
    auto& pool=pools.at(c.caster);
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const auto base=a->GetPosition();
    auto from=c.origin+up;
    auto dir=Bearing(a->GetAngleZ());
    if (p.pattern->AstralRay()) {
        if (!c.missileContact && c.origin.GetDistance(base)<1.f) {
            from=base+Point{0,0,1.5f};
            Point eye{},look{};
            if (FLP::Emit::AimLook(a,eye,look) && look.Unitize()>0) dir=look;
            else dir=dir*std::cos(a->GetAngleX())+Point{0,0,-std::sin(a->GetAngleX())};
        } else {
            auto offset=c.origin-base;
            offset.z=0;
            if (offset.Unitize()>0) dir=offset;
        }
    }
    if (k==Kind::ASSwarm) {
        int count=0;
        for (auto& w:active) if (!w.consumed && w.caster==c.caster && w.cell==c.cell && w.Type()==k) ++count;
        if (count>=std::min(6,1+c.Mod(Passive::AstralCommand)+c.On(Passive::AsmNexus))) return false;
    }
    if (k==Kind::ASSwap || k==Kind::ASCharge) {
        auto* v=AstralTarget(c,a,from,4.f);
        if (!v || !Open(a,base+up,v->GetPosition()+up,.7f)) return false;
        Cast* fuel=nullptr;
        float distance=1e6f;
        for (auto& w:active) if (w.Type()==Kind::ASSwarm && w.echoDelay<=0 && !w.consumed && w.cell==c.cell && w.caster==c.caster) {
            const float r=w.lanes[0].pos.GetDistance(k==Kind::ASSwap ? base : from);
            if (r<distance) { fuel=&w; distance=r; }
        }
        if (!fuel) return false;
        if (k==Kind::ASSwap) {
            auto dest=v->GetPosition(), back=base;
            if (!Floor(a,dest) || !Floor(v,back) || !Open(a,dest+up,dest+up*2.f,.15f) ||
                !Open(v,back+up,back+up*2.f,.15f)) return false;
            v->SetPosition(back,true);
            a->SetPosition(dest,true);
            c.origin=back;
            from=back+up;
        } else {
            from=base+up;
            c.lanes[0].prey=v->GetFormID();
        }
        fuel->consumed=true;
        pool.residue=std::min(3,pool.residue+1);
        pool.crystal=60.f;
    }
    if (k==Kind::ASCrystal || k==Kind::ASCage || k==Kind::ASOmega) --pool.residue;
    if (k==Kind::ASDischarge) {
        pool.fatigue=0;
        (void)Motion::Push(a,Bearing(a->GetAngleZ()+tau*.25f)*3.f);
    } else if ((p.pattern->AstralRay() && k<=Kind::ASCollapse) || k==Kind::ASMantle || k==Kind::ASBarrier) {
        pool.tired=10.f;
        if (++pool.fatigue>=15) {
            pool.fatigue=0; pool.overdraw=12.f;
            Audio::Play("d2_asm_astral_overdrawn",base,false);
            VisualFx::OverlayBurst(base+up,static_cast<unsigned>(Mat::Ice),1.f);
        }
    }
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.pos=from;
        l.dir=Bearing(tau*i/p.lanes);
        if (k==Kind::ASCage) l.pos+=l.dir*p.reach;
        if (p.pattern->AstralRay()) {
            float angle=(i-(p.lanes-1)*.5f)*.18f;
            l.dir={dir.x*std::cos(angle)+dir.y*std::sin(angle),dir.y*std::cos(angle)-dir.x*std::sin(angle),dir.z};
        }
        l.previous=l.pos;
    }
    // Only the strongest tier of each movement family fires.
    int forward=c.Mod(Passive::AstralCharge5Amp) ? 5 : c.Mod(Passive::AstralChargeAmp) ? 1 : 0;
    int side=c.Mod(Passive::AstralSidestep4Amp) ? 4 : c.Mod(Passive::AstralSidestep3Amp) ? 3 :
        c.Mod(Passive::AstralSidestep2Amp) ? 2 : c.Mod(Passive::AstralSidestepAmp) ? 1 : 0;
    if (forward || side || c.Mod(Passive::AstralBackstepAmp)) {
        auto heading=c.origin-base;
        heading.z=0;
        if (heading.Unitize()<.5f) heading=Bearing(a->GetAngleZ());
        auto delta=heading*float(forward-(c.Mod(Passive::AstralBackstepAmp) ? 1 : 0))
            +Point{heading.y,-heading.x,0}*float(side);
        float dist=delta.Unitize();
        auto end=base+delta*dist;
        if (dist>0 && Floor(a,end) && std::abs(end.z-base.z)<1.f && Open(a,base+up,end+up))
            (void)Motion::Push(a,delta*std::min(10.f,2.5f*dist));
    }
    const int extra=c.Mod(Passive::AstralOverdrawnAmp);
    if (extra) {
        pool.fatigue=std::min(14,pool.fatigue+5);
        pool.tired=10.f;
        pool.overdraw=12.f;
        Audio::Play("d2_asm_astral_overdrawn",base,false);
    }
    // Roll once per cast, never per actor, lane or frame.
    const bool echo=c.On(Passive::AsmEcho) && ((c.id*2246822519ULL)^c.caster)%100<8;
    if (echo) {
        pool.tired=10.f;
        if (++pool.fatigue>=15) { pool.fatigue=0; pool.overdraw=12.f; }
    }
    const auto* av=RE::ActorValue::GetSingleton();
    if (av && av->oxygen && (c.On(Passive::AsmRecovery) || c.On(Passive::AsmGlide)))
        a->RestoreActorValue(*av->oxygen,float(c.On(Passive::AsmRecovery)+2*c.On(Passive::AsmGlide)));
    if (av && av->health && c.On(Passive::AsmRecovery)) a->RestoreActorValue(*av->health,1.f);
    if (k==Kind::ASSense || c.On(Passive::AsmPerception)) {
        const float radius=k==Kind::ASSense ? p.reach : 22.f;
        for (auto* v:Targeting::HostilesNearPoint(a,base,radius)) if (AstralVisible(c,a,base+up,v))
            VisualFx::OverlayBurst(v->GetPosition()+up,static_cast<unsigned>(Mat::Plasma),.65f);
        for (auto& w:active) if (w.cell==c.cell && !w.consumed && w.echoDelay<=0 &&
            (w.Type()==Kind::ASSwarm || w.Type()==Kind::ASCrystal || w.Type()==Kind::ASOmega) &&
            base.GetDistance(w.lanes[0].pos)<=radius)
            VisualFx::OverlayBurst(w.lanes[0].pos,static_cast<unsigned>(Mat::Ice),.7f);
    }
    c.repeat=echo || extra || (c.Mod(Passive::AstralEchoAmp) &&
        ((c.id*2654435761ULL)^(c.id>>4)^c.caster)%100<20);
    if (c.Mod(Passive::AstralClaritySurgeAmp))
        c.leech=std::min(60.f,15.f+c.Mod(Passive::AstralClaritySurgeAmp)*2.f);
    AstralSound(c);
    c.reactions.resize(7);
    c.reactions[5].Reaction("Arc_MGEF_Decay",4,3);
    c.reactions[6].Reaction("Arc_MGEF_Arc",12,0);
    c.reactions[2].Reaction("Arc_MGEF_Dazzle",40,4);
    c.reactions[3].Reaction("Arc_MGEF_Slow",25,3);
    c.reactions[4].Reaction("Arc_MGEF_Contact",30,0);
    c.reactions[0].Reaction("Arc_MGEF_Contact",2,0);
    c.reactions[1].Reaction("Arc_MGEF_Contact",20,0);
    return true;
}
static void AstralHit(Cast& c,RE::Actor* a,RE::Actor* v,Point source,int stacks,Point force={}) {
    auto id=v->GetFormID();
    auto& m=frostMarks[(std::uint64_t(c.caster)<<32)|id];
    if (m.cell!=c.cell) m={c.cell};
    const int challenge=c.Mod(Passive::AstralChallengerIIAmp) ? 2 : c.Mod(Passive::AstralChallengerIAmp) ? 1 : 0;
    stacks+=challenge+(c.Mod(Passive::FrostbiteConvergenceAmp) ? 2 : 0)+(c.Mod(Passive::FrostburnNovaAmp) ? 3 : 0);
    m.cold=8.f;
    m.frost=std::min(20,m.frost+stacks);
    m.reclaim=std::max(m.reclaim,c.Mod(Passive::ColdReclamation));
    const Point up{0,0,.8f};
    const auto at=v->GetPosition()+up;
    auto apply=[&](auto& fx,RE::Actor* target){fx.Rearm(target->GetFormID()); fx.Apply(a,target);};
    if (c.On(Passive::AsmAnalysis)) { Passive::MarkTarget(v,4); apply(c.reactions[3],v); }
    if (c.On(Passive::AsmFlame)) apply(c.reactions[5],v);
    if (c.On(Passive::AsmWind)) apply(c.reactions[3],v);
    if (c.On(Passive::AsmThunder)) apply(c.reactions[2],v);
    if (c.On(Passive::AsmStone)) {
        auto dir=at-source;
        if (dir.Unitize()>0) force+=dir*5.f;
    }
    if (c.On(Passive::AsmNexus)) { Passive::MarkTarget(v,5); apply(c.reactions[0],v); }
    if (c.Type()==Kind::ASRend || c.Type()==Kind::ASBacklash) {
        m.taint=10.f; m.corruption+=3;
        Passive::MarkTarget(v,m.corruption);
        if (m.corruption>=5) {
            m.corruption=0;
            Audio::Play("d2_asm_corruption_burst",at,false);
            VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Plasma),.85f);
            for (auto* other:Targeting::HostilesNearPoint(a,at,4.f)) if (AstralVisible(c,a,at,other)) {
                apply(c.reactions[1],other);
                if (other==v) continue;
                auto& near=frostMarks[(std::uint64_t(c.caster)<<32)|other->GetFormID()];
                near.cell=c.cell; near.taint=10.f; near.corruption=std::min(4,near.corruption+1);
            }
        }
    }
    if (force.SqrLength()>0) (void)Motion::Push(v,force);
    Flash(source,at,unsigned(c.id+id),false);
    Spray(at,up,Mat::Ice,3.f,6);
    const auto* av=RE::ActorValue::GetSingleton();
    const float before=c.leech>0 && av && av->health ? a->GetActorValue(*av->health) : 0.f;
    const float victimHealth=before>0 ? v->GetActorValue(*av->health) : 0.f;
    if (challenge) Passive::MarkTarget(v,challenge*3);
    if (challenge || c.Mod(Passive::AstralBurnStaminaAmp)) {
        if (av && av->oxygen) v->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,
            -(challenge+std::min(30.f,5.f*c.Mod(Passive::AstralBurnStaminaAmp))));
        apply(c.reactions[3],v);
    }
    if (c.Mod(Passive::AstralBurningLightAmp)) {
        apply(c.reactions[2],v);
        VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Ember),.45f);
        if (c.proc<=c.plan.elapsed) {
            Audio::Play("d2_asm_stamina_burning_light_trigger",at,false);
            c.proc=c.plan.elapsed+1.f;
        }
    }
    apply(c.contact,v);
    if (before>0) {
        float loss=victimHealth-std::max(0.f,v->GetActorValue(*av->health));
        float recovered=std::min(c.leech,.4f*loss);
        if (recovered>0) { a->RestoreActorValue(*av->health,recovered); c.leech-=recovered; }
    }
    if (c.Mod(Passive::FrostburnNovaAmp) && m.frost>=10) {
        const int count=m.frost;
        m.frost=0;
        Audio::Play("d2_asm_shatterfrost_collapse",at,false);
        VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Ice),1.2f);
        for (auto* other:Targeting::HostilesNearPoint(a,at,4.f)) if (AstralVisible(c,a,at,other)) {
            apply(c.reactions[4],other);
            for (int j=10;j<count;++j) apply(c.reactions[0],other);
        }
    }
    for (int i=0;i<=m.frost/5;++i) apply(c.reactions[0],v);
    if (c.Type()==Kind::ASCollapse || c.Type()==Kind::ASDischarge)
        for (int i=0;i<c.rank/3;++i) apply(c.reactions[1],v);
    const int rupture=c.Mod(Passive::AstralRupture);
    if (rupture && !c.spent && (c.Type()!=Kind::ASFrostline || (c.id*2654435761ULL+c.caster)%100<50)) {
        c.spent=true;
        Audio::Play("d2_asm_rupture_spark_chain",at,false);
        int left=std::min(10,2+rupture/3);
        for (auto* other:Targeting::HostilesNearPoint(a,at,7.f)) if (other!=v && AstralVisible(c,a,at,other)) {
            Flash(at,other->GetPosition()+up,unsigned(c.id+left),false);
            apply(c.reactions[1],other);
            if (!--left) break;
        }
    }
}

static void AstralPulse(Cast& c,RE::Actor* a,int n) {
    auto& p=c.plan;
    auto& lead=c.lanes[0];
    const auto k=c.Type();
    const auto now=p.Due(n);
    const Point up{0,0,.8f};
    const auto center=a->GetPosition()+up;
    const auto origin=c.origin+up;
    if (k==Kind::ASSense) return;
    if (p.pattern->AstralRay()) {
        for (int i=0;i<p.lanes;++i) {
            auto& l=c.lanes[i];
            if (l.blocked) continue;
            l.previous=l.pos;
            const auto end=l.pos+l.dir*(p.reach/p.steps);
            auto ray=WorldRay::CastFor(a,l.pos,end);
            l.pos=ray.hit ? ray.point : end;
            l.blocked=ray.hit;
            Spray(l.pos,l.dir*(-1.f),Mat::Ice,2.f,3);
            for (auto* v:Targeting::HostilesNearPoint(a,l.previous,p.reach/p.steps+2.f)) {
                if (c.volley.contains(v->GetFormID()) || !AstralVisible(c,a,l.previous,v)) continue;
                const auto diff=v->GetPosition()+up-l.previous;
                const auto t=std::clamp(diff.x*l.dir.x+diff.y*l.dir.y+diff.z*l.dir.z,0.f,l.pos.GetDistance(l.previous));
                if ((diff-l.dir*t).SqrLength()>c.width*c.width*(k==Kind::ASCollapse ? 2.25f : .81f)) continue;
                c.volley[v->GetFormID()]=1;
                AstralHit(c,a,v,l.previous,k==Kind::ASCollapse ? 2 : 1,
                    k==Kind::ASCyclone ? l.dir*9.f+up*3.f : k==Kind::ASShove ? l.dir*4.f :
                    k==Kind::ASRiftchain ? Point{l.dir.y,-l.dir.x,0}*4.f : k==Kind::ASCollapse ? l.dir*5.f : Point{});
                if (k==Kind::ASBurst || (k==Kind::ASRiftchain && c.On(Passive::AsmNexus) &&
                    !c.endedChain && ((c.id*3266489917ULL)^c.caster)%100<15)) {
                    c.endedChain=true;
                    auto at=v->GetPosition()+up;
                    for (int j=0;j<2;++j) {
                        auto* next=AstralTarget(c,a,at,7.f);
                        if (!next) break;
                        c.volley[next->GetFormID()]=1;
                        Flash(at,next->GetPosition()+up,unsigned(c.id+j),false);
                        c.reactions[6].Rearm(next->GetFormID());
                        c.reactions[6].Apply(a,next);
                        at=next->GetPosition()+up;
                    }
                }
                if (k>=Kind::ASBurst && k<=Kind::ASShove && k!=Kind::ASGale) {
                    l.blocked=true;
                    break;
                }
            }
        }
        return;
    }
    if (k==Kind::ASRend || k==Kind::ASCharge) {
        bool dash=k==Kind::ASCharge;
        if (!dash && n%10==0) {
            // Bound actors act as conduits, never as a global faction override.
            for (auto id:c.minds) {
                auto* host=RE::TESForm::LookupByID<RE::Actor>(id);
                if (!host || host->IsDead() || SteelRain::Cell(host)!=c.cell || !Sway::MindBound(id,c.id)) continue;
                auto from=host->GetPosition()+up;
                if (auto* foe=AstralTarget(c,a,from,12.f)) {
                    Flash(from,foe->GetPosition()+up,unsigned(c.id+id+n),false);
                    c.contact.Rearm(foe->GetFormID());
                    c.contact.Apply(a,foe);
                }
            }
        }
        if (c.endedChain) return;
        if (now<lead.cooldown) return;
        auto at=dash ? center : lead.pos;
        auto* v=lead.prey ? RE::TESForm::LookupByID<RE::Actor>(lead.prey) : AstralTarget(c,a,at,p.reach);
        if (!AstralVisible(c,a,at,v) || at.GetDistance(v->GetPosition()+up)>p.reach+1.f) {
            c.endedChain=true;
            c.consumed=dash || c.minds.empty();
            return;
        }
        lead.previous=lead.pos;
        auto dir=v->GetPosition()+up-at;
        float distance=dir.Unitize();
        if (dash && distance>2.f) {
            lead.pos=center+dir*.6f;
            float speed=std::min(16.f,(8.f+c.brood)*Passive::Speed(c.Mod(Passive::AstralMomentum)));
            (void)Motion::Push(a,dir*std::min(speed,distance*3.f));
            lead.prey=v->GetFormID();
            Spray(center,dir*(-1.f),Mat::Ice,3.f,5);
            return;
        }
        lead.prey=0;
        lead.pos=v->GetPosition()+up;
        c.volley[v->GetFormID()]=1;
        AstralHit(c,a,v,at,dash ? 1 : 3,dash ? Point{dir.y,-dir.x,0}*(c.brood%2 ? 5.f : -5.f) : Point{});
        if (!dash && !v->IsDead() && v->GetNPC() && !v->GetNPC()->IsEssential() &&
            Sway::BindMind(v,c.id,6.f)) c.minds.push_back(v->GetFormID());
        lead.cooldown=now+(dash ? .1f : .2f)/c.tempo;
        if (++c.brood>=(dash ? 6 : 5)) {
            c.endedChain=true;
            c.consumed=dash || c.minds.empty();
        }
        return;
    }
    const bool wisp=k==Kind::ASSwarm || k==Kind::ASCrystal || k==Kind::ASOmega;
    if (k==Kind::ASChill && center.GetDistance(c.origin+up)>2.f) {
        VisualFx::OverlayBurst(c.origin+up,static_cast<unsigned>(Mat::Ice),.8f);
        c.origin=a->GetPosition();
    }
    const bool ward=k==Kind::ASChill || k==Kind::ASBarrier || k==Kind::ASMantle;
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.previous=l.pos;
        if (wisp && l.summon.bound) continue;
        if (ward || wisp) {
            float angle=tau*i/p.lanes+now*(ward ? 3.f : 1.f)+float(c.id%17);
            auto next=center+Bearing(angle)*(wisp ? 1.6f : 1.f)+Point{0,0,.25f+.32f*std::sin(angle*2)};
            if (n==1 && k==Kind::ASSwarm) next=origin;
            l.pos=Open(a,center,next) ? next : center;
        } else if (k!=Kind::ASCage) {
            auto next=origin+l.dir*(p.reach*now/p.travel);
            if (Open(a,origin,next)) l.pos=next;
        }
    }
    if (now<lead.cooldown) return;
    if (k==Kind::ASOmega || (k==Kind::ASSwarm && n>1)) {
        auto* v=AstralTarget(c,a,lead.pos,p.reach);
        lead.summon.Target(v);
        if (!v) { lead.cooldown=now+.3f; return; }
        const int phase=k==Kind::ASOmega ? c.brood++%3 : -1;
        const auto hit=v->GetPosition()+up;
        auto dir=hit-lead.pos;
        dir.Unitize();
        AstralHit(c,a,v,lead.pos,phase==2 ? 2 : 1,phase==1 ? Point{dir.y,-dir.x,0}*4.f : Point{});
        if (phase==0 || phase==2) {
            auto source=phase==0 ? lead.pos : hit;
            for (auto* other:Targeting::HostilesNearPoint(a,source,phase==0 ? p.reach : 4.f)) {
                if (other==v || !AstralVisible(c,a,source,other)) continue;
                auto delta=other->GetPosition()+up-source;
                float along=delta.x*dir.x+delta.y*dir.y+delta.z*dir.z;
                if (phase==2 || (along>=0 && (delta-dir*along).SqrLength()<1.f))
                    AstralHit(c,a,other,source,phase==2 ? 2 : 1);
            }
        }
        lead.cooldown=now+1.25f/c.tempo;
        return;
    }
    const auto at=ward ? center : k==Kind::ASCrystal ? lead.pos : origin;
    const auto radius=k==Kind::ASSwarm ? 4.f*c.width : p.reach;
    lead.cooldown=now+(k==Kind::ASCage ? .6f : ward ? 2.f : 1.5f)/c.tempo;
    if (k==Kind::ASCrystal && n%30==1) Audio::Play("d2_asm_astral_frost_aura",at,false);
    if (k==Kind::ASSwap || k==Kind::ASDischarge) lead.cooldown=p.travel+1.f;
    if (ward && k!=Kind::ASChill) {
        const auto* av=RE::ActorValue::GetSingleton();
        if (av && av->health) {
            float hp=a->GetActorValue(*av->health);
            if (c.shelter.previous>hp) a->RestoreActorValue(*av->health,
                (c.shelter.previous-hp)*std::min(.45f,.16f+.025f*c.Mod(Passive::AstralResonance)));
            c.shelter.previous=a->GetActorValue(*av->health);
        }
    }
    VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Ice),.52f);
    for (auto* v:Targeting::HostilesNearPoint(a,at,radius+1.f)) {
        auto delta=v->GetPosition()+up-at;
        auto distance=delta.Unitize();
        if (distance>radius+.5f || !AstralVisible(c,a,at,v)) continue;
        if (k==Kind::ASCage && n>1 && distance<radius-.7f) continue;
        AstralHit(c,a,v,at,k==Kind::ASCage ? 2 : 1,k==Kind::ASBarrier || k==Kind::ASSwarm ? delta*4.f : Point{});
    }
}
