// Included in ARC::Disaster. The cast owns both the summon and its in-flight
// missiles. Releasing a spent plant waits for its final missile or gas pulse.
namespace VC=ARC::VenomCalling;
namespace VAV=SFCF::DynamicAV;
static VAV::Handle venomRank{},venomPower{},venomResist{},venomLength{},acidCorrosion{},acidResistance{},catalysis{};
// Silence belongs to the struck actor, never its shared NPC base or faction.
struct Gag {
    float left{};
    bool spoke{}, castBlocked{}, paused{};
    void Apply(RE::Actor* v,float seconds) {
        if (!left) {
            spoke=v->boolFlags.all(RE::Actor::BOOL_FLAGS::kCanSpeak);
            castBlocked=v->boolFlags.all(RE::Actor::BOOL_FLAGS::kCastingDisabled);
            paused=v->boolBits.all(RE::Actor::BOOL_BITS::kVoicePausedByScript);
        }
        left=std::max(left,seconds);
        v->boolFlags.reset(RE::Actor::BOOL_FLAGS::kCanSpeak);
        v->boolFlags.set(RE::Actor::BOOL_FLAGS::kCastingDisabled);
        v->boolBits.set(RE::Actor::BOOL_BITS::kVoicePausedByScript);
    }
    void Release(RE::Actor* v) {
        if (!left || !v) return;
        if (spoke) v->boolFlags.set(RE::Actor::BOOL_FLAGS::kCanSpeak);
        if (!castBlocked) v->boolFlags.reset(RE::Actor::BOOL_FLAGS::kCastingDisabled);
        if (!paused) v->boolBits.reset(RE::Actor::BOOL_BITS::kVoicePausedByScript);
        left=0;
    }
};
struct Etching {
    Gag gag{};
    RE::TESFormID spreader{};
    float spreadRange{}, rawFumes{}, neutralized{};
    RE::TESFormID cell{};
    float left{}, brand{}, meltClock{}, catalystTime{}, poisonClock{}, poisonRate{};
    int layers{}, catalyst{}, poisonTicks{};
};
struct Puddle { Point at; RE::TESFormID caster,cell; float left,clock; };
static std::vector<Puddle> acidPools;
static std::unordered_map<RE::TESFormID,Etching> etching;
static void InitVenom() {
    auto declare=[](const char* name,float initial,float low,float high,bool persistent=true) {
        if (auto h=VAV::Find(name)) return h;
        VAV::Declaration d;
        d.name=name; d.source="ArcaneConduit"; d.defaultValue=initial;
        d.minValue=low; d.maxValue=high; d.persist=persistent;
        return VAV::Declare(d) ? VAV::Find(name) : VAV::kNone;
    };
    venomRank=declare("ArcVenomRank",5,1,Passive::MaxStored);
    venomPower=declare("ArcVenomPower",1,0,20);
    venomResist=declare("ArcVenomResistance",0,0,100);
    venomLength=declare("ArcVenomDurationReduction",0,0,100);
    declare("ArcAcidRank",5,1,Passive::MaxStored);
    acidCorrosion=declare("ArcAcidCorrosion",0,0,10,false);
    acidResistance=declare("ArcAcidResistance",0,0,100);
    catalysis=declare("ArcAcidCatalysis",0,0,5,false);
}
static float MeltArmor(RE::Actor* v) {
    const auto it=etching.find(v->GetFormID());
    return it!=etching.end() && it->second.cell==SteelRain::Cell(v) ? 2.f*it->second.layers : 0.f;
}
static float Safety(RE::Actor* v) {
    float rank=0;
    for (const auto& b:active)
        if (!b.consumed && b.caster==v->GetFormID() && b.cell==SteelRain::Cell(v))
            rank=std::max(rank,b.Amp(Passive::AcidLabSafety));
    return rank;
}
static void MeltDamage(RE::Actor* v,float amount) {
    const auto* av=RE::ActorValue::GetSingleton();
    const float heal=.1f*Safety(v);
    const float before=heal && av && av->health ? v->GetActorValue(*av->health) : 0.f;
    Kinetics::ApplyDamage(v,amount);
    if (before>0 && !v->IsDead())
        v->RestoreActorValue(*av->health,heal*std::clamp(before-v->GetActorValue(*av->health),0.f,amount));
}
static float Solvent(RE::Actor* v,const Etching& s,int pierce=0) {
    int resist=acidResistance ? int(VAV::Get(v,acidResistance)) : 0;
    for (const auto& buff:active) if (buff.caster==v->GetFormID() && buff.cell==s.cell &&
        !buff.consumed && buff.Mod(Passive::AcidNeutralizingSaltsAmp)) { resist+=4; break; }
    for (const auto& buff:active) if (buff.caster==v->GetFormID() && buff.cell==s.cell && !buff.consumed)
        resist+=buff.Type()==Kind::ACWard ? 10+int(buff.Amp(Passive::AcidMagicMastery)) :
            buff.Type()==Kind::ACStep ? 20+int(2*buff.Amp(Passive::AcidMagicMastery)) : 0;
    resist+=int(20*Safety(v))-pierce;
    return VC::AcidFactor(resist,s.layers,s.brand>0);
}
static void ClearEtch(RE::Actor* v) {
    if (v && acidCorrosion) VAV::Set(v,acidCorrosion,0);
    if (v && catalysis) VAV::Set(v,catalysis,0);
}
static void AgeVenom(float dt) {
    // Defer insertions until iteration ends. Transfer once, with no new duration.
    struct Transfer { RE::TESFormID target,cell; int ticks; float raw,clock; };
    std::vector<Transfer> transfers;
    for (auto it=etching.begin();it!=etching.end();) {
        auto* v=RE::TESForm::LookupByID<RE::Actor>(it->first);
        auto& s=it->second;
        if (v && !v->IsDead() && SteelRain::Cell(v)==s.cell) {
            if (s.gag.left>0) {
                if (s.gag.left<=dt) s.gag.Release(v);
                else { s.gag.left-=dt; s.gag.Apply(v,s.gag.left); }
            }
            s.brand-=dt;
            s.neutralized-=dt;
            if (s.catalyst && (s.catalystTime-=dt)<=0) {
                s.catalyst=0;
                if (catalysis) VAV::Set(v,catalysis,0);
            }
            if (s.layers) {
                s.meltClock+=std::min(dt,s.left);
                int ticks=int(s.meltClock+.0001f);
                if (ticks) {
                    s.meltClock-=ticks;
                    MeltDamage(v,ticks*s.layers*Solvent(v,s));
                    Spray(v->GetPosition()+Point{0,0,.55f},{0,0,-1},Mat::Acid,1.f,4);
                }
                if ((s.left-=dt)<=0) {
                    s.layers=0; s.meltClock=0;
                    if (acidCorrosion) VAV::Set(v,acidCorrosion,0);
                }
            }
            if (s.poisonTicks && !v->IsDead()) {
                s.poisonClock+=dt;
                int ticks=std::min(s.poisonTicks,int(s.poisonClock));
                if (ticks) {
                    s.poisonClock-=ticks;
                    s.poisonTicks-=ticks;
                    Kinetics::ApplyDamage(v,ticks*s.poisonRate);
                }
            }
            if (!v->IsDead() && (s.gag.left || s.neutralized>0 || s.layers || s.brand>0 || s.catalyst || s.poisonTicks)) { ++it; continue; }
        }
        s.gag.Release(v);
        if (v && v->IsDead() && s.spreader && s.poisonTicks && s.poisonRate>0 && SteelRain::Cell(v)==s.cell) {
            auto* a=RE::TESForm::LookupByID<RE::Actor>(s.spreader);
            if (a && !a->IsDead() && SteelRain::Cell(a)==s.cell) {
                const auto at=v->GetPosition()+Point{0,0,.7f};
                for (auto* next:Targeting::HostilesNearPoint(a,at,s.spreadRange)) {
                    if (!next || next==v || next->IsDead() || SteelRain::Cell(next)!=s.cell ||
                        !Open(a,at,next->GetPosition()+Point{0,0,.7f},.4f)) continue;
                    transfers.push_back({next->GetFormID(),s.cell,s.poisonTicks,s.rawFumes,s.poisonClock});
                    break;
                }
            }
        }
        ClearEtch(v);
        it=etching.erase(it);
    }
    for (auto& t:transfers) {
        auto* v=RE::TESForm::LookupByID<RE::Actor>(t.target);
        if (!v || v->IsDead() || SteelRain::Cell(v)!=t.cell) continue;
        auto& s=etching[t.target];
        if (s.cell!=t.cell) {s.gag.Release(v);s={};s.cell=t.cell;}
        const float rate=t.raw*std::clamp(1.f-.01f*(venomResist ? VAV::Get(v,venomResist) : 0.f),0.f,1.f);
        if (s.neutralized>0 || rate*t.ticks<=s.poisonRate*s.poisonTicks) continue;
        s.spreader=0;
        s.poisonRate=rate; s.poisonTicks=t.ticks; s.poisonClock=t.clock;
        Spray(v->GetPosition()+Point{0,0,.8f},{0,0,1},Mat::Gel,1.6f,7);
    }
    std::erase_if(acidPools,[&](Puddle& p) {
        auto* a=RE::TESForm::LookupByID<RE::Actor>(p.caster);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=p.cell) return true;
        if ((p.clock-=dt)<=0) {
            p.clock=.5f;
            Spray(p.at,{0,0,1},Mat::Acid,1.f,9);
            for (auto* v:Targeting::HostilesNearPoint(a,p.at,1.6f)) {
                if (SteelRain::Cell(v)!=p.cell || !Open(a,p.at,v->GetPosition()+Point{0,0,.8f},.4f)) continue;
                auto& state=etching[v->GetFormID()];
                if (state.cell!=p.cell) {state.gag.Release(v);state={};state.cell=p.cell;}
                MeltDamage(v,3.f*Solvent(v,state));
            }
        }
        return (p.left-=dt)<=0;
    });
}
static void ClearVenom() {
    plants.Clear();
    for (auto& [id,state]:etching) {
        auto* v=RE::TESForm::LookupByID<RE::Actor>(id);
        state.gag.Release(v);
        ClearEtch(v);
    }
    etching.clear();
    acidPools.clear();
}
static bool PrepareVenom(Cast& c,RE::Actor* actor) {
    auto& p=c.plan;
    c.rank=Passive::Effective(actor,venomRank,5,100);
    c.venomMods=c.contact.VenomMods();
    c.brood=1;
    const Point up{0,0,.8f};
    if (p.pattern->Plant()) {
        auto at=c.origin;
        if (WorldRay::Ready() && (!Floor(actor,at) || !Open(actor,c.origin+up,at+up))) return false;
        c.origin=at;
        const auto plant=static_cast<VC::Plant>(int(c.Type())-int(Kind::VThorn));
        if (!plants.Place(static_cast<unsigned>(c.id),c.caster,plant,c.rank)) return false;
    } else if (!p.pattern->ToxicAura()) {
        c.brood=VC::Count(static_cast<VC::Brood>(int(c.Type())-int(Kind::VLarva)),c.rank);
    }
    p.lanes=c.brood*(p.pattern->VenomShot() ? 2 : 1);
    for (int i=0;i<p.lanes;++i) {
        auto& l=c.lanes[i];
        l.dir=Bearing(actor->GetAngleZ());
        l.pos=c.origin;
        if (i>=c.brood) l.pos.z+=.75f;
        else if (!p.pattern->Plant()) {
            auto at=c.origin+Bearing(tau*i/c.brood+actor->GetAngleZ())*1.6f;
            if (Open(actor,c.origin+up,at+up) && (!WorldRay::Ready() || Floor(actor,at))) l.pos=at;
        }
        l.previous=l.pos;
        l.cooldown=.25f+i*.07f-.1f*c.On(Passive::AcidQuickPourAmp);
    }
    return true;
}
static bool VenomVisible(const Cast& c,RE::Actor* a,Point from,RE::Actor* v) {
    return v && !v->IsDead() && SteelRain::Cell(v)==c.cell &&
        Open(a,from,v->GetPosition()+Point{0,0,.8f},.65f);
}
// Acid is a separate impact. No Decay row, poison mastery or poison resistance
// participates in the melting calculation. Only explicit fume supports add poison.
static void AcidHit(Cast& c,RE::Actor* a,RE::Actor* v) {
    if (!c.acidRank || v->IsDead()) return;
    const auto id=v->GetFormID();
    auto& source=etching[c.caster];
    auto& s=etching[id];
    if (source.cell!=c.cell) {source.gag.Release(a);source={};source.cell=c.cell;}
    if (s.cell!=c.cell) {s.gag.Release(v);s={};s.cell=c.cell;}
    const Point up{0,0,.7f};
    const auto at=v->GetPosition()+up;
    const auto* av=RE::ActorValue::GetSingleton();
    const int spent=(c.Mod(Passive::AcidVolatileCatalystAmp) || c.Mod(Passive::AcidRunawayReactionAmp)) ? s.layers : 0;
    const auto k=c.Type();
    const bool school=c.plan.pattern->Acid();
    const float base=school ? c.pressure*(1.f+.025f*(c.acidRank-1))+(k==Kind::ACGag ? s.layers : 0) : 6.f+.5f*c.acidRank;
    const float mastery=.10f*c.Amp(Passive::AcidMagicMastery);
    const float linger=1.f+c.Amp(Passive::AcidLingeringCorrosion);
    const int pierce=int(10*c.Amp(Passive::AcidCorrosiveExposure)+15*c.Amp(Passive::AcidaraReagent));
    const float factor=Solvent(v,s,pierce)*(1.f+mastery+.12f*c.Amp(Passive::AcidaraReagent));
    const auto wound=marks.find(id);
    const float tissue=wound!=marks.end() && wound->second.cell==c.cell ?
        .5f*c.Amp(Passive::AcidTissueDegradation)*wound->second.hydraulic.cuts : 0.f;
    // Separate rolls per target and pulse. Bonus darts cannot trigger more rolls.
    auto proc=[&](int mod,int chance) {
        if (!c.On(mod)) return false;
        auto x=std::uint32_t(c.id)*0x9e3779b9u ^ id ^ std::uint32_t(mod)*0x85ebca6bu ^ std::uint32_t(c.plan.elapsed*1000.f);
        x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; x^=x>>16;
        return x%100u<unsigned(chance);
    };
    const bool dart=proc(Passive::AcidCatalyticBurst,30);
    if (k==Kind::ACGag && v!=Essence::PlayerActor()) s.gag.Apply(v,2.f*linger);
    float damage=(base+tissue+source.catalyst*(2.f*c.Amp(Passive::AcidUnleashCatalysisAmp)+
        c.Amp(Passive::AcidWeakUnleashAmp)))*factor;
    if (spent) {
        if (av && av->oxygen && c.On(Passive::AcidChemicalRecycling))
            a->RestoreActorValue(*av->oxygen,6.f*spent*c.Amp(Passive::AcidChemicalRecycling));
        s.layers=0; s.meltClock=0;
        if (c.Mod(Passive::AcidRunawayReactionAmp)) Passive::MarkTarget(v,spent*2);
    }
    if (k==Kind::ACCryo && (c.id*31u+id)%100<15) damage*=2;
    if (k==Kind::ACHemo && damage>0) {
        auto found=marks.find(id);
        if (found!=marks.end() && found->second.cell==c.cell) {
            auto& h=found->second.hydraulic;
            damage+=.35f*h.cuts;
            h.cuts=0; h.wound=h.bleedClock=0;
        }

    }
    int add=(k==Kind::ACTotal || k==Kind::ACSpray ? 3 : 1)+c.On(Passive::AcidCorrosiveCoatingAmp)+2*c.On(Passive::AcidAquaRegiaAmp);
    add+=int(proc(Passive::AcidCorrosivePrimer,25));
    if (dart) {
        const auto start=a->GetPosition()+Point{0,0,1.3f};
        if (Open(a,start,at,.4f)) {
            auto axis=at-start;
            for (int j=1;j<=6;++j) Spray(start+axis*(j/6.f),{0,0,-1},Mat::Acid,.6f,2);
            damage+=(5.f+.5f*c.acidRank)*factor;
            ++add;
        }
    }
    if (c.Mod(Passive::AcidCatalystAmp)) {damage*=.5f; add+=int(std::min(10.f,damage));}
    if (c.Mod(Passive::AcidAcidarasBrandAmp)) {
        s.brand=10.f;
        const int frost=int(std::min(10.f,damage*.6f));
        damage*=.4f;
        auto& m=marks[id];
        if (m.cell!=c.cell) {m={};m.cell=c.cell;}
        m.AddRime(frost);
        Spray(at,{0,0,1},Mat::Ice,3.f,6);
    }
    if (damage>0) {
        if (k==Kind::ACMelt || k==Kind::ACEtch || k==Kind::ACTotal || k==Kind::ACReaction || k==Kind::ACAura)
            Passive::MarkTarget(v,c.acidRank);
        if (k==Kind::ACCryo || k==Kind::ACSpray) {
            auto& m=marks[id];
            if (m.cell!=c.cell) {m={};m.cell=c.cell;}
            m.AddRime(1);
            if (k==Kind::ACSpray) {
                m.Kindle(1,3.f);
                m.hydraulic.Wound(1+Hydraulic::Wounds(damage,.2f),false);
                Spray(at,{0,0,1},Mat::Ember,2.f,6);
            }
        }
        s.layers=std::min(10,s.layers+add);
        s.left=(8.f+3*c.On(Passive::AcidOleumAmp)+c.On(Passive::AcidDripAmp))*linger;
        source.catalyst=std::min(5,source.catalyst+1+int(proc(Passive::AcidCatalyticWake,15)));
        source.catalystTime=8.f*(1.f+mastery);
        if (catalysis) VAV::Set(a,catalysis,float(source.catalyst));
    }
    if (acidCorrosion) VAV::Set(v,acidCorrosion,float(s.layers));
    const float force=1.6f*c.On(Passive::AcidSplashbackAmp)+.45f*spent*c.On(Passive::AcidVolatileCatalystAmp);
    auto dir=at-a->GetPosition();
    if (force && dir.Unitize()>0) (void)Motion::Push(v,dir*force);
    const int drain=(k==Kind::ACCryo ? 2 : 0)+4*c.On(Passive::AcidLungBurnAmp)+2*c.On(Passive::AcidStingAmp);
    if (drain && av && av->oxygen) v->ModActorValue(RE::ACTOR_VALUE_MODIFIER::kDamage,*av->oxygen,-float(drain));
    if (c.Mod(Passive::AcidFleshSolventAmp) && av && av->health) {
        auto it=marks.find(id);
        if (it!=marks.end() && it->second.cell==c.cell) {
            auto& h=it->second.hydraulic;
            if (h.cuts) {
                a->RestoreActorValue(*av->health,.25f*.35f*h.cuts);
                h.cuts=0; h.wound=h.bleedClock=0;
            }
        }
    }
    if (c.Mod(Passive::AcidAlkaliCrashAmp) && s.poisonTicks) {
        Kinetics::ApplyDamage(v,s.poisonTicks*s.poisonRate);
        s.poisonTicks=0;
    }
    const int fumes=int(k==Kind::ACSpray)+2*c.On(Passive::AcidFumingMixtureAmp)+c.On(Passive::AcidFumeKissAmp);
    if (fumes && s.neutralized<=0) {
        const float resistance=venomResist ? VAV::Get(v,venomResist) : 0.f;
        s.spreader=c.On(Passive::AcidChainReaction) ? c.caster : 0;
        s.spreadRange=6.f*c.Amp(Passive::AcidChainReaction);
        s.rawFumes=float(fumes);
        s.poisonRate=fumes*std::clamp(1.f-.01f*resistance,0.f,1.f);
        s.poisonClock=0; s.poisonTicks=2+2*c.On(Passive::AcidFumingMixtureAmp);
    }
    if (c.Mod(Passive::AcidResidualPoolAmp) && !c.endedChain) {
        c.endedChain=true;
        for (int i=0;i<3 && acidPools.size()<48;++i) {
            auto pos=v->GetPosition()+Bearing(tau*i/3.f)*1.2f;
            if ((!WorldRay::Ready() || Floor(a,pos)) && Open(a,at,pos+up))
                acidPools.push_back({pos+Point{0,0,.14f},c.caster,c.cell,3.f+c.On(Passive::AcidDripAmp),0.f});
        }
    }
    if (damage>0 && !v->IsDead()) {
        const float dealt=damage*Passive::Vulnerability(v);
        const float before=k==Kind::ACHemo && av && av->health ? v->GetActorValue(*av->health) : 0.f;
        MeltDamage(v,dealt);
        if (before>0) a->RestoreActorValue(*av->health,.02f*std::clamp(before-v->GetActorValue(*av->health),0.f,dealt));
    }
    Spray(at,{0,0,-1},Mat::Acid,2.f,8);
}
// Alter only explicit Decay rows. Other edited instant and timed effects retain
// their magnitudes, order and durations, even if the user removed poison.
static void VenomContact(Cast& c,RE::Actor* a,RE::Actor* v) {
    if (c.acidRank) AcidHit(c,a,v);
    if (v->IsDead()) return;
    auto* master=WaterBuff(c,Kind::VMaster);
    int defense=0;
    for (const auto& buff:active)
        if (buff.caster==v->GetFormID() && buff.cell==c.cell && !buff.consumed &&
            (buff.Type()==Kind::VBlood || (buff.venomMods&1)) &&
            buff.plan.elapsed<buff.plan.Life()) defense=std::max(defense,buff.rank);
    const int mastery=std::max(master ? master->rank : 0,(c.venomMods&2) ? c.rank : 0);
    const auto resist=std::clamp(VC::Resistance(defense)+(venomResist ? int(VAV::Get(v,venomResist)) : 0),0,100);
    const auto shorter=std::clamp(VC::Shorten(defense)+(venomLength ? int(VAV::Get(v,venomLength)) : 0),0,100);
    const float power=VC::PoisonFactor(mastery,c.plan.pattern->ToxicAura(),resist)*
        (venomPower ? VAV::Get(a,venomPower) : 1.f);
    using J=nlohmann::json;
    auto raw=c.contact.EffectsOn(R"(["Venom Calling",[],{"field":"VenomThornBloom","school":"Vitalics","material":"gel","delivery":"touch","mod":[1,0,0,100,100],"when":null,"payload":null,"target":"actor"}])");
    auto recipe=J::parse(raw);
    auto& effects=recipe[2]["effects"];
    for (auto it=effects.begin();it!=effects.end();) {
        auto& e=*it;
        if (e[0]=="Arc_MGEF_Decay") {
            const int seconds=e[2].get<int>();
            if (power<=0 || (seconds && shorter>=100)) {it=effects.erase(it); continue;}
            e[1]=std::clamp(e[1].get<double>()*power,.01,SpellLimits::magnitude);
            if (seconds) e[2]=std::max(1,int(std::round(seconds*(1.f-.01f*shorter))));
        }
        ++it;
    }
    if (effects.empty()) return;
    SpellForms::FieldContact hit;
    hit.BindActorEffects(recipe.dump());
    hit.Prepare(1.f,1.f);
    hit.Apply(a,v);
    Spray(v->GetPosition()+Point{0,0,.7f},{0,0,1},Mat::Acid,2.3f,7);
}
static void VenomWeapons(const std::vector<WindBlow>& hits) {
    for (auto& c:active) {
        if (!c.plan.pattern->ToxicAura()) continue;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(c.caster);
        if (!a || a->IsDead() || SteelRain::Cell(a)!=c.cell) continue;
        const bool blood=c.Type()==Kind::VBlood;
        for (auto h:hits) {
            if ((blood ? h.victim : h.source)!=c.caster) continue;
            const auto id=blood ? h.source : h.victim;
            if (c.last.contains(id) && c.plan.elapsed-c.last[id]<.65f) continue;
            for (auto* v:Targeting::HostilesInRange(a,c.plan.reach)) {
                if (v->GetFormID()!=id || !VenomVisible(c,a,a->GetPosition()+Point{0,0,.8f},v)) continue;
                c.last[id]=c.plan.elapsed;
                VenomContact(c,a,v);
                break;
            }
        }
    }
}
static void VenomGas(Cast& c,RE::Actor* a,Point at,float reach,int clouds) {
    for (int i=0;i<clouds;++i) {
        auto dir=Bearing(tau*i/clouds+.35f*c.plan.done);
        Spray(at,dir+Point{0,0,.18f},Mat::Acid,reach,9);
        auto edge=at+dir*(reach*.65f);
        if (Open(a,at,edge)) Spray(edge,{0,0,1},Mat::Mist,1.4f,8);
    }
    for (auto* v:Targeting::HostilesNearPoint(a,at,reach))
        if (VenomVisible(c,a,at,v)) VenomContact(c,a,v);
}
static bool VenomLaunch(Cast& c,int i,Point from,RE::Actor* target) {
    auto& bolt=c.lanes[c.brood+i];
    if (bolt.prey || !target || target->IsDead()) return false;
    bolt.pos=bolt.previous=from;
    bolt.dir=target->GetPosition()+Point{0,0,.8f}-from;
    if (bolt.dir.Unitize()<.01f) bolt.dir=c.lanes[i].dir;
    bolt.prey=target->GetFormID();
    bolt.remaining=c.plan.reach+1.f;
    return true;
}
static void VenomFlight(Cast& c,RE::Actor* a,Lane& bolt) {
    if (!bolt.prey) return;
    bolt.previous=bolt.pos;
    const bool jav=c.Type()==Kind::VSerpent;
    const float step=std::min(bolt.remaining,c.Type()==Kind::VThorn ? 3.3f : jav ? 2.6f : 1.85f);
    const auto end=bolt.pos+bolt.dir*step;
    const auto ray=WorldRay::CastFor(a,bolt.pos,end);
    const float limit=ray.hit ? std::min(step,ray.point.GetDistance(bolt.pos)) : step;
    bolt.pos+=bolt.dir*limit;
    bolt.remaining-=step;
    for (int j=0;j<4;++j)
        Spray(bolt.previous+bolt.dir*(limit*j*.25f),bolt.dir*(-1.f),jav ? Mat::Acid : Mat::Gel,1.6f,3);
    RE::Actor* victim=nullptr;
    float best=limit+.01f;
    for (auto* v:Targeting::HostilesNearPoint(a,bolt.previous,step+2.f)) {
        if (!VenomVisible(c,a,bolt.previous,v)) continue;
        const auto delta=v->GetPosition()+Point{0,0,.8f}-bolt.previous;
        const auto along=std::clamp(delta.x*bolt.dir.x+delta.y*bolt.dir.y+delta.z*bolt.dir.z,0.f,limit);
        const float miss=(delta-bolt.dir*along).SqrLength();
        if (miss<.55f && along<best) {best=along; victim=v;}
    }
    if (victim) {
        bolt.pos=bolt.previous+bolt.dir*best;
        VenomContact(c,a,victim);
        if (c.Type()==Kind::VToad) (void)Motion::Push(victim,bolt.dir*4.f+Point{0,0,1.f});
    }
    if (jav) c.patches.push_back({bolt.pos,c.plan.done*c.plan.cadence});
    if (victim || ray.hit || bolt.remaining<=0) bolt.prey=0;
}
static void VenomPulse(Cast& c,RE::Actor* a,int n) {
    auto& p=c.plan;
    const auto k=c.Type();
    const Point up{0,0,.8f};
    const float now=n*p.cadence;
    if (p.pattern->ToxicAura()) {
        auto& l=c.lanes[0];
        l.previous=l.pos;
        l.dir=Bearing(now*2.5f+(k==Kind::VBlood ? 0 : tau*.5f));
        l.pos=a->GetPosition()+up+l.dir*.75f;
        if (n%3==0) Spray(l.pos,l.dir,Mat::Acid,1.4f,3);
        return;
    }
    if (p.pattern->VenomShot()) for (int i=0;i<c.brood;++i) VenomFlight(c,a,c.lanes[i+c.brood]);
    if (k==Kind::VSerpent && n%3==0) {
        std::erase_if(c.patches,[&](const Patch& q){return now-q.born>1.3f;});
        for (const auto& q:c.patches) Spray(q.at,{0,0,1},Mat::Acid,.7f,2);
        for (auto* v:Targeting::HostilesInRange(a,p.reach+4.f)) {
            auto id=v->GetFormID();
            if (c.last.contains(id) && now-c.last[id]<1.2f) continue;
            for (const auto& q:c.patches) if (q.at.GetDistance(v->GetPosition()+up)<1.15f && VenomVisible(c,a,q.at,v)) {
                c.last[id]=now;
                VenomContact(c,a,v);
                break;
            }
        }
    }
    if (p.pattern->Plant()) {
        auto& l=c.lanes[0];
        if (c.spent) {c.consumed=!c.lanes[1].prey; return;}
        if (l.ref && !Marker(c,l)) {c.consumed=true; return;}
        if ((l.cooldown-=p.cadence)>0 || c.lanes[1].prey) return;
        l.cooldown=.3f;
        const auto from=l.pos+up;
        std::vector<VC::Candidate> near;
        for (auto* v:Targeting::HostilesNearPoint(a,l.pos,p.reach))
            near.push_back({v->GetFormID(),l.pos.GetDistance(v->GetPosition()),true,VenomVisible(c,a,from,v)});
        auto result=plants.TryFire(static_cast<unsigned>(c.id),p.reach,near,[&](VC::Attack shot) {
            auto* v=RE::TESForm::LookupByID<RE::Actor>(shot.trigger);
            if (!VenomVisible(c,a,from,v)) return false;
            l.dir=v->GetPosition()-l.pos;
            l.dir.Unitize();
            if (shot.clouds) {VenomGas(c,a,from,p.reach,shot.clouds); return true;}
            return VenomLaunch(c,0,from,v);
        });
        if (result==VC::Result::Missing) c.consumed=true;
        if (result==VC::Result::Exhausted) c.spent=true;
        // A shot launched just before timeout retains its caster and recipe.
        // Only flight advances during the grace period. No new attacks.
        if (c.lanes[1].prey) {
            const int arrival=n+int(std::ceil(c.lanes[1].remaining/(k==Kind::VThorn ? 3.3f : 1.85f)))+1;
            if (arrival>p.steps) {
                c.spent=true;
                plants.Remove(static_cast<unsigned>(c.id));
                p.steps=arrival;
                p.travel=arrival*p.cadence;
            }
        }
        if (result==VC::Result::Fired || c.spent) l.cooldown=k==Kind::VThorn ? .85f : k==Kind::VGas ? 2.5f : 1.7f;
        return;
    }
    if (n%2==0) return;
    const auto targets=Targeting::HostilesInRange(a,p.reach);
    for (int i=0;i<c.brood;++i) {
        auto& body=c.lanes[i];
        body.previous=body.pos;
        body.cooldown-=.2f;
        RE::Actor* victim=nullptr;
        float nearest=p.reach+3;
        int crowd=0;
        const auto from=body.pos+up;
        for (auto* v:targets) {
            if (!VenomVisible(c,a,from,v)) continue;
            const float distance=v->GetPosition().GetDistance(body.pos);
            if (distance<6.f) ++crowd;
            if (distance<nearest) {victim=v; nearest=distance;}
        }
        const auto orbit=Bearing(tau*i/c.brood+now*(k==Kind::VSwarm ? 2.4f : .45f));
        auto goal=victim ? victim->GetPosition() : a->GetPosition()+orbit*1.9f;
        if (victim && c.brood>1) goal+=orbit*.65f;
        auto dir=goal-body.pos;
        dir.z=0;
        float distance=dir.Unitize();
        if (distance>.1f) body.dir=dir;
        const bool ranged=p.pattern->VenomShot()!=nullptr;
        if (distance>(victim ? (ranged ? 5.f : .7f) : .3f)) {
            auto next=body.pos+dir*std::min(distance,k==Kind::VHulk ? .95f : 1.4f);
            if (Open(a,from,next+up) && (!WorldRay::Ready() || Floor(a,next))) body.pos=next;
        }
        if (k==Kind::VHulk && now>=c.proc && crowd>=2) {
            c.proc=now+1.f;
            if ((c.id*37+(n/10)*17)%5==0) {
                VenomGas(c,a,from,6.f,8);
                c.proc=now+6.f;
            }
        }
        if (!victim || body.cooldown>0) continue;
        if (ranged) {
            if (nearest<=p.reach && VenomLaunch(c,i,from,victim)) body.cooldown=k==Kind::VToad ? 1.9f : 1.5f;
        } else if (nearest<1.9f) {
            VenomContact(c,a,victim);
            body.cooldown=k==Kind::VHulk ? 1.65f : 1.15f;
        }
    }
}
