#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class Projectile;
	class SpellItem;
}

namespace ARC::Construct
{
	struct Charge;
}

namespace ARC::Groundburst
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Groundburst
	// so a live shot that strikes terrain or static world geometry converts
	// into an AOE dump at that point and stops travelling. Actor hits do not
	// convert. Extra emitters fatten radius (sqrt), not burst count.
	//
	// MaterialID + leftover Charge ride the dump (HitWorld / AfterBreak /
	// ArcChain / splash). Wildmagic jitters radius; Cluster/Hydra tags
	// satellite pops; Energy Leach siphons; Overheat searing is a Ground Nova.
	// Not Cluster Bomb (parent split), not Nova (INI expanding shell), not
	// Hollow Burst (first hostile pop), not Storm (weather trigger), not Bloom.
	// Meshless — OverlayBurst + field_burst. No groundburst_* bank, no unique HAZD.

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasGroundburst(RE::SpellItem* a_spell);

	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _tag{ false };
	};

	[[nodiscard]] bool Active();
	[[nodiscard]] bool Armed();
	[[nodiscard]] bool Live();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	void Attach(RE::TESFormID a_id);
	[[nodiscard]] bool Has(RE::TESFormID a_id);

	[[nodiscard]] bool ImpactIsTerrain(RE::Projectile* a_proj);

	// Terrain dump. Returns true when the parent shot was converted (caller
	// should cancel travel / skip leftover Burst).
	bool RecordContact(RE::Actor* caster, RE::Projectile* proj, std::uint32_t material, float extent, float energyScale);

	bool TryBurst(
		RE::Actor*               a_caster,
		const RE::NiPoint3&      a_pos,
		Construct::Charge*       a_charge,
		float                    a_energy,
		bool                     a_terrain);

	bool OnProjectileImpact(
		RE::TESFormID  a_id,
		RE::Actor*     a_caster,
		RE::Projectile* a_proj);

	void Clear();
}
