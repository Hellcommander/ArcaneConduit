#include "ThreatScan.h"

#include "Config.h"
#include "GameRefs.h"

#include "RE/A/Actor.h"
#include "RE/M/MissileProjectile.h"
#include "RE/T/TESObjectREFR.h"

namespace EI::ThreatScan
{
	namespace
	{
		// A missile with no declared target (dumb-fire, flak, spread barrage) is
		// still a threat if it is physically closing on the ship.
		[[nodiscard]] bool IsClosingOn(RE::MissileProjectile* a_missile, RE::TESObjectREFR* a_ship)
		{
			const auto toShip = a_ship->GetPosition() - a_missile->GetPosition();
			return a_missile->velocity.Dot(toShip) > 0.0f;
		}

		[[nodiscard]] bool TargetsPlayerShip(
			RE::MissileProjectile* a_missile,
			RE::TESObjectREFR*     a_playerShip,
			RE::Actor*             a_player)
		{
			if (auto* desired = GameRefs::ResolveHandle(a_missile->desiredTargetHandle)) {
				return desired == a_playerShip ||
				       desired == a_player ||
				       GameRefs::ShipOf(desired) == a_playerShip;
			}
			return IsClosingOn(a_missile, a_playerShip);
		}
	}

	bool Qualify(
		RE::MissileProjectile* a_missile,
		RE::TESObjectREFR*     a_playerShip,
		const InterceptConfig& a_cfg,
		ThreatInfo&            a_out)
	{
		if (!a_missile || !a_playerShip) {
			return false;
		}

		auto* player = GameRefs::GetPlayerActor();
		if (!player) {
			return false;
		}

		if (GameRefs::DistanceBetween(a_missile, a_playerShip) > a_cfg.maxEngagementRange) {
			return false;
		}

		if (!GameRefs::BaseEditorIDMatches(a_missile, a_cfg.missileKeywords)) {
			return false;
		}

		auto* shooter = GameRefs::ResolveHandle(a_missile->shooterHandle);
		if (!shooter || shooter == player || shooter == a_playerShip) {
			return false;
		}

		auto* firingShip = GameRefs::ShipOf(shooter);
		if (firingShip == a_playerShip) {
			return false;
		}

		if (a_cfg.hostileOnly && !GameRefs::IsHostileTo(shooter, player)) {
			return false;
		}

		if (!TargetsPlayerShip(a_missile, a_playerShip, player)) {
			return false;
		}

		a_out.missileFormID = static_cast<std::uint32_t>(a_missile->GetFormID());
		a_out.shooterHandle = a_missile->shooterHandle;
		// Only meaningful when the shooter is itself the ship; otherwise the
		// engine handle belongs to the pilot and there is no ship handle to take.
		a_out.firingShipHandle = firingShip == shooter ? a_missile->shooterHandle : 0;
		return true;
	}
}
