#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class SpellItem;
}

namespace ARC::Twining
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Twining
	// so a live ranged shot launches a linked pair around a shared
	// centerline. Distinct from Arc_Behavior_Spirally (one-shot spin),
	// Arc_Behavior_Spiral (Flight corkscrew), Forking / Splitter / Cluster
	// Bomb / Hydra (split or extra heads). Still the base spell — same mesh,
	// material, and hit/break event. Audio is an XAudio2 filter on that
	// clip, not a twining_* bank. No unique HAZD. Extra emitters fatten
	// radius/rate (√n), never a third strand. Two bodies, one LastCost.

	enum class Mode : std::uint8_t
	{
		Symmetric,
		Asymmetric,
		Converging,
		Diverging,
		Chaotic
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasTwining(RE::SpellItem* a_spell);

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
	[[nodiscard]] Mode LiveMode();
	[[nodiscard]] std::size_t Count();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	// Strand A's slice of one LastCost. B is 1 − ShareA(). Sum is 1.0.
	[[nodiscard]] float ShareA();

	[[nodiscard]] RE::TESFormID AllocId();

	// Link two live synthetic ids. a_fatten is √(extra emitters); radius
	// and rate scale, strand count does not.
	void Bind(
		RE::TESFormID       a_idA,
		RE::TESFormID       a_idB,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir,
		float               a_fatten = 1.0f,
		std::uint32_t       a_gen = 0);

	[[nodiscard]] bool IsLeader(RE::TESFormID a_id);
	[[nodiscard]] std::uint32_t Generation(RE::TESFormID a_id);
	[[nodiscard]] bool CanInherit(RE::TESFormID a_parent);

	// One gen-1 pair from a split volley. No-ops if the parent is already gen 1.
	void Inherit(
		RE::TESFormID       a_parent,
		RE::TESFormID       a_idA,
		RE::TESFormID       a_idB,
		const RE::NiPoint3& a_pos,
		const RE::NiPoint3& a_dir);

	// Flight SplitForking/SplitSplitter read this once per volley.
	void NoteInherit(RE::TESFormID a_parent);
	[[nodiscard]] RE::TESFormID ConsumeInherit();

	// First call this frame (the leader) stores a_center / a_dir and
	// advances phase. The follower copies those. Returns the braid offset
	// so the delivery can set pos = center + offset.
	RE::NiPoint3 Tick(
		RE::TESFormID a_id,
		RE::NiPoint3& a_center,
		RE::NiPoint3& a_dir,
		float         a_dt);

	// Partner collision-share: phase kick so the living strand is off-axis.
	void OnHit(RE::TESFormID a_id, const RE::NiPoint3& a_pos);

	// Widow: radius → 0. Pair drops when both strands are gone.
	void OnLost(RE::TESFormID a_id);

	// Contact damage mul from strand proximity. Not a second LastCost.
	[[nodiscard]] float Resonance(RE::TESFormID a_id);

	void Clear();
}
