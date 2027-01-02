#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <string_view>

namespace ARC::MeleeMesh {
// Relative density (water = 1), normalized indentation hardness and edge
// quality, and nominal work in J for a reference contact to breach a layer.
struct Material {
    float density{4.5f},hardness{.55f},sharpness{},resistance{};
};
struct Interface {
    Material tool{},layer{1,.1f,0,0};
    float incidence{1};
    bool specified{};
    float apply(float base,float kg,float speed) const {
        if(!(base>0 && kg>0 && speed>0) || !std::isfinite(base+kg+speed)) return 0;
        const float drive=.5f*kg*speed*speed;
        const float edge=tool.sharpness;
        const float retention=std::clamp(1.f+tool.hardness-layer.hardness,.1f,1.f);
        // Normal velocity already discounts glancing blows. Obliquity here
        // lengthens the path through the layer only.
        const float work=layer.resistance*(.6f+.8f*layer.hardness)*
            std::sqrt(layer.density/3.f)/std::max(.2f,incidence);
        const float pressure=drive*(.5f+tool.hardness)*(1+3*edge*retention);
        const float through=work>0 ? pressure/(pressure+work):1.f;
        const float coupling=(.75f+.5f*tool.hardness)*
            std::clamp(std::pow(tool.density/4.5f,.1f),.8f,1.15f);
        // Even a stopped edge transmits a bounded blunt impact.
        return std::min(1.6f,base*coupling*(.55f+through*(.45f+.35f*edge*retention)));
    }
};
inline std::string lower(std::string_view text) {
    std::string s(text);
    for(auto& c:s) if(c>='A' && c<='Z') c+=32;
    return s;
}
struct Materials {
    std::map<std::pair<std::string,std::string>,Material> rows;
    bool insert(std::string line) {
        std::istringstream in(line);
        std::string owner,node,extra;
        Material m;
        if(!std::getline(in,owner,'|') || !std::getline(in,node,'|') || owner.empty() || node.empty() ||
           !(in>>m.density>>m.hardness>>m.sharpness>>m.resistance) || in>>extra ||
           !(m.density>=.01f && m.density<=30 && m.hardness>=0 && m.hardness<=1 &&
             m.sharpness>=0 && m.sharpness<=1 && m.resistance>=0 && m.resistance<=10000)) return false;
        auto [it,ok]=rows.emplace(std::make_pair(owner,node),m);
        if(!ok) it->second.density=0; // ambiguous across providers
        return ok;
    }
    const Material* find(std::string_view owner,std::string_view node) const {
        if(rows.empty()) return nullptr;
        auto i=rows.find({std::string(owner),std::string(node)});
        return i!=rows.end() && i->second.density>0 ? &i->second:nullptr;
    }
    Material armor(std::string_view node) const {
        if(auto* m=find("@armor",node)) return *m;
        const auto s=lower(node);
        auto has=[&](auto token){return s.find(token)!=s.npos;};
        if(has("plate") || has("helmet") || has("armor") || has("armour")) return {5,.86f,0,75};
        if(has("spacesuit") || has("space_suit") || s.starts_with("suit_") || s.starts_with("pack_")) return {2.4f,.55f,0,38};
        if(has("boot") || has("glove") || has("leather")) return {1.2f,.35f,0,14};
        if(has("cloth") || has("outfit") || has("jacket") || has("fabric")) return {.6f,.15f,0,5};
        return {1,.1f,0,0}; // native armor still applies on unidentified meshes
    }
    Material weapon(std::string_view owner,std::string_view node,bool single=false) const {
        if(auto* m=find(owner,node)) return *m;
        if(owner.starts_with("NPC_")) return {1,.15f,0,0};
        if(owner.starts_with("AG_")) return {4.5f,.8f,0,0};
        auto s=lower(node);
        auto has=[&](auto token){return s.find(token)!=s.npos;};
        if(has("grip") || has("wrap") || has("handle") || has("shaft")) return {1.2f,.3f,0,0};
        if(has("guard") || has("pommel") || has("frame") || has("core") || has("link")) return {5,.6f,0,0};
        if(single) s+=" "+lower(owner);
        const bool blade=has("blade") || has("edge") || has("knife") || has("sword") ||
            has("katana") || has("axe") || has("slicer") || has("cutter") || has("machete");
        return {has("steel")?7.8f:4.5f,blade?.78f:.55f,blade?.85f:0.f,0};
    }
};
template<class Density>
float seatFraction(unsigned seat,unsigned last,float tip,Density density) {
    float sum=0,selected=0;
    for(unsigned i=0;i<=last;++i) {
        float d=density(i);
        if(!(d>0 && std::isfinite(d))) d=1;
        const float weight=(i==last?tip:1.f)*std::clamp(d,.05f,30.f);
        sum+=weight;
        if(i==seat) selected=weight;
    }
    return sum>0?selected/sum:0;
}
}
