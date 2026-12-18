#pragma once

namespace RE
{
	class MissileProjectile;
}

namespace EI
{
	struct InterceptConfig;

	namespace Homing
	{
		// Steers an orb toward its assigned missile. Runs after the engine's own
		// update for that frame, so this value is what the next integration step
		// actually uses.
		void Steer(RE::MissileProjectile* a_orb, RE::MissileProjectile* a_missile, const InterceptConfig& a_cfg);
	}
}
