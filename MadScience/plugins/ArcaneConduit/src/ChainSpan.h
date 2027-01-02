#pragma once
#include "ChainJoint.h"
#include "ChainNative.h"
#include "RE/N/NiPoint.h"
namespace RE { class Actor; }
namespace ARC::ChainDynamics {
    struct Reel {
        Feed feed;
        std::shared_ptr<Lease> pool;
        unsigned active{};
        std::array<unsigned,Lease::count> retiringIDs{};
        std::array<unsigned,Lease::count> retiringRefs{};
        void remember(unsigned k) {
            if(!pool || !pool->refs[k].load()) return;
            retiringIDs[k]=pool->ids[k];
            retiringRefs[k]=pool->refs[k].load();
        }
        void retire() {
            if(pool) for(unsigned k=0;k<Lease::count;++k) remember(k);
            pool.reset();
            active=0;
        }
    };
    struct Span {
        Reel reel;
        Line<RE::NiPoint3> line;
        std::vector<Contact<RE::NiPoint3>> contacts;
        float scan{},spark{},load{};
        unsigned cursor{};
        std::shared_ptr<Lease> native;
        float retry{};
        unsigned pitch{};
        RE::NiPoint3 bend{};
        bool independent{},indexed{},reverse{};
        bool ready() const { return line.joints.empty() || line.conducting; }
    };
}
namespace ARC::LiveProjectile {
    bool AdvanceSpan(ChainDynamics::Span&,RE::Actor*,RE::NiPoint3,RE::NiPoint3,float dt,float slack,unsigned material);
}
