#pragma once
#include "Guard.h"
#include "../EchoIntercept/src/GameRefs.h"
#include "RE/A/Actor.h"
#include "RE/P/PlayerCharacter.h"

namespace CombatShields {
    // These existing gates have no contact point. Estimate the line to the
    // player's animated chest, rather than treating the whole forward arc as covered.
    inline bool intercept(RE::Actor* attacker, RE::TESObjectREFR* victim, Strike kind) {
        if (!attacker || attacker==victim || !victim || victim!=RE::PlayerCharacter::GetSingleton()) return false;
        const auto p=attacker->GetPosition();
        std::optional<float> damage;
        if (kind==Strike::projectile) {
            damage=MissileScope::sample([&](std::uint32_t handle){
                return EI::GameRefs::ResolveHandle(handle)==attacker;
            });
        }
        return guard.block({p.x,p.y,p.z+(kind==Strike::melee?1.15f:1.45f)},kind,Guard::Clock::now(),damage);
    }
}
