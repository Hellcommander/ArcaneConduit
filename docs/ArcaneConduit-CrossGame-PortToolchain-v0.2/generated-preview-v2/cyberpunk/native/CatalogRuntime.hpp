// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "BuiltinCatalog.hpp"
#include "VirtualRecords.hpp"
#include <mutex>
#include <map>
#include <sstream>
namespace ACport {
class CatalogRuntime {
    struct Weapon {Grid grid;Compiled compiled;std::uint64_t handle=0;};
    std::mutex mutex;
    std::map<std::pair<std::int32_t,std::int32_t>,Weapon> weapons;
    VirtualRecords records;
    void Invalidate(Weapon& w){if(w.handle)records.Release(w.handle);w.handle=0;w.compiled={};}
public:
    int Count(int kind){return BuiltinCatalog().Count(kind);}
    bool SetRune(int actor,int weapon,int x,int y,int kind,int index){
        if(!actor||!weapon||x<0||x>=5||y<0||y>=5)return false;
        auto* rune=kind?BuiltinCatalog().At(kind,index):nullptr;
        if(kind&&!rune)return false;
        std::lock_guard g(mutex);auto& w=weapons[{actor,weapon}];Invalidate(w);
        w.grid.cells[y*5+x]=rune?rune->id:"";return true;
    }
    bool CompileWeapon(int actor,int weapon){
        if(!actor||!weapon)return false;
        std::lock_guard g(mutex);auto it=weapons.find({actor,weapon});if(it==weapons.end())return false;
        auto& w=it->second;Invalidate(w);
        w.compiled=Compile(BuiltinCatalog(),w.grid);
        if(!w.compiled.valid)return false;
        // Collision-free length-prefix encoding; identical layouts share one
        // virtual record. Do not put this token in the save's form table.
        std::string key;
        for(auto& cell:w.grid.cells)key+=std::to_string(cell.size())+":"+cell;
        w.handle=records.Acquire(key,key);
        return w.handle!=0;
    }
    float Cost(int actor,int weapon){
        std::lock_guard g(mutex);auto p=weapons.find({actor,weapon});
        return p==weapons.end()||!p->second.handle||!p->second.compiled.priced?-1.f:static_cast<float>(p->second.compiled.totalCost);
    }
    int Branches(int actor,int weapon){
        std::lock_guard g(mutex);auto p=weapons.find({actor,weapon});
        return p==weapons.end()||!p->second.handle?0:static_cast<int>(p->second.compiled.branches.size());
    }
    int Unresolved(int actor,int weapon){
        std::lock_guard g(mutex);auto p=weapons.find({actor,weapon});
        return p==weapons.end()||!p->second.handle?-1:static_cast<int>(p->second.compiled.unresolved.size());
    }
    int VirtualCount(){return static_cast<int>(records.Size());}
    void Forget(int actor){
        std::lock_guard g(mutex);
        for(auto it=weapons.begin();it!=weapons.end();){
            if(it->first.first==actor){Invalidate(it->second);it=weapons.erase(it);}else ++it;
        }
    }
    void Reset(){
        std::lock_guard g(mutex);for(auto& [key,w]:weapons)Invalidate(w);weapons.clear();
    }
};
inline CatalogRuntime catalogRuntime;
}
