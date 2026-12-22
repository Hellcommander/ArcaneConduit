// Native PMIS launches use the same one-shot shooter/SPEL binding as split rounds.
// Rays select a destination and ceiling clearance only. Damage requires an impact.
namespace Cosmic {
    using namespace Passive;
    using Point = RE::NiPoint3;
    using Traits = SpellCraft::Traits;
    struct State {
        RE::TESObjectCELL* cell{};
        int charge{}, gravity{}, exposure{};
        float chargeLife{}, gravityLife{}, exposed{}, fire{}, tick{}, burn{}, slow{}, guard{};
        float speed{}, armor{}, heat{}, cold{}, shock{};
    };
    std::unordered_map<RE::TESFormID, State> actors;
    void publish(RE::Actor* a,const char* key,int amount) {
        if (auto h=AV::Find(key)) AV::Set(a,h,float(amount));
    }
    void adjust(RE::Actor* a,RE::ActorValueInfo* av,float& old,float value) {
        if (av && old!=value) {
            a->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kTemporary,*av,value-old);
            old=value;
        }
    }
    void restore(RE::Actor* a,State& st) {
        if (a) {
            if (auto* av=RE::ActorValue::GetSingleton()) {
                adjust(a,av->speedMult,st.speed,0);
                adjust(a,av->damageResist,st.armor,0);
                adjust(a,av->fireResist,st.heat,0);
                adjust(a,av->frostResist,st.cold,0);
                adjust(a,av->electricResist,st.shock,0);
            }
            publish(a,"ArcCosmicGravity",0);
            publish(a,"ArcCosmicCharge",0);
            publish(a,"ArcCosmicExposure",0);
        }
        st={};
    }
    State& state(RE::Actor* a) {
        auto& st=actors[a->GetFormID()];
        if (st.cell && st.cell!=a->parentCell) restore(a,st);
        st.cell=a->parentCell;
        return st;
    }
    void charge(RE::Actor* a,int amount) {
        if (!amount) return;
        auto& st=state(a);
        st.charge=std::clamp(st.charge+amount,0,8);
        st.chargeLife=st.charge ? 9.f : 0.f;
        publish(a,"ArcCosmicCharge",st.charge);
    }
    void tick(float dt) {
        std::erase_if(actors,[dt](auto& entry){
            auto* a=RE::TESForm::LookupByID<RE::Actor>(entry.first);
            auto& st=entry.second;
            if (!a || a->IsDead() || st.cell!=a->parentCell) { restore(a,st); return true; }
            if (st.charge && (st.chargeLife-=dt)<=0) { st.charge=0; publish(a,"ArcCosmicCharge",0); }
            if (st.gravity && (st.gravityLife-=dt)<=0) { st.gravity=0; publish(a,"ArcCosmicGravity",0); }
            if (st.exposure && (st.exposed-=dt)<=0) { st.exposure=0; publish(a,"ArcCosmicExposure",0); }
            if (st.fire>0) {
                st.fire-=dt;
                if ((st.tick-=dt)<=0) { st.tick+=1.f; Kinetics::ApplyDamage(a,st.burn); }
            }
            st.slow-=dt;
            st.guard-=dt;
            if (auto* av=RE::ActorValue::GetSingleton()) {
                if (st.slow<=0 && st.guard<=0) adjust(a,av->speedMult,st.speed,0);
                if (st.guard<=0 && !st.exposure) adjust(a,av->damageResist,st.armor,0);
                if (st.guard<=0) {
                    adjust(a,av->fireResist,st.heat,0);
                    adjust(a,av->frostResist,st.cold,0);
                    adjust(a,av->electricResist,st.shock,0);
                }
            }
            return !st.charge && !st.gravity && !st.exposure && st.guard<=0 && st.slow<=0 && st.fire<=0;
        });
    }
    void guard(RE::Actor* a,float life,float armor,float speed,float heat,float shield) {
        auto& st=state(a);
        st.guard=std::max(st.guard,life);
        if (auto* av=RE::ActorValue::GetSingleton()) {
            adjust(a,av->speedMult,st.speed,std::max(st.speed,speed));
            adjust(a,av->damageResist,st.armor,std::max(st.armor,armor));
            adjust(a,av->fireResist,st.heat,std::max(st.heat,heat));
            adjust(a,av->frostResist,st.cold,std::max(st.cold,shield));
            adjust(a,av->electricResist,st.shock,std::max(st.shock,shield));
        }
    }
    void self(RE::Actor* a,RE::SpellItem* spell,Mask mask) {
        if (int ward=Rank(a,mask,CosmicStellarWard)) {
            const float protection=std::min(40.f,6.f+ward+state(a).charge);
            guard(a,12.f,protection,10.f,12.f,12.f);
            (void)Ward::Fire(a,spell,1);
            VisualFx::OverlayBurst(a->GetPosition(),0,.8f);
        }
        if (int step=Rank(a,mask,CosmicAstralStep)) {
            const float yaw=a->GetAngleZ();
            Point dir{std::sin(yaw),std::cos(yaw),0};
            auto from=a->GetPosition()+Point{0,0,.8f};
            if (WorldRay::Ready() && !WorldRay::CastFor(a,from,from+dir*3.f).hit) {
                if (Motion::Push(a,dir*std::min(12.f,7.f+step))) {
                    charge(a,1);
                    guard(a,3.f,0,5.f,0,0);
                    VisualFx::OverlayBurst(from,0,.4f);
                }
            }
        }
    }
    bool meteor(const Traits& t) { return t.cosmicBody.starts_with("meteor_"); }
    bool swarm(const Traits& t) { return meteor(t) && t.tuning.variant=="Splitter"; }
    bool chance(unsigned percent) {
        static thread_local std::minstd_rand gen{0xc05c1cu};
        return gen()%100 < percent;
    }
    bool cast(RE::Actor* a,RE::SpellItem* spell,const Traits& t) {
        if (!a || !a->parentCell || a->IsDead()) return false;
        auto* target=Targeting::PickSpellTarget(a,spell);
        if (!target || target==a) return false;
        auto rank=[&](int i){return Rank(a,t.passives,i);};
        const bool rain=swarm(t);
        const bool repeat=chance(5u*(int(rank(CosmicChargeSparkAmp)>0)+int(rank(CosmicUnleashChargeAmp)>0)));
        const int count=(rain ? 9 : 1)+int(repeat);
        if (g_branches.size()+LaunchCount()+count>64) return false;
        if (meteor(t)) {
            Point at=target->GetPosition();
            Point aim{};
            if (a->GetFormID()==0x14) {
                if (WorldRay::AimPoint(a,float(t.cosmicReach),aim)) at=aim;
                else {
                    // A miss stays on the sight line. Never redirect it to a picked enemy.
                    const float yaw=a->GetAngleZ();
                    at=a->GetPosition()+Point{std::sin(yaw),std::cos(yaw),0}*(t.cosmicReach*.95f);
                }
            }
            if (VecLen(at-a->GetPosition())>t.cosmicReach+1.f) return false;
            const float seconds=rain ? .55f : t.cosmicSpeed==30 ? 2.f : t.cosmicSpeed==32 ? 1.f : .5f;
            REX::INFO("[Cosmic] queue {} x{} effects={} gravityTick={} at {:.2f},{:.2f},{:.2f}",t.cosmicBody,count,
                spell->listOfEffects.size(),rank(CosmicGravityTickAmp),at.x,at.y,at.z);
            for (int i=0;i<count;++i) {
                BranchShot shot;
                shot.owner=a->GetFormID();
                shot.cell=a->parentCell;
                shot.destination=target->GetFormID();
                shot.recipe=t.cosmicRecipe;
                shot.scale=rain ? .4f : 1.f;
                float radius=rain ? 1.5f*std::sqrt(float(i)) : 0.f;
                float phase=i*2.399963f;
                Point point=at+Point{radius*std::cos(phase),radius*std::sin(phase),0};
                float height=std::min({float(t.cosmicReach)*.8f,seconds*t.cosmicSpeed,35.f});
                if (rank(CosmicQuickFallAmp)) height=std::max(2.f,height-.1f*t.cosmicSpeed);
                auto start=point+Point{0,0,1.8f};
                auto ceiling=WorldRay::CastFor(a,start,point+Point{0,0,height});
                if (ceiling.hit) height=std::clamp(ceiling.point.z-point.z-.35f,1.8f,height);
                shot.origin=point+Point{0,0,height};
                shot.dir={0,0,-1};
                shot.launchSpeed=float(t.cosmicSpeed);
                shot.delay=std::max(0.f,seconds-height/t.cosmicSpeed+
                    (rank(CosmicInflationAmp) ? .1f : 0.f)-(rank(CosmicQuickFallAmp) ? .1f : 0.f))+
                    i*(rain ? .44f : .2f);
                g_branches.push_back(std::move(shot));
            }
        } else {
            if (!VmBridge::CastSpell(a,spell,target)) return false;
            if (repeat) (void)VmBridge::CastSpell(a,spell,target);
        }
        if (rank(CosmicStarcallerPact) || (rain && rank(CosmicFallingSky) && chance(35))) {
            constexpr auto star=R"(["Falling Star",[],{"school":"Pyrolysis","material":"ember","delivery":"aimed","effects":[["Arc_MGEF_Contact",18,0]],"mod":[1,0,0,100,100],"record":["Arc_Proj_Imported_d2_fx_cm_starshard",62,55,6,"",0,0,"",0,0],"motion":[0,2,0,0],"when":null,"payload":null,"target":"actor"}])";
            if (auto* child=SpellForms::Craft(star,0,a)) (void)VmBridge::CastSpell(a,child,target);
        }
        if (auto* av=RE::ActorValue::GetSingleton();av && av->oxygen && rank(CosmicCheapOrbitAmp))
            a->RestoreActorValue(*av->oxygen,float(rank(CosmicCheapOrbitAmp)));
        if (rank(CosmicChargeSparkAmp)) charge(a,1);
        if (rank(CosmicCheapOrbitAmp)) Essence::RefillActive(a,1.f);
        const int body=rank(CosmicStarForgedBody), space=rank(CosmicSpaceAdapted);
        if (body || space || rank(CosmicGravitationalMastery))
            guard(a,9.f,body ? 12.f : 0.f,rank(CosmicGravitationalMastery) ? 10.f : 0.f,
                  body ? 25.f : 0.f,space ? 25.f : 0.f);
        return true;
    }
    void impact(RE::Actor* caster,RE::Actor* victim,const Point& point,const Traits& t) {
        auto rank=[&](int i){return Rank(caster,t.passives,i);};
        bool molten=rank(CosmicMoltenDescentAmp) || t.cosmicBody=="meteor_molten";
        bool frost=rank(CosmicCryoCometAmp) || rank(CosmicVoidfallAmp) || t.cosmicBody=="meteor_void";
        auto& owner=state(caster);
        int spend=rank(CosmicUnleashChargeAmp) ? owner.charge : 0;
        if (spend) {
            charge(caster,-spend);
            if (auto* av=RE::ActorValue::GetSingleton();av && av->oxygen && rank(CosmicKineticHarvest))
                caster->RestoreActorValue(*av->oxygen,float(spend));
        }
        if (t.cosmicBody=="starshard" || rank(CosmicStarForgedBody) ||
            (molten && rank(CosmicPlasmaWake)) || (!molten && rank(CosmicKineticHarvest))) charge(caster,1);
        auto targets=t.recordRadius ? Targeting::HostilesNearPoint(caster,point,float(t.recordRadius)) : std::vector<RE::Actor*>{};
        if (victim && victim!=caster && std::ranges::find(targets,victim)==targets.end()) targets.push_back(victim);
        for (auto* v:targets) {
            if (!v || v==caster || v->IsDead()) continue;
            auto& st=state(v);
            int weight=2*rank(CosmicEventTideAmp)+rank(CosmicGravityTickAmp)+rank(CosmicGravitationalMastery)+
                int(t.cosmicBody=="voidshard_a" || t.cosmicBody=="voidshard_b");
            if (weight) {
                st.gravity=std::min(8,st.gravity+weight);
                st.gravityLife=4.f;
                publish(v,"ArcCosmicGravity",st.gravity);
            }
            int shear=rank(CosmicGravitationalShearAmp);
            int expose=int(t.cosmicBody=="starlance")+rank(CosmicAstralInfusionAmp)+rank(CosmicShatteringImpactAmp)+
                rank(CosmicVoidfallAmp)+shear*st.gravity+rank(CosmicEmberAmp);
            if (expose) {
                st.exposure=std::min(8,st.exposure+expose);
                st.exposed=6.f;
                publish(v,"ArcCosmicExposure",st.exposure);
                if (auto* av=RE::ActorValue::GetSingleton();av && av->damageResist)
                    adjust(v,av->damageResist,st.armor,-std::min(60.f,6.f*st.exposure+15.f*int(shear>0)));
            }
            const bool collapse=rank(CosmicGravityCollapseAmp)>0;
            if (collapse || frost || weight) {
                st.slow=4.f;
                if (auto* av=RE::ActorValue::GetSingleton();av && av->speedMult)
                    adjust(v,av->speedMult,st.speed,-std::min(80.f,2.5f*st.gravity+(frost ? 35.f : 10.f)));
            }
            if (collapse || rank(CosmicThunderstrikeAmp) || rank(CosmicCryoCometAmp))
                NonLethal::Stun(v,15.f+5.f*st.gravity);
            if (molten || rank(CosmicEmberAmp)) {
                st.fire=3.f;
                st.burn=2.f*int(molten)+rank(CosmicEmberAmp)+rank(CosmicMoltenDescentAmp);
                if (rank(CosmicPlasmaWake) && chance(10)) st.burn*=2.f;
            }
            float distance=VecLen(caster->GetPosition()-point);
            float extra=2.f*spend*rank(CosmicUnleashChargeAmp)+distance*
                (rank(CosmicOrbitalVelocityAmp)+.5f*rank(CosmicShortArcAmp));
            if (rank(CosmicThunderstrikeAmp) && chance(25)) extra+=18.f;
            if (rank(CosmicShatteringImpactAmp)) {
                auto dir=v->GetPosition()-caster->GetPosition();
                if (dir.Unitize()>.01f && Motion::Push(v,dir*7.f+Point{0,0,1})) extra+=.25f*(t.recordDamage+12);
            }
            if (extra>0) {
                Kinetics::ApplyDamage(v,extra*(1.f+.05f*st.exposure));
                Kinetics::Track(v,caster);
            }
        }
        if (meteor(t)) {
            REX::INFO("[Cosmic] impact {} z={:.2f} targets={} charge={} gravity={}",t.cosmicBody,point.z,targets.size(),
                state(caster).charge,targets.empty() ? 0 : state(targets.front()).gravity);
            const auto mat=FLP::Catalog::Lookup(molten ? "ember" : frost ? "slush" :
                t.cosmicBody=="meteor_storm" ? "plasma" : "iron").value_or(0u);
            if (t.recordRadius && !swarm(t) && g_lava.size()<32)
                g_lava.push_back({caster->GetFormID(),point,.7f*t.recordRadius,
                    t.cosmicSpeed==30 ? 6.f : t.cosmicSpeed==32 ? 4.f : 2.f,.5f,mat,caster->parentCell,
                    molten ? 5.f : 3.f});
            VisualFx::OverlayBurst(point,mat,.65f);
            Audio::Play("meteor_crater",point,false);
        }
    }
}
