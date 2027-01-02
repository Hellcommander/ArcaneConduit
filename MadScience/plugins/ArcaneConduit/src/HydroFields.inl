// Included inside ARC::Disaster. Auras use their caster and cell as ownership boundaries.
static Cast* WaterBuff(const Cast& c,Kind k) {
    for (auto& b:active)
        if (b.caster==c.caster && b.cell==c.cell && b.Type()==k &&
            b.plan.elapsed<b.plan.Life() && b.contact.Bound()) return &b;
    return nullptr;
}
static void WaterLine(Point a,Point b,float width) {
    auto delta=b-a;
    const int steps=std::clamp(int(delta.Unitize()*2),4,32);
    for (int i=0;i<=steps;++i) {
        float t=float(i)/steps;
        Spray(a+(b-a)*t+Point{0,0,width*std::sin(t*tau*.5f)},delta,Mat::Water,3.f,3);
    }
}
static float PressureHit(RE::Actor* v,float power,bool cracked,bool rupture=false) {
    if (power<=0 || !v || v->IsDead()) return 0;
    const auto* av=RE::ActorValue::GetSingleton();
    if (!av || !av->health) return 0;
    static auto* resist=SFCF::Forms::ByEditorID<RE::ActorValueInfo>("DamageResist");
    const float armor=resist && !rupture ? v->GetActorValue(*resist)-MeltArmor(v) : 0.f;
    const float before=v->GetActorValue(*av->health);
    Kinetics::ApplyPressure(v,Hydraulic::Physical(power,armor,cracked));
    return std::clamp(before-v->GetActorValue(*av->health),0.f,std::max(before,0.f));
}
static float WaterPayload(Cast& c,RE::Actor* actor,RE::Actor* v,bool cracked,bool rupture=false) {
    const float dealt=PressureHit(v,c.pressure,cracked,rupture);
    c.contact.Apply(actor,v);
    return dealt;
}
static void WaterHit(Cast& c,RE::Actor* actor,RE::Actor* v,int soak,int cuts=0,bool secondary=false) {
    const auto k=c.Type();
    const auto id=v->GetFormID();
    const auto at=v->GetPosition()+Point{0,0,.85f};
    auto& m=marks[id];
    if (m.cell!=c.cell) m={};
    m.cell=c.cell;
    auto& h=m.hydraulic;
    const bool brittle=m.rimed>0;
    const bool steam=m.parched>0;
    const bool exposed=h.cracked>0;
    const int stacks=m.Saturation();
    soak+=c.On(Passive::HydroDewfallAmp)+2*c.On(Passive::HydroSoakedGroundAmp);
    const int stun=c.Mod(Passive::HydroRiptideDetonationAmp) ? m.Riptide(soak) : 0;
    if (stun) {
        auto& dazzle=c.reactions[stun-1];
        dazzle.Rearm(id);
        dazzle.Apply(actor,v);
        Spray(at,{0,0,1},Mat::Mist,2.f,6+stun);
        soak=0;
    }
    if (soak) {
        m.AddWater(soak);
        Wetness::Splash(v,static_cast<unsigned>(Mat::Water),.07f*soak);
    }
    if (k==Kind::HGeyser || k==Kind::HGiant) h.cracked=5.f;
    const bool burst=soak && h.Soak(soak);
    if (soak && c.Mod(Passive::HydroSoakLingerAmp)) { h.wet+=1.f; m.wetTime+=1.f; }
    float power=c.pressure+2.f*stacks*(c.On(Passive::HydroCrushingCurrentAmp)+
        c.On(Passive::HydroSaturationBurstAmp))/c.plan.Hits();
    if (k==Kind::HBrine || k==Kind::HFluid) power+=6.f*c.Amp(Passive::HydroBrineThornsAmp);
    if (c.acidRank) AcidHit(c,actor,v);
    const float dealt=PressureHit(v,power,exposed);
    if (!v->IsDead()) c.contact.Apply(actor,v);
    const int force=2*c.On(Passive::HydroCrushingCurrentAmp)+c.On(Passive::HydroSprayAmp)
        -2*c.On(Passive::HydroUndertowSupportAmp)-3*c.On(Passive::HydroMaelstromSocketAmp)-c.On(Passive::HydroLightPullAmp);
    if (force && !v->IsDead()) {
        auto dir=v->GetPosition()-c.origin;
        dir.z=0;
        if (dir.Unitize()<.1f) dir=Bearing(actor->GetAngleZ());
        (void)Motion::Push(v,dir*(1.7f*force));
    }
    if (k==Kind::HJet || k==Kind::HGeyser)
        cuts=Hydraulic::Wounds(dealt,k==Kind::HJet ? .3f : .2f);
    if (dealt>0) {
        if (c.Mod(Passive::HydroPinprickBleedAmp)) cuts+=1+Hydraulic::Wounds(dealt,.2f);
        cuts+=2*c.On(Passive::HydroHydraulicLacerationAmp);
    }
    const int rupture=h.Wound(cuts,k==Kind::HFall);
    if (steam && soak) Spray(at,{0,0,1},Mat::Mist,3.f,12);
    if (brittle && cuts) Spray(at,{0,0,1},Mat::Ice,3.f,9);

    if (k<Kind::HGround) {
        if (auto* b=WaterBuff(c,Kind::HPressure)) WaterPayload(*b,actor,v,exposed);
    }
    if (burst) {
        VisualFx::OverlayBurst(at,static_cast<unsigned>(Mat::Water),1.3f);
        WaterPayload(c,actor,v,exposed);
        (void)Motion::Push(v,{0,0,1.6f});
        if (auto* b=WaterBuff(c,Kind::HDeep)) WaterPayload(*b,actor,v,exposed);
    }
    if (rupture) {
        Spray(at,{0,0,1},Mat::Water,5.f,18);
        auto* core=WaterBuff(c,Kind::HCore);
        for (int j=0;j<rupture;++j) {
            // The column opens an existing cut, bypassing the armor layer.
            WaterPayload(c,actor,v,true,true);
            if (core) WaterPayload(*core,actor,v,true,true);
        }
    }
    if (!secondary && c.links>0) {
        c.volley[id]=1;
        for (auto* other:Targeting::HostilesNearPoint(actor,at,5.f)) {
            if (other==v || other->IsDead() || SteelRain::Cell(other)!=c.cell || c.volley.contains(other->GetFormID())) continue;
            const auto dest=other->GetPosition()+Point{0,0,.85f};
            if (!Open(actor,at,dest,.5f)) continue;
            WaterLine(at,dest,.35f);
            c.volley[other->GetFormID()]=1;
            WaterHit(c,actor,other,1,0,true);
            if (!--c.links) break;
        }
    }
}
static void WaterArea(Cast& c,RE::Actor* actor,Point center,float radius,int soak) {
    const auto k=c.Type();
    const Point up{0,0,.85f};
    for (auto* v:Targeting::HostilesNearPoint(actor,center,radius)) {
        const auto pos=v->GetPosition();
        if (SteelRain::Cell(v)!=c.cell || !Open(actor,center+up,pos+up,.5f)) continue;
        if (k==Kind::HMastery && Wetness::Of(v)<.1f && (!marks.contains(v->GetFormID()) ||
            !marks.at(v->GetFormID()).soaked)) continue;
        Point dir=pos-center;
        dir.z=0;
        const float dist=dir.Unitize();
        const bool pull=k==Kind::HPull || k==Kind::HVortex;
        const bool push=k==Kind::HBolt || k==Kind::HGeyser || k==Kind::HSurge || k==Kind::HFluid;
        if (pull && dist>.65f) (void)Motion::Push(v,dir*(-std::min(6.f,dist*1.6f)));
        if (push) (void)Motion::Push(v,dir*3.4f+Point{0,0,k==Kind::HGeyser ? 3.f : .5f});
        WaterHit(c,actor,v,soak,k==Kind::HBrine ? 1 : 0);
    }
}
static void WaterResidue(Cast& c,Kind kind,Point at) {
    if (auto* buff=WaterBuff(c,kind)) {
        if (buff->patches.size()>=8) buff->patches.erase(buff->patches.begin());
        buff->patches.push_back({at,buff->plan.elapsed});
        Spray(at,{0,0,1},kind==Kind::HGround ? Mat::Water : Mat::Mist,2.f,12);
    }
}
static void WaterAuraPulse(Cast& c,RE::Actor* actor,int n) {
    const auto k=c.Type();
    const auto center=actor->GetPosition();
    const Point up{0,0,.9f};
    const auto radius=c.plan.reach;
    if (c.plan.pattern->Guardian()) {
        auto& body=c.lanes[0];
        const auto dir=Bearing(actor->GetAngleZ()+(k==Kind::HGiant ? -1.85f : 1.85f));
        auto goal=center+dir*1.75f;
        body.previous=body.pos;
        if (!body.summon.bound)
            body.pos=Open(actor,center+up,goal+up) && (!WorldRay::Ready() || Floor(actor,goal)) ? goal : center;
        const auto from=body.pos+up;
        RE::Actor* nearest=nullptr;
        float best=radius;
        for (auto* v:Targeting::HostilesNearPoint(actor,from,radius)) {
            if (SteelRain::Cell(v)!=c.cell) continue;
            auto at=v->GetPosition()+up;
            float d=from.GetDistance(at);
            if (d<best && Open(actor,from,at,.5f)) { nearest=v; best=d; }
        }
        body.summon.Target(nearest);
        if (nearest) {
            const auto at=nearest->GetPosition();
            WaterLine(from,at+up,.65f);
            if (k==Kind::HGiant) WaterArea(c,actor,at,3.f+c.area,3);
            else WaterHit(c,actor,nearest,2);
        }
        return;
    }
    if (k==Kind::HGround || k==Kind::HVeil) {
        const bool fog=k==Kind::HVeil;
        std::erase_if(c.patches,[&](const Patch& patch){return c.plan.Due(n)-patch.born>(fog ? 2.2f : 3.4f);});
        for (const auto& patch:c.patches) {
            for (int j=0;j<10;++j) {
                const Point dir=Bearing(j*tau/10.f);
                Spray(patch.at+dir*1.6f,{0,0,1},fog ? Mat::Mist : Mat::Water,fog ? 2.f : .45f,6);
            }
            WaterArea(c,actor,patch.at,radius,1);
        }
        if (!fog) return;
    }
    const auto* av=RE::ActorValue::GetSingleton();
    if (k==Kind::HFluid || k==Kind::HBrine) {
        if (!av || !av->health) return;
        const float hp=actor->GetActorValue(*av->health);
        const bool hurt=hp+.05f<c.shelter.previous;
        const float loss=std::max(0.f,c.shelter.previous-hp);
        const float caught=c.shelter.Refund(hp);
        const float refund=caught+std::min(loss-caught,5.f*c.Amp(Passive::HydroMistguardAmp));
        if (refund>0) actor->RestoreActorValue(*av->health,refund);
        c.shelter.previous=actor->GetActorValue(*av->health);
        if (!hurt) return;
    } else if (k==Kind::HEbb) {
        if (av && av->health) actor->RestoreActorValue(*av->health,1.f);
        Essence::RefillActive(actor,1.f);
    } else if (k!=Kind::HMastery && k!=Kind::HVeil) return;
    for (int j=0;j<10;++j) Spray(center+up,Bearing(n+j*tau/10.f),k==Kind::HVeil ? Mat::Mist : Mat::Water,3.f);
    WaterArea(c,actor,center,radius,k==Kind::HVeil ? 1 : 0);
}
static void WaterPulse(Cast& c,RE::Actor* actor,int n) {
    const auto& p=c.plan;
    const auto k=c.Type();
    if (p.pattern->WaterAura()) { WaterAuraPulse(c,actor,n); return; }
    const Point up{0,0,.85f};
    const float t=p.Fraction(n);
    if (n==1 && p.pattern->WaterPoint()) {
        if (auto* pact=WaterBuff(c,Kind::HPact)) {
            const auto from=actor->GetPosition()+up;
            if (Open(actor,from,c.origin+up,.5f)) {
                WaterLine(from,c.origin+up,.5f);
                WaterArea(*pact,actor,c.origin,pact->plan.reach,4);
            }
        }
    }
    if (k==Kind::HSplash || k==Kind::HJet || k==Kind::HBolt || k==Kind::HSurge) {
        const bool wave=k==Kind::HSurge;
        if (wave && n==1) {
            WaterArea(c,actor,c.origin,p.reach*.48f,5);
            WaterResidue(c,Kind::HGround,c.origin);
        }
        bool scanned=false;
        for (int i=0;i<p.lanes;++i) {
            auto& l=c.lanes[i];
            if (l.blocked) continue;
            l.previous=l.pos;
            auto next=c.origin+l.dir*(p.reach*t);
            if (wave) {
                next.z=l.pos.z;
                if (WorldRay::Ready() && !Floor(actor,next)) {l.blocked=true;continue;}
                next.z+=.24f;
            } else next.z+=.9f;
            if (!Open(actor,l.pos,next)) {
                l.blocked=true;
                if (k==Kind::HBolt) WaterArea(c,actor,l.pos-up,3.5f+c.area,4);
                continue;
            }
            l.pos=next;
            Spray(next,l.dir+Point{0,0,.25f},Mat::Water,3.2f,6);
            if (k==Kind::HJet) WaterLine(l.previous,next,.02f);
            if (wave) Spray(next,{0,0,1},Mat::Mist,2.f,7);
            if (wave && scanned) continue;
            scanned=true;
            const auto aim=wave ? c.origin : next-up;
            bool hit=false;
            for (auto* v:Targeting::HostilesNearPoint(actor,aim,wave ? p.reach+1.f : 1.15f)) {
                if (SteelRain::Cell(v)!=c.cell || c.last.contains(v->GetFormID())) continue;
                auto at=v->GetPosition();
                auto dir=at-c.origin;
                dir.z=0;
                const float dist=dir.Unitize();
                if (wave && (std::abs(dist-p.reach*t)>.75f || std::abs(at.z-c.origin.z)>2.f)) continue;
                if (!Open(actor,aim+up,at+up,.5f)) continue;
                if (k==Kind::HBolt) {
                    if (c.pierces<=0) {hit=true;break;}
                    --c.pierces;
                    WaterArea(c,actor,aim,3.5f+c.area,4);
                    c.last[v->GetFormID()]=p.Due(n);
                    continue;
                }
                c.last[v->GetFormID()]=p.Due(n);
                WaterHit(c,actor,v,k==Kind::HJet ? 1 : wave ? 5 : 1);
                if (k!=Kind::HJet) (void)Motion::Push(v,dir*3.f+Point{0,0,.4f});
            }
            if (k==Kind::HBolt && (hit || n==p.steps)) {
                WaterArea(c,actor,aim,3.5f+c.area,4);
                Spray(next,{0,0,1},Mat::Water,5.f,22);
                l.blocked=true;
            }
        }
        return;
    }
    const auto at=k==Kind::HStep ? actor->GetPosition() : c.origin;
    const bool mist=k==Kind::HBank;
    for (int j=0;j<12;++j) {
        const Point dir=Bearing(j*tau/12.f+n*.5f);
        auto spot=at+dir*(p.reach*(mist || k==Kind::HVortex ? .65f : t));
        if (!Open(actor,at+up,spot+up)) continue;
        if (k==Kind::HFall) Spray(at+Point{0,0,c.height} + dir*.45f,{0,0,-1},Mat::Water,9.f,6);
        else if (k==Kind::HGeyser) Spray(at+dir*.48f,dir*.3f+up,Mat::Water,7.f,6);
        else if (mist) Spray(spot+up,dir,Mat::Mist,2.f,15);
        else Spray(spot,Point{dir.y-dir.x,-dir.x-dir.y,.3f},Mat::Water,4.f,6);
    }
    if (k==Kind::HVortex || mist) {
        WaterArea(c,actor,at,p.reach,1);
        if (k==Kind::HVortex && n==p.steps) WaterResidue(c,Kind::HGround,at);
    } else if (n==(k==Kind::HStep || k==Kind::HFall ? 6 : 2)) {
        WaterArea(c,actor,at,p.reach,k==Kind::HFall ? 5 : k==Kind::HGeyser ? 2 : 1);
        if (k==Kind::HGeyser || k==Kind::HStep) WaterResidue(c,Kind::HVeil,at);
    }
}
