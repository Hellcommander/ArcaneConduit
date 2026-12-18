#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::Frostwall
{
	// Frostwall Impact — base Cryonics conjuration.
	//
	// Lobbed seed → ground impact fabricates a vertical frost wall.
	// Collision is a PlaceAtMe STAT (sCollisionObject) with authored box
	// collision, posed via Papyrus SetPosition/SetAngle/SetScale. HAZD is
	// the growth overlay. Soft OBB + Havok::Impulse stays as fallback when
	// the STAT is missing. Shatter deletes the STAT and emits shard bolts.
	// MaterialID defaults to Cryo Slush; Construct::LastMaterial overrides.
	//
	// Claim: Arc_Behavior_Frostwall and/or Editor ID Arc_Spell_Frostwall.
	// CK: KYWD + SPEL + STAT Arc_STAT_Frostwall. Hijack via [Frostwall]
	// sEditorID for testing.

	void BindMesh(RE::TESObjectREFR* a_ref);

	bool Fire(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles = 1,
		const std::vector<RE::SpellItem*>* a_payloads = nullptr,
		const RE::NiPoint3*                a_origin = nullptr);

	[[nodiscard]] bool LastImpact(RE::NiPoint3& a_out);

	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	void Collapse();
	void Clear();
}
