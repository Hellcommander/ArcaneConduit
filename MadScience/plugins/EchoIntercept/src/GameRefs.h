#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace RE
{
	class Actor;
	class MissileProjectile;
	class Projectile;
	class TESForm;
	class TESObjectREFR;
}

namespace EI::GameRefs
{
	[[nodiscard]] RE::Actor* GetPlayerActor();

	// The spaceship the player is currently piloting, or nullptr when on foot.
	// Never falls back to the player actor: "am I flying" is a real gate here,
	// not a detail to paper over.
	[[nodiscard]] RE::TESObjectREFR* GetPlayerShip();

	// Resolves an engine TESPointerHandle from a live struct. Returns nullptr
	// for stale handles. Never persist this uint32 — use ResolveFormID /
	// Util/RefrSidecar after 4M/8M pointer-handle layouts.
	[[nodiscard]] RE::TESObjectREFR* ResolveHandle(std::uint32_t a_handle);

	[[nodiscard]] RE::TESObjectREFR* ResolveFormID(std::uint32_t a_formID);

	// Form-type checked downcast. Anything that is not a PMIS reference yields
	// nullptr rather than a bogus pointer with a foreign vtable.
	[[nodiscard]] RE::MissileProjectile* AsMissile(RE::TESObjectREFR* a_ref);

	// The ship a shooter is flying, or the shooter itself when it is the ship.
	[[nodiscard]] RE::TESObjectREFR* ShipOf(RE::TESObjectREFR* a_ref);

	[[nodiscard]] bool IsHostileTo(RE::TESObjectREFR* a_shooter, RE::Actor* a_player);

	// True when the projectile's base form Editor ID contains any keyword.
	// An empty keyword list matches everything.
	[[nodiscard]] bool BaseEditorIDMatches(RE::Projectile* a_projectile, const std::vector<std::string>& a_lowerKeywords);

	[[nodiscard]] float DistanceBetween(RE::TESObjectREFR* a_lhs, RE::TESObjectREFR* a_rhs);
}
