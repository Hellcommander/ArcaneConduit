#pragma once
#include "Guard.h"
#include "REX/LOG.h"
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
        if (kind==Strike::projectile || MissileScope::hitscan()) {
            damage=MissileScope::sample([&](std::uint32_t handle){
                return EI::GameRefs::ResolveHandle(handle)==attacker;
            });
        }
        const bool instant=damage.has_value() && MissileScope::hitscan();
        if(instant) kind=Strike::projectile;
        BlockDecision info;
        const bool traceHit=traceGuard.load(std::memory_order_relaxed);
        const bool caught=guard.block({p.x,p.y,p.z+(kind==Strike::melee?1.15f:1.45f)},kind,
            Guard::Clock::now(),damage,traceHit ? &info : nullptr,instant);
        if(traceHit) {
            REX::INFO("[ShieldGate] attacker={:08X} kind={} result={} mode={} braced={} powered={} surface={} sampled={} damage={} from={},{},{} to={},{},{}",
                attacker->GetFormID(),instant ? "hitscan" : kind==Strike::melee ? "melee" : "projectile",info.reason,
                int(info.mode),info.braced,info.powered,info.surface==Surface::plate ? "plate" :
                info.surface==Surface::field ? "field" : "none",info.sampled,damage.value_or(-1.f),
                info.from.x,info.from.y,info.from.z,info.to.x,info.to.y,info.to.z);
        }
        return caught;
    }
}
