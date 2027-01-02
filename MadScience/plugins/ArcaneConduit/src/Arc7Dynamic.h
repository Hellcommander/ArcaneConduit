#pragma once
#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"
#include "RE/T/TESGlobal.h"
#include "RE/B/BGSPerk.h"
#include "RE/P/PerkRankData.h"
#include "Arc7Mods.h"
#include <algorithm>
#include <fstream>
#include <map>

namespace ARC::Arc7Parts {
    namespace DF = SFCF::DynamicForms;
    using Mod = RE::BGSMod::Attachment::Mod;
    using Recipe = RE::BGSConstructibleObject;
    using Json = nlohmann::json;
    using ID = std::uint32_t;
    constexpr auto owner = "Arc7Parts";
    constexpr const char* files[] = {"gc's_firemodeaddon.esm","ProjectilesUnbound_Main.esm",
        "qog-modularammo.esm","avontechblacksiteblueprints.esm"};
    constexpr const char* labels[] = {"FireMode","Projectiles Unbound","Modular Arsenal","Blacksite"};
    struct Row {
        ID source, donor, recipe, slot, gate, count;
        std::uint64_t omit;
        ID project, perk, rank, equal;
        std::string Key() const { return std::format("arc7:{}:{:X}",source,donor); }
    };
    static_assert(sizeof(Row)==48);
    inline std::vector<Row> index;
    inline std::vector<ID> projects;
    inline std::vector<RE::TESGlobal*> gates;
    inline ID prefix[4]{};
    inline std::map<ID,std::vector<ID>> materials;
    inline RE::TESForm* Ingredient(RE::TESForm* f) {
        if (!f || !f->Is(RE::FormType::kIRES)) return f;
        auto it=materials.find(static_cast<ID>(f->GetFormID()));
        if(it==materials.end()) return nullptr;
        auto* item=RE::TESForm::LookupByID(it->second.front());
        return item && item->Is(RE::FormType::kMISC) ? item : nullptr;
    }
    inline ID Base(ID source) { return source==1 ? 0 : prefix[source]; }
    inline ID Id(RE::TESForm* f) { return f ? static_cast<ID>(f->GetFormID()) : 0; }

    inline void Load() {
        auto* handler=RE::TESDataHandler::GetSingleton();
        if (!handler) return;
        const auto& plugins=handler->compiledFileCollection;
        for (ID i=0;i<4;++i) {
            for(auto* f:plugins.files)
                if(f && !_stricmp(f->fileName,files[i])) prefix[i]=ID(f->compileIndex)<<24;
            for(auto* f:plugins.smallFiles)
                if(f && !_stricmp(f->fileName,files[i])) prefix[i]=0xFE000000u|(ID(f->smallIndex)<<12);
        }
        if (!std::ranges::any_of(prefix,[](ID p){return p!=0;})) return;
        std::ifstream in("Data/SFSE/Plugins/MadScience/Arc7Parts.bin",std::ios::binary);
        char header[8];
        if(!in.read(header,8) || std::string_view(header,8)!="ARC7IDX4") return;
        ID count{};
        if(!in.read(reinterpret_cast<char*>(&count),4) || count>512) return;
        const auto resolve=[](ID id) {
            return id>>24==0 ? id : (id>>24==1 && prefix[2] ? prefix[2]|(id&0xfff) : 0u);
        };
        for(ID i=0;i<count;++i) {
            ID ids[2]{};
            if(!in.read(reinterpret_cast<char*>(ids),sizeof ids)) return;
            const auto a=resolve(ids[0]),b=resolve(ids[1]);
            if(a && b) materials[a].push_back(b);
        }
        Row r{};
        while(in.read(reinterpret_cast<char*>(&r),sizeof r)) {
            if(r.source>=4 || !r.count || r.count>64 || !r.donor || !r.recipe ||
               (r.donor|r.recipe|r.gate|r.slot)>0xffffff || (r.source==3 && !r.gate) ||
               index.size()>200000) { index.clear(); return; }
            if(!prefix[r.source]) continue;
            if(r.project) {
                const auto id=resolve(r.project);
                if(!id) continue;
                auto it=std::ranges::find(projects,id);
                const auto bit=static_cast<ID>(it-projects.begin());
                if(bit>=30) continue;
                if(it==projects.end()) projects.push_back(id);
                r.project=1u<<bit;
            }
            // Only cache pointers to static forms. Values change with the save.
            auto* gate=r.gate ? RE::TESForm::LookupByID<RE::TESGlobal>(prefix[r.source]|r.gate) : nullptr;
            if(r.gate && !gate) continue;
            gates.push_back(gate);
            index.push_back(r);
        }
        if(in.gcount()!=0 || !in.eof()) index.clear();
        REX::INFO("[ARC7] {} optional attachment patterns indexed",index.size());
    }
    inline const Row* Lookup(ID source, ID donor) {
        auto key=std::pair{source,donor};
        auto it=std::ranges::lower_bound(index,key,{},[](const Row& r){return std::pair{r.source,r.donor};});
        return it!=index.end() && it->source==source && it->donor==donor ? &*it : nullptr;
    }
    inline const Row* Stored(RE::TESForm* form) {
        if((Id(form)>>24)!=255) return nullptr;
        auto key=DF::KeyOf(form);
        if(!key.starts_with("arc7:") || DF::Find(owner,key)!=form) return nullptr;
        auto data=DF::Data(form);
        if(!data.is_array() || data.size()!=2 || !data[0].is_number_unsigned() || !data[1].is_number_unsigned()) return nullptr;
        auto* r=Lookup(data[0].get<ID>(),data[1].get<ID>());
        return r && key==r->Key() ? r : nullptr;
    }
    inline Mod* Donor(const Row& r) {
        auto* m=RE::TESForm::LookupByID<Mod>(Base(r.source)|r.donor);
        return m && Id(m->attachPoint)==((r.source==1?prefix[1]:0)|r.slot) ? m : nullptr;
    }
    inline Recipe* Cost(const Row& r) {
        auto* co=RE::TESForm::LookupByID<Recipe>(Base(r.source)|r.recipe);
        return co && co->createdObject && co->createdObject==Donor(r) && Id(co->benchKeyword)==0x2ce1c0 ? co : nullptr;
    }
    using Property=Mod::Data::Property;
    inline bool Flatten(Mod* m,const Row& r,ID& n,std::vector<Property>& props,int depth=0) {
        if(!m || depth>=6 || m->data.includes.size()>64 || m->data.properties.size()>64 ||
            std::string_view(m->name.c_str())!="TESObjectWEAP_InstanceData") return false;
        for(const auto& child:m->data.includes)
            if(child.level || !Flatten(child.mod,r,n,props,depth+1)) return false;
        for(const auto& p:m->data.properties) {
            if(n>=r.count) return false;
            if(!(r.omit & (1ull<<n))) props.push_back(p);
            ++n;
        }
        return true;
    }
    inline bool Apply(Mod* m,const Row* r) {
        if(!m) return false;
        m->data.properties.resize(0);
        m->attachPoint=nullptr;
        auto* src=r ? Donor(*r) : nullptr;
        ID n=0;
        std::vector<Property> props;
        if(!src || !Flatten(src,*r,n,props) || n!=r->count || props.empty()) return false;
        m->data.properties.reserve(static_cast<ID>(props.size()));
        if(m->data.properties.capacity()<props.size()) return false;
        for(auto& p:props) m->data.properties.push_back(p);
        m->name=src->name;
        m->priority=src->priority;
        static_cast<RE::TESFullName&>(*m).fullName=static_cast<RE::TESFullName&>(*src).fullName;
        m->attachPoint=src->attachPoint;
        return true;
    }
    inline std::map<std::string,const Row*> Available(RE::Actor* actor,ID completed,
                                                      const Json* requested=nullptr) {
        std::map<std::string,const Row*> result;
        if(!actor || index.empty()) return result;
        std::map<ID,ID> ranks;
        if(actor->perks && actor->perks->perkRanks)
            for(const auto& p:*actor->perks->perkRanks) if(p.perk)
                ranks[Id(p.perk)]=static_cast<ID>(std::max<int>(1,p.currentRank));
        for(std::size_t i=0;i<index.size();++i) {
            const auto& r=index[i];
            auto* gate=gates[i];
            if(gate && !(gate->GetValue()>0)) continue;
            const ID rank=r.perk && ranks.contains(r.perk) ? ranks.at(r.perk) : 0;
            if(!Arc7::Unlocked(completed,r.project,rank,r.rank,r.gate!=0,gate?gate->GetValue():0,r.equal)) continue;
            auto key=r.Key();
            if(requested && std::find(requested->begin(),requested->end(),key)==requested->end()) continue;
            if(Cost(r)) result.emplace(key,&r);
        }
        return result;
    }
    inline const char* Slot(ID point) {
        switch(point) {
        case 0x806:return "Projectile";
        case 0x22499:return "Optics";
        case 0x2249c:return "Muzzle";
        case 0x2249d:return "Barrel";
        case 0x2249f:return "Grip";
        case 0x24004:return "Receiver";
        case 0x5d4d7:return "Magazine";
        default:return "Internal";
        }
    }
    inline Json Options(RE::Actor* actor,ID completed) {
        auto list=Json::array();
        for(auto& [key,r]:Available(actor,completed)) {
            auto* m=Donor(*r);
            list.push_back({key,std::format("{} / {} [{:X}]",labels[r->source],
                static_cast<RE::TESFullName&>(*m).fullName.c_str(),r->donor),Id(m->attachPoint),Slot(r->slot)});
        }
        return list;
    }
    inline RE::TESForm* Bind(const Row& r) {
        auto key=r.Key();
        auto* f=DF::Find(owner,key);
        if(f) return Stored(f)==&r && f->As<Mod>() && f->As<Mod>()->attachPoint ? f : nullptr;
        f=DF::CreateNew(owner,RE::FormType::kOMOD,Json::array({r.source,r.donor}),key);
        if(!f || Apply(f->As<Mod>(),&r)) return f;
        (void)DF::Dispose(f);
        return nullptr;
    }
    inline void Install() {
        Load();
        DF::RegisterOwner(owner,[](RE::TESForm* f,const Json&) {
            if(DF::InEarlyRestore()) return true;
            // Leave an inert placeholder if the optional provider was disabled.
            (void)Apply(f->As<Mod>(),Stored(f));
            return true;
        });
    }
}
