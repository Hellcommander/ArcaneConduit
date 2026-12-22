static void PrepareAcid(Cast& c,RE::Actor* a) {
    const auto& p=c.plan;
    const auto k=c.Type();
    const bool direct=!c.contact.projectile && c.origin.GetDistance(a->GetPosition())<1.f;
    Point eye{},aim{};
    const bool sight=p.pattern->AcidRay() && direct && FLP::Emit::AimLook(a,eye,aim) && aim.Unitize()>0;
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.pos=c.origin+Point{0,0,.8f};
        if (p.pattern->AcidRay() && direct) {
            l.pos=a->GetPosition()+Point{0,0,1.45f};
            if (sight) {
                const float angle=(i-(p.lanes-1)*.5f)*.19f;
                l.dir=aim*std::cos(angle)+Point{aim.y,-aim.x,0}*std::sin(angle);
                l.dir.Unitize();
            }
        } else if (k==Kind::ACPool) {
            auto pos=c.origin;
            if (i) pos+=Bearing(tau*i/5.f)*(p.reach*.6f);
            if ((WorldRay::Ready() && !Floor(a,pos)) || !Open(a,l.pos,pos+Point{0,0,.3f})) l.blocked=true;
            l.pos=pos+Point{0,0,.12f};
        }
        l.previous=l.pos;
    }
}
static void AcidThorns(const std::vector<WindBlow>& hits) {
    for (const auto& c:active) if (c.Type()==Kind::ACAura && !c.consumed) {
        auto* a=RE::TESForm::LookupByID<RE::Actor>(c.caster);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=c.cell) continue;
        for (const auto& hit:hits) if (hit.victim==c.caster) {
            auto* v=RE::TESForm::LookupByID<RE::Actor>(hit.source);
            if (!v || !v->IsHostileToActor(a) || !VenomVisible(c,a,a->GetPosition()+Point{0,0,.8f},v)) continue;
            auto& state=etching[hit.source];
            if (state.cell!=c.cell) {state.gag.Release(v);state={};state.cell=c.cell;}
            MeltDamage(v,3.f*Solvent(v,state));
        }
    }
}
static void AcidPulse(Cast& c,RE::Actor* a,int n) {
    const auto& p=c.plan;
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const auto center=p.pattern->Aura() ? a->GetPosition()+up : c.origin+up;
    if (p.pattern->Aura()) for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.previous=l.pos;
        l.pos=center+Bearing(tau*i/p.lanes+p.elapsed*3.f)*.8f;
        Spray(l.pos,{0,0,1},Mat::Acid,.8f,2);
    }
    if (p.pattern->AcidSelf()) {
        if (n!=1) return;
        if (k==Kind::ACCharge) {
            auto& state=etching[c.caster];
            if (state.cell!=c.cell) {state.gag.Release(a);state={};state.cell=c.cell;}
            state.catalyst=std::min(5,state.catalyst+1);
            state.catalystTime=8.f*(1.f+.1f*c.Amp(Passive::AcidMagicMastery));
            if (catalysis) VAV::Set(a,catalysis,float(state.catalyst));
        } else if (k==Kind::ACStep) {
            const auto dir=Bearing(a->GetAngleZ());
            if (Open(a,center,center+dir*p.reach)) (void)Motion::Push(a,dir*std::min(12.f,p.reach*2.f));
        }
        c.contact.Apply(a,a);
        return;
    }
    auto hit=[&](RE::Actor* v) {
        c.volley[v->GetFormID()]=1;
        if (k==Kind::ACNeutral) {
            auto& state=etching[v->GetFormID()];
            if (state.cell!=c.cell) {state.gag.Release(v);state={};state.cell=c.cell;}
            state.poisonTicks=0;
            state.neutralized=std::max(state.neutralized,2.f*c.Amp(Passive::AcidLingeringCorrosion));
            if (c.pressure>0) Kinetics::ApplyDamage(v,c.pressure*(1.f+.1f*c.Amp(Passive::AcidMagicMastery)));
        } else AcidHit(c,a,v);
        if (!v->IsDead()) c.contact.Apply(a,v);
    };
    if (p.pattern->AcidRay()) {
        for (int i=0;i<p.lanes;++i) {
            auto& l=c.lanes[i];
            if (l.blocked) continue;
            l.previous=l.pos;
            const auto end=l.pos+l.dir*(p.reach/p.steps);
            auto ray=WorldRay::CastFor(a,l.pos,end);
            l.pos=ray.hit ? ray.point : end;
            l.blocked=ray.hit;
            Spray(l.pos,l.dir*(-1.f),Mat::Acid,1.8f,4);
            RE::Actor* first=nullptr;
            float distance=1.e6f;
            for (auto* v:Targeting::HostilesNearPoint(a,l.previous,p.reach/p.steps+2.f)) {
                if (c.volley.contains(v->GetFormID()) || !AstralVisible(c,a,l.previous,v)) continue;
                const auto d=v->GetPosition()+up-l.previous;
                const float t=std::clamp(d.x*l.dir.x+d.y*l.dir.y+d.z*l.dir.z,0.f,l.pos.GetDistance(l.previous));
                if ((d-l.dir*t).SqrLength()>.85f*c.width*c.width) continue;
                if (k==Kind::ACEtch || k==Kind::ACSpray) hit(v);
                else if (d.SqrLength()<distance) { first=v; distance=d.SqrLength(); }
            }
            if (first) { hit(first); l.blocked=true; }
        }
        return;
    }
    const bool pool=k==Kind::ACPool;
    if (!pool && k!=Kind::ACAura && n!=p.steps) {
        Spray(center,{0,0,1},Mat::Acid,1.f,3);
        return;
    }
    c.volley.clear();
    for (int i=0;i<(pool ? p.lanes : 1);++i) {
        if (c.lanes[i].blocked) continue;
        const auto at=pool ? c.lanes[i].pos+Point{0,0,.3f} : center;
        const float range=pool ? p.reach*.48f : p.reach;
        Spray(at,{0,0,1},Mat::Acid,pool ? 1.f : 4.f,pool ? 6 : 22);
        for (auto* v:Targeting::HostilesNearPoint(a,at,range+1.f))
            if (!c.volley.contains(v->GetFormID()) && AstralVisible(c,a,at,v) && at.GetDistance(v->GetPosition()+up)<=range)
                hit(v);
    }
}
