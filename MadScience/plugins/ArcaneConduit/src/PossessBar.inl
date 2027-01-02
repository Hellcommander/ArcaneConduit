// Included inside ARC::FluxRuntime after the form and path helpers.
namespace CreatureBar {
    using Json=nlohmann::json;
    enum class Kind { Combat, Graph, Power, Kitten, Pulse };
    struct Action {
        Kind kind;
        std::string key,label;
        float cooldown;
        std::uint32_t value{};
        float wait{};
    };
    struct Session {
        std::uint32_t host{}, race{}, base{};
        std::string profile;
        std::vector<Action> actions;
        std::array<unsigned,8> slots{};
        std::array<unsigned,10> serial{};
        float lock{},handshake{};
        bool masked{};
    };
    static Session bar;
    static Json db,preferences;
    static bool writable{};
    static fs::path settings;

    static std::string Identity(RE::TESForm* form) {
        if (!form) return {};
        auto id=SFCF::EditorIDIndex::EditorIDOf(form->GetFormID());
        if (!id.empty()) return std::string(id);
        const auto* name=form->GetFormEditorID();
        return name ? name : "";
    }
    static void Load() {
        if (!db.is_null()) return;
        db=Json::object();
        std::ifstream input(PluginDir()/"ArcaneConduit"/"SpellDB"/"CreatureAbilities.json");
        auto data=Json::parse(input,nullptr,false);
        if (data.is_object() && data["version"]==1 && data["attacks"].is_object()) db=std::move(data);
        else REX::WARN("[Possess] No valid attack database. Using live host abilities.");
        wchar_t folder[1024]{};
        const auto n=GetEnvironmentVariableW(L"LOCALAPPDATA",folder,1024);
        preferences=Json::object();
        if (!n || n>=1024) return;
        settings=fs::path(folder)/"ArcaneConduit"/"PossessHotbars.json";
        std::error_code ec;
        fs::create_directories(settings.parent_path(),ec);
        if (ec) return;
        if (fs::exists(settings,ec)) {
            std::ifstream saved(settings);
            auto doc=Json::parse(saved,nullptr,false);
            if (!doc.is_object()) return;
            preferences=std::move(doc);
        }
        writable=!ec;
    }
    static std::future<Json> building;
    static unsigned revision{};
    static void StartDatabase(){
        auto* handler=RE::TESDataHandler::GetSingleton();
        if(!handler || building.valid()) return;
        std::vector<CreatureDB::File> files;
        const auto& group=handler->compiledFileCollection;
        auto collect=[&](const auto& list){
            for(auto* f:list) {
                if(!f || !f->fileName[0]) continue;
                if(f->flags&0x100u) files.push_back({f->fileName,0xfe000000u|(unsigned(f->smallIndex)<<12),0xfffu});
                else if(f->flags&0x400u) files.push_back({f->fileName,0xfd000000u|(unsigned(f->mediumIndex)<<16),(f->flags&0x200000u)?0xffffffu:0xffffu});
                else if(f->compileIndex!=0xff) files.push_back({f->fileName,unsigned(f->compileIndex)<<24,0xffffffu});
            }
        };
        collect(group.files);collect(group.mediumFiles);collect(group.smallFiles);
        if(files.empty()) return;
        Load();
        building=std::async(std::launch::async,[files=std::move(files),dir=GameRoot()/"Data",file=settings]{
            CreatureDB::Rows rows;
            Json result={{"version",1},{"sources",Json::array()},{"unread",Json::array()},{"hosts",Json::object()}};
            for(const auto& f:files) {
                result["sources"].push_back(f.name);
                if(!CreatureDB::Read(dir/f.name,f,files,rows)) result["unread"].push_back(f.name);
            }
            for(auto& [id,row]:rows)
                result["hosts"][std::to_string(id)]={{"name",row.id},{"origin",row.origin},{"attacks",std::move(row.attacks)}};
            if(!file.empty() && !rows.empty()){
                auto path=file.parent_path()/"CreatureAbilities.active.json";
                auto tmp=path;tmp+=L".tmp";
                std::ofstream output(tmp,std::ios::trunc);
                output<<result.dump(1,' ',false,Json::error_handler_t::replace);
                output.close();
                result["written"]=output.good() && !!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
            }
            return result;
        });
    }
    static void PumpDatabase(){
        if(!building.valid() || building.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try {
            auto active=building.get();
            REX::INFO("[Possess] active database {} plugins, {} attack records, {} unread, written {}",
                active["sources"].size(),active["hosts"].size(),active["unread"].size(),active.value("written",false));
            db["hosts"]=std::move(active["hosts"]);
        } catch(const std::exception& e) { REX::WARN("[Possess] database build failed: {}",e.what()); }
    }
    static bool Save() {
        if (!writable || bar.profile.empty()) return false;
        auto& saved=preferences[bar.profile];
        saved=Json::array();
        for (auto index:bar.slots) saved.push_back(index<bar.actions.size()?bar.actions[index].key:"");
        auto tmp=settings;
        tmp+=L".tmp";
        std::ofstream file(tmp,std::ios::trunc);
        file<<saved.dump(2);
        file.close();
        return file.good() && MoveFileExW(tmp.c_str(),settings.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }
    static void Mask(bool on) {
        if (bar.masked==on) return;
        for(unsigned i=0;i<10;++i) {
            if (on) Input::Watch(i+2);
            if (on || (!GaleForm::shifted && !GaleForm::thorn)) Input::FormKey(i+2,on);
            bar.serial[i]=Input::PressSerial(i+2);
        }
        bar.masked=on;
    }
    static void Clear() { Mask(false); bar={}; }
    static void Add(Action a) {
        if (!std::ranges::any_of(bar.actions,[&](auto& x){return x.key==a.key;}))
            bar.actions.push_back(std::move(a));
    }
    // Allow only direct combat effects. No scripted spawning, summoning, proxies or passives.
    static bool ActivePower(RE::SpellItem* s) {
        if (!s || !s->hostileCount || s->listOfEffects.empty() ||
            s->GetDelivery()==RE::MagicSystem::Delivery::kSelf ||
            s->GetCastingType()==RE::MagicSystem::CastingType::kConstantEffect) return false;
        using Type=RE::MagicSystem::SpellType;
        const auto t=s->GetSpellType();
        if (t!=Type::kSpell && t!=Type::kPower && t!=Type::kLesserPower) return false;
        using A=RE::EffectArchetypes::ArchetypeID;
        for (auto* e:s->listOfEffects) {
            if(!e || !e->effectSetting) return false;
            switch(e->effectSetting->data.archetype.get()) {
            case A::kDamage: case A::kValueModifier: case A::kDualValueModifier: case A::kAbsorb:
            case A::kStagger: case A::kDemoralize: case A::kParalysis: case A::kDisarm: case A::kConcussion:
                break;
            default: return false;
            }
        }
        return true;
    }
    static void Power(RE::SpellItem* s) {
        if(!ActivePower(s)) return;
        auto name=Identity(s);
        if(!name.empty()) Add({Kind::Power,"spell:"+name,name,6.f,s->GetFormID()});
    }
    static void Begin(RE::Actor* host) {
        Clear();
        Load();
        bar.host=host->GetFormID();
        auto* npc=host->GetNPC();
        bar.race=host->race->GetFormID();
        bar.base=npc?npc->GetFormID():0;
        const auto race=Identity(host->race);
        const auto base=Identity(npc);
        const auto ref=Identity(host);
        if (!race.empty() || !base.empty())
            bar.profile=race+"|"+base+"|"+(Possess::Xeno(ref)?ref:"");
        Add({Kind::Combat,"combat","Engage",1.f});
        if (base=="Arc_NPC_RoboKitten" && RoboKitten::IsKittenActor(host)) {
            using C=RoboKitten::Command;
            for(auto [cmd,label]:{std::pair{C::kPounce,"Pounce"},{C::kTailShot,"Tail shot"},
                                   {C::kDisarm,"Disarm"},{C::kDistract,"Taunt"}})
                Add({Kind::Kitten,std::string("kitten:")+label,label,cmd==C::kDistract?12.f:cmd==C::kPounce?8.f:3.f,static_cast<unsigned>(cmd)});
        }
        for (const auto& shot:g_live) {
            using W=SummonActors::Wisp;
            if (!shot.summonTicket || SummonActors::live.Actor(shot.summonTicket)!=bar.host) continue;
            if (shot.wisp==W::Fire || shot.wisp==W::Storm || shot.wisp==W::Shadow || shot.wisp==W::Prism ||
                shot.wisp==W::Scout || shot.wisp==W::Elite) {
                const auto* label=shot.wisp==W::Fire?"Fire pulse":shot.wisp==W::Storm?"Storm relay":
                    shot.wisp==W::Shadow?"Shadow mark":shot.wisp==W::Prism?"Prism pulse":"Scout mark";
                Add({Kind::Pulse,std::string("wisp:")+label,label,.5f});
                bar.profile+="|"+std::string(label);
            }
            break;
        }
        if (db["species"].is_object()) for(auto& [keyword,entry]:db["species"].items()) {
            auto* kw=SFCF::Forms::ByEditorID<RE::BGSKeyword>(keyword.c_str());
            if (!kw || !host->HasKeyword(kw) || !entry.is_string()) continue;
            const auto name=entry.get<std::string>();
            if (keyword=="KW_ThornquillRatSpecies" && name=="Quill volley")
                Add({Kind::Graph,"FireSingleStart_Mouth1",name,2.2f});
            else if (name=="Arc_Spell_SporeCloudBurst" || name=="Arc_Spell_ChemicalFlicker")
                Power(SFCF::Forms::ByEditorID<RE::SpellItem>(name.c_str()));
        }
        if(npc) for(auto* s:npc->spells) Power(s);
        for(auto* s:host->race->spells) Power(s);
        auto& records=db["hosts"];
        // NPC override takes precedence over race. Never offer the union of unrelated graphs.
        const auto who=std::to_string(npc?npc->GetFormID():0u);
        auto match=[&](std::string id,const std::string& name){
            if(records.contains(id) && (name.empty() || records[id]["name"]==name)) return id;
            if(!name.empty() && records.is_object())
                for(auto& [k,row]:records.items()) if(row["name"]==name) return k;
            return std::string{};
        };
        auto key=match(who,base);
        if(key.empty()) key=match(std::to_string(bar.race),race);
        if(records.contains(key)) bar.profile=records[key]["origin"].get<std::string>()+"|"+bar.profile;
        if(records.contains(key) && records[key]["attacks"].is_array()) for(auto& item:records[key]["attacks"]) {
            if(!item.is_string()) continue;
            auto name=item.get<std::string>();
            const auto prefix=Possess::AttackPrefix(name);
            if(prefix.empty() || name.size()>96 || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")!=name.npos) continue;
            auto suffix=name.substr(prefix.size());
            if(suffix.starts_with("Start")) suffix.erase(0,5);
            if(suffix.starts_with("_")) suffix.erase(0,1);
            Add({Kind::Graph,name,(prefix=="MeleeAttackPower"?"Power ":"Strike ")+suffix,1.1f});
        }
        const auto saved=preferences.find(bar.profile);
        for(unsigned i=0;i<8;++i) {
            bar.slots[i]=i;
            if(saved!=preferences.end() && saved->is_array() && i<saved->size()) {
                const auto& wanted=(*saved)[i];
                auto found=std::ranges::find_if(bar.actions,[&](auto& x){return x.key==wanted;});
                bar.slots[i]=static_cast<unsigned>(found-bar.actions.begin());
            }
        }
        REX::INFO("[Possess] host {:08X} {} actions {}",bar.host,bar.profile,bar.actions.size());
    }
    static std::mutex guard;
    static bool menu{};
    static std::string Edit(int token,int slot,int choice) {
        std::scoped_lock lock(guard);
        if (!bar.host || bar.host!=Possess::actor.load() || (token && unsigned(token)!=revision)) return "{}";
        if(slot==-2){menu=false;return "{}";}
        menu=true;
        bool saved=true;
        if(slot>=0 && slot<8 && choice>=-1 && choice<int(bar.actions.size()) && unsigned(token)==revision){
            Possess::Assign(bar.slots,slot,choice<0?unsigned(bar.actions.size()):unsigned(choice),unsigned(bar.actions.size()));
            saved=Save();
        }
        Json names=Json::array();
        for(const auto& a:bar.actions) names.push_back(a.label);
        return Json{{"revision",revision},{"slots",bar.slots},{"names",names},{"host",bar.profile},{"saved",saved}}.dump();
    }
    static RE::Actor* Enemy(RE::Actor* p,RE::Actor* host) {
        const auto here=host->GetPosition();
        const auto origin=here+RE::NiPoint3{0,0,.65f};
        auto* foe=static_cast<RE::Actor*>(nullptr);
        float best=1e6f;
        const auto yaw=host->GetAngleZ();
        for(auto* a:Targeting::ActorsNearPoint(p,here,32.f,host)){
            if(a==p || !a->IsHostileToActor(p) || a->IsDisabled()) continue;
            const auto aim=a->GetPosition()+RE::NiPoint3{0,0,.8f};
            auto delta=aim-origin;
            const auto distance=delta.Unitize();
            const auto facing=delta.x*std::sin(yaw)+delta.y*std::cos(yaw);
            const auto score=distance+20.f*(1.f-facing);
            if(score>=best || (facing<.35f && distance>2.f)) continue;
            const auto ray=WorldRay::CastFor(host,origin,aim);
            if(!ray.queried || (ray.hit && ray.distance+.85f<distance)) continue;
            best=score; foe=a;
        }
        return foe;
    }
    static bool Use(Action& a,RE::Actor* p,RE::Actor* host){
        if(a.kind==Kind::Graph){
            const auto prefix=Possess::AttackPrefix(a.key);
            auto event=a.key;
            if(!prefix.empty() && !std::string_view(event).substr(prefix.size()).starts_with("Start"))
                event.insert(prefix.size(),"Start");
            if(host->NotifyAnimationGraphImpl(RE::BSFixedString{event.c_str()})) return true;
            if(event!=a.key && host->NotifyAnimationGraphImpl(RE::BSFixedString{a.key.c_str()})) return true;
            VmBridge::NotifyHud("Possess: this creature's graph declined the move");
            return false;
        }
        auto* foe=Enemy(p,host);
        if(!foe){VmBridge::NotifyHud("Possess: face a visible hostile within 32 m");return false;}
        if(a.kind==Kind::Pulse){
            for (auto& shot:g_live) {
                if (!shot.summonTicket || SummonActors::live.Actor(shot.summonTicket)!=bar.host) continue;
                PulseWisp(shot,p,host,foe,host->GetPosition().GetDistance(foe->GetPosition()));
                if(!shot.destination && shot.effectCooldown<=0) VmBridge::NotifyHud("Move closer to pulse");
                return shot.destination || shot.effectCooldown>0;
            }
            return false;
        }
        if(a.kind==Kind::Kitten){
            RoboKitten::PilotOrder(bar.host,static_cast<RoboKitten::Command>(a.value),foe);
            return true;
        }
        if(a.kind==Kind::Power && !ActivePower(RE::TESForm::LookupByID<RE::SpellItem>(a.value))) return false;
        Possess::target=foe->GetFormID();
        Possess::power=a.kind==Kind::Combat?1u:a.value;
        return true;
    }
    static void Stop(){std::scoped_lock lock(guard);Clear();menu=false;}
    static void Update(RE::Actor* p,RE::Actor* body,float dt) {
        std::scoped_lock lock(guard);
        const auto id=Possess::actor.load();
        if(bar.host && bar.host!=id){Clear();menu=false;}
        if(!id || !p || !body) return;
        if(bar.host && (bar.race!=body->race->GetFormID() ||
            bar.base!=(body->GetNPC()?body->GetNPC()->GetFormID():0u))) {
            Possess::End();Clear();menu=false;return;
        }
        if(!bar.host){
            ++revision;
            Begin(body);
        }
        if(Possess::rejected==id || CMT::IsMounted() || (Possess::pilot!=id && (bar.handshake+=dt)>4.f)){
            VmBridge::NotifyHud("Possess: creature controls unavailable");
            Possess::End(); Clear();menu=false;return;
        }
        if (Possess::pilot!=id || GaleForm::Blocked()) {Mask(false);return;}
        if(!bar.masked) VmBridge::NotifyHud("Possess   1-8 abilities   9 favorites   0 return");
        Mask(true);
        for(auto& a:bar.actions) a.wait=std::max(0.f,a.wait-dt);
        bar.lock=std::max(0.f,bar.lock-dt);
        for(int i=9;i>=0;--i){
            const auto serial=Input::PressSerial(i+2);
            if(std::exchange(bar.serial[i],serial)==serial) continue;
            if(i==9 && !menu){Possess::End();Clear();return;}
            if(Possess::power) continue;
            if(i==8 && !menu){Possess::power=2;continue;}
            if(menu) continue;
            const auto index=bar.slots[i];
            if(index>=bar.actions.size()){VmBridge::NotifyHud("Empty slot. Press 9 to assign a creature ability.");continue;}
            auto& a=bar.actions[index];
            if(a.wait>0 || bar.lock>0) {VmBridge::NotifyHud("Possess: recovering");continue;}
            if(Use(a,p,body)){a.wait=a.cooldown;bar.lock=.4f;}
        }
    }
}
std::string EditPossessBar(int token,int slot,int choice){return CreatureBar::Edit(token,slot,choice);}
