#include "OrbSpawner.h"

#include "Config.h"
#include "GameRefs.h"
#include "ThreatScan.h"
#include "VmBridge.h"

#include "Util/StarPower.h"

#include "RE/A/Actor.h"
#include "RE/M/MissileProjectile.h"
#include "RE/S/SpellItem.h"
#include "RE/T/TESObjectREFR.h"

#include "REX/LOG.h"

namespace EI::OrbSpawner
{
	bool Conjure(
		const InterceptConfig& a_cfg,
		const ResolvedForms&   a_forms,
		const ThreatInfo&      a_threat,
		RE::MissileProjectile* a_missile,
		RE::TESObjectREFR*     a_playerShip)
	{
		if (!a_forms.Complete() || !a_missile || !a_playerShip) {
			return false;
		}

		auto* pilot = GameRefs::GetPlayerActor();
		if (!pilot) {
			return false;
		}

		const bool costsPower = a_cfg.starPowerCostPerIntercept > 0.0f;
		if (costsPower && !SFCF::StarPower::HasMinimum(pilot, a_cfg.starPowerCostPerIntercept)) {
			if (a_cfg.debugLog) {
				REX::DEBUG("[OrbSpawner] not enough star power to conjure against {:#x}.", a_threat.missileFormID);
			}
			return false;
		}

		RE::TESObjectREFR* source = a_cfg.spawnSource == SpawnSource::Pilot
		                                ? static_cast<RE::TESObjectREFR*>(pilot)
		                                : a_playerShip;

		if (!VmBridge::ConjureOrb(a_forms.orbSpell, source, pilot, a_missile)) {
			return false;
		}

		if (costsPower) {
			(void)SFCF::StarPower::DrainPercent(pilot, a_cfg.starPowerCostPerIntercept);
		}

		REX::INFO("[OrbSpawner] conjured orb against missile {:#x}.", a_threat.missileFormID);
		return true;
	}
}
