#pragma once

namespace CombatShields {
// One owner per actor. Only send events declared by the melee behavior
// graphs. The physical plate and field remain the damage authority.
struct ShieldGraph {
    bool requested{}, accepted{}, custom{}, retried{};
    template<class Send>
    void update(bool want, bool caught, Send send, bool useBranch=false, bool entered=false) {
        // A drawing actor may reject the press but be ready when the plate
        // reaches guard. Never loop on rejection or on a bobbing stance.
        const bool retry=want && requested && entered && !accepted && !retried;
        if (want!=requested || retry) {
            retried=retry;
            requested=want;
            if(want) {
                custom=useBranch && send("CS770A_GuardOn");
                accepted=send("BlockStart");
                if(!accepted && custom) {
                    send("CS770A_GuardOff");
                    custom=false;
                }
            }
            else {
                if(accepted) send("BlockStop");
                if(custom) send("CS770A_GuardOff");
                accepted=custom=false;
            }
        } else if(accepted && caught) {
            send("BlockHitStart");
        }
    }
};
}
