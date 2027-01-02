#pragma once
#include <cmath>
#include <cstdint>
#include <string_view>

namespace ARC::WeaponVisibility {
// A weapon NIF calls its root WEAPON. The engine can intern it with
// the skeleton socket's spelling. Accept only exact attachment names.
inline bool mount(std::string_view key) {
    return key=="WEAPON" || key=="Weapon" || key=="weapon" ||
        key=="P-Spine" || key=="ConduitDummySpine";
}
inline const char* grip(std::string_view stem) {
    return stem.ends_with("launcher") ? "Seg_Grip" : "Seg_00";
}
inline bool liveLeaf(std::string_view name,float scale,bool segmented) {
    if(!(scale>.001f) || !std::isfinite(scale)) return false; // severed or retracted
    if(!segmented) return name.starts_with("Chassis_");
    return name.starts_with("Seg_") || name.starts_with("AW_") || name=="Joint_00" || name=="Barrel_00";
}
// Only unit-scale attachment nodes between a known active part and its own
// hand socket. Validate the whole path before writing anything.
template<class Node,class Refresh>
bool recover(Node* socket,Node* part,bool drawn,Refresh refresh,bool* valid=nullptr) {
    if(valid) *valid=false;
    if(!drawn || !socket || !part || part==socket) return false;
    Node* p=part;
    unsigned depth=0;
    while(p && p!=socket && ++depth<=6) {
        if(p!=part) {
            std::string_view name=p->name.c_str()?p->name.c_str():"";
            if(!mount(name)) return false;
        }
        p=p->parent;
    }
    if(p!=socket) return false;
    if(valid) *valid=true;
    Node* dirty=nullptr;
    for(p=part;p!=socket;p=p->parent) {
        auto& scale=p->local.scale;
        if(!std::isfinite(scale) || (scale>=0 && scale<.001f)) {
            scale=1.f;
            dirty=p;
        }
        if(p->flags&1) {
            p->flags &= ~std::uint64_t{1};
            dirty=p;
        }
    }
    if(dirty) refresh(dirty);
    return dirty!=nullptr;
}
}
