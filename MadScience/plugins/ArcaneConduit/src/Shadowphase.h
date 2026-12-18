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

namespace ARC::Shadowphase
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_Shadowphase
	// so a live shot flickers between Phased Out (ghosts geometry and deals
	// no damage) and Phased In (collides, hits, OnHit / OnExpire). Distinct
	// from Piercing (keeps travelling after a hit), Dim Rift (teleport hole),
	// Cloak (caster shroud), and Shadow Vortex (sphere well). Still the base
	// spell — same mesh / MaterialID. Audio is an XAudio2 filter, not a
	// shadowphase_* bank. No unique HAZD.
	//
	// TES wall-pass uses ProcessImpacts + Havok::Drive / SetPosition. Never
	// MissileProjectile::UpdateImpl (EchoIntercept owns that slot).

	enum class Wall : std::uint8_t
	{
		Detonate,
		Ricochet,
		Embed
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasShadowphase(RE::SpellItem* a_spell);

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
	[[nodiscard]] bool RiskMode();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] bool AnyOut();
	[[nodiscard]] bool AnyIn();
	[[nodiscard]] std::size_t Count();

	[[nodiscard]] RE::TESFormID AllocId();
	void Attach(RE::TESFormID a_id);
	[[nodiscard]] bool Has(RE::TESFormID a_id);

	// True when the shot may damage / fire OnHit. Untagged ids return true.
	[[nodiscard]] bool AllowsHit(RE::TESFormID a_id);
	[[nodiscard]] bool AllowsHit(RE::TESFormID a_id, RE::Actor* a_victim);

	[[nodiscard]] bool MayHitAlly(RE::Actor* a_caster, RE::Actor* a_victim);
	[[nodiscard]] float ScaleDamage(RE::Actor* a_caster, RE::Actor* a_victim, float a_damage);

	// Advance the clock. Writes jittered pos/dir when Chaos is live.
	// False when MaxPhaseCount or max Phased-Out travel is spent.
	[[nodiscard]] bool Tick(
		RE::TESFormID a_id,
		float         a_dt,
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float         a_stepped);

	// TES ProcessImpacts: skip destroy, punch through along velocity.
	[[nodiscard]] bool PassImpact(RE::Projectile* a_proj);
	// TES ProcessImpacts: stamp kBounce for WallBehavior=Ricochet while In.
	[[nodiscard]] bool PrepareWall(RE::Projectile* a_proj);
	[[nodiscard]] bool SuppressTriggers(RE::Projectile* a_proj);

	void OnExpire(RE::TESFormID a_id, RE::Actor* a_caster, const RE::NiPoint3& a_pos);

	void Clear();
}
