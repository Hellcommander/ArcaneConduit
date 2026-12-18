#pragma once

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::Apotheosis
{
	// MANTLE PEAK. Equipped: −max hull / −max shields (INI). Toggle (default G)
	// spends aether to Phase: no crash/impulse with enemies, targets, and small
	// debris; overlaps instead. Docking, landed, interiors, and large station
	// geometry stay solid. Not DualCast (construct Recall stays on fusion).
	// Havok has no mapped collision-mask switch — pass-through is Drive restore
	// plus ignored plugin crash/impulse. No HUD.

	using HasFn = bool (*)(RE::TESObjectREFR* a_ship);
	using SpendFn = float (*)(RE::TESObjectREFR* a_ship, float a_amount);
	using AetherFn = float (*)(RE::TESObjectREFR* a_ship);

	void SetHas(HasFn a_fn);
	void SetSpend(SpendFn a_fn);
	void SetAether(AetherFn a_fn);

	[[nodiscard]] bool Equipped() noexcept;
	[[nodiscard]] bool Phased() noexcept;
	[[nodiscard]] bool Phased(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool Ignores(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool Ignores(RE::Actor* a_actor);
	[[nodiscard]] float Penalty() noexcept;
	[[nodiscard]] float DefenseMul(RE::TESObjectREFR* a_ref);

	void Update(float a_seconds);
	void Clear();
}
