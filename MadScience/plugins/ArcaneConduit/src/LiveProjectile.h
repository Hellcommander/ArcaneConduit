#pragma once

#include "Config.h"
#include "NativeSplitGate.h"
#include "RE/N/NiPoint.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class Projectile;
	class SpellItem;
}

namespace ARC::LiveProjectile
{
    // Enqueue only a direct, non-branching child recipe constructed by the Void field.
    bool LaunchSpore(RE::Actor* owner,RE::Actor* target,const RE::NiPoint3& from,std::string_view recipe);
	// Per-instance patches on live Projectile objects (PMIS, PBEA, …).
	//
	// Records.cpp writes BGSProjectileData on the loaded form, which every
	// consumer of that PROJ shares for the session. Modifiers and triggers need
	// the opposite: retag *this shot* -- material (MATT; Skyrim called it MATO),
	// collision layer (COLL → COL_LAYER), damage AV / MGEF, instance damage /
	// speed / range -- without retuning Arc_Proj_* for every other reference.
	//
	// The instance has no ActorValueInfo* slot of its own. Extra AV damage is
	// applied to the collidee from a sidecar when ProcessImpacts runs. The
	// Havok collision object is not touched.

	// Vtable hooks on IsGrenadeProjectile (0x131), ProcessImpacts (0x13B),
	// and InitializeImpl (0x155). Deliberately not UpdateImpl (0x13A):
	// EchoIntercept already owns that slot on MissileProjectile.
	void Install();

	// Sticky loadout patch. Applied to matching Conduit shots that are not
	// claimed by Queue. Empty clears the sticky state. Kept armed from the
	// live compile so a gun projectile that InitializeImpl'd before Cast()
	// still picks the patch up on first sight / on impact. This is the Echoes
	// of Mystralia compile (form + adjacency). Magi-Tech modifiers stack onto
	// that base at strength; they do not replace it. Magi-Tech launcher shells
	// skip this and use MagiTechRuntime::LoadoutPatch() instead.
	void Arm(const ShotPatchDef& a_patch);

	// Next a_shots matching instances consume this patch instead of the sticky
	// one. Used for trigger-branch CastSpell shots that spawn after FireBranch.
	void Queue(const ShotPatchDef& a_patch, std::uint32_t a_shots);

	// Writes instance fields and records the sidecar. Never writes the PROJ
	// record. Safe to call more than once on the same object.
	void Apply(RE::Projectile* a_proj, const ShotPatchDef& a_patch);

	// Drops the sticky patch, the queue, and every sidecar. For a data load.
	void Clear();

	// Drops queued (not sticky, not live) patches so a new Cast cannot inherit
	// a previous trigger branch's leftover shots.
	void ClearQueue();

	// Re-arms from the live (or fused) compile. Call from the physics tick so
	// the sticky patch is in place before the gun projectile InitializeImpl's.
	void SyncLoadout();

	// Multi / wide shots: count in the current volley so packing can fit the
	// bore. Call from FireBranch (adapted compile) or SyncLoadout (gun fire).
	void SetVolley(std::uint32_t a_count);

	// Grows packed gun PROJs to full scale / fan as they leave the barrel.
	void Update(float a_seconds);

	// Native projectiles expose speed and instance scale, not physical mass.
	// Mass/radius are estimated from the configured unit-scale Flight round.
	struct NativeSplitState
	{
		float mass{};
		float speed{}; // legacy Flight units/s
		float radius{}; // legacy Flight units
		float temperatureC{};
		bool tracked{ false };
	};
	[[nodiscard]] NativeSplitState SplitState(std::uint32_t a_id);
	[[nodiscard]] NativeSplit::Ledger::Reservation ReserveNativeSplit(std::uint32_t a_id, RE::Projectile* a_proj = nullptr);
	[[nodiscard]] bool NativeSplitConsumed(std::uint32_t a_id);

	// Plain spells ride the Conduit's own round, Skyrim-style: the spells are
	// applied to the first actor that round hits, and a miss is a miss. Binds
	// to the player's Conduit shot that left the barrel in the last half second
	// (the trigger pull is seen a tick after the shot spawns), or failing that
	// to the next one within half a second. False when there is no round to
	// carry them (the caller then falls back to applying on a picked target).
	// An engaged result means this recipe owns its delivery, even on a miss.
	void CosmicSelf(RE::Actor* caster, RE::SpellItem* spell);
    [[nodiscard]] std::optional<bool> CastWithTraits(RE::Actor* caster, RE::SpellItem* spell);
	[[nodiscard]] std::optional<bool> FireVolley(const std::vector<RE::SpellItem*>& spells, RE::Actor* caster,
		std::uint32_t emitters, const ShotPatchDef& shot);
	void FireLeftCrystal(std::uint32_t weaponID);
    void ReleaseFilaments(RE::Actor* player,std::uint32_t id,bool left);
    void CrystalLayers(const std::vector<RE::SpellItem*>& spells, std::string_view material, std::string_view school);
    bool CarryOnBolt(const std::vector<RE::SpellItem*>& a_spells, RE::Actor* a_caster, unsigned chainEmitters = 0);

	// The round record takes the docked plain spell's model and flight now (charge start),
	// so a round that spawns before its cast is registered already looks right.
	void PrimeRound();

	// Live sidecars currently tracked.
	[[nodiscard]] std::size_t Count();

	// Prefix-gated Conduit shot from the player or an NPC caster.
	[[nodiscard]] bool Ours(RE::Projectile* a_proj);

	// Branch-local speed / damage tune from the compiled ShotPatch. Armed for
	// the duration of FireBranch so plugin deliveries (Flight, Magma, Meteor…)
	// can slow a shot and keep hit energy honest via mass compensation.
	struct TuneScope
	{
		explicit TuneScope(const ShotPatchDef& a_patch);
		~TuneScope();

		TuneScope(const TuneScope&) = delete;
		TuneScope& operator=(const TuneScope&) = delete;
	};

	[[nodiscard]] float TuneSpeedMult();
	[[nodiscard]] float TuneDamageMult();
	// End-of-life size mult from the armed ShotPatch (1 = none).
	[[nodiscard]] float TuneLifeScale();
	// Granted bounce count from ShotPatch bounceAdd (−1 = none).
	[[nodiscard]] std::int32_t TuneBounceAdd();
	// Shove multiplier on bounce contacts (0 = none).
	[[nodiscard]] float TuneKnockBounce();
	// Mild Seeking blend from ShotPatch homingBlend (0 = none).
	[[nodiscard]] float TuneHomingBlend();
	// Conditional bounce hops (Static mark) from ShotPatch condBounce (0 = none).
	[[nodiscard]] std::int32_t TuneCondBounce();
	// Hollow Burst fraction from ShotPatch (−1 = none).
	[[nodiscard]] float TuneHollowBurstFrac();
	// Sticky loadout homingBlend, or TuneScope if nested in FireBranch.
	[[nodiscard]] float ArmedHomingBlend();

	// Apply armed tune to a kinetic body: speed *= speedMult; mass scaled so
	// ½mv² rises by damageMult (+damage / −speed tradeoff).
	void ApplyKineticTune(float& a_speed, float& a_mass);
}
