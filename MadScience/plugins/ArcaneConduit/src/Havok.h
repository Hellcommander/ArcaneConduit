#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>

namespace RE
{
    class NiAVObject;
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
	//   - ExtraHavok â†’ bhkWorld* â†’ hknpWorld* (cell gravity / air density)
	//   - Actor/REFR â†’ bhkNPCollisionObject slot → system body array (hknpBodyId)
	//   - hknpBSWorld velocity wrapper (ID 125074, guarded layout and code)
	//   - Motion::Push / Shove / Limp fallback when no world/body
	//   - TESObjectCELL::SetGravityScale / hknpWorld::SetAirDensity (Air/Gravity)
	//
	// What is NOT mapped (stubs return false â€” do not invent):
	//   - Place kinematic box / phantom wall collider (bhkAddBodiesCommand
	//     only inserts already-allocated body ids, it does not mint a box)
	//   - World raycast / ClosestHit from an arbitrary origin
	//   - ApplyHavokImpulse by address (Address Library gap; Papyrus functor only)
	//   - hknpAddConstraintCommand / GravityGun::Step from SPEL
	//
	// Effects that need a "wall" use OBB soft-block + Impulse/Limp, with a
	// HAZD/Construct visual. See docs/HAVOK-SURFACE.md.

	constexpr std::uint32_t kInvalidBodyId = 0xFFFFFFFFu;

    // Direct attachment only. Never recurse into actor or adjacent links.
    bool ContactFrame(void* world, std::uint32_t slot, std::uint32_t& id, RE::NiPoint3& pos, RE::NiPoint3* axes, bool fixedOnly=false);
    bool LinkPosition(void* world, RE::NiAVObject* node, std::uint32_t& id, RE::NiPoint3& position);
    bool Linked(void* world, RE::NiAVObject* node, unsigned a, unsigned b);
    bool SeverLink(void* world, RE::NiAVObject* node, unsigned a, unsigned b);
    bool DriveLink(void* world, RE::NiAVObject* node, std::uint32_t expected, const RE::NiPoint3& velocity);

	void Init();

	// Cell â†’ hknpWorld*. Null when ExtraHavok missing or vtable mismatch.
	[[nodiscard]] void* NPWorld(RE::TESObjectCELL* a_cell);
	[[nodiscard]] void* NPWorldOf(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool  HasWorld(RE::TESObjectCELL* a_cell);

	// REFR 3D â†’ hknpBodyId. Invalid when unloaded or proxy collision.
	[[nodiscard]] std::uint32_t BodyId(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool OwnsBody(RE::TESObjectREFR* ref, std::uint32_t index);
	[[nodiscard]] bool BranchOwnsBody(RE::NiAVObject* root, void* world, std::uint32_t index);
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

	// Queue velocity on a verified BS world with an NP body. No ragdoll.
	// One-shot kicks (biometal pulse thrust, void hops). Does not integrate.
	bool Drive(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_velocity);

	// Unmapped â€” always false. Kept so callers have one seam to upgrade later.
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
