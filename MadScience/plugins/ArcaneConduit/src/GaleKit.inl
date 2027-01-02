// Included inside ARC::Disaster, after HydroFields. Uses the same physical wound ledger.
static float WindPower(const Cast& c,const WindMarks& w) {
    return c.pressure*(1.f+(.03f+.05f*c.Amp(Passive::BaroUnleashMomentumAmp))*w.momentum+.02f*w.shear*c.On(Passive::WindShearResonance));
}
static void WindSupport(Cast& c,RE::Actor* a,RE::Actor* v,Mark& m,Point dir,float power,bool nativePush=false) {
    auto& w=m.wind;
    m.windCaster=c.caster;
    if (c.On(Passive::WindTurbulenceField)) {
        c.reactions[6].Rearm(v->GetFormID());
        c.reactions[6].Apply(a,v);
    }
    if (c.On(Passive::WindCycloneHeart) && (c.id*31u+v->GetFormID()+c.volley[v->GetFormID()]*7u)%20u==0)
        PressureHit(v,power,m.hydraulic.cracked>0);
    const int spark=c.On(Passive::BaroMomentumSparkAmp);
    const int shear=c.On(Passive::BaroShearTickAmp);
    w.Add(shear+int(spark && (shear || w.shear)),spark);
    if (shear || spark) {
        if (m.soaked) Spray(v->GetPosition(),dir,Mat::Mist,3.f,6);
        m.WindSpray(shear+spark);
    }
    if (c.Mod(Passive::BaroCollapseShearAmp) && w.shear && m.hydraulic.Cut(2*w.shear,false))
        PressureHit(v,power*6.f,true,true);
    const int shove=c.On(Passive::WindPressurePulse)+c.On(Passive::BaroShearEdgeAmp)+c.On(Passive::BaroOverbreezeAmp);
    const float impact=.2f*c.Amp(Passive::BaroWallCollisionAmp)+.1f*c.Amp(Passive::BaroLightCollisionAmp);
    if (nativePush || (!shove && !impact) || v->IsDead()) return;
    const Point up{0,0,.9f};
    const auto at=v->GetPosition()+up;
    if (dir.Unitize()<.1f) dir=Bearing(a->GetAngleZ());
    const auto end=at+dir*1.45f;
    if (!Motion::Push(v,dir*(2.f+1.5f*shove)+Point{0,0,.35f}) || !impact || w.slam>0) return;
    bool slam=!Open(a,at,end);
    if (!slam) for (auto* other:Targeting::HostilesNearPoint(a,end,2.f))
        if (other!=v && SteelRain::Cell(other)==c.cell && (other->GetPosition()+up).GetDistance(end)<.76f) { slam=true; break; }
    if (slam) {
        w.slam=1.f;
        PressureHit(v,power*impact,m.hydraulic.cracked>0);
        Spray(at,dir,Mat::Sand,3.f,8);
    }
}
static void WindAfter(Cast& c,RE::Actor* a,RE::Actor* v,bool first) {
    if (v->IsDead()) return;
    const auto id=v->GetFormID();
    auto& w=marks[id].wind;
    if (first && !c.plan.pattern->WindAura()) {
        if (auto* b=WaterBuff(c,Kind::BInstinct)) WaterPayload(*b,a,v,false);
        if ((w.shear || w.momentum)) if (auto* b=WaterBuff(c,Kind::BMaster)) WaterPayload(*b,a,v,false);
    }
    for (auto kind:{Kind::BUnleash,Kind::BCollapse}) {
        const bool collapse=kind==Kind::BCollapse;
        if (collapse ? marks[id].wind.shear<5 : marks[id].wind.momentum<6) continue;
        auto* b=WaterBuff(c,kind);
        if (!b) continue;
        if (collapse) marks[id].wind.shear=0;
        else { marks[id].wind.momentum=0; Essence::RefillActive(a,3.f); }
        const auto origin=v->GetPosition();
        const Point up{0,0,.9f};
        VisualFx::OverlayBurst(origin+up,static_cast<unsigned>(Mat::Mist),1.25f);
        for (auto* other:Targeting::HostilesNearPoint(a,origin,b->plan.reach)) {
            auto delta=other->GetPosition()-origin;
            if (SteelRain::Cell(other)!=c.cell || !Open(a,origin+up,other->GetPosition()+up,.5f)) continue;
            const float hit=WaterPayload(*b,a,other,false);
            if (auto* mastery=WaterBuff(c,Kind::BPressure)) WaterPayload(*mastery,a,other,false);
            if (collapse && hit>0) {
                auto& m=marks[other->GetFormID()];
                m.cell=c.cell;
                if (m.hydraulic.Cut(std::max(1,Hydraulic::Wounds(hit,.2f)),false))
                    PressureHit(other,b->pressure*6,true,true);
            } else if (!collapse) {
                if (delta.Unitize()<.1f) delta=Bearing(a->GetAngleZ());
                (void)Motion::Push(other,delta*5.f+up);
            }
        }
    }
}
static void WindStrike(Cast& c,RE::Actor* a,RE::Actor* v,int shear,int momentum,float cutRate=0,float bonus=0) {
    if (v->IsDead()) return;
    const auto id=v->GetFormID();
    auto& m=marks[id]; if (m.cell!=c.cell) m={}; m.cell=c.cell;
    auto& w=m.wind;
    const bool first=c.volley[id]++==0;
    const float power=WindPower(c,w)+bonus;
    w.Add(shear,momentum);
    WindSupport(c,a,v,m,v->GetPosition()-a->GetPosition(),power);
    if (v->IsDead()) return;
    const float dealt=PressureHit(v,power,m.hydraulic.cracked>0);
    if (cutRate>0 && dealt>0 && m.hydraulic.Cut(Hydraulic::Wounds(dealt,cutRate),false))
        PressureHit(v,power*6,true,true);
    if (w.shear && (shear || c.Mod(Passive::BaroShearTickAmp) || c.Mod(Passive::BaroMomentumSparkAmp)) && !v->IsDead()) {
        auto& slow=c.reactions[w.shear-1];
        slow.Rearm(id);
        slow.Apply(a,v);
    }
    c.contact.Apply(a,v);
    WindAfter(c,a,v,first);
}
static void WindWeaponEvents() {
    windListener.listening=std::any_of(active.begin(),active.end(),[](const Cast& c){return c.plan.pattern->WindAura() || c.plan.pattern->Blessing() || c.plan.pattern->ToxicAura() || c.Type()==Kind::ACAura;});
    std::vector<WindBlow> hits;
    { const std::scoped_lock lock{windListener.mutex}; hits.swap(windListener.queue); }
    if (hits.empty()) return;
    CinderWeapons(hits);
    VenomWeapons(hits);
    AcidThorns(hits);
    const Point up{0,0,.9f};
    for (auto& c:active) {
        if (!c.plan.pattern->WindAura()) continue;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(c.caster);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=c.cell) continue;
        const auto k=c.Type();
        const bool attack=k==Kind::BFlow || k==Kind::BPressure;
        if (k==Kind::BFlow && !WaterBuff(c,Kind::BVeil) && !WaterBuff(c,Kind::BSlip) && !WaterBuff(c,Kind::BGale)) continue;
        const float baseRefund=k==Kind::BCalm ? .35f : k==Kind::BVeil || k==Kind::BSlip ? .1f :
            k==Kind::BReflex || k==Kind::BBarrier || k==Kind::BGale ? .05f : 0;
        const float refund=baseRefund+.05f*(c.On(Passive::WindShearReflex)+c.On(Passive::WindDraftShield));
        if (!attack && refund==0) continue;
        for (auto h:hits) {
            if ((attack ? h.source : h.victim)!=c.caster) continue;
            auto* v=RE::TESForm::LookupByID<RE::Actor>(attack ? h.victim : h.source);
            if (!v || v==a || v->IsDead() || SteelRain::Cell(v)!=c.cell) continue;
            const auto* av=RE::ActorValue::GetSingleton();
            if (refund && av && av->health) a->RestoreActorValue(*av->health,h.damage*refund);
            if (k==Kind::BGale) continue;
            auto dir=v->GetPosition()-a->GetPosition();
            if (dir.Unitize()>c.plan.reach || !Open(a,a->GetPosition()+up,v->GetPosition()+up,.5f)) continue;
            const auto enemies=Targeting::HostilesInRange(a,c.plan.reach);
            if (std::find(enemies.begin(),enemies.end(),v)==enemies.end()) continue;
            if (k==Kind::BFlow) Essence::RefillActive(a,1.f);
            if (k==Kind::BVeil || k==Kind::BPressure || k==Kind::BCalm) (void)Motion::Push(v,dir*4.f+up);
            Spray(v->GetPosition()+up,dir,Mat::Mist,3.f,7);
            WindStrike(c,a,v,int(k==Kind::BBarrier || k==Kind::BVeil || k==Kind::BReflex)+c.On(Passive::WindShearReflex),k==Kind::BFlow);
        }
    }
}
static void SkyGuardian(Cast& c,RE::Actor* a,int n) {
    const bool storm=c.Type()==Kind::BStorm;
    const Point up{0,0,.9f};
    const auto base=a->GetPosition();
    auto& l=c.lanes[0];
    l.previous=l.pos;
    auto goal=base+Bearing(a->GetAngleZ()+1.9f+.18f*std::sin(n*.6f))*1.85f;
    if (!l.summon.bound) l.pos=Open(a,base+up,goal+up) && (!WorldRay::Ready() || Floor(a,goal)) ? goal : base;
    auto from=l.pos+up;
    Spray(from,{0,0,1},storm ? Mat::Plasma : Mat::Mist,2.f,8);
    l.summon.Target(nullptr);
    const bool nova=storm && n%4==0;
    int count=0;
    for (auto* v:Targeting::HostilesNearPoint(a,from,c.plan.reach)) {
        const auto at=v->GetPosition()+up;
        if (SteelRain::Cell(v)!=c.cell || !Open(a,from,at,.5f)) continue;
        if (!count) l.summon.Target(v);
        if (storm) Flash(from,at,n*31+count,count==0);
        else {
            auto d=at-from;
            for (int j=0;j<12;++j) Spray(from+d*(j/12.f),{0,0,.5f},Mat::Mist,2.f,3);
            d.Unitize(); (void)Motion::Push(v,d*4.f+up);
        }
        WindStrike(c,a,v,!storm,0);
        if (++count>=(nova ? 5 : 1)) break;
    }
}
static void GalePulse(Cast& c,RE::Actor* a,int n) {
    const auto k=c.Type();
    const auto& p=c.plan;
    if (p.pattern->AirPet()) { SkyGuardian(c,a,n); return; }
    const bool heart=k==Kind::BHeart, gale=k==Kind::BGale, calm=k==Kind::BCalm;
    const bool aura=p.pattern->WindAura();
    const bool jet=k==Kind::BJet, step=k==Kind::BStep, nova=k==Kind::BNova;
    const bool needles=k==Kind::BNeedles, claw=k==Kind::BClaw;
    const Point up{0,0,.9f};
    const auto origin=(aura || step || jet ? a->GetPosition() : c.origin)+up;
    auto& l=c.lanes[0];
    l.previous=l.pos;
    const auto f=l.dir;
    const float t=p.Fraction(n), r=p.reach;
    if (aura) {
        const int bands=gale ? 24 : heart || calm ? 12 : 2;
        for (int j=0;j<bands;++j) {
            float phase=n*1.3f+j*2.4f;
            const auto d=Bearing(phase);
            Spray(origin+d*(gale ? .64f : .84f)+Point{0,0,.7f*std::sin(phase*1.4f)},
                Point{d.y,-d.x,.5f},Mat::Mist,3.f,3);
        }
        if (!heart && !gale && (!calm || n>1)) return;
    } else if (needles || claw) {
        const float angle=std::atan2(f.x,f.y);
        const float half=claw ? 1.1f : .65f;
        const int blades=claw ? 3 : 10;
        l.pos=origin+Bearing(angle+half*(2*t-1))*r*t;
        for (int j=0;j<blades;++j) {
            auto d=Bearing(angle+half*(2.f*j/(blades-1)-1.f));
            auto tip=origin+d*r*t;
            if (Open(a,origin,tip)) Spray(tip,d,Mat::Mist,6.f,3);
        }
    } else if (jet || step) {
        l.pos=origin;
        Spray(origin,f*(-1.f),Mat::Mist,6.f,9);
        if (step && n!=p.steps*3/4) return;
        if (jet && l.blocked) return;
    } else {
        const bool pull=k==Kind::BInhale;
        const float radius=r*(pull ? 1.f-t : t);
        l.pos=origin+Point{0,0,k==Kind::BLift ? 2.f*t : 0.f};
        for (int j=0;j<16;++j) {
            const auto d=Bearing(tau*j/16);
            const auto at=origin+d*radius;
            if (Open(a,origin,at)) Spray(at,k==Kind::BLift ? up : d*(pull ? -1.f : 1.f),Mat::Mist,4.f,3);
        }
        if (!nova && n!=p.steps/2) return;
    }
    if (heart && n==p.steps) VisualFx::OverlayBurst(origin,static_cast<unsigned>(Mat::Mist),2.f);
    auto victims=Targeting::HostilesNearPoint(a,origin,jet ? 2.4f : r+1.f);
    if (jet) std::sort(victims.begin(),victims.end(),[&](auto* x,auto* y){
        return origin.GetDistance(x->GetPosition())<origin.GetDistance(y->GetPosition());
    });
    for (auto* v:victims) {
        const auto at=v->GetPosition()+up;
        const auto id=v->GetFormID();
        auto d=at-origin;
        const float dist=d.Unitize();
        if (v->IsDead() || SteelRain::Cell(v)!=c.cell || dist>(jet ? 2.f : r) ||
            c.volley.contains(id) && !(gale || heart) || !Open(a,origin,at,.5f)) continue;
        const float dot=f.x*d.x+f.y*d.y;
        if ((claw || needles || jet) && dot<(claw ? .45f : needles ? .79f : .5f)) continue;
        if ((nova || needles || claw) && dist>r*t+.25f) continue;
        if (dist<.1f) d=f;
        const bool stopJet=jet && c.pierces<=0;
        if (jet && !stopJet) --c.pierces;
        if (stopJet) { l.blocked=true; (void)Motion::Push(a,f*(-5.f)); }
        if (k==Kind::BInhale && dist>.6f) (void)Motion::Push(v,d*(-std::min(8.f,dist*2.f)));
        if (claw || nova || step || calm || (heart && n==p.steps)) (void)Motion::Push(v,d*5.f+up);
        float bonus=nova ? 2.f*marks[id].wind.shear : 0.f;
        if (k==Kind::BLift) {
            if (!Open(a,at,at+up*2.f)) bonus+=c.pressure*.5f;
            (void)Motion::Push(v,d*2.f+Point{0,0,7.f});
        }
        if (heart && n<p.steps) {
            c.reactions[5].Rearm(id);
            c.reactions[5].Apply(a,v);
        }
        WindStrike(c,a,v,jet || step || calm ? 0 : nova ? 2 : 1,jet ? 2 : step ? 1 : 0,
                   claw ? 1.f/3.f : nova ? .2f : 0.f,bonus);
        if (stopJet) break;
    }
}
