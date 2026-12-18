#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class Actor;
	class BGSKeyword;
	class TESForm;
	class TESObjectREFR;
}

namespace ARC::Anchorage
{
	// Chaos Anchorage is a living star system. Phase is driven by in-game days.
	//   0 Safe      — salvage wrecks, lowest risk
	//   1 Bloom     — rift blossoms, seed harvest
	//   2 Chaos     — high reward, gravity teeth, weather buff
	//   3 Lockdown  — rifts collapsed, harvest blocked, inbound warp refused
	enum class Phase : std::int32_t
	{
		kSafe = 0,
		kBloom = 1,
		kChaos = 2,
		kLockdown = 3,
	};

	inline constexpr std::string_view PhaseName(Phase a_phase) noexcept
	{
		switch (a_phase) {
		case Phase::kBloom:
			return "Bloom";
		case Phase::kChaos:
			return "Chaos";
		case Phase::kLockdown:
			return "Lockdown";
		default:
			return "Safe";
		}
	}

	inline constexpr int kClaimSalvage = 0;
	inline constexpr int kClaimSeed = 1;
	inline constexpr int kClaimGift = 2;
	inline constexpr int kClaimAuction = 3;
	inline constexpr int kClaimChoir = 4;

	void Load();
	void Init();
	void Update(float a_seconds);

	[[nodiscard]] bool  Enabled();
	[[nodiscard]] Phase CurrentPhase();
	[[nodiscard]] float SecondsUntilNextPhase();
	[[nodiscard]] bool  PlayerInSystem();

	// Extra essence refill while in the system during Bloom/Chaos.
	[[nodiscard]] float RegenBonus();

	// Extra misfire percent on crafted-spell ship weapons during Chaos.
	[[nodiscard]] float InstabilityExtra();

	// Lore gate: only Starborn may enter the Chaos system. True when
	// bRequireStarborn=0, the actor has sStarbornKeyword, or holds a perk whose
	// EDID matches sStarbornPerkFilter (same rule as ShipWeaponPowers).
	[[nodiscard]] bool IsStarborn(RE::Actor* a_actor);

	// Inbound warp also requires IsStarborn(player); leaving never does.
	[[nodiscard]] bool  CanRiftWarp();
	[[nodiscard]] float WarpCost();
	bool                TryRiftWarp();  // spends essence; Papyrus MoveTo's the ship
	[[nodiscard]] RE::TESObjectREFR* WarpMarker();

	[[nodiscard]] bool CanClaim(int a_mode);
	bool               ClaimHatchling(int a_mode);
	[[nodiscard]] bool IsClaimed(RE::TESObjectREFR* a_ship);
	[[nodiscard]] RE::BGSKeyword* HullKeyword();

	[[nodiscard]] int   SeedsLeftThisBloom();
	[[nodiscard]] float SeedQuality();
	[[nodiscard]] float Bonding();
	[[nodiscard]] int   AuctionCost();
	[[nodiscard]] int   PlayerCredits();
	[[nodiscard]] bool  CanChoirSing();
	bool                TryChoirSing();
	[[nodiscard]] std::string DescribeHud();
	[[nodiscard]] RE::TESForm* PickSourceItem();

	// System-edge curtain. Mutates dir/speed inside the band; relocates
	// `a_pos` and returns true when the body hits the outer wall (caller
	// should skip its linear step). No-ops when the player is not in-system.
	bool EdgeWarp(
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float&        a_speed,
		float         a_seconds);

	// 0 inside the safe volume, 1 at the outer wall.
	[[nodiscard]] float EdgeIntensity(const RE::NiPoint3& a_pos);

	// Gravity Teeth belt. Mutates dir/speed near the wells; never relocates.
	void TeethWarp(
		RE::NiPoint3& a_pos,
		RE::NiPoint3& a_dir,
		float&        a_speed,
		float         a_seconds);

	// 0 off the belt, 1 in a well. 0 during Safe.
	[[nodiscard]] float TeethIntensity(const RE::NiPoint3& a_pos);
}
