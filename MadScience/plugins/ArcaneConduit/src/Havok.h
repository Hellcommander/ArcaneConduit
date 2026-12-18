#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
	class Actor;
	class TESObjectCELL;
	class TESObjectREFR;
}

namespace ARC::Havok
{
	// Shared Havok NP surface for Conduit effects (Frostwall, ArcPath shove,
	// freeze pulses, debris lift).
	//
	// What is mapped and callable today:
	//   - ExtraHavok → bhkWorld* → hknpWorld* (cell gravity / air density)
	//   - Actor/REFR → bhkNPCollisionObject::bodyId (hknpBodyId)
	//   - hknpWorld::SetBodyLinearVelocity (unique signature; Address Library
	//     ID 160855 is a fallback when versionlib for this exe is present)
	//   - Motion::Push / Shove / Limp fallback when no world/body
	//   - TESObjectCELL::SetGravityScale / hknpWorld::SetAirDensity (Air/Gravity)
	//
	// What is NOT mapped (stubs return false — do not invent):
	//   - Place kinematic box / phantom wall collider (bhkAddBodiesCommand
	//     only inserts already-allocated body ids, it does not mint a box)
	//   - World raycast / ClosestHit from an arbitrary origin
	//   - ApplyHavokImpulse by address (Address Library gap; Papyrus functor only)
	//   - hknpAddConstraintCommand / GravityGun::Step from SPEL
	//
	// Effects that need a "wall" use OBB soft-block + Impulse/Limp, with a
	// HAZD/Construct visual. See docs/HAVOK-SURFACE.md.

	constexpr std::uint32_t kInvalidBodyId = 0xFFFFFFFFu;

	void Init();

	// Cell → hknpWorld*. Null when ExtraHavok missing or vtable mismatch.
	[[nodiscard]] void* NPWorld(RE::TESObjectCELL* a_cell);
	[[nodiscard]] void* NPWorldOf(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool  HasWorld(RE::TESObjectCELL* a_cell);

	// REFR 3D → hknpBodyId. Invalid when unloaded or proxy collision.
	[[nodiscard]] std::uint32_t BodyId(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool          HasBody(RE::TESObjectREFR* a_ref);

	// Drive motion. When HasBody and a_limpFirst, ragdoll then push so the
	// animation graph stops fighting the carry (same lesson as tether shove).
	bool Impulse(RE::Actor* a_victim, const RE::NiPoint3& a_velocity, bool a_limpFirst = true);
	bool Shove(
		RE::TESObjectREFR*  a_from,
		RE::Actor*          a_victim,
		float               a_force,
		bool                a_limpFirst = true);
	bool Lift(RE::Actor* a_victim, float a_upSpeed);

	// SetBodyLinearVelocity on any REFR with an NP body. No ragdoll.
	// One-shot kicks (biometal pulse thrust, void hops). Does not integrate.
	bool Drive(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_velocity);

	// Unmapped — always false. Kept so callers have one seam to upgrade later.
	bool PlaceKinematicBox(
		RE::TESObjectREFR*  a_anchor,
		const RE::NiPoint3& a_center,
		const RE::NiPoint3& a_halfExtents,
		const RE::NiPoint3& a_forward);
	bool ClosestHit(
		RE::TESObjectREFR*  a_from,
		const RE::NiPoint3& a_origin,
		const RE::NiPoint3& a_dir,
		float               a_maxDist,
		RE::NiPoint3&       a_hitOut,
		std::uint32_t&      a_bodyOut);
}
