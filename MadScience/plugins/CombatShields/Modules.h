#pragma once
#include <string_view>

namespace CombatShields {
// Read once from the equipped stack, then copy only numeric values into physics.
struct Modules {
    static constexpr float baseParrySeconds=.30f;
    float recovery{1}, heat{1}, cooling{1}, conversion{1}, bash{1}, pulse{1};
    float reserveRate{8}, redirectCost{25}, parrySeconds{baseParrySeconds}, shutdown{3};
    float projectileRecovery{1}, meleeRecovery{1};
    int reactiveSpell{};
    void apply(std::string_view id) {
        // Only the optional master-dependent adapters use these names.
        if (id=="MS_CS770A_AT_Guardbrace") projectileRecovery*=.86f;
        if (id=="MS_CS770A_AT_Stonehold") { heat*=.88f; bash*=1.12f; }
        if (id=="MS_CS770A_AT_Stillcore") { cooling*=1.2f; parrySeconds+=.02f; }
        if (id=="MS_CS770A_KGC_ForceExtruded") meleeRecovery*=.75f;
        if (id=="MS_CS770A_KGC_Weighted") { bash*=1.25f; recovery*=1.1f; }
        if (id=="MS_CS770A_KGC_Ergonomic") parrySeconds+=.04f;
        if (id=="MS_CS770A_Voltaic") reactiveSpell=0x003;
        if (id=="MS_CS770A_Blizzard") reactiveSpell=0x817;
        if (id=="MS_CS770A_Miasma") reactiveSpell=0x81E;
        if (id=="MS_CS770A_Flux") { reserveRate=12; heat*=1.15f; }
        if (id=="MS_CS770A_Economy") { redirectCost=20; reserveRate=6; }
        if (id=="MS_CS770A_Collector") { conversion*=1.5f; cooling*=.8f; }
        if (id=="MS_CS770A_Pulse") { pulse*=1.3f; bash*=.9f; }
        if (id=="MS_CS770A_Prism") { parrySeconds+=.06f; heat*=1.12f; }
        if (id=="MS_CS770A_Impulse") { bash*=1.3f; pulse*=.85f; }
        if (id=="MS_CS770A_Radiator") { cooling*=1.5f; recovery*=1.1f; }
        if (id=="MS_CS770A_Quench") { shutdown=1.5f; heat*=1.1f; }
        if (id=="MS_CS770A_Ballistic") { projectileRecovery*=.75f; meleeRecovery*=1.15f; }
        if (id=="MS_CS770A_Padded") { meleeRecovery*=.6f; projectileRecovery*=1.1f; }
        if (id=="MS_CS770A_Heavy") { heat*=.75f; recovery*=1.15f; }
        if (id=="mod_Tanto_Handle_ForceExtruded") meleeRecovery*=.9f;
        if (id=="mod_Tanto_Handle_Lightweight") recovery*=.93f;
        if (id=="mod_Tanto_Handle_ExperimentalAlloy") conversion*=1.1f;
        if (id=="mod_Tanto_Handle_Ergonomic") parrySeconds+=.025f;
        if (id=="mod_Tanto_Handle_Alloy") heat*=.92f;
        if (id=="mod_Tanto_Handle_Weighted") bash*=1.15f;
    }
};
}
