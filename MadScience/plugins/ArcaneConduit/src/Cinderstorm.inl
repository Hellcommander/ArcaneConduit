// Included by Disaster.inl. Child missiles have no field tag or inherited procs.
static void CinderstormPulse(Cast& c,RE::Actor* a,int n) {
    const auto k=c.Type();
    const auto& p=c.plan;
    const Point up{0,0,.8f};
    const Point center=p.pattern->Aura() ? a->GetPosition() : c.origin;
    auto markFor=[&](RE::Actor* target)->Mark& {
        auto& m=marks[target->GetFormID()];
        if (m.cell!=c.cell) m={};
        m.cell=c.cell;
        return m;
    };
    auto* av=RE::ActorValue::GetSingleton();
    if (k==Kind::CstWard) {
        markFor(a).ConsumeBurn();
        Passive::Shroud(a,Passive::CinderWard,std::max(0.f,p.Life()-p.Due(n)));
        if (c.Mod(Passive::CstFlesh)) Passive::Shroud(a,Passive::Cauterized,5);
        return;
    }
    if (k==Kind::CstBlast && n==1) {
        auto& lungs=markFor(a);
        lungs.breathTime=6;
        if (++lungs.lungs>=5) {
            lungs.lungs=0;
            if (!c.Mod(Passive::CstFlesh)) {
                Kinetics::ApplyDamage(a,3.f);
                lungs.Kindle(1,3.f);
            }
            VisualFx::OverlayBurst(a->GetPosition()+up,unsigned(Mat::Ember),1.f);
        }
    }
    const Point from=center+up;
    auto targets=Targeting::HostilesNearPoint(a,center,p.reach+1.f);
    std::erase_if(targets,[&](RE::Actor* v){
        if (!v || v->IsDead() || SteelRain::Cell(v)!=c.cell ||
            center.GetDistance(v->GetPosition())>p.reach || !Open(a,from,v->GetPosition()+up,.5f)) return true;
        if (k!=Kind::CstBreath) return false;
        const auto delta=v->GetPosition()-center;
        return delta.x*c.lanes[0].dir.x+delta.y*c.lanes[0].dir.y<.64f*std::hypot(delta.x,delta.y);
    });
    if (targets.empty()) {
        if (k==Kind::CstIfrit) for (int i=0;i<p.lanes;++i) c.lanes[i].summon.Target(nullptr);
        return;
    }
    if (k==Kind::CstIfrit) {
        constexpr auto flame=R"(["Living Flame",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",7,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_sel_firefly",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
        for (int i=0;i<p.lanes;++i) {
            const auto& lane=c.lanes[i];
            auto* v=targets[(n-1+i)%targets.size()];
            if (!lane.blocked) lane.summon.Target(v);
            if (!lane.blocked && Open(a,lane.pos,v->GetPosition()+up,.25f) &&
                LiveProjectile::LaunchSpore(a,v,lane.pos,flame)) StormContact(c,a,v,1);
        }
        return;
    }
    if (k==Kind::CstFragments || k==Kind::CstIonic) {
        constexpr auto rock=R"(["Falling Fragment",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",7,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_cm_meteor_stone",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
        constexpr auto bolt=R"(["Ionic Bolt",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Arc",12,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_sel_stormorb",36,20,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
        auto* v=targets[(n-1)%targets.size()];
        auto at=v->GetPosition()+up;
        auto sky=at+Point{0,0,4};
        if (Open(a,at,sky,.15f)) LiveProjectile::LaunchSpore(a,v,sky,k==Kind::CstIonic ? bolt : rock);
    }
    if (k==Kind::CstPitch && !c.spent)
        c.spent=std::any_of(targets.begin(),targets.end(),[&](auto* v){return markFor(v).embers>0;});
    for (auto* v:targets) {
        auto& m=markFor(v);
        auto react=[&](int index) {
            c.reactions[index].Rearm(v->GetFormID());
            c.reactions[index].Apply(a,v);
        };
        int base=0;
        switch (k) {
            case Kind::CstPitch:
                react(0);
                if (!c.spent) continue;
                base=2;
                break;
            case Kind::CstWave:
                m.exhaustion=std::min(5,m.exhaustion+2);
                m.heatTime=6;
                react(0);
                if (av && av->oxygen) v->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,-float(m.exhaustion));
                break;
            case Kind::CstHaze:
                m.miasma=std::min(10,m.miasma+2);
                m.toxinTime=6;
                react(1);
                break;
            case Kind::CstFragments: react(1); base=4; break;
            case Kind::CstSear:
                if (int damage=m.ConsumeBurn()) Kinetics::ApplyDamage(v,float(damage));
                break;
            case Kind::CstVenom: base=2+m.ConsumeToxin(); break;
            case Kind::CstAsh: case Kind::CstBreath: case Kind::CstEye: case Kind::CstRain: base=2; break;
            default: break;
        }
        if (!v->IsDead()) StormContact(c,a,v,base);
    }
}
