// Included by Field.cpp. Resolve each impact once, even if it hits several actors.
struct HeartState {
    RE::TESObjectCELL* cell{};
    RE::TESFormID puppet{};
    Sanguimancy::History history;
    RE::NiPoint3 last{};
    float ward{},fortify{},regen{},spawn{},step{},control{},shot{},ascend{};
    int stacks{};
    SpellArt::Ticket art{};
};
struct BloodSlime {
    RE::TESFormID owner;
    RE::TESObjectCELL* cell;
    RE::NiPoint3 pos;
    float life{8},shot{};
    GridSummon body{};
    SpellArt::Ticket art{};
};
std::unordered_map<RE::TESFormID,HeartState> hearts;
std::vector<BloodSlime> slimes;
bool BloodEnemy(RE::Actor* a,RE::Actor* v) {
    return a && v && a!=v && !v->IsDead() && v->parentCell==a->parentCell &&
        !v->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor) &&
        (v->IsHostileToActor(a) || a->IsHostileToActor(v));
}
void Shed(RE::Actor* a,RE::NiPoint3 pos) {
    auto id=a->GetFormID();
    if (slimes.size()>=16 || std::count_if(slimes.begin(),slimes.end(),
        [&](auto& slime){return slime.owner==id;})>=4) return;
    auto floor=WorldRay::CastFor(a,pos+RE::NiPoint3{0,0,.4f},pos-RE::NiPoint3{0,0,3});
    if (floor.hit && floor.normal.z>.35f) {
        slimes.push_back({id,a->parentCell,floor.point});
        auto& slime=slimes.back();
        slime.body.Open(a,"Arc_NPC_FogWispSporeling",slime.pos,.32f,slime.life);
    }
}
// Terminal PMIS recipes cannot inherit the parent's branch or summon modifiers.
constexpr auto bloodShot=R"(["Blood volley",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",6,0],["Arc_MGEF_Decay",2,2]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_sgm_leap",36,14,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
void BloodFire(RE::Actor* a,RE::NiPoint3 pos,float skip,int count,float range,RE::Actor* exclude=nullptr) {
    auto from=pos+RE::NiPoint3{0,0,.45f};
    for (auto* v:Targeting::HostilesNearPoint(a,pos,range)) {
        if (v==exclude || !BloodEnemy(a,v) || v->GetPosition().GetDistance(pos)<=skip) continue;
        if (LiveProjectile::LaunchSpore(a,v,from,bloodShot) && --count<=0) break;
    }
}
void AgeBlood(float dt) {
    auto* av=RE::ActorValue::GetSingleton();
    std::erase_if(vessels,[&](auto& item){
        auto& x=item.second;
        if ((x.remaining-=dt)<=0) return true;
        x.exposure-=dt;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(RE::TESFormID(item.first>>32));
        auto* v=RE::TESForm::LookupByID<RE::Actor>(RE::TESFormID(item.first));
        if (!a || a->IsDead() || !BloodEnemy(a,v)) return true;
        if (x.beats>0 && (x.pulse-=dt)<=0) {
            --x.beats;
            x.pulse=1;
            Kinetics::ApplyDamage(v,x.recoil);
        }
        return false;
    });
    std::erase_if(hearts,[&](auto& pair){
        auto& h=pair.second;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(pair.first);
        if (!a || a->IsDead() || a->parentCell!=h.cell || !av || !av->health) {
            SpellArt::Hide(h.art);
            return true;
        }
        if ((h.ascend-=dt)<=0) h.stacks=0;
        h.fortify-=dt;
        if ((h.ward-=dt)>0)
            SpellArt::Show(h.art,SpellArt::Kind::BloodWard,pair.first,a->GetPosition()+RE::NiPoint3{0,0,.6f});
        else SpellArt::Hide(h.art);
        if ((h.ward>0 || h.fortify>0) && (h.regen-=dt)<=0) {
            a->RestoreActorValue(*av->health,(h.ward>0?2.f:0.f)+(h.fortify>0?.2f:0.f));
            h.regen=1;
        }
        if ((h.spawn-=dt)>0 && (h.step-=dt)<=0 && h.last.GetDistance(a->GetPosition())>=2.f) {
            Shed(a,h.last);
            h.last=a->GetPosition();
            h.step=1;
        }
        if ((h.control-=dt)>0) {
            auto* v=RE::TESForm::LookupByID<RE::Actor>(h.puppet);
            if (!BloodEnemy(a,v)) h.control=0;
            else {
                h.history.Sample(a->GetActorValue(*av->health));
                if ((h.shot-=dt)<=0) {
                    BloodFire(a,v->GetPosition(),0,1,12,v);
                    h.shot=1.5f;
                    auto& vessel=vessels[(std::uint64_t(pair.first)<<32)|h.puppet];
                    vessel.pressure=std::min(14,vessel.pressure+1);
                    vessel.remaining=8;
                }
            }
        }
        return std::max({h.ascend,h.control,h.spawn,h.ward,h.fortify})<=0;
    });
    std::erase_if(slimes,[&](auto& slime){
        auto* a=RE::TESForm::LookupByID<RE::Actor>(slime.owner);
        if (!a || a->IsDead() || a->parentCell!=slime.cell || (slime.life-=dt)<=0 ||
            !slime.body.Update(a,slime.pos,dt)) {
            slime.body.Close();
            SpellArt::Hide(slime.art);
            return true;
        }
        SpellArt::Show(slime.art,SpellArt::Kind::BloodSlime,slime.owner,slime.pos,{0,1,0},{0,0,1},.65f);
        if ((slime.shot-=dt)<=0) {
            slime.body.Target(nullptr);
            for (auto* v:Targeting::HostilesNearPoint(a,slime.pos,10.f)) {
                if (!BloodEnemy(a,v)) continue;
                slime.body.Target(v);
                if (LiveProjectile::LaunchSpore(a,v,slime.pos+RE::NiPoint3{0,0,.45f},bloodShot)) break;
            }
            slime.shot=2;
        }
        return false;
    });
}
void BloodImpact(Zone& z,RE::Actor* a) {
    auto* av=RE::ActorValue::GetSingleton();
    if (!av || !av->health) return;
    auto has=[&](int id){return Passive::Rank(a,z.bloodMods,id)>0;};
    auto& h=hearts[z.caster];
    if (h.cell!=a->parentCell) {
        SpellArt::Hide(h.art);
        h={};
        h.cell=a->parentCell;
    }
    const float duration=has(Passive::SgmAscension)?20.f:8.f;
    if (has(Passive::SgmAscension)) {
        h.ascend=6;
        h.stacks=std::min(10,h.stacks+1);
        z.drain*=1.f+.03f*h.stacks;
    }
    if (has(Passive::SgmMastery)) z.drain*=1.1f;
    if (has(Passive::SgmTrickle)) {
        a->RestoreActorValue(*av->health,1);
        if (av->oxygen) a->RestoreActorValue(*av->oxygen,3);
    }
    if (has(Passive::SgmWeave)) Passive::Shroud(a,Passive::Weave,6);
    if (has(Passive::SgmFortitude) && a->GetActorValue(*av->health)<.5f*a->GetPermanentActorValue(*av->health)) {
        Passive::Shroud(a,Passive::Fortified,6);
        h.fortify=6;
    }
    if (z.fold==VKind::Bloodward) {
        h.ward=duration;
        Passive::Shroud(a,Passive::Ward,duration);
    } else if (z.fold==VKind::BloodshedSpawn) {
        h.spawn=duration;
        h.last=a->GetPosition();
        Shed(a,z.pos);
    } else if (z.fold==VKind::SanguineRupture && h.control>0) {
        auto* v=RE::TESForm::LookupByID<RE::Actor>(h.puppet);
        if (BloodEnemy(a,v) && v->GetPosition().GetDistance(z.pos)<=z.radius) {
            z.pos=v->GetPosition();
            h.history.Sample(a->GetActorValue(*av->health));
            z.drain+=h.history.Revenge();
            h.control=0;
        }
    }
    int shots=(z.fold==VKind::ContagiousRupture?2:0)+2*has(Passive::SgmChain)+
        has(Passive::SgmJump)+has(Passive::SgmPierce);
    if (shots) BloodFire(a,z.pos,z.radius,shots,10.f+has(Passive::SgmReach));
}
