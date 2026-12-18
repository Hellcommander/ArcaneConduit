#pragma once

// Starfield 1.16.244 addresses used by FriendlyFire, all found in our own
// reverse engineering of Starfield.exe (dumps: tools/re/out/ff-*.txt).
// Every hook site is byte-checked before it is written; on any other build the
// module leaves the game alone.

#include "RE/A/Actor.h"
#include "RE/T/TESObjectREFR.h"

#include <cstdint>

namespace FFR::Game
{
	// --- functions ---------------------------------------------------------
	// CombatGroup: does the group hold this actor as a combat target? (group, actor)
	inline constexpr std::uintptr_t kGroupIsTarget = 0x1B99930;
	// Actor::IsHostileToActor (this, other)
	inline constexpr std::uintptr_t kIsHostileToActor = 0x191FCA0;
	// Victim's reaction to a hit: friend/ally hit counting, start combat. (victim, attacker, weaponInfo*, extra)
	inline constexpr std::uintptr_t kHitReaction = 0x197CE10;
	// CombatProjectileAimController line-of-fire test. 1 = clear shot.
	//   (ctl, shooterInfo* (+8 = shooter actor), target REFR*, muzzle*, aimPoint*, shooterPos*, outHit*)
	inline constexpr std::uintptr_t kAimLineOfFire = 0x1B698B0;

	// --- hook sites ----------------------------------------------------------
	// Projectile impact: `call qword ptr [rax+0xB08]` = shooter->MayHitInCombat(target).
	inline constexpr std::uintptr_t kSiteProjectileGate = 0x1B4686A;
	// Melee hit: `call kGroupIsTarget` (rcx group, rdx victim, r15 attacker).
	inline constexpr std::uintptr_t kSiteMeleeGate = 0x197F391;
	// Hit handler and magic/other path calling kHitReaction.
	inline constexpr std::uintptr_t kSiteReaction[] = { 0x198245D, 0x18C7DF7 };
	// Aim controller callers of kAimLineOfFire.
	inline constexpr std::uintptr_t kSiteLineOfFire[] = { 0x1B68835, 0x1B69537, 0x1B69842 };

	// --- game settings (value at +8) -------------------------------------
	inline constexpr std::uintptr_t kSetFriendHitTimer = 0x5ED8FE0;          // float
	inline constexpr std::uintptr_t kSetFriendHitCombat = 0x5ED9020;         // int
	inline constexpr std::uintptr_t kSetFriendHitNonCombat = 0x5ED9040;
	inline constexpr std::uintptr_t kSetAllyHitCombat = 0x5ED9060;
	inline constexpr std::uintptr_t kSetAllyHitNonCombat = 0x5ED9080;

	// --- vtable slots (byte offsets in the primary Actor vtable) -------------
	inline constexpr std::size_t kVSlotCombatGroup = 0xAF8;
	inline constexpr std::size_t kVSlotMayHitInCombat = 0xB08;
	inline constexpr std::size_t kVSlotIsInCombat = 0xB58;

	// --- keywords (Starfield.esm) ----------------------------------------
	inline constexpr std::uint32_t kKwWeaponTypeShotgun = 0x226454;
	inline constexpr std::uint32_t kKwWeaponTypeExplosive = 0x4C922;
	inline constexpr std::uint32_t kKwAnimGrenade = 0x12345;

	[[nodiscard]] std::uintptr_t Base();  // 0 when this is not 1.16.244

	[[nodiscard]] inline bool IsActor(const RE::TESObjectREFR* a_ref)
	{
		return a_ref && *reinterpret_cast<const std::uint8_t*>(reinterpret_cast<std::uintptr_t>(a_ref) + 0x2E) == 0x4B;
	}

	[[nodiscard]] inline bool IsPlayerTeammate(const RE::Actor* a_actor)
	{
		// Actor bool flags at +0x208, bit 26 (the game tests it the same way).
		return a_actor && ((*reinterpret_cast<const std::uint32_t*>(reinterpret_cast<std::uintptr_t>(a_actor) + 0x208) >> 26) & 1) != 0;
	}

	template <class R, class... A>
	[[nodiscard]] inline R VCall(const void* a_obj, std::size_t a_slot, A... a_args)
	{
		const auto vtbl = *reinterpret_cast<const std::uintptr_t*>(a_obj);
		using Fn = R (*)(const void*, A...);
		return reinterpret_cast<Fn>(*reinterpret_cast<const std::uintptr_t*>(vtbl + a_slot))(a_obj, a_args...);
	}

	[[nodiscard]] inline void* CombatGroup(const RE::Actor* a_actor) { return VCall<void*>(a_actor, kVSlotCombatGroup); }
	[[nodiscard]] inline bool  InCombat(const RE::Actor* a_actor) { return VCall<bool>(a_actor, kVSlotIsInCombat); }

	[[nodiscard]] bool GroupIsTarget(void* a_group, const RE::Actor* a_actor);
	[[nodiscard]] bool IsHostile(const RE::Actor* a_self, const RE::Actor* a_other);
	[[nodiscard]] int   IntSetting(std::uintptr_t a_rva);
	[[nodiscard]] float FloatSetting(std::uintptr_t a_rva);
}
