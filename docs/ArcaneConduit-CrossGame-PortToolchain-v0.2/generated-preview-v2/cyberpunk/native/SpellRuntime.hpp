// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>
#include <deque>
#include <utility>

namespace ACport {
struct Effect { std::string archetype; double magnitude, area, duration; };
struct Rune {
    int kind; std::string id,name,editorID; double cost,multiplier; int extraProjectiles;
    std::string added,overrideSpell,trigger; double delay; int repeats; double threshold,consume;
    std::string rank,school,material;
    std::vector<Effect> effects; std::vector<std::string> patterns; std::string raw;
};
class Catalog {
    std::vector<Rune> rows;
    std::unordered_map<std::string,std::size_t> ids, editors;
public:
    explicit Catalog(std::vector<Rune> r):rows(std::move(r)) {
        for(std::size_t i=0;i<rows.size();++i) {
            auto& v=rows[i];
            if(!ids.emplace(v.id,i).second) throw std::invalid_argument("duplicate rune");
            if(!v.editorID.empty()&&!editors.emplace(v.editorID,i).second) throw std::invalid_argument("duplicate editor ID");
        }
    }
    const Rune* Find(const std::string& id) const { auto p=ids.find(id); return p==ids.end()?nullptr:&rows[p->second]; }
    const Rune* Editor(const std::string& id) const { auto p=editors.find(id); return p==editors.end()?nullptr:&rows[p->second]; }
    int Count(int kind) const { return static_cast<int>(std::count_if(rows.begin(),rows.end(),[&](const auto& r){return r.kind==kind;})); }
    const Rune* At(int kind,int index) const { if(index<0)return nullptr; for(auto& r:rows) if(r.kind==kind && index--==0)return &r; return nullptr; }
};
struct Branch {
    std::string form,trigger; int parent=-1, projectiles=1;
    double cost=0; std::vector<std::string> members,payloads,patterns,missing;
    std::vector<Effect> effects;
};
struct Compiled {
    bool valid=false, priced=false; std::string error;
    std::vector<Branch> branches; double totalCost=0; std::vector<std::string> unresolved;
};
struct Grid {
    int width=5,height=5;
    // Stable IDs (empty string for unfilled cell), not engine or table indices.
    std::vector<std::string> cells=std::vector<std::string>(25);
};
// Initial cardinal-grid implementation of the base rune branch ordering from
// SpellGrid.cpp; relay links, random topologies, recipe-specific pricing and
// progression require adapters. Unsupported behaviors are never executed here.
inline Compiled Compile(const Catalog& cat,const Grid& grid) {
    Compiled out;
    auto reject=[&](const char* e){out.error=e;return out;};
    if(grid.width<1||grid.height<1||grid.width>32||grid.height>32||
        grid.cells.size()!=static_cast<std::size_t>(grid.width*grid.height))return reject("grid dimensions");
    std::vector<const Rune*> cells;
    int start=-1;
    for(auto& k:grid.cells){
        auto p=k.empty()?nullptr:cat.Find(k);
        if(!k.empty()&&!p)return reject("unknown rune");
        if(p&&(p->kind==1||p->kind==5)&&start<0)start=static_cast<int>(cells.size());
        cells.push_back(p);
    }
    if(start<0)return reject("missing form");
    auto neighbors=[&](int i){
        std::vector<int> n;
        if(i%grid.width>0)n.push_back(i-1);
        if(i%grid.width+1<grid.width)n.push_back(i+1);
        if(i>=grid.width)n.push_back(i-grid.width);
        if(i+grid.width<static_cast<int>(cells.size()))n.push_back(i+grid.width);
        return n;
    };
    struct Work{std::vector<int> roots;int parent;const Rune* trigger;int depth;};
    std::deque<Work> queue{{{start},-1,nullptr,0}}; std::vector<bool> seen(cells.size());
    bool price=true;
    auto addPayload=[&](Branch& b,const std::string& id){
        if(id.empty())return;
        b.payloads.push_back(id);
        auto p=cat.Editor(id);
        if(!p){b.missing.push_back("ExternalSpell:"+id);return;}
        b.effects.insert(b.effects.end(),p->effects.begin(),p->effects.end());
    };
    while(!queue.empty()){
        auto w=std::move(queue.front());queue.pop_front();
        if(w.depth>=8||out.branches.size()>=32)return reject("branch limit");
        std::deque<int> front(w.roots.begin(),w.roots.end());
        std::vector<int> segment,boundaries;
        while(!front.empty()){
            int i=front.front();front.pop_front();
            if(seen[i]||!cells[i])continue;
            seen[i]=true;
            if(cells[i]->kind==4){boundaries.push_back(i);continue;}
            segment.push_back(i);for(int n:neighbors(i))if(!seen[n])front.push_back(n);
        }
        if(segment.empty())continue;
        Branch b;b.parent=w.parent;
        if(w.trigger)b.trigger=w.trigger->id;
        const Rune* form=nullptr;
        for(int i:segment)if(cells[i]->kind==1||cells[i]->kind==5){
            if(form)return reject("multiple forms in one branch; explicit trigger required");
            form=cells[i];
        }
        if(!form)return reject("branch without form");
        b.form=form->id;b.cost=form->cost;
        if(form->kind==5){price=false;b.missing.push_back("RecipePricing:"+form->id);}
        const Rune* primary=form;
        for(int i:segment)b.members.push_back(cells[i]->id);
        for(int i:segment)if(cells[i]->kind==2){
            auto r=cells[i];b.cost*=r->multiplier;addPayload(b,r->added);
        }
        for(int i:segment)if(cells[i]->kind==3){
            auto r=cells[i];b.cost*=r->multiplier;
            if(r->extraProjectiles<0||r->extraProjectiles>1024-b.projectiles)return reject("projectile limit");
            b.projectiles+=r->extraProjectiles;
            addPayload(b,r->added);
            if(!r->overrideSpell.empty()){
                primary=cat.Editor(r->overrideSpell);
                if(!primary)b.missing.push_back("ExternalSpell:"+r->overrideSpell);
            }
            // The raw modifier is retained in the catalog; special effects,
            // patch merge and progression restrictions need target adapters.
            b.missing.push_back("ModifierRuntime:"+r->id);
        }
        if(primary){
            b.effects.insert(b.effects.begin(),primary->effects.begin(),primary->effects.end());
            b.patterns=primary->patterns;
            for(auto& pat:b.patterns)b.missing.push_back("Behavior:"+pat);
        }
        for(auto& effect:b.effects)b.missing.push_back("Effect:"+effect.archetype);
        if(w.trigger){b.cost*=w.trigger->multiplier;b.missing.push_back("TriggerRuntime:"+w.trigger->id);}
        if(!std::isfinite(b.cost)||b.cost<0||b.cost>1e9)return reject("cost overflow");
        out.totalCost+=b.cost;
        for(auto& m:b.missing)out.unresolved.push_back(m);
        int parent=static_cast<int>(out.branches.size());out.branches.push_back(std::move(b));
        for(int i:boundaries){auto roots=neighbors(i);roots.erase(std::remove_if(roots.begin(),roots.end(),[&](int n){return seen[n]||!cells[n];}),roots.end());
            if(roots.empty())return reject("trigger without child branch");
            queue.push_back({std::move(roots),parent,cells[i],w.depth+1});}
    }
    for(std::size_t i=0;i<cells.size();++i)if(cells[i]&&!seen[i])return reject("disconnected rune");
    if(out.branches.empty()||!std::isfinite(out.totalCost)||out.totalCost>1e9)return reject("invalid total");
    out.valid=true;out.priced=price;
    return out;
}
}
