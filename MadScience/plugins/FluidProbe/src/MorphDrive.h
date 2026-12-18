#pragma once

#include "RE/B/BSFixedString.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace RE
{
	class TESObjectREFR;
}

namespace FLP::Morph
{
	// Temporary mesh swell / compress driven by a 0..1 fill value. Only nodes
	// with morph labels move: expand= / swell= / FLP_Expand / Expand_ / MAG
	// liner, or compress= / shrink= / deform= / FLP_Compress / Compress_.
	// Untagged children stay at authored rest — including magic-effect art
	// parented under the target. axis=x|y|z grows or squashes that local axis;
	// omit for uniform. Same node can carry both expand= and compress=.
	//
	// MorphTo on an actor (player / NPC) SetScale's the capsule when the
	// fill is a whole-body shrink/grow. Per-mesh swell (MAG, one plate)
	// scales that node and its collision_* / bhk body with it. Hide/swap
	// collapses that mesh's collision. Split / Detach reparents matching
	// collision_* (sibling collision_Hull_03 next to Hull_03, col_*, bhk,
	// or a Collision/ folder) under the piece so Havok stays bound to that
	// body. collide=1 forces REFR SetScale; collide=0 is visual-only.
	// Projectiles stay with LiveProjectile unless collide=1.
	//
	// This is the live stand-in for a morph.dat weight until we can drive
	// BSMorphDB from the plugin. Same Papyrus face either way.

	void Start();
	void HandleSFSEMessage(std::uint32_t a_type, void* a_data);
	void Tick();

	void SetFill(RE::TESObjectREFR* a_ref, float a_fill);
	void MorphTo(RE::TESObjectREFR* a_ref, float a_fill, float a_seconds);
	float AddFill(RE::TESObjectREFR* a_ref, float a_delta);
	void SetSwellLimit(RE::TESObjectREFR* a_ref, float a_swell);
	void SetShrinkLimit(RE::TESObjectREFR* a_ref, float a_shrink);
	[[nodiscard]] float GetFill(RE::TESObjectREFR* a_ref);
	// Reapply existing fill after a scene rebuild without restarting the transition.
	void ReapplyFill(RE::TESObjectREFR* a_ref);
	[[nodiscard]] float React(RE::TESObjectREFR* a_ref, std::uint32_t a_matA, std::uint32_t a_matB);
	// Swell every loaded segmented / already-tracked morph ref whose 3D is
	// within afRadius of the world point. Dual-reagent grenades use this so
	// a floor blast still hits tagged MAG / hull, not only the MGEF target.
	// aiSkipFormID is omitted (the direct hit already React'd). Never BreakRef.
	std::int32_t ReactRadius(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_matA,
		std::uint32_t a_matB,
		float         a_morphSeconds,
		std::uint32_t a_skipFormID = 0);
	// Incoming reagent vs each nearby mesh's authored mat= tag (flesh if
	// actor with no tag, metal if world prop). Mod extras participate via
	// Catalog. Same ReactionDelta table as flasks.
	std::int32_t ReactIncoming(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		std::uint32_t a_incoming,
		float         a_morphSeconds,
		std::uint32_t a_skipFormID = 0);
	[[nodiscard]] std::uint32_t MeshMaterial(RE::TESObjectREFR* a_ref);
	// mat= on a tagged segment, or nullopt when the mesh has no authored material.
	[[nodiscard]] std::optional<std::uint32_t> AuthoredMaterial(RE::TESObjectREFR* a_ref);
	void Clear(RE::TESObjectREFR* a_ref);
	// Live projectiles are not found by TESForm::LookupByID. A caller that
	// drives a round's parts pins it while it flies (so Tick and the radius
	// reactions keep its state), then ForgetRef's it when the round ends:
	// fill, rest pose, part HP, segment records and overlay are dropped
	// (the engine reuses the form ID); detached pieces stay in the world.
	void PinRef(RE::TESObjectREFR* a_ref);
	// Broken parts of a quiet ref spill no liquid (no splash, no drip). Cleared by ForgetRef.
	void SetQuiet(RE::TESObjectREFR* a_ref, bool a_quiet);
	void ForgetRef(RE::TESObjectREFR* a_ref);
	// Split tagged child meshes off the parent. Matching collision_* rides
	// the piece. They stay in the world until lifetime expires or
	// RemoveDetached. Returns how many pieces split.
	std::int32_t Detach(RE::TESObjectREFR* a_ref);
	void RemoveDetached(RE::TESObjectREFR* a_ref);
	[[nodiscard]] std::int32_t DetachedCount(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool Ready() noexcept;

	// Authored tile / segment destruction. Pre-segment the NIF; no runtime
	// fracture. Child nodes tagged hp= / mat= / break= / FLP_Tile hold
	// per-segment HP. Hide/detach takes that tile's collision_* with it.
	// BreakRef disables the whole reference when the wall is one convex.
	[[nodiscard]] std::int32_t SegmentCount(RE::TESObjectREFR* a_ref);
	[[nodiscard]] RE::BSFixedString SegmentName(RE::TESObjectREFR* a_ref, std::int32_t a_index);
	[[nodiscard]] float GetHP(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	void SetHP(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_hp);
	float Damage(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_damage);
	std::int32_t DamageAt(RE::TESObjectREFR* a_ref, float a_x, float a_y, float a_z, float a_radius, float a_damage);
	std::int32_t DamageAtAs(
		RE::TESObjectREFR* a_ref,
		float              a_x,
		float              a_y,
		float              a_z,
		float              a_radius,
		float              a_damage,
		std::uint32_t      a_material);
	// Every loaded segmented ref whose 3D is within afRadius of the world point.
	std::int32_t DamageRadius(float a_x, float a_y, float a_z, float a_radius, float a_damage);
	std::int32_t DamageRadiusAs(
		float         a_x,
		float         a_y,
		float         a_z,
		float         a_radius,
		float         a_damage,
		std::uint32_t a_material);
	std::int32_t DamageAll(RE::TESObjectREFR* a_ref, float a_damage);
	// Flight wear only: optional segment speed/heat thresholds gate this damage.
	std::int32_t DamageAllThermal(RE::TESObjectREFR* a_ref, float a_damage, float a_speed, float a_heatC);
	std::int32_t DetachSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_ix, float a_iy, float a_iz);
	void HideSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	void ShowSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	void SwapSegment(RE::TESObjectREFR* a_ref, std::string_view a_from, std::string_view a_to);
	[[nodiscard]] bool IsAttached(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] bool IsVisible(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	// Removes a game-created REFR through the engine (Papyrus Disable + Delete, arc_conduitcast.
	// DeleteConstruct). Never SetDelete it from C++: the cell keeps listing the ref, the engine frees
	// it, and the next radius scan (any mod's FindAllReferences*) reads freed memory
	// (Gravity Well crash, Starfield.exe+0588FE5, 2026-12-07).
	void DeleteCreatedRef(RE::TESObjectREFR* a_ref);

	void BreakRef(RE::TESObjectREFR* a_ref);
	void RestoreRef(RE::TESObjectREFR* a_ref);

	// Proactive segment discovery. TESObjectLoadedEvent already scans tagged
	// NIFs; call Discover to rescan after a live 3D swap.
	std::int32_t Discover(RE::TESObjectREFR* a_ref);
	// Materials from FLP absorb= tags on the ref's 3D (deduped, up to a_max).
	std::uint32_t AbsorbList(RE::TESObjectREFR* a_ref, std::uint32_t* a_out, std::uint32_t a_max);
	[[nodiscard]] bool HasSegments(RE::TESObjectREFR* a_ref);
	[[nodiscard]] std::int32_t SegmentMaterial(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] RE::BSFixedString SegmentGroup(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] float GetMaxHP(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] std::int32_t BrokenCount(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] std::int32_t CrippledCount(RE::TESObjectREFR* a_ref, std::string_view a_limb);
	[[nodiscard]] RE::BSFixedString GetLastBroken(RE::TESObjectREFR* a_ref);
	[[nodiscard]] bool IsBroken(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] bool IsCracked(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] std::int32_t SegmentLeak(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] RE::BSFixedString SegmentHazard(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] RE::BSFixedString SegmentAnim(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] RE::BSFixedString SegmentReveal(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] RE::BSFixedString SegmentSwap(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] float SegmentRadius(RE::TESObjectREFR* a_ref, std::string_view a_segment);

	// Overlay a .flp.json document onto this ref and force Discover.
	// Returns segment count, or -1 if the string is not object JSON.
	std::int32_t ApplySegmentJson(RE::TESObjectREFR* a_ref, std::string_view a_json);

	std::int32_t ClearSegmentJson(RE::TESObjectREFR* a_ref);
	[[nodiscard]] RE::BSFixedString DumpSegmentJson(RE::TESObjectREFR* a_ref);

	float DamageAs(RE::TESObjectREFR* a_ref, std::string_view a_segment, float a_damage, std::uint32_t a_material);
	[[nodiscard]] RE::BSFixedString FindNearest(RE::TESObjectREFR* a_ref, float a_x, float a_y, float a_z);
	[[nodiscard]] float SegmentX(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] float SegmentY(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] float SegmentZ(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	[[nodiscard]] std::int32_t GroupCount(RE::TESObjectREFR* a_ref);
	[[nodiscard]] RE::BSFixedString GroupName(RE::TESObjectREFR* a_ref, std::int32_t a_index);
	[[nodiscard]] RE::BSFixedString SegmentChain(RE::TESObjectREFR* a_ref, std::string_view a_segment);

	// Poll queue: 0 empty, 1 break, 2 crack, 3 restore. Then read Event*.
	std::int32_t PollEvent();
	[[nodiscard]] std::int32_t PendingEventCount();
	[[nodiscard]] RE::TESObjectREFR* EventRef();
	[[nodiscard]] RE::BSFixedString EventSegment();
	[[nodiscard]] RE::BSFixedString EventGroup();
	[[nodiscard]] RE::BSFixedString EventHazard();
	[[nodiscard]] RE::BSFixedString EventAnim();
	[[nodiscard]] std::int32_t EventLeak();
	[[nodiscard]] float EventX();
	[[nodiscard]] float EventY();
	[[nodiscard]] float EventZ();

	// Living creature: hide the limb mesh, keep the bone. Animation keeps
	// playing on an invisible limb. Never strips skeleton bones. Clothing
	// tagged FLP_Detach still reparents via Detach / DetachSegment.
	// AI / navmesh / anim-graph swaps are Papyrus — this does not rewrite them.
	std::int32_t Cripple(RE::TESObjectREFR* a_ref, std::string_view a_limb);
	void RestoreSegment(RE::TESObjectREFR* a_ref, std::string_view a_segment);
	void RestoreLimb(RE::TESObjectREFR* a_ref, std::string_view a_limb);
	[[nodiscard]] bool IsCrippled(RE::TESObjectREFR* a_ref, std::string_view a_limb);
}
