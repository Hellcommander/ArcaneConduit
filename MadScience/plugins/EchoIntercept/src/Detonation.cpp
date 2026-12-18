#include "Detonation.h"

#include "Config.h"
#include "GameRefs.h"

#include "RE/M/MissileProjectile.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace EI::Detonation
{
	namespace
	{
		// Explosions do not hurt the team that owns them. The missile's owner is
		// the enemy that fired it, so detonating it next to that enemy while it
		// still belongs to them does nothing at all — which is exactly why the
		// first pass at this mod looked like it worked and dealt no damage.
		// Handing the warhead to the player's ship makes the enemy a valid
		// target for its own payload, and credits the kill correctly.
		void ApplyAttribution(RE::MissileProjectile* a_orb, RE::MissileProjectile* a_missile, const InterceptConfig& a_cfg)
		{
			switch (a_cfg.attribution) {
			case DamageAttribution::Player:
				if (a_orb->shooterHandle != 0) {
					a_missile->shooterHandle = a_orb->shooterHandle;
				} else {
					REX::WARN("[Detonation] orb has no shooter handle; leaving missile ownership alone.");
				}
				break;

			case DamageAttribution::FiringShip:
				// Already the case in vanilla; kept so the behaviour can be
				// compared against Player attribution in-game.
				break;

			case DamageAttribution::Unchanged:
			default:
				break;
			}
		}
	}

	bool TryResolve(RE::MissileProjectile* a_orb, RE::MissileProjectile* a_missile, const InterceptConfig& a_cfg)
	{
		if (!a_orb || !a_missile) {
			return false;
		}

		const float distance = GameRefs::DistanceBetween(a_orb, a_missile);
		if (distance >= a_cfg.interceptRadius) {
			return false;
		}

		ApplyAttribution(a_orb, a_missile, a_cfg);

		// Non-silent TurnOff is what makes the warhead go off where it stands.
		// A silent turn-off just deletes the missile, which is a shield, not the
		// counter-battery detonation the design calls for.
		a_missile->TurnOff(nullptr, a_cfg.silentDetonation);
		a_orb->TurnOff(nullptr, true);

		REX::INFO(
			"[Detonation] missile {:#x} detonated at {:.0f} units from the orb.",
			static_cast<std::uint32_t>(a_missile->GetFormID()),
			distance);
		return true;
	}

	void ExpireOrb(RE::MissileProjectile* a_orb)
	{
		if (a_orb) {
			a_orb->TurnOff(nullptr, true);
		}
	}
}
