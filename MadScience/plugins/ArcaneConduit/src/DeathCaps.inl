// Included by Field.cpp. Only process constructs on the field update thread.
// Reserve ownership before dispatching contacts. Child bursts never enqueue spells.
using VKind=VoidMagic::Kind;
struct Garden {
    RE::TESObjectCELL* cell{};
    VoidMagic::Seeds seeds;
    float cooldown{},ghost{},pulse{};
    int frost{};
    VoidMagic::Strain strain;
    SpellArt::Ticket halo{};
};
struct Cap {
    RE::TESFormID owner{};
    RE::TESObjectCELL* cell{};
    RE::NiPoint3 pos{};
    SpellArt::Ticket art{};
    float life{};
    bool eternal{},mend{},reaction{},empowered{},power{},ward{};
    float shot{1.f};
    GridSummon body{};
};
std::vector<Cap> caps;
std::unordered_map<RE::TESFormID,Garden> gardens;
bool Chance(int percent) {
    static thread_local std::mt19937 rng{std::random_device{}()};
    return std::uniform_int_distribution<int>(1,100)(rng)<=percent;
}
int Nearby(RE::Actor* actor,const RE::NiPoint3& at,float radius) {
    return int(std::count_if(caps.begin(),caps.end(),[&](const Cap& c){
        return c.owner==actor->GetFormID() && c.cell==actor->parentCell && c.pos.GetDistance(at)<=radius;
    }));
}
void Spores(const Cap& cap,RE::Actor* a,bool closing) {
    const int count=Nearby(a,cap.pos,10.f);
    const int damage=6+(cap.empowered?count:0)+(cap.power?2+count:0);
    SpellForms::FieldContact poison;
    poison.Reaction("Arc_MGEF_Decay",damage,2);
    for (auto* v:Targeting::HostilesNearPoint(a,cap.pos,2.f)) {
        if (!v || v==a || v->IsDead() || v->parentCell!=cap.cell ||
            v->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) continue;
        const auto from=cap.pos+RE::NiPoint3{0,0,.35f};
        const auto to=v->GetPosition()+RE::NiPoint3{0,0,.75f};
        auto ray=WorldRay::CastFor(a,from,to);
        if (ray.queried && (!ray.hit || ray.distance>=from.GetDistance(to)-.5f)) poison.Apply(a,v);
    }
    if (cap.ward && a->GetPosition().GetDistance(cap.pos)<=2.f)
        Passive::Shroud(a,Passive::Ascend,3.f);
    if (cap.mend && a->GetPosition().GetDistance(cap.pos)<=2.f && Chance(35))
        if (auto* av=RE::ActorValue::GetSingleton();av && av->health)
            a->RestoreActorValue(*av->health,6.f);
    if (closing && cap.reaction && Chance(50))
        for (auto& other:caps) if (other.owner==cap.owner && other.cell==cap.cell &&
            other.pos.GetDistance(cap.pos)<=3.f) other.life=std::min(.25f,other.life);
}
void Sow(RE::Actor* a,Zone& zone,RE::NiPoint3 center,int requested,bool eternal=false) {
    const int owned=int(std::count_if(caps.begin(),caps.end(),[&](const Cap& c){return c.owner==zone.caster;}));
    int n=VoidMagic::Room(owned,int(caps.size()),requested);
    for (int i=0;i<n;++i) {
        const float angle=6.2831853f*i/n+owned*.77f;
        auto pos=center+RE::NiPoint3{std::cos(angle),std::sin(angle),.12f}*(n>4?1.5f:.8f);
        const RE::NiPoint3 up{0,0,1};
        auto path=WorldRay::CastFor(a,center+up*.25f,pos+up*.25f);
        if (path.hit) continue;
        auto floor=WorldRay::CastFor(a,pos+up*.4f,pos-up*3.f);
        if (floor.hit && floor.normal.z>.35f) pos=floor.point+up*.025f;
        Cap cap{zone.caster,a->parentCell,pos,{},eternal?80.f:zone.capLife,eternal,
            zone.mend,zone.reaction,zone.empowered,zone.power,zone.ward};
        if (floor.hit && floor.normal.z>.35f)
            cap.body.Open(a,"Arc_NPC_FogWispSporeling",pos,.36f,cap.life);
        caps.push_back(cap);
        Spores(cap,a,false);
    }
}
struct PoisonWatch { RE::TESFormID caster; float left; };
std::unordered_map<RE::TESFormID,PoisonWatch> poisoned;
Garden& GardenFor(RE::Actor* a) {
    auto& g=gardens[a->GetFormID()];
    if (g.cell!=a->parentCell) {
        SpellArt::Hide(g.halo);
        g={};
        g.cell=a->parentCell;
    }
    return g;
}
void Purge(RE::Actor* a) {
    auto& g=GardenFor(a);
    if (auto* av=RE::ActorValue::GetSingleton(); g.frost && av && av->health) {
        a->RestoreActorValue(*av->health,4.f*g.frost);
        g.frost=0;
    }
}
void Cloud(RE::Actor* a,bool chill) {
    SpellForms::FieldContact hit;
    hit.Reaction(chill?"Arc_MGEF_Slow":"Arc_MGEF_Decay",chill?25:12,2);
    for(auto* v:Targeting::HostilesNearPoint(a,a->GetPosition(),chill?3.f:4.f)) {
        if (!v || v==a || v->IsDead() || v->parentCell!=a->parentCell ||
            v->boolFlags.all(RE::Actor::BOOL_FLAGS::kIsCommandedActor)) continue;
        hit.Apply(a,v);
        if (chill) Kinetics::ApplyDamage(v,2.f);
    }
}
void ResolveCaps(Zone& zone,RE::Actor* a) {
    if (!a->parentCell || a->IsDead()) return;
    auto& g=GardenFor(a);
    if (zone.fold==VKind::Ghost) {
        g.ghost=40.f; g.pulse=0;
        Passive::Shroud(a,Passive::Ghost,40.f);
    }
    if (zone.fold==VKind::Purge) Purge(a);
    if (zone.fold==VKind::Fade || zone.fold==VKind::Slip)
        Passive::Shroud(a,Passive::Fade,3.f);
    if (zone.fold==VKind::Drift || zone.fold==VKind::Slip) {
        auto dir=zone.pos-a->GetPosition();
        dir.z=0;
        const float distance=dir.Unitize();
        if (distance>.5f) Motion::Push(a,dir*std::min(8.f,distance*2.f));
    }
    if (zone.fold==VKind::Lash && zone.extra>0 && zone.harvest>0)
        Sow(a,zone,zone.pos,zone.extra);
    if (zone.fold==VKind::Spawn) {
        Sow(a,zone,zone.pos,std::max(3,g.seeds.count)+zone.extra);
        g.seeds={};
    }
    if (zone.fold==VKind::Bloom || (zone.eternal && g.cooldown<=0 && Chance(12))) {
        Sow(a,zone,a->GetPosition(),2+zone.extra,true);
        g.cooldown=10.f;
    }
    if (g.seeds.Add(zone.harvest+int(zone.choir))) Sow(a,zone,a->GetPosition(),10);
}
void AgeCaps(float dt) {
    std::erase_if(poisoned,[&](auto& item) {
        auto* a=RE::TESForm::LookupByID<RE::Actor>(item.second.caster);
        auto* v=RE::TESForm::LookupByID<RE::Actor>(item.first);
        if (!a || !v || a->IsDead() || v->parentCell!=a->parentCell || (item.second.left-=dt)<0) return true;
        if (!v->IsDead()) return false;
        if (auto* av=RE::ActorValue::GetSingleton(); av && av->oxygen)
            a->RestoreActorValue(*av->oxygen,6.f);
        return true;
    });
    std::erase_if(gardens,[&](auto& item){
        auto& g=item.second;
        auto* a=RE::TESForm::LookupByID<RE::Actor>(item.first);
        g.cooldown-=dt;
        if (!a || a->IsDead() || a->parentCell!=g.cell) {SpellArt::Hide(g.halo); return true;}
        g.strain.Age(dt);
        if (g.ghost>0 && (g.ghost-=dt)>0) {
            SpellArt::Show(g.halo,SpellArt::Kind::HollowRing,item.first,a->GetPosition()+RE::NiPoint3{0,0,.15f},{0,1,0},{0,0,1},1.5f);
            if ((g.pulse-=dt)<=0) {
                g.pulse=1.f;
                g.frost=std::min(10,g.frost+1);
                Cloud(a,true);
            }
        } else if (g.halo) SpellArt::Hide(g.halo);
        return g.seeds.Expire(dt) && g.cooldown<=0 && !g.strain.stacks && g.ghost<=0;
    });
    for (size_t i=caps.size();i>0;--i) {
        auto& c=caps[i-1];
        auto* a=RE::TESForm::LookupByID<RE::Actor>(c.owner);
        const bool valid=a && !a->IsDead() && a->parentCell==c.cell;
        if (valid && (c.life-=dt)>0 && c.body.Update(a,c.pos,dt)) {
            if ((c.shot-=dt)<=0) {
                c.shot=3.f;
                c.body.Target(nullptr);
                static constexpr auto shot=R"(["Cap spore",[],{"school":"Phasics","material":"prismatic_solvent","delivery":"aimed","effects":[["Arc_MGEF_Contact",4,0]],"mod":[1,0,0,100,100],"when":null,"target":"actor","record":["Arc_Proj_Imported_d2_fx_vdm_voidspore",36,14,0,"",0,0,"",0,0],"motion":[50,0,0,0],"payload":null}])";
                for (auto* target:Targeting::HostilesNearPoint(a,c.pos,10.f)) {
                    if (!LiveProjectile::LaunchSpore(a,target,c.pos+RE::NiPoint3{0,0,.45f},shot)) continue;
                    c.body.Target(target);
                    if (c.body.bound) break;
                    auto away=c.pos-target->GetPosition(); away.z=0;
                    const float distance=away.Unitize();
                    if (distance>.1f && distance<3.f) {
                        auto next=c.pos+away*.7f;
                        const RE::NiPoint3 up{0,0,.4f};
                        auto path=WorldRay::CastFor(a,c.pos+up,next+up);
                        auto floor=WorldRay::CastFor(a,next+up,next-up);
                        if (path.queried && !path.hit && floor.hit && floor.normal.z>.5f)
                            c.pos=floor.point+RE::NiPoint3{0,0,.025f};
                    }
                    break;
                }
            }
            SpellArt::Show(c.art,c.eternal?SpellArt::Kind::EternalCap:SpellArt::Kind::DeathCap,
                c.owner,c.pos,{0,1,0},{0,0,1},.42f);
            continue;
        }
        c.body.Close();
        SpellArt::Hide(c.art);
        auto spent=c;
        caps.erase(caps.begin()+i-1);
        if (valid) Spores(spent,a,true);
    }
}
