#pragma once

#include <cstdint>

namespace RE
{
	class MissileProjectile;
	class TESObjectREFR;
}

namespace EI
{
	struct InterceptConfig;

	struct ThreatInfo
	{
		std::uint32_t missileFormID{ 0 };
		std::uint32_t shooterHandle{ 0 };
		std::uint32_t firingShipHandle{ 0 };
	};

	namespace ThreatScan
	{
		// Decides whether one missile — the one currently being updated by the
		// engine — is a hostile threat to the player's ship.
		//
		// There is no global projectile sweep any more. Every missile evaluates
		// itself during its own update tick, which removes the need for a
		// projectile-manager singleton and guarantees the pointer is live.
		[[nodiscard]] bool Qualify(
			RE::MissileProjectile* a_missile,
			RE::TESObjectREFR*     a_playerShip,
			const InterceptConfig& a_cfg,
			ThreatInfo&            a_out);
	}
}
