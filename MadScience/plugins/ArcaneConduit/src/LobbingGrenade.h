#pragma once

#include "RE/N/NiPoint.h"
#include "RE/T/TESForm.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace RE
{
	class Actor;
	class SpellItem;
	class TESObjectREFR;
}

namespace ARC::LobbingGrenade
{
	// Payload tag, not a delivery. Dual-cast / socket Arc_Behavior_LobbingGrenade
	// so any ranged shot becomes a high-arc, gravity-affected mortar with a
	// fuse. Still the base spell — same mesh, material, and hit/break event.
	// Audio/visual are filters (no grenade_* bank). Unique HAZD is only the
	// container shell when the primary has no projectile of its own
	// (Electric Orb / Mini Twister / Burgeoning / Host of Chains).
	//
	// Overlay (Magma, Flight, Meteorite, gun PMIS): LaunchAngle + ballistic
	// gravity + fuse. Container: throw a plugin round of segmented links
	// around a compressed spell. Hits peel Link_* (Shell_* fallback); the
	// payload stays contained while enough links remain. Release when too
	// few links are left, or when the fuse / proximity / airburst / lifetime
	// dumps like a grenade. Not Host of Chains (ChainCharge latch), not
	// Electric Orb ChargeUnits, not Flail / Horror tendrils.
	// Cluster Bomb / Spirally / Devouring Chaos hang ride the parent.
	// Not Flight Cluster, not Hydra, not a delivery.

	enum class Mode : std::uint8_t
	{
		Impact = 1 << 0,
		Timer = 1 << 1,
		Proximity = 1 << 2,
		Airburst = 1 << 3
	};

	struct Fuse
	{
		bool          armed{ false };
		float         age{ 0.0f };
		float         fuseLeft{ 1.5f };
		float         peakZ{ 0.0f };
		bool          falling{ false };
		std::uint32_t bouncesLeft{ 0 };
		std::uint32_t modes{ 0 };
	};

	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool SpellHasGrenade(RE::SpellItem* a_spell);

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
	[[nodiscard]] bool Detonating();

	[[nodiscard]] float ExtraInstability();
	[[nodiscard]] float ExtraInstabilityFor(const std::vector<RE::SpellItem*>& a_spells);

	[[nodiscard]] bool HasMode(Mode a_mode);

	// True when the primary has no projectile of its own and this tag should
	// throw a container that Fire()s it at detonation. Overlay deliveries
	// (Magma / Flight / …) stay the live shot.
	[[nodiscard]] bool ShouldContainer(RE::SpellItem* a_primary);

	// Raise heading by LaunchAngle. Overlay keeps parent speed; container
	// uses ThrowForce. Arms a_fuse. False if the tag is not live.
	bool Launch(RE::NiPoint3& a_dir, float& a_speed, Fuse& a_fuse, bool a_container);

	// Ballistic gravity, fuse clock, proximity, airburst, instability wobble.
	// True = detonate now.
	[[nodiscard]] bool Tick(
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float&              a_speed,
		float               a_dt,
		Fuse&               a_fuse);

	// World / body hit. True = detonate (bounce consumed or impact fuse).
	[[nodiscard]] bool OnHit(RE::NiPoint3& a_dir, float& a_speed, Fuse& a_fuse);

	[[nodiscard]] bool OwnsGravity(const Fuse& a_fuse);

	// Magma-style floor plane (spawnZ - drop). Overlay bounce uses this.
	[[nodiscard]] float FloorDrop();

	// 1 except while a container shell is detonating. Water / metal / corpses
	// scale the Fire() fatten of Electric / Mini Twister / Burgeoning / Host.
	[[nodiscard]] float EnvPayloadMul();

	void Attach(RE::TESFormID a_id);
	bool SteerLaunch(RE::TESFormID a_id, RE::NiPoint3& a_dir, float& a_speed);
	[[nodiscard]] bool Has(RE::TESFormID a_id);
	[[nodiscard]] bool TickProjectile(
		RE::TESFormID       a_id,
		RE::Actor*          a_caster,
		const RE::NiPoint3& a_pos,
		RE::NiPoint3&       a_dir,
		float&              a_speed,
		float               a_dt);
	[[nodiscard]] bool OnProjectileImpact(RE::TESFormID a_id, RE::NiPoint3& a_dir, float& a_speed);
	void Forget(RE::TESFormID a_id);

	bool Throw(
		RE::Actor*                         a_caster,
		RE::SpellItem*                     a_spell,
		std::uint32_t                      a_projectiles,
		const std::vector<RE::SpellItem*>* a_payloads,
		std::string_view                   a_hint);

	void Announce(const RE::NiPoint3& a_pos, const RE::NiPoint3& a_dir);
	void Burst(const RE::NiPoint3& a_pos);

	// PlaceTrackedHazard callback — container shell only, never overlay.
	void BindMesh(RE::TESObjectREFR* a_ref);

	void Clear();
}
