#pragma once

namespace RE
{
	class MissileProjectile;
	class TESObjectREFR;
}

namespace EI
{
	struct InterceptConfig;
	struct ResolvedForms;
	struct ThreatInfo;

	namespace OrbSpawner
	{
		// Conjures one orb against a qualified threat. Returns true when the
		// cast was dispatched and the star-power cost was paid.
		//
		// The orb reference is not returned: Spell.RemoteCast is asynchronous,
		// so the orb shows up on a later frame and identifies itself by base
		// projectile form when it first ticks.
		bool Conjure(
			const InterceptConfig& a_cfg,
			const ResolvedForms&   a_forms,
			const ThreatInfo&      a_threat,
			RE::MissileProjectile* a_missile,
			RE::TESObjectREFR*     a_playerShip);
	}
}
