#pragma once
#include "Loadout.h"
#include <fstream>
#include <charconv>
#include <tuple>

namespace aetherguard {
inline std::string_view Family(Grip grip,bool ranged) {
    if(ranged) return "ranged";
    switch(grip) {
    case Grip::knife: return "knife";
    case Grip::sword: return "sword";
    case Grip::impact: return "impact";
    case Grip::longWeapon: return "long";
    default: return "melee";
    }
}
inline Combination Describe(const Gear& gear,std::string_view primary={},std::string_view offhand={}) {
    Combination c;
    if(gear.primary) {
        (gear.leftPrimary?c.left:c.right)=primary.empty()?Family(gear.grip,gear.ranged):primary;
        if(!gear.leftPrimary && !offhand.empty()) c.left=offhand;
    }
    if(gear.fists[0]) c.left="fist";
    if(gear.fists[1]) c.right="fist";
    c.feet=gear.feet[0]?(gear.feet[1]?"both":"left"):(gear.feet[1]?"right":"none");
    c.overlay=gear.overlay?"yes":"no";
    return c;
}
struct Combinations {
    struct Rule {
        std::string left,right,feet,overlay,style;
        int priority{};
        int specificity{};
    };
    std::vector<Rule> rules;
    bool add(std::string_view line,const Catalog& catalog) {
        std::array<std::string_view,6> f;
        for(unsigned i=0;i<f.size();++i) {
            auto n=line.find('|');
            if(n==0 || (n==line.npos)!=(i==5)) return false;
            f[i]=line.substr(0,n);
            if(i<5) line.remove_prefix(n+1);
        }
        Rule r{std::string(f[1]),std::string(f[2]),std::string(f[3]),std::string(f[4]),std::string(f[5])};
        const auto end=f[0].data()+f[0].size();
        auto parsed=std::from_chars(f[0].data(),end,r.priority);
        if(parsed.ec!=std::errc{} || parsed.ptr!=end || !catalog.styles.contains(r.style)) return false;
        if(!Combination{r.left,r.right,r.feet,r.overlay}.valid()) return false;
        for(int i=1;i<=4;++i) r.specificity+=f[i]=="*"?0:f[i]=="any"?1:2;
        rules.push_back(std::move(r));
        return true;
    }
    template<class Warn>
    void load(const std::filesystem::path& dir,const Catalog& catalog,Warn warn) {
        rules.clear();
        std::error_code ec;
        std::filesystem::directory_iterator it(dir,ec),end;
        for(;!ec && it!=end;it.increment(ec)) {
            if(it->path().extension()!=".combos" || !it->is_regular_file(ec)) continue;
            std::ifstream file(it->path());
            unsigned n=0;
            std::string line;
            while(std::getline(file,line)) {
                if(++n==1 && line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
                if(!line.empty() && line.back()=='\r') line.pop_back();
                if(!line.empty() && line.front()!='#' && !add(line,catalog)) warn(it->path(),n);
            }
            if(!file.eof()) warn(it->path(),0);
        }
        if(ec) warn(dir,0);
    }
    const Rule* match(Combination c) const {
        auto fits=[](std::string_view pattern,std::string_view actual){return pattern=="*" || pattern==actual;};
        const Rule* best=nullptr;
        bool conflict=false;
        for(const auto& r:rules) {
            if(!fits(r.left,c.left) || !fits(r.right,c.right) || !fits(r.overlay,c.overlay) ||
               !(fits(r.feet,c.feet) || (r.feet=="any" && c.feet!="none"))) continue;
            const auto rank=std::tie(r.priority,r.specificity);
            if(!best || rank>std::tie(best->priority,best->specificity)) {
                best=&r;
                conflict=false;
            } else if(rank==std::tie(best->priority,best->specificity) && best->style!=r.style) conflict=true;
        }
        return conflict?nullptr:best;
    }
};
inline std::string SelectedStyle(const std::map<std::string,std::string>& saved,std::string_view actor,
                                  const std::string& key,const std::string& legacy,const std::string& fallback) {
    if(auto i=saved.find(ChoiceKey(actor,key));i!=saved.end()) return i->second=="@auto"?fallback:i->second;
    if(!legacy.empty()) if(auto i=saved.find(ChoiceKey(actor,legacy));i!=saved.end()) return i->second;
    return fallback;
}
}
