#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectCELL;
}

namespace ARC::WorldRay
{
	// World raycast through the game's hknpBSWorld::CastRay wrapper, ported
	// from the Climb plugin (plugins/Climb/src/Probe.cpp, same RE notes):
	// rva 0x232F460 on 1.16.244, byte- and RTTI-checked at Init, every call
	// SEH-guarded (a fault turns the ray off for the session).
	//
	// Query (0x70) and closest-hit collector (0xA0) layouts come from the
	// gravity gun's pick (rva 0x30A4B60). Which of the collector's two hit
	// readings is right (position field or fraction along the ray) was not
	// verified in game when this was ported; the first hits are logged with
	// both so a run can settle it.
	struct Hit
	{
		bool          hit{ false };
		RE::NiPoint3  point{};
		RE::NiPoint3  normal{};
		float         distance{ 0.0f };
		std::uint32_t body{ 0xFFFFFF };
		bool          queried{};  // Valid hit or confirmed zero-hit collector. False on failure.
	};

	bool Init();

	// The hknpWorld of a cell, picked the way the engine does (callers of ExtraHavok
	// GetWorld, rva 0x5105C0): interior (cell+0x48 bit 1) -> ExtraHavok in the cell's
	// extra list (*(cell+0x50)) -> bhkWorld -> +0x50; exterior -> *(base+0x61DF6E8) -> +0x50.
	// Lock-free, SEH-guarded, vtable-checked; nullptr when anything does not fit.
	// Havok::NPWorld uses it (the old walk skipped the interior check and crashed).
	[[nodiscard]] void* CellWorld(const RE::TESObjectCELL* a_cell, bool* a_interior = nullptr);
	[[nodiscard]] bool Ready();
	[[nodiscard]] bool WorldLoaded();

	// Ray from a_from to a_to (game coordinates, metres), cast in the caster's cell
	// physics world (interior: the cell's ExtraHavok world; exterior: the exterior
	// global), like the engine does. Proven indoors 2026-12-07 (QASmoke); exteriors
	// untested. The game's own CastRay wrapper casts in a different, empty world
	// indoors, which is why the Climb port first never hit.
	[[nodiscard]] Hit Cast(const RE::NiPoint3& a_from, const RE::NiPoint3& a_to);
	[[nodiscard]] Hit CastFor(RE::Actor* caster, const RE::NiPoint3& from, const RE::NiPoint3& to);

	// Tries the three cast routes (game wrapper, the actor's cell world, the global world) with
	// rays straight down and keeps the first that hits. Logged. Runs once.
	void SelfTest(RE::Actor* a_actor);

	// Where a_actor is aiming (camera look in first person / iron sights, else
	// the actor's facing from eye height), up to a_maxUnits metres. False when the
	// ray is off or nothing was hit.
	[[nodiscard]] bool AimPoint(RE::Actor* a_actor, float a_maxUnits, RE::NiPoint3& a_out);
}
