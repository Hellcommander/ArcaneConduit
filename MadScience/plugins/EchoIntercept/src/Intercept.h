#pragma once

namespace RE
{
	class MissileProjectile;
}

namespace EI::Intercept
{
	// Called once per missile projectile per frame, from the vtable hook on
	// MissileProjectile::UpdateImpl, after the engine's own update has run.
	//
	// The projectile is either one of our orbs or a potential threat; both
	// branches work purely from the reference the engine just handed us.
	void OnMissileTick(RE::MissileProjectile* a_missile);

	void Reset();
}
