#pragma once
#include "EggStorageData.h"
#include "ShipBlueprint.h"
#include "ModAssembly.h"
#include "RE/E/ExtraDataList.h"
#include "RE/T/TESBoundObject.h"
#include "RE/T/TESObjectREFR.h"
#include <set>

namespace SWP::Storage {
    using Ref=RE::TESObjectREFR;
    using Type=RE::FormType;
    inline bool portable(Type t){
        switch(t){
        case Type::kAMMO: case Type::kMISC: case Type::kALCH: case Type::kWEAP:
        case Type::kARMO: case Type::kBOOK: case Type::kNOTE: case Type::kSLGM:
        case Type::kINGR: case Type::kKEYM: case Type::kOMOD: case Type::kIRES:
            return true;
        default:return false;
        }
    }
    inline std::string locker(Ref* ref){
        if(!ref || ref->IsDeleted() || ref->IsDisabled()) return {};
        auto base=ref->GetBaseObject();
        if(!base || base->GetFormType()!=Type::kCONT) return {};
        const auto id=Hull::describe(reinterpret_cast<Hull::Ptr>(base.get()));
        if(!id.is_object()) return {};
        auto p=ref->GetPosition();
        return Json::array({id,std::lround(p.x*100),std::lround(p.y*100),std::lround(p.z*100)}).dump();
    }
    inline bool read(Ref* ref,Rows& out,bool knownEmpty=false){
        if(!ref || ref->IsDeleted()) return false;
        // An unloaded reference can have no inventory list. Only Papyrus
        // GetItemCount after initialization may certify an empty container.
        if(const auto list=ref->inventoryList.LockRead(); !*list) return knownEmpty;
        bool ok=true;
        ref->ForEachInventoryItem([&](const RE::BGSInventoryItem& item){
            if(!item.object || !portable(item.object->GetFormType()) ||
               item.flags.any(RE::BGSInventoryItem::Flag::kTemporary))
                return RE::BSContainer::ForEachResult::kContinue;
            if(item.object->IsCreated()){
                REX::WARN("[UnityEgg] skipping generated item {:08X}",static_cast<unsigned>(item.object->GetFormID()));
                return RE::BSContainer::ForEachResult::kContinue;
            }
            const auto base=Hull::describe(reinterpret_cast<Hull::Ptr>(item.object));
            for(const auto& stack:item.stacks){
                if(!stack.count || (stack.extra && stack.extra->HasType(RE::ExtraDataType::kAliasInstanceArray))) continue;
                std::vector<RE::TESForm*> attached;
                if(!SFCF::ModAssembly::ReadAttachments(stack.extra.get(),attached)){
                    ok=false;
                    break;
                }
                Json mods=Json::array();
                for(auto* mod:attached) mods.push_back(Hull::describe(reinterpret_cast<Hull::Ptr>(mod)));
                if(!merge(out,{{"base",base},{"mods",mods},{"count",stack.count}})){
                    ok=false;
                    break;
                }
            }
            return ok ? RE::BSContainer::ForEachResult::kContinue : RE::BSContainer::ForEachResult::kStop;
        });
        return ok;
    }
    inline std::vector<int> encode(const Json& row){
        if(row.is_null()) return {0};
        if(!validRow(row)) return {};
        auto* base=Hull::resolve(row.at("base"));
        if(!base || !portable(base->GetFormType())) return {};
        std::vector<int> result{static_cast<int>(base->GetFormID()),row.at("count").get<int>()};
        for(const auto& link:row.at("mods")){
            auto* mod=Hull::resolve(link);
            if(!mod || mod->GetFormType()!=Type::kOMOD) return {};
            result.push_back(static_cast<int>(mod->GetFormID()));
        }
        return result;
    }
    using Lockers=std::map<std::string,std::uint32_t>;
    inline Lockers locate(const std::vector<Ref*>& refs){
        Lockers found;
        for(auto* ref:refs){
            auto key=locker(ref);
            if(key.empty()) continue;
            auto [it,added]=found.emplace(key,ref->GetFormID());
            if(!added && it->second!=ref->GetFormID()) it->second=0;
        }
        return found;
    }
    inline void capture(Json& egg,int now,Ref* ship,const Lockers& lockers){
        Rows hold;
        if(read(ship,hold)) snapshot(egg,now,"hold",hold);
        for(const auto& [key,id]:lockers){
            if(!id) continue;
            auto* ref=RE::TESForm::LookupByID<Ref>(id);
            Rows items;
            if(locker(ref)==key && read(ref,items)) snapshot(egg,now,key,items);
        }
    }
}
