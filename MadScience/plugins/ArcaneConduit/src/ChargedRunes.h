#pragma once

#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class SpellItem;
}

namespace ARC::ChargedRunes
{
	// Payload tag, not a delivery. Arc_Behavior_ChargedRunes on a branch
	// (dual-cast or socketed) attaches a charging rune to each live shot.
	// Charge accumulates while the projectile / Flight round lives; OnImpact
	// Burst discharges AoE and ArcPath-solves bolts from the glyph to each
	// victim, then leftover hops via SelectTarget (uChainCap / fChainChance).
	// Not in IsDeliverySpell — same class as Stun / Irradiate, but with
	// per-shot state.

	void Init();

	[[nodiscard]] bool SpellHasRunes(RE::SpellItem* a_spell);

	// RAII around one FireBranch. Nested scopes OR together.
	struct CastScope
	{
		explicit CastScope(const std::vector<RE::SpellItem*>& a_spells);
		~CastScope();

		CastScope(const CastScope&) = delete;
		CastScope& operator=(const CastScope&) = delete;

	private:
		bool _runes{ false };
	};

	[[nodiscard]] bool Active();

	// Synthetic FormID for plugin-flown rounds (Flight) that have no TESForm.
	[[nodiscard]] RE::TESFormID AllocId();

	[[nodiscard]] bool Has(RE::TESFormID a_id);

	// Bind a rune to a live projectile FormID or AllocId() synthetic.
	void Attach(RE::TESFormID a_id, const RE::NiPoint3& a_origin, float a_seedCharge = 0.0f);

	void SetPosition(RE::TESFormID a_id, const RE::NiPoint3& a_pos);

	void Update(float a_dt);

	// Burst discharge at a_pos (consumes charge, places HAZD, reports impact).
	void OnImpact(RE::TESFormID a_id, const RE::NiPoint3& a_pos);

	// Extra charge on every live rune inside a_radius (Mini Twister storm).
	// Does not Burst here — Update's AutoFail still owns detonation.
	void FeedStorm(const RE::NiPoint3& a_pos, float a_radius, float a_dt);

	void RemoteDetonate(RE::TESFormID a_id);
	// Retire the flying parent and return distinct micro-rune IDs for up to
	// a_count children. Each child receives 1/N of the original charge,
	// capacity and recharge rate; missing slots dissipate their shares.
	[[nodiscard]] std::vector<RE::TESFormID> OnSplit(RE::TESFormID a_parent, std::uint32_t a_count, const RE::NiPoint3& a_pos);
	// Retire a lost projectile without touching an already planted anchor.
	void Discard(RE::TESFormID a_id);
	// Charge bump on one rune. Position is refreshed.
	void OnPulse(RE::TESFormID a_id, const RE::NiPoint3& a_pos);

	void Clear();
	[[nodiscard]] std::size_t Count();
	// 0–1 of ChargedRunesMaxCharge on the hottest live rune. Audio uses this
	// as a rising low-pass / saturation (still the parent clip).
	[[nodiscard]] float ChargeNorm();
}
