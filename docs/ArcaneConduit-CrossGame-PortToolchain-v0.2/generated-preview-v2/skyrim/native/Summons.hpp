// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace ACport {
// No fixed array or record per summon. Engine actor handles are represented
// by stable, save-scoped adapter keys; actual spawning is an adapter operation.
class Summons {
public:
    struct Entry{std::string recipe; std::uint64_t actor=0;};
private:
    std::mutex mutex;
    std::map<std::uint32_t,std::map<std::string,Entry>> owners;
public:
    bool Register(std::uint32_t owner,std::string slot,std::string recipe){
        if(!owner||slot.empty()||recipe.empty()||slot.size()>1024||recipe.size()>1024)return false;
        std::lock_guard g(mutex);auto& e=owners[owner][slot];
        if(e.actor && e.recipe!=recipe)return false;
        e.recipe=std::move(recipe);return true;
    }
    bool Attach(std::uint32_t owner,const std::string& slot,std::uint64_t actor){
        if(!actor)return false;
        std::lock_guard g(mutex);auto p=owners.find(owner);if(p==owners.end()||!p->second.contains(slot))return false;
        auto& r=p->second.at(slot);if(r.actor)return false;
        for(auto& [o,slots]:owners)for(auto& [s,e]:slots)if(e.actor==actor)return false;
        r.actor=actor;return true;
    }
    bool Detach(std::uint32_t owner,const std::string& slot,std::uint64_t actor){
        std::lock_guard g(mutex);auto p=owners.find(owner);if(p==owners.end()||!p->second.contains(slot)||!actor||p->second.at(slot).actor!=actor)return false;
        p->second.at(slot).actor=0;return true;
    }
    std::vector<Entry> Entries(std::uint32_t owner){
        std::lock_guard g(mutex);std::vector<Entry> result;auto p=owners.find(owner);
        if(p!=owners.end())for(auto& [slot,e]:p->second)result.push_back(e);
        return result;
    }
};
}
