#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
}

namespace ARC::Seeking
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Seeking
	// so any ranged shot acquires a hostile and corrects heading under a
	// true angular cap. Distinct from Flight/Saw Arc_Behavior_Homing (a
	// travel *shape* on those modules). Still the base spell — same mesh,
	// material, and hit/break event. Audio is an XAudio2 filter on that
	// clip, not a seeking_* bank. No unique HAZD.

	enum class Mode : std::uint8_t
	{
		Soft,
		Hard,
		Predictive,
		Chain
	};

	enum class Priority : std::uint8_t
	{
		Closest,
		Wounded,
		Threat
	};

	struct Guidance
	{
		RE::TESFormID              lock{ 0 };
		float                      lockLeft{ 0.0f };
		std::uint32_t              hops{ 0 };
		bool                       pulsed{ false };
		bool                       haveLast{ false };
		RE::NiPoint3               lastPos{};
		std::vector<RE::TESFormID> immune;
		// 1 = full Seeking turn. 0.30 = Volt Latch mild blend. 0 = resolve
		// at Tick (ArmedHomingBlend, else full).
		float                      turnMul{ 0.0f };
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasSeeking(RE::SpellItem* a_spell);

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
	// Keyword Seeking *or* a ShotPatch homingBlend on the armed loadout.
	// Spawn-time only — do not use as a mid-flight gate.
	[[nodiscard]] bool Wanted();
	// 1 when keyword Seeking is in CastScope; otherwise the armed blend.
	[[nodiscard]] float TurnMulNow();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] Mode     ConfigMode();
	[[nodiscard]] Priority ConfigPriority();

	// Steer a_dir toward a locked hostile. True if heading changed.
	// Drains a_arcane first, then Essence. Drops the lock if the bill fails.
	[[nodiscard]] bool Tick(
		RE::Actor*    a_caster,
		RE::NiPoint3  a_pos,
		RE::NiPoint3& a_dir,
		float         a_speed,
		float         a_dt,
		Guidance&     a_state,
		float*        a_arcane);

	// Chain mode: drop lock, count a hop, ignore the victim next acquire.
	void OnHit(Guidance& a_state, RE::Actor* a_victim);

	// Bounce / shatter children: keep hop/immune history, drop the lock so
	// the next Tick acquires in the new heading. Not a Chain hop.
	void Relock(Guidance& a_state);

	// Copy hop/immune onto a fragment; do not copy the parent's live lock.
	void Inherit(Guidance& a_child, const Guidance& a_parent);

	[[nodiscard]] RE::Actor* LockActor(const Guidance& a_state);

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);
	void Snap(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);

	void Attach(RE::TESFormID a_id, float a_turnMul = 0.0f);
	[[nodiscard]] bool Has(RE::TESFormID a_id);
	void OnProjectileImpact(RE::TESFormID a_id, RE::Actor* a_victim);

	void Clear();
}
