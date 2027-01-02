#pragma once

namespace RE
{
	class Actor;
	class TESForm;
	class NiPoint3;
	class SpellItem;
	class TESObjectCELL;
	class TESObjectREFR;
}

namespace ARC::VmBridge
{
	// Binds the arc_conduitbridge natives. Safe to call more than once; the
	// plugin registers both at API-init and after kPostDataLoad because the VM
	// is not guaranteed to exist at either point alone.
	void Register();
	bool DisarmWhip(RE::Actor* wielder, RE::Actor* target, RE::TESForm* weapon, bool left);

	bool SpawnSummon(RE::Actor* owner, std::uint32_t base, std::int32_t ticket,
		const RE::NiPoint3& pos, float scale, float life);

	// Asks Papyrus to actually cast a_spell from a_caster onto a_target.
	//
	// The engine's "apply a spell" entry point is not in the Address Library, so
	// the cast itself is executed script-side via DoCombatSpellApply -- the same
	// split EchoIntercept uses for conjuring. This plugin still owns the
	// decision, the essence cost, and which actor is the target.
	bool CastSpell(RE::Actor* a_caster, RE::SpellItem* a_spell, RE::TESObjectREFR* a_target);

	// Gravitic yank: impulse on a_victim toward a_toward. Used by Anchorchain.
	bool YankVictim(RE::Actor* a_victim, RE::TESObjectREFR* a_toward, float a_force);

	// Flies a_caster to a_dest with ObjectReference.TranslateTo. Used by the
	// Boostpack dash: Motion::Push will not carry the player (camera fight).
	bool DashCaster(RE::Actor* a_caster, const RE::NiPoint3& a_dest, float a_speed);
	bool StopDash(RE::Actor* a_caster);

	// ObjectReference.SetHarvested. Used by Harvestbloom so ResetFlora and
	// the Harvest Bloom script path stay in lockstep.
	bool SetFloraHarvested(RE::TESObjectREFR* a_flora, bool a_harvested);

	// Cell.SetGravityScale. Fallback when the native setter prologue does not
	// match this Starfield.exe. Interiors only; the engine no-ops exteriors.
	bool SetCellGravity(RE::TESObjectCELL* a_cell, float a_scale);

	// Goes limp. An animated actor largely ignores Havok impulses -- its
	// movement is driven by its animation graph -- so a body has to be ragdolled
	// before the tether can actually throw it.
	bool RagdollVictim(RE::Actor* a_victim);

	// EM knockout: StopCombat + SetUnconscious. Non-Lethal Framework's
	// restrain perk keys off unconscious humanoids the same way it keys off
	// an EM pistol knockout.
	bool KnockOutVictim(RE::Actor* a_victim);

	// Knocks a_actor away from a_from. Used for the momentum a thrown body
	// passes to whatever it hits, which is why reeling into a crowd works.
	bool ShoveVictim(RE::TESObjectREFR* a_from, RE::Actor* a_actor, float a_force);

	// Plays or stops an effect shader on a reference. This is the tether's
	// entire visual: Starfield has no RFCT records, so there is no
	// VisualEffect form a beam between two points could be built from.
	//
	// The shader is identified by FormID, not by a typed form -- see the
	// implementation for why. a_duration is in seconds; the caller is expected
	// to pass a finite one so a leaked shader expires on its own.
	bool PlayShader(std::uint32_t a_shader, RE::TESObjectREFR* a_target, float a_duration);
	bool StopShader(std::uint32_t a_shader, RE::TESObjectREFR* a_target);

	// Spawns an explosion on a reference, for Emberbloom's detonation. Also
	// identified by FormID, for the same reason as the shaders above.
	//
	// The record supplies only the sight and sound; its damage and force are
	// zeroed at build time because the plugin applies both itself.
	bool PlaceExplosion(std::uint32_t a_explosion, RE::TESObjectREFR* a_at);

	// Spawns a hazard on a reference: the visual for a field or a well.
	//
	// This is the only route a mod has to real particles. A HAZD carries a
	// serialised ParticleFormComponent, which cannot be authored -- it is
	// opaque binary with no documented layout -- but clones intact, so the mod
	// gets Starfield's own particle system by copying a record rather than by
	// faking one out of meshes.
	bool PlaceHazard(std::uint32_t a_hazard, RE::TESObjectREFR* a_at);
	// Placed disabled on a_at, moved to a_pos, then enabled (arc_conduitcast.PlaceHazardAt / PlaceConstructAt).
	bool PlaceHazardAt(std::uint32_t a_hazard, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos);
	void RetireChainLinks();
    bool PlaceChainLink(unsigned ticket,unsigned form,RE::TESObjectREFR* at,const RE::NiPoint3& pos);
	bool PlaceConstructAt(std::uint32_t a_form, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos);
	bool PlaceTrackedHazardAt(std::uint32_t a_hazard, RE::TESObjectREFR* a_at, const RE::NiPoint3& a_pos);

	// HAZD PlaceAtMe that stays alive and binds back to ElectricOrb for FLP
	// segment peel (Shell_* / ArcPoint_* / Internal_Plasma). deleteWhenAble=false.
	bool PlaceTrackedHazard(std::uint32_t a_hazard, RE::TESObjectREFR* a_at);

	// Generic PlaceAtMe (persist=true). Used for Myconidra egg sacs — not DEST.
	bool PlaceForm(std::uint32_t a_form, RE::TESObjectREFR* a_at);

	// Overlay landing STAT/ACTI. PlaceAtMe then SetPosition on the executor.
	bool PlaceOverlayProp(
		std::uint32_t      a_form,
		RE::TESObjectREFR* a_at,
		float              a_x,
		float              a_y,
		float              a_z,
		float              a_yaw);

	// Frostwall collision STAT/ACTI. PlaceAtMe then BindFrostwallCollider.
	bool PlaceBarrier(std::uint32_t a_form, RE::TESObjectREFR* a_at);
	bool PoseBarrier(
		RE::TESObjectREFR*  a_ref,
		const RE::NiPoint3& a_pos,
		float               a_yawDegrees,
		float               a_scale);

	// HUD line via Papyrus Debug.Notification. RE::DebugNotification is a
	// stub (Address Library ID 0) in this CommonLibSF build.
	bool NotifyHud(const char* a_text);

	// DEST construct body: PlaceAtMe of Arc_ACTI_Construct, DamageObject, Delete.
	bool PlaceConstruct(std::uint32_t a_form, RE::TESObjectREFR* a_at);
	bool DamageConstruct(RE::TESObjectREFR* a_ref, float a_damage);
	bool DeleteConstruct(RE::TESObjectREFR* a_ref);

	// Spills every inventory stack as world items at a_from's feet, including
	// worn gear. Synchronous: Carrionweld must finish this before it deletes
	// the corpse, or loot goes with the body. Papyrus DropFirstObject is not
	// used here — DispatchStaticCall does not wait, so a following Delete
	// would race it.
	bool DropAllItems(RE::TESObjectREFR* a_from);
}
