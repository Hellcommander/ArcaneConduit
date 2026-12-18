#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::PhantomStrike
{
	// PHASE CRASH. Crash damage on a living hostile teleports the caster to
	// the far flank (mirror across the target), then fires one empowered
	// mantle shot that ignores weapon cooldown. Not Warp Strike (shot wrap),
	// not Displacement (Void Slice teleport-cut), not DimRift.
	//
	// Invalid flanks try ±15/30/60°, then a short dash. One resolve at a
	// time. No HUD, no aim-lock freeze, no command wheel.
	//
	// Organ corruption is folded in at trigger time (no extra identity):
	// Fractured = two empowered shots, Parasitic = hull leech, Chaotic =
	// shuffled / nearby flank, Void-Touched = void-phase on that shot.

	inline constexpr std::uint32_t kFractured = 1u;
	inline constexpr std::uint32_t kParasitic = 2u;
	inline constexpr std::uint32_t kChaotic = 4u;
	inline constexpr std::uint32_t kVoid = 8u;

	using HasFn = bool (*)(RE::TESObjectREFR* a_ship);
	using MutFn = std::uint32_t (*)(RE::TESObjectREFR* a_ship);
	using FireFn = void (*)(
		RE::TESObjectREFR* a_ship,
		RE::TESObjectREFR* a_target,
		float              a_damageMul,
		bool               a_voidPhase,
		std::uint32_t      a_shots);
	using LeechFn = void (*)(RE::TESObjectREFR* a_ship, float a_amount);

	void SetHas(HasFn a_fn);
	void SetMut(MutFn a_fn);
	void SetFire(FireFn a_fn);
	void SetLeech(LeechFn a_fn);

	[[nodiscard]] bool Equipped(RE::TESObjectREFR* a_ref);
	[[nodiscard]] float CrashDealtMul(RE::TESObjectREFR* a_ref);
	[[nodiscard]] float CrashResist(RE::TESObjectREFR* a_ref);

	// Thrown-body slam (Kinetics). Blame is the caster credited with the ram.
	void OnCrash(RE::Actor* a_attacker, RE::Actor* a_target, float a_damage);

	// Ship ram: proximity + sudden slowdown vs last hostile.
	// a_equipped / a_mut are passed from ShipEntity (g_mutex already held).
	void TickRam(
		RE::TESObjectREFR* a_ship,
		RE::TESObjectREFR* a_hostile,
		float              a_seconds,
		bool               a_equipped,
		std::uint32_t     a_mut);

	void Update(float a_seconds);
	void Clear();
}
