// The original PROJ owns one RecordImpact. Side missiles have their own
// engine collision and a different body so they cannot recursively split.
namespace ChainMagic {
    namespace AV=SFCF::DynamicAV;
    using V=RE::NiPoint3;
    using Actor=RE::Actor;
    using Json=nlohmann::json;
    struct State {
        RE::TESObjectCELL* cell{};
        int links{}, shackles{};
        SpellArt::Ticket restraint{};
        SpellArt::Kind style{SpellArt::Kind::Cuff};
        float remaining{}, decay{}, lock{}, speed{};
    };
    std::unordered_map<RE::TESFormID,State> states;
    void speed(Actor* a, State& s) {
        if (auto* av=RE::ActorValue::GetSingleton())
            Cosmic::adjust(a,av->speedMult,s.speed,s.lock>0 ? -95.f : -std::min(55.f,s.shackles*9.f));
    }
    void release(Actor* a,State& s) {
        if (a) {
            s.lock=0; s.shackles=0; speed(a,s);
            Cosmic::publish(a,"ArcChainLinks",0);
            Cosmic::publish(a,"ArcChainShackled",0);
        }
        SpellArt::Hide(s.restraint);
        s={};
    }
    State& state(Actor* a) {
        auto& s=states[a->GetFormID()];
        if (s.cell && s.cell!=a->parentCell) release(a,s);
        s.cell=a->parentCell;
        return s;
    }
    void tick(float dt) {
        std::erase_if(states,[dt](auto& e){
            auto* a=RE::TESForm::LookupByID<Actor>(e.first);
            auto& s=e.second;
            if (!a || a->IsDead() || a->parentCell!=s.cell) { release(a,s);return true; }
            if (s.links && (s.remaining-=dt)<=0) {
                s.links=0; Cosmic::publish(a,"ArcChainLinks",0);
            }
            if (s.lock>0 && (s.lock-=dt)<=0) speed(a,s);
            if (s.shackles && (s.decay-=dt)<=0) {
                s.shackles=0; speed(a,s); Cosmic::publish(a,"ArcChainShackled",0);
            }
            if (s.shackles || s.lock>0)
                SpellArt::Show(s.restraint,s.style,e.first,a->GetPosition()+V{0,0,.9f});
            else SpellArt::Hide(s.restraint);
            return !s.links && !s.shackles && s.lock<=0;
        });
    }
    void clear() {
        for(auto& [id,s]:states) release(RE::TESForm::LookupByID<Actor>(id),s);
        states.clear();
    }
    // Only a primary launch carries optional modifiers. Child recipes omit the mask.
    void launch(Actor* a,Passive::Mask mask) {
        if (!a || !mask || !a->parentCell || a->IsDead()) return;
        auto has=[&](int i){return Passive::Rank(a,mask,i)>0;};
        if (has(Passive::ChmLight)) {
            auto* av=RE::ActorValue::GetSingleton();
            if (av && av->oxygen) a->RestoreActorValue(*av->oxygen,2.f);
        }
        int links=int(has(Passive::ChmSoul))+int(has(Passive::ChmMomentum));
        if (has(Passive::ChmMomentum)) Essence::RefillActive(a,1.f);
        if (!links) return;
        auto& s=state(a);
        s.links=std::min(10,s.links+links);
        s.remaining=6.f;
        Cosmic::publish(a,"ArcChainLinks",s.links);
    }
    float weaponPower(Actor* a) {
        float damage=0.f;
        a->ForEachEquippedItem([&](const RE::BGSInventoryItem& item) {
            if (item.IsEquipped() && item.object)
                if (auto* w=item.object->As<RE::TESObjectWEAP>(); w && w->weaponData && w->weaponData->WeaponDamage)
                    damage=std::max(damage,float(w->weaponData->WeaponDamage->attackDamage));
            return RE::BSContainer::ForEachResult::kContinue;
        });
        return std::clamp(damage,0.f,150.f);
    }
    bool valid(Actor* a,Actor* v) {
        return v && v!=a && !v->IsDead() && v->parentCell==a->parentCell && v->IsHostileToActor(a);
    }
    void impact(Actor* a,Actor* victim,const V& point,std::string_view recipe) {
        constexpr std::string_view prefix="Arc_Proj_Imported_d2_fx_chm_";
        if (!a->parentCell || a->IsDead()) return;
        auto doc=Json::parse(recipe,nullptr,false);
        if (!doc.is_array() || doc.size()!=3 || !doc[2].contains("record")) return;
        const auto& record=doc[2]["record"];
        if (!record.is_array() || record.empty() || !record[0].is_string()) return;
        std::string_view key=record[0].get_ref<const std::string&>();
        // Delayed arrivals retain the paid recipe. Resolve it without looking up a mutable Grid slot.
        auto* part=Passive::ChainBody(key);
        float extent=1.f, duration=1.f;
        auto select=[&](const Json& row) {
            if (!row.is_array() || row.size()!=3 || !row[0].is_string()) return;
            if (auto* p=Passive::ChainPartFor(row[0].get_ref<const std::string&>())) {
                part=p;
                extent=row[1].get<int>()*.01f;
                duration=row[2].get<int>()*.01f;
            }
        };
        const auto& opts=doc[2];
        if (opts.contains("impactShape")) select(opts["impactShape"]);
        if (opts.contains("mix")) for (auto& row:opts["mix"]) select(row);
        if (part) key=part->stem;
        else if (key.starts_with(prefix)) key.remove_prefix(prefix.size());
        else return;
        Passive::Mask mask;
        int price=0;
        if (part && opts.contains("passives") && !opts.contains("fieldTune") &&
            !Passive::Decode(opts["passives"],part->id,mask,price)) mask={};
        auto mod=[&](int i){return Passive::Rank(a,mask,i);};
        static thread_local std::mt19937 rng{std::random_device{}()};
        auto roll=[&](int chance){return std::uniform_int_distribution<int>(1,100)(rng)<=chance;};
        const bool cage=key=="cage",anchor=key=="anchor",hook=key=="hook",swap=key=="cuffs";
        const bool lash=key=="lash",blade=key=="sickle",coil=key=="coil",volley=key=="shackle";
        const bool secondary=key=="ghostlash" || key=="shards" || key=="ghostarc";
        const bool direct=valid(a,victim);
        if (!direct && !cage && !anchor) return;
        auto rank=[&](const char* id){return Passive::Effective(a,AV::Find(id),0);};
        const bool weapon=mod(Passive::ChmWeapon)>0;
        const bool weight=mod(Passive::ChmWeighted)>0;
        const bool lattice=mod(Passive::ChmLattice)>0;
        const bool lock=mod(Passive::ChmLock)>0;
        const bool forge=mod(Passive::ChmForge)>0;
        const bool forged=mod(Passive::ChmForged)>0, spectral=mod(Passive::ChmSpectral)>0;
        const float power=(weapon || forged) ? weaponPower(a) : 0.f;
        float base=0.f;
        for (const auto& e:opts.at("effects"))
            if ((e[0]=="Arc_MGEF_Contact" || e[0]=="Arc_MGEF_Arc") && e[2]==0)
                base+=e[1].get<float>();
        base*= (lock?.8f:1.f)*(lattice?1.1f:1.f);
        auto* av=RE::ActorValue::GetSingleton();
        auto oxygen=[&](float value){
            if (av && av->oxygen && mod(Passive::ChmUnbroken)) a->RestoreActorValue(*av->oxygen,value);
        };
        const int mastery=rank("ArcChainMastery")+mod(Passive::ChmMastery);
        const int heavy=rank("ArcChainHeavyShackles");
        const int lockRank=rank("ArcChainGaolersLock");
        auto& owner=state(a);
        int gain=(!direct || secondary) ? 0 : cage ? 4 : (coil || key=="whirlarc") ? 2 : 1;
        if (gain && weapon && power>0) ++gain;
        const bool legacy=record[0].get_ref<const std::string&>().starts_with(prefix) && !mask;
        if (gain && (mod(Passive::ChmTight) || (legacy && rank("ArcChainExtraLinks")>0))) ++gain;
        const bool breaking=gain && owner.links+gain>=10 &&
            (mod(Passive::ChmBreaking) || (legacy && rank("ArcChainBreakingPoint")>0));
        const int prior=direct ? owner.links : 0;
        if (gain) {
            owner.links=breaking ? 0 : std::min(10,prior+gain);
            owner.remaining=6*duration;
            Cosmic::publish(a,"ArcChainLinks",owner.links);
        }
        if (breaking) oxygen(10.f);
        const auto mat=FLP::Catalog::Lookup("iron").value_or(0u);
        VisualFx::OverlayBurst(point,mat,breaking ? 1.1f : cage ? .85f : .32f);
        auto bind=[&](Actor* v){
            auto& s=state(v);
            const int spent=blade ? s.shackles : 0;
            const int forgedStacks=forge ? std::clamp(int(std::min(base,20.f)*.5f),0,10) : 0;
            s.shackles=blade ? 0 : std::min(10,s.shackles+forgedStacks+2*lock+(cage ? 4 : coil || volley ? 2 : 1)
                +int(mod(Passive::ChmHeavy)>0)+int(mod(Passive::ChmBite)>0)+int(mod(Passive::ChmHook)>0));
            if (s.lock<=0 || cage) s.style=cage ? SpellArt::Kind::Gaol :
                coil || mod(Passive::ChmBind) ? SpellArt::Kind::Bind : SpellArt::Kind::Cuff;
            s.decay=4*duration;
            const float seconds=cage || coil ? 3.f : volley ? 2.f : anchor || hook || mod(Passive::ChmBind) ? 1.f : 0.f;
            s.lock=std::max(s.lock,std::max(seconds,lock?1.f:0.f)*duration*(1.f+.025f*std::min(lockRank,12)));
            speed(v,s);
            Cosmic::publish(v,"ArcChainShackled",s.shackles);
            const bool pushed=weight && Motion::Shove(a,v,6.f);
            if (lock) (void)Motion::Limp(v);
            const float attack=(forged && !spectral ? .25f*power : .7f*std::min(mastery,60)*(spectral && !forged ? 2.f : 1.f));
            float bonus=prior*(mod(Passive::ChmUnleash) ? 2.55f : .55f)+attack+spent*5.f+
                s.shackles*.2f*std::min(heavy,15)*extent;
            if (weapon && power>0 && roll(5)) bonus+=power;
            if ((pushed || hook || swap) && mod(Passive::ChmCrush)) bonus+=.2f*(bonus+base);
            bonus*=(lock?.8f:1.f)*(lattice?1.1f:1.f)*(forge?.5f:1.f);
            const float hp=av && av->health ? std::max(0.f,v->GetActorValue(*av->health)) : 0.f;
            if (bonus>0) Kinetics::ApplyDamage(v,bonus);
            if (hp>0 && mod(Passive::ChmDrain))
                a->RestoreActorValue(*av->health,.04f*std::min(hp,bonus+(v==victim ? base*(forge?.5f:1.f) : 0.f)));
            if (hp>0 && (v->IsDead() || v->GetActorValue(*av->health)<=0) && av->oxygen) oxygen(.1f*a->GetPermanentActorValue(*av->oxygen));
        };
        if (direct) {
            if (hook || swap || mod(Passive::ChmHook)) (void)Motion::Yank(victim,a,(hook ? 500.f : 345.f)*extent);
            if (swap || anchor) (void)Motion::Yank(a,victim,345.f*extent);
            if (hook && a->GetFormID()==0x14) Tether::Attach(a,{victim},1);
            bind(victim);
        }
        int budget=breaking ? 5 : lash ? 2 : blade ? 3 : 0;
        if (lash && mod(Passive::ChmEcho) && roll(25)) ++budget;
        if (hook && mod(Passive::ChmReel) && roll(30)) budget+=2;
        if ((blade || cage) && mod(Passive::ChmEndless) && roll(blade ? 50 : 35)) budget+=blade ? 1 : 3;
        if (mod(Passive::ChmExtra)) ++budget;
        if (lattice) budget+=2;
        const float area=2.8f*extent+float(lattice);
        if (!budget && !cage && !anchor) return;
        auto targets=Targeting::HostilesNearPoint(a,point,budget ? std::max(7.f*extent,area) : area);
        int caught=0;
        std::vector<RE::TESFormID> seen;
        for(auto* v:targets) {
            if (v==victim || !valid(a,v) || std::ranges::find(seen,v->GetFormID())!=seen.end()) continue;
            seen.push_back(v->GetFormID());
            V dir=v->GetPosition()+V{0,0,.85f}-point;
            const float range=dir.Unitize();
            if (!(range>.15f)) continue;
            if ((anchor || cage) && range<=area && caught<8) {
                const V start=point;
                auto ray=WorldRay::CastFor(a,start,point+dir*range);
                if (ray.queried && (!ray.hit || ray.distance>=range-.5f)) {bind(v);++caught;}
            }
            if (!budget || g_branches.size()+LaunchCount()>=64) continue;
            // Only the primary owns triggers, summons, explosion and repeats.
            Json child={{"school",doc[2]["school"]},{"material",doc[2]["material"]},
                {"delivery","aimed"},{"effects",doc[2]["effects"]},{"mod",{1,0,0,100,100}},
                {"when",nullptr},{"record",{std::string(prefix)+(breaking?"shards":"ghostlash"),42,int(8*extent+1),2,"",0,0,"",0,0}}};
            BranchShot shot;
            shot.recipe=Json::array({"Chain Echo",Json::array(),child}).dump();
            if (shot.recipe.size()>SpellLimits::recipeBytes) break;
            shot.cell=a->parentCell; shot.owner=a->GetFormID(); shot.destination=v->GetFormID();
            shot.origin=point; shot.chainEcho=true; shot.dir=dir; shot.launchSpeed=42.f;
            shot.scale=breaking ? .32f : .5f; shot.delay=.04f*float(--budget);
            g_branches.push_back(std::move(shot));
        }
    }
}
