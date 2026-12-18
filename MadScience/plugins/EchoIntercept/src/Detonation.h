#pragma once

namespace RE
{
	class MissileProjectile;
}

namespace EI
{
	struct InterceptConfig;

	namespace Detonation
	{
		// Pops the missile when the orb is inside InterceptRadius.
		// Returns true when the intercept resolved this tick.
		bool TryResolve(RE::MissileProjectile* a_orb, RE::MissileProjectile* a_missile, const InterceptConfig& a_cfg);

		// Removes an orb that timed out or lost its target, without an explosion.
		void ExpireOrb(RE::MissileProjectile* a_orb);
	}
}
