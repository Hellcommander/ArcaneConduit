#pragma once

#include "RE/N/NiPoint.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class Actor;
	class TESObjectREFR;
}

namespace ARC::Construct
{
	// Structural integrity of a live spell instance.
	//
	// Durability is not health and it is not a perk. It is how much abuse the
	// construct can take before the matter bound into it has to go somewhere
	// else. Essence paid at cast is still in the world, and conservation says
	// a snap or a loadout swap cannot delete it -- leftover is released as a
	// blast.
	//
	// Creation Engine already does this for windows, tanks, panels: a DEST
	// component on an ACTI/MSTT, DamageObject to advance stages, and
	// OnDestroyed when the last stage breaks. Spell bodies are cloned DEST
	// activators (Arc_ACTI_Construct, from UC01_DestructiblePowerBox), or a
	// claimed world prop when [Construct] bAdoptWorld finds one nearby.
	// Guns and explosions damage DEST through the engine. Claimed refs are
	// never Delete()'d — expiry and swap convert leftover and let go.
	// Stress() calls DamageObject so tension and triggers use the same pool.
	// OnDestroyed converts leftover arcane + potential, because DEST only
	// knows the object's own stage health -- it does not know the essence
	// still bound in the spell.
	//
	// Havok NP (hknp) world-gravity is wrapped via TESObjectCELL::SetGravityScale
	// (ID 62781). Constraint-force events and destruction shape properties are
	// still unmapped. DEST is the public CK/Papyrus API that already works for
	// construct break.

	struct Charge
	{
		float durability{ 0.0f };
		float maxDurability{ 0.0f };
		// Unused essence still bound in the instance. Drains over the
		// construct's life so a natural expiry is a whimper and a mid-fight
		// swap is a bang.
		float arcane{ 0.0f };
		// Physics energy that has been stored and not yet spent as damage:
		// tension, inertia, leftover bolt fuel.
		float potential{ 0.0f };
		// GPU-liquid MaterialID stamped at Forge(). Split / death splash.
		std::uint32_t material{ 14 };
		// True when forged under Wildmagic CastScope — Dump/OnBroken may mutate.
		bool wild{ false };
		// True when forged under Hydra CastScope — Dump/OnBroken may grow heads.
		bool hydra{ false };
		// True when forged under ClusterBomb CastScope — Dump may split.
		bool clusterBomb{ false };
		// True when forged under Piercing CastScope — hits do not stop the shot.
		bool piercing{ false };
		// True when forged under Forking CastScope — live shot splits into children.
		bool forking{ false };
		// True when forged under Splitter CastScope — live shot divides equally.
		bool splitter{ false };
		// True when forged under DevouringChaos CastScope — Dump opens a field.
		bool devouringChaos{ false };
		// True when forged under Seeking CastScope — heading corrects toward a lock.
		bool seeking{ false };
		// Seeking turn scale baked at forge (1 = keyword, 0.30 = Volt Latch).
		float seekTurnMul{ 1.0f };
		// True when forged under LobbingGrenade CastScope — ballistic fuse.
		bool grenade{ false };
		// True when forged under GravityMatrix CastScope — Dump overlays a field.
		bool gravityMatrix{ false };
		// Shared by every extra emitter from one Gravity Matrix Fire(). Nudge
		// skips siblings with this id so a multishot volley is not collapsed.
		std::uint32_t gravityVolley{ 0 };
		// True when forged under Spirally CastScope — helix overlay on flight.
		bool spirally{ false };
		// True when forged under EnergyLeach CastScope — hits harvest PE.
		bool energyLeach{ false };
		// True when forged under Storm CastScope — Dump opens a localized storm.
		bool storm{ false };
		// True when forged under Groundburst CastScope — terrain dump to AOE.
		bool groundburst{ false };
	};

	// The cost of the branch that is about to Fire(). Each delivery reads this
	// when it forges its Charge, so durability tracks what was actually paid.
	void RememberCast(float a_cost);
	[[nodiscard]] float LastCost();

	// GPU-liquid profile for the branch that is about to Fire(). Spawn and
	// Burst splash this MaterialID. Empty / unknown falls back to gel (14).
	void RememberMaterial(std::string_view a_name);
	[[nodiscard]] std::uint32_t LastMaterial();
	// Dual-cast water (or another ionic liquid) mixed into this cast. 0 = none.
	void RememberReagent(std::string_view a_name);
	[[nodiscard]] std::uint32_t LastReagent();
	void RememberSchool(std::string_view a_name);
	[[nodiscard]] std::string_view LastSchool();

	[[nodiscard]] Charge Make(float a_essenceCost, float a_mass);
	[[nodiscard]] Charge Forge(float a_mass);

	void AddPotential(Charge& a_charge, float a_energy);

	// Removes a_fraction (0-1) of a_charge.potential and returns the slice.
	float TakePotential(Charge& a_charge, float a_fraction);

	// Next Forge() calls split this energy across a_shares constructs, so a
	// trigger that spends potential hands it to the hanging branch instead of
	// deleting it. FireBranch clears the hold when it returns.
	void RememberPayload(float a_energy, std::uint32_t a_shares = 1);

	// Sum of stored potential on every live DEST body and every delivery that
	// keeps its own charge (saws, rounds, blooms, devices, TK fields).
	[[nodiscard]] float TotalPotential();

	// Read-only HUD snapshot. Advance the cursor once per successful preview.
	[[nodiscard]] std::string SwapPreview(std::size_t a_cursor, std::uint32_t a_pending);

	// Spends a_fraction of that world reservoir. Returns the energy taken.
	// Trigger branches call this; leftover on the parent is what remains.
	float ConsumePotential(float a_fraction);

	// Tension / inertia stored into every live construct. Converted with the
	// leftover arcane when the DEST body breaks.
	void StoreEnergy(float a_energy);

	// Burns unused essence over the remaining life. a_lifeLeft is seconds
	// still on the clock *after* this tick.
	void TickLife(Charge& a_charge, float a_seconds, float a_lifeLeft);

	// True when the construct snapped. Remaining arcane and potential stay
	// on the charge for Burst to convert.
	bool Stress(Charge& a_charge, float a_amount);

	[[nodiscard]] bool Alive(const Charge& a_charge) noexcept;

	// Weakest live DEST construct as a 0-1 fraction. 1 when none are live.
	[[nodiscard]] float WeakestFraction();

	// Leftover conversion helper. Builds a charge from unused arcane + unspent
	// potential and Burst()s it. Call this when a delivery dies without a DEST
	// body of its own (a bloom, a flight round) or when a physics reservoir is
	// still sitting on the instance after DEST already took the essence.
	void Dump(RE::Actor* a_caster, const RE::NiPoint3& a_pos, float a_arcane, float a_potential);

	// Ages DEST bodies that were spawned with a lifetime. Unused essence
	// burns off so a natural expiry is a whimper and a mid-fight snap is a bang.
	void Update(float a_seconds);

	// Places a DEST activator at a_at, or claims a nearby world prop when
	// [Construct] bAdoptWorld is on. Claimed refs are never Delete()'d —
	// timer expiry and loadout swap convert leftover and let go. DEST
	// OnDestroyed still converts. a_lifeSeconds > 0 also TickLife()s the
	// bound essence and converts whatever is left when the clock runs out.
	void Spawn(RE::TESObjectREFR* a_at, float a_lifeSeconds = 0.0f);

	// Same, searching around a_pos. a_anchor supplies the cell (and the
	// PlaceAtMe fallback). Mines, fields, maws, and portals pass their
	// placement so the possessed object is the one under the spell.
	void SpawnAt(RE::TESObjectREFR* a_anchor, const RE::NiPoint3& a_pos, float a_lifeSeconds = 0.0f);

	// Papyrus PlaceAtMe finished; bind the new reference to the waiting spawn.
	void Bind(RE::TESObjectREFR* a_ref);

	// DEST last stage broke (OnDestroyed). Convert leftover energy.
	void OnBroken(RE::TESObjectREFR* a_ref);

	// Apply strain to every live DEST body (tension, trigger, impact).
	// DamageObject is the CK API; Stress is the leftover-essence bookkeeping.
	void Wound(float a_amount);

	// Restore durability on the nearest live DEST body in range. Repair
	// spheres use this as the structure channel.
	void MendAt(const RE::NiPoint3& a_pos, float a_radius, float a_amount);

	// Converts leftover arcane + potential into a radial blast and zeroes
	// the charge. No-ops when disabled or the leftover is below the floor.
	void Burst(RE::Actor* a_caster, const RE::NiPoint3& a_pos, Charge& a_charge, bool a_materialFx = true);

	// Loadout swap: every live construct dumps its leftover and despawns.
	// Silent Clear() paths (save load) must not call this.
	void CollapseWorld(RE::Actor* a_caster, bool keepOwnedPair = false);
}
