#pragma once
#include "ShipBlueprintData.h"
#include <algorithm>
#include <map>
#include <limits>

namespace SWP::Storage {
    using Hull::Json;
    using Rows=std::map<std::string,Json>;
    inline std::string identity(const Json& row){
        return Json::array({row.at("base"),row.at("mods")}).dump();
    }
    inline bool validRow(const Json& row){
        try{
            if(!Hull::link(row.at("base")) || !Hull::number(row.at("count")) ||
                row.at("count")==0 || row.at("count")>INT32_MAX) return false;
            const auto& mods=row.at("mods");
            if(!mods.is_array() || mods.size()>64) return false;
            for(const auto& mod:mods) if(!Hull::link(mod)) return false;
            return true;
        }catch(const Json::exception&){return false;}
    }
    inline bool merge(Rows& items,const Json& row){
        if(!validRow(row)) return false;
        auto [it,added]=items.emplace(identity(row),row);
        if(!added){
            auto& count=it->second.at("count");
            const auto total=count.get<int64_t>()+row.at("count").get<int64_t>();
            if(total>INT32_MAX) return false;
            count=total;
        }
        return true;
    }
    inline Json contents(const Rows& items){
        auto out=Json::array();
        for(const auto& [_,row]:items) out.push_back(row);
        return out;
    }
    // The source cycle belongs to each compartment. A new hull must not
    // replace an unvisited cabin's saved inventory with its initial contents.
    inline bool snapshot(Json& egg,int now,const std::string& key,const Rows& items){
        if(key.empty() || egg.at("source")!=now || egg.at("hatched")!=false) return false;
        auto& stores=egg["storage"];
        if(stores.contains(key) && stores.at(key).at("cycle")!=now) return false;
        stores[key]={{"cycle",now},{"items",contents(items)}};
        return true;
    }
    // Issue a single grant at a time. Journal the observed count before
    // leaving native code so that a retry can recognize a completed AddItem.
    inline Json next(Json& store,int now,const Rows& live,bool fallback=false){
        if(!Hull::number(store.at("cycle")) || store.at("cycle")>now ||
            !store.at("items").is_array()) return false;
        if(store.at("cycle")==now) return nullptr;
        const auto& items=store.at("items");
        // Keep the complete manifest until the last grant is verified.
        // Crossing Unity again mid-restore starts from the full manifest.
        if(store.value("restoring",-1)!=now){
            store["restoring"]=now;
            store["cursor"]=0;
            store.erase("grant");
            store.erase("baseline");
        }
        auto cursor=store.at("cursor").get<size_t>();
        if(cursor>items.size()) return false;
        while(cursor<items.size()){
            const auto& row=items[cursor];
            if(!validRow(row)) return false;
            auto it=live.find(identity(row));
            int count=it==live.end()?0:it->second.at("count").get<int>();
            int target=row.at("count").get<int>();
            // Another locker can contain the same ammo as the hold. Add to
            // the observed baseline once, including across interrupted grants.
            if(fallback){
                if(!store.contains("baseline")) store["baseline"]=count;
                const auto& base=store.at("baseline");
                if(!Hull::number(base) || base>INT32_MAX-target) return false;
                target+=base.get<int>();
            }
            if(count>=target){
                store["cursor"]=++cursor;
                store.erase("grant");
                store.erase("baseline");
                continue;
            }
            int64_t total=0;
            for(const auto& [_,other]:live) if(other.at("base")==row.at("base"))
                total+=other.at("count").get<int>();
            if(store.contains("grant")){
                const auto& grant=store.at("grant");
                // Stop on unexpected changes, including equipment that lost a mod.
                if(grant.at("count")>count || (grant.at("total")!=total && grant.at("count")==count)) return false;
            }
            store["grant"]={{"count",count},{"total",total}};
            auto request=row;
            request["count"]=row.at("mods").empty()?target-count:1;
            return request;
        }
        store={{"cycle",now},{"items",fallback ? Json::array() : contents(live)}};
        return nullptr;
    }
}
