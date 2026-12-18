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

namespace ARC::Piercing
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Piercing
	// so hits do not stop the shot: it pays energy, may ignore armor, and
	// keeps travelling. Distinct from Flight/Saw Arc_Behavior_Pierce (a
	// contact shape on those modules). Still the base spell — same mesh,
	// material, and hit/break event. Audio is an XAudio2 filter on that
	// clip, not a piercing_* bank.

	enum class Medium : std::uint8_t
	{
		Soft,
		Armored,
		Wood,
		Stone,
		Metal
	};

	enum class After : std::uint8_t
	{
		Stop,
		Continue,
		Ricochet
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasPiercing(RE::SpellItem* a_spell);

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

	[[nodiscard]] bool RiskMode();
	[[nodiscard]] bool MayHitAlly(RE::Actor* a_caster, RE::Actor* a_victim);
	[[nodiscard]] float FriendlyScale(RE::Actor* a_caster, RE::Actor* a_victim);

	[[nodiscard]] std::uint32_t MultiHitCap();
	[[nodiscard]] float         EnergyRetention();
	[[nodiscard]] float         ArmorIgnore();
	[[nodiscard]] float         DepthUnits();

	[[nodiscard]] Medium Classify(RE::Actor* a_victim);
	[[nodiscard]] float  ScaleDamage(RE::Actor* a_caster, RE::Actor* a_victim, float a_damage);

	// Energy tax + continue/ricochet/stop. Increments a_hitsUsed.
	// Pushes a_pos along a_dir by PenetrationDepth when the shot lives.
	// No unique audio — parent hit event is already playing (filter tints it).
	[[nodiscard]] After ConsumeHit(
		RE::Actor*          a_caster,
		RE::Actor*          a_victim,
		std::uint32_t&      a_hitsUsed,
		float&              a_speed,
		float*              a_potential,
		RE::NiPoint3&       a_pos,
		const RE::NiPoint3& a_dir);

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);

	void Attach(RE::TESFormID a_id);
	[[nodiscard]] bool Has(RE::TESFormID a_id);
	void OnProjectileImpact(RE::TESFormID a_id, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);

	void Clear();
}
