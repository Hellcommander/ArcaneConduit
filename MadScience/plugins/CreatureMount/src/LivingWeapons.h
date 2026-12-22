#pragma once
#include "LivingDesigner.h"
#include <cstdint>

namespace CMT::Designer {
    inline int cargoFit(int count,float weight,float free){
        if(count<=0 || !std::isfinite(weight) || !std::isfinite(free) || weight<0.f) return 0;
        if(weight==0.f) return count;
        if(free<=0.f) return 0;
        return static_cast<int>(std::min(static_cast<double>(count),
            std::floor(static_cast<double>(free)/weight)));
    }
    struct Mount {
        std::uint32_t ref{},barrel{},weapon{};
        bool matches(std::uint32_t id) const { return id && (id==ref || id==barrel); }
    };
    struct GunTable {
        std::map<int,Mount> mounts;
        std::map<int,int> codes;
        std::array<int,4> organs{};
        std::array<int,4> last{};
        void configure(const Plan& plan,const Catalogue& cat=catalogue()){
            codes.clear();
            organs={};
            last={};
            for(int i=0;i<plan.count;i++){
                const int code=plan.rows[i][0];
                if(cat.entries.at(moduleId(code)).individual) codes[slotOf(code)]=code;
                if(cat.entries.at(moduleId(code)).natural) organs[groupOf(code)]=code;
            }
        }
        // An unmatched slot is not an invitation to use another copy's magazine.
        int exact(std::uint32_t id) const {
            for(auto& [slot,code]:codes){
                auto it=mounts.find(slot);
                if(it!=mounts.end() && it->second.matches(id)) return slot;
            }
            for(auto& [slot,m]:mounts) if(m.ref==id) return slot;
            for(auto& [slot,m]:mounts) if(m.matches(id)) return slot;
            return 0;
        }
        int select(std::uint32_t weapon,int group){
            if(group<1 || group>3 || !weapon) return 0;
            int first=0;
            for(auto& [slot,m]:mounts){
                // Some ship packs expose both a mount and its linked barrel.
                if(exact(m.ref)!=slot || (m.barrel && exact(m.barrel)!=slot && !codes.contains(slot))) continue;
                auto it=codes.find(slot);
                int assigned=it==codes.end()?0:groupOf(it->second);
                if(assigned && assigned!=group) continue;
                if(m.weapon ? m.weapon!=weapon : assigned!=group) continue;
                if(!first) first=slot;
                if(slot>last[group]) return last[group]=slot;
            }
            return last[group]=first;
        }
        const Module* definition(int slot,const Catalogue& cat=catalogue()) const {
            auto it=codes.find(slot);
            return it==codes.end()?nullptr:&cat.entries.at(moduleId(it->second));
        }
    };
}
