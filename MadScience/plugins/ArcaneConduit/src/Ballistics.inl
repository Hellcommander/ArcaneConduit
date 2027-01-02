// Included by Disaster.inl. One circuit per caster and victim, shared by
// separate casts. Buffs are looked up at impact so expired payloads stop.
static void AgeCircuits(float dt) {
    std::erase_if(circuits,[&](auto& entry) {
        auto& s=entry.second;
        s.expose-=dt;
        s.grounded-=dt;
        for (int i=0;i<4;++i) if ((s.life[i]-=dt)<=0) s.charge[i]=0;
        return (s.age-=dt)<=0;
    });
}
static bool PrepareBallistics(Cast& c,RE::Actor* a) {
    const auto& p=c.plan;
    const Point up{0,0,.8f};
    auto from=c.origin+up,dir=Bearing(a->GetAngleZ());
    if (p.pattern->Arrow()) {
        if (!c.missileContact && c.origin.GetDistance(a->GetPosition())<1.f) {
            from=a->GetPosition()+Point{0,0,1.5f};
            Point eye{},look{};
            if (FLP::Emit::AimLook(a,eye,look) && look.Unitize()>0) dir=look;
            else dir=dir*std::cos(a->GetAngleX())+Point{0,0,-std::sin(a->GetAngleX())};
        } else {
            dir=c.origin-a->GetPosition();
            dir.z=0;
            if (dir.Unitize()<=0) dir=Bearing(a->GetAngleZ());
        }
    }
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.dir=dir;
        l.pos=from;
        if (p.pattern->Arrow()) {
            const float angle=(i-(p.lanes-1)*.5f)*.115f;
            l.dir={dir.x*std::cos(angle)+dir.y*std::sin(angle),
                   dir.y*std::cos(angle)-dir.x*std::sin(angle),dir.z};
            l.remaining=p.reach;
            if (c.missileContact) l.pos=c.origin;
        } else if (!p.pattern->Infusion()) {
            l.pos=c.origin;
            if (p.lanes>1) l.pos+=Bearing(a->GetAngleZ()+tau*i/p.lanes+tau*.25f)*1.65f;
            if (WorldRay::Ready() && (!Floor(a,l.pos) || !Open(a,from,l.pos+up))) return false;
            l.cooldown=c.Mod(Passive::CheapBatteryAmp) ? .15f : .35f;
            if (c.Mod(Passive::OverchargedCoilsAmp)) l.cooldown+=.1f;
        }
        l.previous=l.pos;
    }
    c.reactions.resize(9);
    c.reactions[0].Reaction("Arc_MGEF_Arc",18+2*c.Mod(Passive::StaticDischarge),0);
    c.reactions[1].Reaction("Arc_MGEF_Dazzle",75,1);
    c.reactions[2].Reaction("Arc_MGEF_Arc",12+2*c.Mod(Passive::OverwatchRelay),0);
    c.reactions[3].Reaction("Arc_MGEF_Slow",75,2);
    c.reactions[4].Reaction("Arc_MGEF_Decay",8,3);
    c.reactions[5].Reaction("Arc_MGEF_Contact",22,0);
    c.reactions[6].Reaction("Arc_MGEF_Decay",9+c.Mod(Passive::PyroCapacitorAmp),2);
    c.reactions[7].Reaction("Arc_MGEF_Decay",6+c.Mod(Passive::ToxicInjectorAmp),3);
    c.reactions[8].Reaction("Arc_MGEF_Contact",6+c.Mod(Passive::KineticAmplifierAmp),0);
    return true;
}
static Cast* BallisticBuff(const Cast& c,Kind k) {
    for (auto& b:active)
        if (b.caster==c.caster && b.cell==c.cell && b.Type()==k && !b.consumed && b.plan.elapsed<b.plan.Life()) return &b;
    return nullptr;
}
static void BallisticHit(Cast& c,RE::Actor* a,RE::Actor* v,Point from) {
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const auto at=v->GetPosition()+up;
    auto& s=circuits[(std::uint64_t(c.caster)<<32)|v->GetFormID()];
    s.age=5.f;
    auto apply=[&](SpellForms::FieldContact& hit,RE::Actor* target){
        hit.Rearm(target->GetFormID());
        hit.Apply(a,target);
    };
    const int paint=c.Mod(Passive::TargetPainterAmp)+2*c.Mod(Passive::ConductiveRoundsAmp)
        +c.Mod(Passive::VoidResonatorAmp)+c.Mod(Passive::ShockExposureAmp);
    if (k==Kind::ABSlug || k==Kind::ABLensed) {
        Passive::MarkTarget(v,3);
        s.expose=3.f;
    }
    if (paint) {
        Passive::MarkTarget(v,paint);
        s.expose=std::max(s.expose,c.Mod(Passive::ConductiveRoundsAmp) ? 2.f : 1.f);
    }
    if (c.Mod(Passive::GroundingBrandAmp)) s.grounded=4.f;
    const auto* av=RE::ActorValue::GetSingleton();
    const auto health=[&] { return av && av->health ? std::max(0.f,v->GetActorValue(*av->health)) : 0.f; };
    const float before=c.Mod(Passive::ChargeConversionAmp) ? health() : 0.f;
    apply(c.contact,v);
    if (before>0) s.shock+=int(std::clamp((before-health())*.5f,0.f,10.f));
    if (c.Mod(Passive::StaggerShotAmp) || c.Mod(Passive::OverloadChargeAmp)) apply(c.reactions[1],v);
    if (c.Mod(Passive::PyroCapacitorAmp)) {
        apply(c.reactions[6],v);
        Spray(at,up,Mat::Ember,2.f,6);
    }
    if (c.Mod(Passive::ToxicInjectorAmp)) {
        apply(c.reactions[7],v);
        Spray(at,up,Mat::Mist,1.5f,4);
    }
    if (c.Mod(Passive::CryoInductorAmp)) {
        apply(c.reactions[3],v);
        Spray(at,up,Mat::Ice,2.f,5);
    }
    if (c.Mod(Passive::AstralLensAmp)) {
        apply(c.reactions[4],v);
        VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Plasma),.5f);
    }
    if (c.Mod(Passive::VoidResonatorAmp) && av && av->oxygen)
        v->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,-10.f);
    if (c.Mod(Passive::KineticAmplifierAmp)) apply(c.reactions[8],v);
    if (c.Mod(Passive::ConductiveCoreAmp)) {
        s.shock+=2;
        apply(c.reactions[0],v);
    }
    // Secondary hits carry the edited payload but cannot start another chain.
    int jumps=(c.Mod(Passive::ArcRelayAmp)>0)+(c.Mod(Passive::ConductiveCoreAmp)>0);
    if (jumps) {
        for (auto* other:Targeting::HostilesNearPoint(a,at,5.f)) {
            if (other==v || !VenomVisible(c,a,at,other)) continue;
            Flash(at,other->GetPosition()+up,unsigned(c.id+other->GetFormID()),false);
            apply(c.contact,other);
            if (!--jumps) break;
        }
    }
    if (k==Kind::ABStatic || k==Kind::ABVoid || k==Kind::ABCannon) s.expose=5.f;
    if (c.plan.pattern->Turret()) {
        if (s.expose>0) { Flash(from+Point{.18f,0,0},at,unsigned(c.id),false); apply(c.contact,v); }
        if (auto* b=BallisticBuff(c,Kind::ABClock)) apply(b->contact,v);
    }
    auto charged=[&](int i) {
        if (i==0) return c.Mod(Passive::ABArcaneCharge)>0;
        if (i==1) return c.Mod(Passive::ABFrostCharge)>0;
        if (i==2) return c.Mod(Passive::ABAstralCharge)>0;
        return i==3 && c.Mod(Passive::ABVoidCharge)>0;
    };
    auto release=[&](int i){
        if (charged(i) && !v->IsDead()) {
            constexpr auto arc=R"(["Arc Spark",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Arc",12,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_sel_stormorb",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
            constexpr auto wisp=R"(["Astral Wisp",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",12,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_ab_arrow",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
            constexpr auto needle=R"(["Shatterfrost Needle",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",10,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_wm_icicle",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
            constexpr auto pulse=R"(["Void Pulse",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",14,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_cm_meteor_void",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
            LiveProjectile::LaunchSpore(a,v,from,i==0 ? arc : i==1 ? needle : i==2 ? wisp : pulse);
        }
        apply(c.reactions[2+i],v);
        for (auto* other:Targeting::HostilesNearPoint(a,at,2.f))
            if (other!=v && VenomVisible(c,a,at,other)) apply(c.reactions[2+i],other);
        Spray(at,up,i==1 ? Mat::Ice : i==2 ? Mat::Ember : Mat::Plasma,4.f,10);
    };
    for (int i=0;i<4;++i) {
        auto* b=BallisticBuff(c,Kind(int(Kind::ABInfArc)+i));
        if (b) apply(b->contact,v);
        const bool channel=int(k)==int(Kind::ABBeam)+i;
        const int draw=(c.Mod(Passive::ArcaneDrawAmp+i)>0)+(i==1 && c.Mod(Passive::CryoInductorAmp));
        const int innate=(i==1 && k==Kind::ABGlacial) || (i==2 && k==Kind::ABLensed) ? 2 :
            i==3 && k==Kind::ABRend ? 3 : 0;
        const bool matching=charged(i) && (innate || channel || b || draw ||
            (i==2 && c.Mod(Passive::AstralLensAmp)) ||
            (i==0 && (k==Kind::ABBarrage || k==Kind::ABMagnet || k==Kind::ABDraw)) ||
            (i==0 && (k==Kind::ABStatic || k==Kind::ABCoil || k==Kind::ABPulse || c.Mod(Passive::ConductiveCoreAmp))) ||
            (i==3 && (k==Kind::ABSing || c.Mod(Passive::VoidResonatorAmp))));
        if (!innate && !b && !channel && !draw && !matching) continue;
        if (matching && i==1) apply(c.reactions[3],v);
        if (matching && i==3 && av && av->oxygen)
            v->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,-1.f);
        s.life[i]=2.f;
        s.charge[i]+=innate+int(matching)+draw+(channel && (i==1 || i==3) ? 2 : int(channel || b));
        if (s.charge[i]>=3) { s.charge[i]%=3; release(i); }
    }
    auto proc=[&](int index,int& counter,int period) {
        int rank=c.Mod(index);
        if (!rank || ++counter<std::max(2,period-(rank-1)/10)) return false;
        counter=0;
        return true;
    };
    if (proc(Passive::ConvergentArrows,s.converge,4)) release((int(k)-int(Kind::ABBeam)+1)%4);
    if (proc(Passive::OverwatchRelay,s.relay,4)) { Flash(from,at,unsigned(c.id),false); release(0); }
    if (proc(Passive::FireSupport,s.support,4)) {
        for (int i=0;i<8;++i) {
            const auto end=at+Bearing(tau*i/8.f)*4.f;
            auto ray=WorldRay::CastFor(a,at,end);
            Flash(at,ray.hit ? ray.point : end,unsigned(c.id+i),false);
        }
        for (auto* other:Targeting::HostilesNearPoint(a,at,4.f))
            if (VenomVisible(c,a,at,other)) apply(c.reactions[2],other);
    }
    const auto wet=marks.find(v->GetFormID());
    s.shock+=k==Kind::ABBarrage ? 5 : k==Kind::ABMagnet || k==Kind::ABDraw || k==Kind::ABFlare ? 3 :
        k==Kind::ABMine ? 2 : k>=Kind::ABCapacitor && k<=Kind::ABVenom ? 0 : 1;
    if (wet!=marks.end() && wet->second.cell==c.cell && wet->second.soaked) ++s.shock;
    const bool discharge=proc(Passive::StaticDischarge,s.discharge,7);
    const int threshold=s.grounded>0 ? 7 : 10;
    if (s.shock>=threshold || discharge) {
        s.shock%=threshold;
        VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Plasma),.9f);
        for (auto* other:Targeting::HostilesNearPoint(a,at,3.6f)) if (VenomVisible(c,a,at,other)) {
            apply(c.reactions[0],other);
            apply(c.reactions[1],other);
        }
        if (c.Mod(Passive::GroundedRig)) {
            if (av && av->health) a->RestoreActorValue(*av->health,float(std::min(20,2+c.Mod(Passive::GroundedRig))));
        }
    }
    auto push=k==Kind::ABMagnet ? at-(a->GetPosition()+up) : at-from;
    if (push.Unitize()>0) {
        if (k==Kind::ABRail || k==Kind::ABPulse || c.Mod(Passive::StaggerShotAmp) ||
            c.Mod(Passive::ArcDischargeAmp) || c.Mod(Passive::KineticAmplifierAmp)) (void)Motion::Push(v,push*4.f);
        if (k==Kind::ABMagnet || k==Kind::ABSing || k==Kind::ABBattery) (void)Motion::Push(v,push*(-3.f));
    }
}
static void BallisticArea(Cast& c,RE::Actor* a,Point at,float radius) {
    VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Plasma),.52f);
    for (auto* v:Targeting::HostilesNearPoint(a,at,radius)) if (VenomVisible(c,a,at,v)) {
        Flash(at,v->GetPosition()+Point{0,0,.8f},unsigned(c.id+v->GetFormID()),false);
        BallisticHit(c,a,v,at);
    }
}

static void BallisticPulse(Cast& c,RE::Actor* a,int n) {
    const auto& p=c.plan;
    const auto& pattern=*p.pattern;
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const float now=p.Due(n);
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.previous=l.pos;
        if (pattern.Infusion()) {
            l.pos=a->GetPosition()+up+Bearing(now*3.f+int(k))*.75f;
            if (n%3==1) Spray(l.pos,up,Mat::Plasma,.7f,2);
            continue;
        }
        if (pattern.Arrow()) {
            const bool burst=k==Kind::ABCapacitor || k==Kind::ABBarrage || k==Kind::ABLensed || k==Kind::ABMagnet;
            const float radiusAtHit=k==Kind::ABMagnet ? 1.8f : 3.f;
            if (burst && c.missileContact && !l.blocked) {
                l.blocked=true;
                BallisticArea(c,a,c.origin,radiusAtHit);
                continue;
            }
            if (l.blocked) {
                if (k==Kind::ABBurst && now>=l.cooldown && now<c.proc) {
                    BallisticArea(c,a,l.pos,4.f);
                    l.cooldown=now+.5f;
                }
                continue;
            }
            const float step=std::min(l.remaining,p.reach/(k==Kind::ABBurst ? 20 : p.steps));
            const auto ray=WorldRay::CastFor(a,l.pos,l.pos+l.dir*step);
            float limit=ray.hit ? std::min(step,l.pos.GetDistance(ray.point)) : step;
            const bool pierce=k==Kind::ABVolley || k==Kind::ABRail || k==Kind::ABBeam ||
                k==Kind::ABLance || k==Kind::ABVoid;
            RE::Actor* first=nullptr;
            const int passes=(k==Kind::ABGlacial ? 2 : k==Kind::ABRend ? 1 : 0)+(c.Mod(Passive::PiercingRoundsAmp)>0);
            const bool extra=passes>0;
            std::vector<std::pair<float,RE::Actor*>> crossings;
            for (auto* v:Targeting::HostilesNearPoint(a,l.pos,step+2.f)) {
                if (!VenomVisible(c,a,l.pos,v)) continue;
                const auto delta=v->GetPosition()+up-l.pos;
                const float t=std::clamp(delta.x*l.dir.x+delta.y*l.dir.y+delta.z*l.dir.z,0.f,limit);
                const float radius=.84f+std::min(.4f,c.Mod(Passive::BallisticFocus)*.02f);
                if ((delta-l.dir*t).SqrLength()>radius*radius) continue;
                if (extra) {
                    if (!(c.volley[v->GetFormID()]&(1<<i))) crossings.emplace_back(t,v);
                } else if (pierce) {
                    auto& bits=c.volley[v->GetFormID()];
                    if (!(bits&(1<<i))) { bits|=1<<i; BallisticHit(c,a,v,l.pos); }
                } else if (!first || t<limit) { first=v; limit=t; }
            }
            if (extra && !crossings.empty()) {
                std::sort(crossings.begin(),crossings.end(),[](auto& x,auto& y){return x.first<y.first;});
                for (auto [t,v]:crossings) {
                    if (l.pierced>=passes) { first=v; limit=t; break; }
                    c.volley[v->GetFormID()]|=1<<i;
                    BallisticHit(c,a,v,l.pos);
                    ++l.pierced;
                }
            }
            l.pos+=l.dir*limit;
            l.remaining-=step;
            if (k==Kind::ABBeam || k==Kind::ABRail) Flash(l.previous,l.pos,unsigned(c.id+n),false);
            else Spray(l.pos,l.dir*(-1.f),k==Kind::ABLance ? Mat::Ice : k==Kind::ABAstral ? Mat::Ember : Mat::Plasma,1.f,3);
            if (first || ray.hit || l.remaining<.001f || n==p.steps) {
                l.blocked=true;
                if (burst) BallisticArea(c,a,l.pos,radiusAtHit);
                else if (k==Kind::ABBurst || k==Kind::ABMag) {
                    BallisticArea(c,a,l.pos,k==Kind::ABMag ? 6.f : 4.f);
                    c.proc=now+3.f;
                    l.cooldown=now+.5f;
                } else if (first) BallisticHit(c,a,first,l.previous);
            }
            continue;
        }
        if (now<l.cooldown) continue;
        const auto source=l.pos+up;
        if (l.blocked) continue;
        if (pattern.Trap() && l.detonateUntil>0) {
            if (now>=l.detonateUntil) { l.blocked=true; continue; }
            BallisticArea(c,a,source,p.reach);
            l.cooldown=now+.5f;
            continue;
        }
        RE::Actor* nearest=nullptr;
        float distance=pattern.Trap() ? std::min(3.f,p.reach) : p.reach;
        const auto targets=Targeting::HostilesNearPoint(a,source,distance+1.f);
        for (auto* v:targets) {
            const float r=source.GetDistance(v->GetPosition()+up);
            if (r<=distance && VenomVisible(c,a,source,v)) { nearest=v; distance=r; }
        }
        if (pattern.Turret()) l.summon.Target(nearest);
        if (!nearest) { l.cooldown=now+.2f; continue; }
        if (pattern.Trap()) {
            BallisticArea(c,a,source,i ? 5.f+(c.Mod(Passive::WideFootingAmp)>0) : p.reach);
            if (!i && k==Kind::ABSing) {
                l.detonateUntil=now+4.f;
                l.cooldown=now+.5f;
            } else l.blocked=true;
            continue;
        }
        const auto end=nearest->GetPosition()+up;
        l.dir=end-source;
        if (l.dir.Unitize()<=0) l.dir=Bearing(a->GetAngleZ());
        const float delay=k==Kind::ABMortar || k==Kind::ABCannon ? 2.f : k==Kind::ABBallista ? 1.5f : 1.f;
        l.cooldown=now+delay*(c.Mod(Passive::CheapBatteryAmp) ? .85f : 1.f)*(BallisticBuff(c,Kind::ABClock) ? .55f : 1.f)/
            (1.f+std::min(.6f,.03f*c.Mod(Passive::TurretNetwork)));
        if (k==Kind::ABBattery || k==Kind::ABPulse) BallisticArea(c,a,source,p.reach);
        else if (k==Kind::ABMortar) {
            Point last=source;
            for (int j=1;j<=8;++j) {
                float t=j/8.f;
                const auto next=source+(end-source)*t+Point{0,0,12.f*t*(1.f-t)};
                const auto ray=WorldRay::CastFor(a,last,next);
                Flash(last,ray.hit ? ray.point : next,unsigned(c.id+j),false);
                last=ray.hit ? ray.point : next;
                if (ray.hit) break;
            }
            BallisticArea(c,a,last,3.5f);
        } else if (k==Kind::ABBallista) {
            const auto tip=source+l.dir*p.reach;
            const auto ray=WorldRay::CastFor(a,source,tip);
            Flash(source,ray.hit ? ray.point : tip,unsigned(c.id+n),true);
            for (auto* v:targets) {
                const auto delta=v->GetPosition()+up-source;
                const float t=std::clamp(delta.x*l.dir.x+delta.y*l.dir.y+delta.z*l.dir.z,0.f,p.reach);
                if ((delta-l.dir*t).SqrLength()<.7f && VenomVisible(c,a,source,v)) BallisticHit(c,a,v,source);
            }
        } else {
            Flash(source,end,unsigned(c.id+n),i==0);
            if (k==Kind::ABCannon) BallisticArea(c,a,end,5.f);
            else BallisticHit(c,a,nearest,source);
        }
    }
    if (pattern.Trap() && std::all_of(c.lanes.begin(),c.lanes.begin()+p.lanes,
        [](const Lane& lane){return lane.blocked;})) c.consumed=true;
}
