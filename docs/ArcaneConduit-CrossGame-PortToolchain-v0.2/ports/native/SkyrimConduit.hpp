// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <RE/Skyrim.h>
#include <cmath>

namespace ACport::Skyrim {

inline RE::PlayerCharacter* EquippedPlayer(const RE::TESObjectWEAP* conduit,
                                          bool requireDrawn)
{
    const auto player = RE::PlayerCharacter::GetSingleton();
    if (!player || !conduit || player->IsDead() ||
        player->GetEquippedObject(false) != conduit ||
        (requireDrawn && !player->IsWeaponDrawn())) {
        return nullptr;
    }
    return player;
}

// The equipment controller supplies a real aimed projectile SPEL.
// Failing to resolve the authored socket must leave resources intact.
inline bool FireConduitSpell(RE::StaticFunctionTag*, RE::TESObjectWEAP* conduit,
                             RE::SpellItem* spell)
{
    const auto player = EquippedPlayer(conduit, true);
    if (!player || !spell || spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell ||
        player->GetEquippedObject(true) == conduit) {
        return false;
    }

    const auto delivery = spell->GetDelivery();
    if (delivery != RE::MagicSystem::Delivery::kAimed &&
        delivery != RE::MagicSystem::Delivery::kSelf) {
        return false;
    }

    const auto model = player->GetCurrent3D();
    const auto muzzle = model ? model->GetObjectByName("AC_ConduitMuzzle") : nullptr;
    if (!muzzle) {
        return false;
    }

    auto* values = player->AsActorValueOwner();
    const float cost = spell->CalculateMagickaCost(player);
    if (!std::isfinite(cost) || cost < 0.0f ||
        !(values->GetActorValue(RE::ActorValue::kMagicka) >= cost)) {
        return false;
    }

    if (delivery == RE::MagicSystem::Delivery::kAimed) {
        const auto effect = spell->GetAVEffect();
        if (!effect || !effect->data.projectileBase) {
            return false;
        }
        RE::Projectile::ProjectileRot angles{player->GetAimAngle(), player->GetAimHeading()};
        if (REL::Module::IsVR()) {
            const auto forward = muzzle->world.rotate.GetVectorY();
            angles = {-std::atan2(forward.z, std::hypot(forward.x, forward.y)),
                      std::atan2(forward.x, forward.y)};
        }
        RE::ProjectileHandle launched;
        RE::Projectile::LaunchSpell(&launched, player, spell, muzzle->world.translate, angles);
        if (!launched) {
            return false;
        }
    } else {
        const auto caster = player->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);
        if (!caster) {
            return false;
        }
        caster->CastSpellImmediate(spell, false, player, 1.0f, false, 0.0f, player);
    }
    if (cost > 0.0f) {
        values->DamageActorValue(RE::ActorValue::kMagicka, cost);
    }
    return true;
}

// Call at reload commit, after validating the magazine and available ammunition.
inline bool PayConduitReload(RE::StaticFunctionTag*, RE::TESObjectWEAP* conduit, float cost)
{
    const auto player = EquippedPlayer(conduit, false);
    if (!player || !std::isfinite(cost) || cost <= 0.0f) {
        return false;
    }
    auto* values = player->AsActorValueOwner();
    if (!(values->GetActorValue(RE::ActorValue::kStamina) >= cost)) {
        return false;
    }
    values->DamageActorValue(RE::ActorValue::kStamina, cost);
    return true;
}

}  // namespace ACport::Skyrim
