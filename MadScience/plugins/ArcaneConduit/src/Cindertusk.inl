// Included in ARC::Disaster. Casts own the visible constructs and their edited
// recipes. A fuse identifies a single detonation, never an NPC or a vanilla pet.
namespace CTAV = SFCF::DynamicAV;
static CTAV::Handle ctMomentum{},ctGored{},ctPower{},ctHerd{};
struct CinderState {
    float momentum{}, wound{}, bleed{}, damage{};
    int stacks{}, cuts{};
    RE::TESFormID cell{};
};
static std::unordered_map<RE::TESFormID,CinderState> cinderStates;
static void InitCinder() {
    auto stat=[](const char* key,float value,float maximum,bool persist){
        if (auto h=CTAV::Find(key)) return h;
        CTAV::Declaration d;
        d.name=key; d.source="ArcaneConduit"; d.persist=persist;
        d.minValue=0; d.maxValue=maximum; d.defaultValue=value;
        return CTAV::Declare(d) ? CTAV::Find(key) : CTAV::kNone;
    };
    ctMomentum=stat("ArcCinderMomentum",0,8,false);
    ctGored=stat("ArcCinderGored",0,4,false);
    ctPower=stat("ArcCinderImpact",1,20,true);
    ctHerd=stat("ArcCinderHerdPower",1,20,true);
}
static void ClearStacks(RE::Actor* a) {
    if (a && ctMomentum) CTAV::Set(a,ctMomentum,0);
    if (a && ctGored) CTAV::Set(a,ctGored,0);
}
static void ResetCinder() {
    for (auto& [id,s]:cinderStates) ClearStacks(RE::TESForm::LookupByID<RE::Actor>(id));
    cinderStates.clear();
}
static void AgeCinder(float dt) {
    if (!(dt>0) || !std::isfinite(dt)) return;
    std::erase_if(cinderStates,[dt](const auto& pair){
        auto* a=RE::TESForm::LookupByID<RE::Actor>(pair.first);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=pair.second.cell) {
            ClearStacks(a);
            return true;
        }
        return false;
    });
    for (auto& [id,s]:cinderStates) {
        auto* a=RE::TESForm::LookupByID<RE::Actor>(id);
        if (!a) continue;
        if (s.momentum>0 && (s.momentum-=dt)<=0) {
            s.stacks=0;
            if (ctMomentum) CTAV::Set(a,ctMomentum,0);
        }
        if (s.wound>0) {
            s.bleed+=std::min(dt,s.wound);
            if (s.bleed>=1) {
                int ticks=int(s.bleed);
                s.bleed-=ticks;
                PressureHit(a,s.damage*ticks*(1.f+.1f*s.cuts),false);
            }
            if ((s.wound-=dt)<=0) {
                s.cuts=0; s.damage=s.bleed=0;
                if (ctGored) CTAV::Set(a,ctGored,0);
            }
        }
    }
    std::erase_if(cinderStates,[](const auto& p){return p.second.momentum<=0 && p.second.wound<=0;});
}
static bool PrepareCinder(Cast& c,RE::Actor* a) {
    const auto k=c.Type();
    const Point up{0,0,.85f};
    if (k==Kind::CBlast) {
        bool found=false;
        for (auto& b:active) {
            if (!b.plan.pattern->Boar() || b.caster!=c.caster || b.cell!=c.cell || b.consumed) continue;
            for (int i=0;i<b.plan.lanes;++i) {
                auto& l=b.lanes[i];
                if (l.fuse || l.blocked || l.pos.GetDistance(c.origin)>c.plan.reach ||
                    !Open(a,c.origin+up,l.pos+up)) continue;
                found=true; l.fuse=c.id;
                b.plan.travel=std::max(b.plan.travel,b.plan.elapsed+c.plan.travel+.25f);
                b.plan.steps=std::max(b.plan.steps,int(b.plan.travel/b.plan.cadence));
            }
        }
        return found;
    }
    if (c.plan.pattern->Boar()) {
        for (int i=0;i<c.plan.lanes;++i) {
            auto& l=c.lanes[i];
            const auto next=c.origin+Bearing(a->GetAngleZ()+(i-(c.plan.lanes-1)*.5f)*.63f)*1.9f;
            auto at=next;
            if (Open(a,c.origin+up,next+up) && (!WorldRay::Ready() || Floor(a,at))) l.previous=l.pos=at;
        }
    }
    if (c.plan.pattern->Rush() && a->GetPosition().GetDistance(c.origin)<1.5f && !CMT::IsMounted()) {
        const auto dir=c.lanes[0].dir;
        const float momentum=ctMomentum ? CTAV::Get(a,ctMomentum) : 0.f;
        if (Open(a,c.origin+up,c.origin+up+dir))
            (void)Motion::Push(a,dir*((k==Kind::CDoze ? 14.f : 10.f)*(1.f+.03f*momentum)));
    }
    return true;
}
static void CinderHit(Cast& c,RE::Actor* a,RE::Actor* v,float scale=1.f) {
    if (v->IsDead()) return;
    if (c.pressure>0) PressureHit(v,c.pressure*scale,false);
    c.contact.Rearm(v->GetFormID());
    c.contact.Apply(a,v);
}
static void CinderWeapons(const std::vector<WindBlow>& blows) {
    for (auto& c:active) {
        if (c.Type()!=Kind::CBristle && c.Type()!=Kind::CHide) continue;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(c.caster);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=c.cell) continue;
        for (auto h:blows) {
            if (h.victim!=c.caster) continue;
            const auto* av=RE::ActorValue::GetSingleton();
            if (av && av->health) a->RestoreActorValue(*av->health,h.damage*(c.Type()==Kind::CHide ? .18f : .12f));
            for (auto* v:Targeting::HostilesInRange(a,c.plan.reach))
                if (v->GetFormID()==h.source && SteelRain::Cell(v)==c.cell && !v->IsDead() &&
                    Open(a,a->GetPosition()+Point{0,0,.8f},v->GetPosition()+Point{0,0,.8f},.5f)) CinderHit(c,a,v);
        }
    }
}
// One bounded recruitment request per pulse, handled after the active cast iteration.
static void HerdRoll(Cast& c,unsigned chance,unsigned salt) {
    if (c.On(Passive::TuskEndless) && (c.id*2654435761ULL+salt*2246822519ULL)%100<chance)
        c.allocateBoar=true;
}
static void Gore(Cast& c,RE::Actor* v,int amount) {
    if (v->IsDead()) return;
    auto& s=cinderStates[v->GetFormID()];
    s.cell=c.cell;
    s.wound=8;
    s.cuts=(ctGored ? int(CTAV::Get(v,ctGored)) : s.cuts)+amount;
    s.damage=std::max(s.damage,.055f*c.pressure);
    if (s.cuts>=4) {
        HerdRoll(c,30,v->GetFormID());
        PressureHit(v,s.damage*18,true);
        Spray(v->GetPosition()+Point{0,0,.6f},{0,0,1},Mat::Ember,5.f,16);
        s.cuts=0; s.wound=s.damage=s.bleed=0;
    }
    if (ctGored) CTAV::Set(v,ctGored,float(s.cuts));
}
static void BuildMomentum(Cast& c,RE::Actor* a,int add) {
    auto& s=cinderStates[c.caster];
    s.cell=c.cell; s.momentum=10;
    s.stacks=(ctMomentum ? int(CTAV::Get(a,ctMomentum)) : s.stacks)+add;
    if (s.stacks>=8) {
        HerdRoll(c,50,17);
        s.stacks=0;
        auto* thunder=WaterBuff(c,Kind::CThunder);
        if (thunder) Essence::RefillActive(a,6.f);
        const auto at=a->GetPosition()+Point{0,0,.8f};
        for (auto* v:Targeting::HostilesInRange(a,thunder ? 8.f : 5.f)) {
            auto dir=v->GetPosition()+Point{0,0,.8f}-at;
            if (SteelRain::Cell(v)!=c.cell || !Open(a,at,at+dir,.5f)) continue;
            dir.Unitize();
            (void)Motion::Push(v,dir*(thunder ? 11.f : 7.f)+Point{0,0,1});
            if (thunder) CinderHit(*thunder,a,v);
        }
        for (int j=0;j<16;++j) Spray(at,Bearing(tau*j/16),Mat::Sand,7.f,6);
    }
    if (ctMomentum) CTAV::Set(a,ctMomentum,float(s.stacks));
}
static void CinderStrike(Cast& c,RE::Actor* a,RE::Actor* v) {
    const auto k=c.Type();
    const bool pet=c.plan.pattern->Boar();
    auto* bonus=WaterBuff(c,pet ? Kind::CInstinct : Kind::CImpact);
    auto* mastery=WaterBuff(c,Kind::CMaster);
    const auto power=pet ? ctHerd : ctPower;
    const auto state=cinderStates.find(c.caster);
    const int stacks=ctMomentum ? int(CTAV::Get(a,ctMomentum)) :
        state!=cinderStates.end() ? state->second.stacks : 0;
    const float scale=(power ? CTAV::Get(a,power) : 1.f)*
        (1.f+stacks*(WaterBuff(c,Kind::CThunder) ? .05f : .03f))*
        (mastery ? 1.15f : 1.f);
    float multiplier=scale*(1.f+.08f*c.Amp(Passive::TuskMomentumBuildAmp));
    auto dir=v->GetPosition()-c.origin;
    const float distance=dir.Unitize();
    if (c.Mod(Passive::TuskRunUpAmp)) multiplier*=1.f+.025f*std::min(20.f,distance)*c.Amp(Passive::TuskRunUpAmp);
    if (c.Mod(Passive::TuskHerdPressureAmp)) {
        int herd=0;
        for (const auto& b:active) if (b.caster==c.caster && b.cell==c.cell && b.plan.pattern->Boar() && !b.consumed)
            for (int i=0;i<b.plan.lanes;++i) if (!b.lanes[i].blocked &&
                b.lanes[i].pos.GetDistance(v->GetPosition())<=10.f) ++herd;
        multiplier*=1.f+.05f*(1+std::min(8,herd))*c.Amp(Passive::TuskHerdPressureAmp);
    }
    if (c.Mod(Passive::TuskAllocBoarAmp) && !c.endedChain) c.allocateBoar=c.endedChain=true;
    const float damage=c.pressure*multiplier;
    int gain=c.On(Passive::TuskMomentumBuildAmp)+c.On(Passive::TuskRooting);
    if (c.On(Passive::TuskHide) && (pet || k==Kind::CBlast)) {
        Kindle(v,c.cell,std::clamp(int(damage*.15f),1,15),3.f);
        Spray(v->GetPosition()+Point{0,0,.5f},{0,0,1},Mat::Ember,4.f,6);
    }
    if (c.Mod(Passive::TuskOverrunAmp)) {
        gain+=int(std::min(8.f,damage*.5f));
        multiplier=0;
    } else if (c.Mod(Passive::TuskCinderTusksAmp) && damage>0) {
        Kindle(v,c.cell,std::clamp(int(damage/4),1,20),4.f);
        multiplier=0;
    }
    if (gain) BuildMomentum(c,a,gain);
    if (c.Mod(Passive::TuskHeavyTusksAmp) && distance>.1f) {
        const auto at=v->GetPosition()+Point{0,0,.8f};
        const auto end=at+dir*1.6f;
        bool slam=!Open(a,at,end);
        for (auto* other:Targeting::HostilesNearPoint(a,end,1.5f))
            if (other!=v && SteelRain::Cell(other)==c.cell && (other->GetPosition()+Point{0,0,.8f}).GetDistance(end)<.8f)
                { slam=true; break; }
        if (Motion::Push(v,dir*6.f+Point{0,0,.8f}) && slam) multiplier*=1.f+.2f*c.Amp(Passive::TuskHeavyTusksAmp);
    }
    CinderHit(c,a,v,multiplier);
    if (mastery) CinderHit(*mastery,a,v);
    if (bonus && (pet || c.plan.pattern->Rush())) CinderHit(*bonus,a,v);
    const int wounds=(pet || k==Kind::CGore || k==Kind::CPin ? (k==Kind::CPin ? 2 : 1) : 0)+c.On(Passive::TuskGoreAmp);
    if (wounds && c.pressure>0 && !c.Mod(Passive::TuskOverrunAmp)) Gore(c,v,wounds);
    // One proc roll per qualifying impact. The original runt mesh follows
    // the strike, then returns to orbit without registering a permanent pet.
    auto* echo=WaterBuff(c,k==Kind::CGore || k==Kind::CBlast ? Kind::CCalling : Kind::CEcho);
    if (echo && !pet && k!=Kind::CBellow && echo->proc<=0 && !v->IsDead()) {
        const auto roll=(c.id*2654435761ULL+v->GetFormID()*2246822519ULL)%100;
        if (roll<(echo->Type()==Kind::CCalling ? 35u : 18u)) {
            echo->proc=.8f;
            echo->lanes[0].pos=v->GetPosition();
            CinderHit(*echo,a,v);
        }
    }
}
static void CinderPulse(Cast& c,RE::Actor* a,int n) {
    const auto& p=c.plan;
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const auto t=p.Fraction(n);
    auto& l=c.lanes[0];
    const auto visible=[&](Point from,RE::Actor* v) {
        return !v->IsDead() && SteelRain::Cell(v)==c.cell &&
            Open(a,from+up,v->GetPosition()+up,.5f);
    };
    if (p.pattern->Blessing()) {
        if (k==Kind::CBristle) {
            if (n==1) BuildMomentum(c,a,1);
            auto* av=RE::ActorValue::GetSingleton();
            if (n%5==0 && av && av->health) a->RestoreActorValue(*av->health,1.f);
        }
        c.proc=std::max(0.f,c.proc-p.cadence);
        l.previous=l.pos;
        l.dir=Bearing(n*.38f+.63f*int(k));
        if (c.proc<=0) l.pos=a->GetPosition()+l.dir*.84f+up;
        Spray(l.pos,l.dir,Mat::Ember,1.3f,2);
        return;
    }
    if (k==Kind::CBlast) {
        for (auto& b:active) {
            if (!b.plan.pattern->Boar() || b.caster!=c.caster || b.cell!=c.cell) continue;
            for (int i=0;i<b.plan.lanes;++i) {
                auto& boar=b.lanes[i];
                if (boar.fuse!=c.id || boar.blocked) continue;
                Spray(boar.pos+up,{0,0,1},Mat::Ember,1+5*t,3+n);
                if (n!=p.steps) continue;
                HerdRoll(c,60,31);
                for (int j=0;j<8;++j) Spray(boar.pos+up,Bearing(tau*j/8)+up*.4f,Mat::Ember,10.f,9);
                // The inner blast and the eight outer shard rays share one
                // edited payload per victim per boar, even at the seams.
                for (auto* v:Targeting::HostilesNearPoint(a,boar.pos,5.f)) {
                    if (!visible(boar.pos,v)) continue;
                    auto dir=v->GetPosition()-boar.pos;
                    const float distance=dir.Unitize();
                    if (distance>3.f) {
                        const float angle=std::atan2(dir.x,dir.y);
                        const float offset=std::remainder(angle,tau/8.f);
                        if (std::abs(std::sin(offset))*distance>.48f) continue;
                    }
                    CinderStrike(c,a,v);
                    (void)Motion::Push(v,dir*6.f+up);
                }
                if (auto* r=Marker(b,boar)) (void)Refs::Remove(r);
                boar.ref=0; boar.blocked=true; boar.fuse=0;
            }
            b.consumed=std::all_of(b.lanes.begin(),b.lanes.begin()+b.plan.lanes,[](const Lane& lane){return lane.blocked;});
        }
        return;
    }
    if (p.pattern->Boar()) {
        auto candidates=Targeting::HostilesInRange(a,p.reach);
        for (int i=0;i<p.lanes;++i) {
            auto& body=c.lanes[i];
            body.previous=body.pos;
            if (body.blocked || body.fuse) continue;
            body.cooldown-=p.cadence;
            RE::Actor* target=nullptr;
            float nearest=p.reach+3.f;
            int crowd=0;
            for (auto* v:candidates) {
                const float d=body.pos.GetDistance(v->GetPosition());
                if (!visible(body.pos,v)) continue;
                if (d<3.5f) ++crowd;
                if (d<nearest) {target=v; nearest=d;}
            }
            const auto goal=target ? target->GetPosition() :
                a->GetPosition()+Bearing(a->GetAngleZ()+(i-(p.lanes-1)*.5f)*.66f)*2.f;
            auto dir=goal-body.pos;
            dir.z=0;
            float dist=dir.Unitize();
            if (dist>.1f) body.dir=dir;
            // Two visible boars should not occupy exactly the same attack spot.
            if (target && p.lanes>1 && dist>1.5f) {
                dir+=Bearing(tau*i/p.lanes)*.32f;
                dir.Unitize();
            }
            if (target && nearest<1.85f && body.cooldown<=0) {
                body.cooldown=k==Kind::CDire ? 1.6f : 1.2f;
                CinderStrike(c,a,target);
                if (k==Kind::CDire && crowd>=2) {
                    for (auto* v:candidates) if (visible(body.pos,v) && v->GetPosition().GetDistance(body.pos)<3.5f) {
                        if (v!=target) CinderHit(c,a,v,.6f);
                        (void)Motion::Push(v,(v->GetPosition()-body.pos)*1.5f+up);
                    }
                    for (int j=0;j<12;++j) Spray(body.pos+up,Bearing(tau*j/12),Mat::Ember,6.f);
                }
            }
            if (dist>(target ? 1.f : .15f)) {
                auto next=body.pos+dir*std::min(dist,k==Kind::CHerd && i>=3 ? .85f : 1.45f);
                if (Open(a,body.pos+up,next+up) && (!WorldRay::Ready() || Floor(a,next))) body.pos=next;
                Spray(body.pos,dir*(-1.f),Mat::Ember,2.f,3);
            }
        }
        return;
    }
    const bool rush=p.pattern->Rush();
    const bool line=rush || k==Kind::CGore;
    if (l.blocked) return;
    l.previous=l.pos;
    float radius=p.reach*t;
    if (line) {
        auto next=c.origin+l.dir*radius;
        if (!Open(a,l.pos+up,next+up) || (WorldRay::Ready() && !Floor(a,next))) {l.blocked=true; return;}
        l.pos=next;
        Spray(next,l.dir*(-1.f)+up,Mat::Sand,4.f,7);
        for (int side:{-1,1}) Spray(next+Point{l.dir.y,-l.dir.x,0}*(side*.5f),l.dir+up,Mat::Ember,3.f);
    } else {
        for (int j=0;j<16;++j) {
            const auto dir=Bearing(tau*j/16+.18f*t);
            auto at=c.origin+dir*radius;
            if (Open(a,c.origin+up,at+up)) Spray(at,dir+up,Mat::Ember,k==Kind::CQuake ? 6.f : 4.f,5);
        }
    }
    if (n==1 && rush) BuildMomentum(c,a,k==Kind::CDoze ? 2 : 1);
    for (auto* v:Targeting::HostilesNearPoint(a,line ? l.pos : c.origin,line ? 1.6f : radius+.3f)) {
        const auto id=v->GetFormID();
        if (c.last.contains(id) || !visible(line ? l.pos : c.origin,v)) continue;
        auto dir=v->GetPosition()-c.origin;
        const float distance=dir.Unitize();
        if (line && (dir.x*l.dir.x+dir.y*l.dir.y<.55f || distance>p.reach+.4f)) continue;
        c.last[id]=p.elapsed;
        CinderStrike(c,a,v);
        if (k==Kind::CPin) {l.blocked=true; break;}
        if (c.Mod(Passive::TuskHeavyTusksAmp)) continue;
        (void)Motion::Push(v,dir*(k==Kind::CQuake ? 7.f : 4.f)+up);
    }
}
