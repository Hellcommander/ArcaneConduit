#pragma once

#include <cstdint>
#include <string_view>

namespace RE
{
	class TESObjectREFR;
	struct TESHitEvent;
	struct TESMagicEffectApplyEvent;
	struct TESActiveEffectApplyFinishEvent;
	struct TESActiveEffectRemovedEvent;
	struct TESSpellCastEvent;
	struct TESSpellCastFailureEvent;
	struct TESLimbCrippleEvent;
	struct TESPlayerActiveEffectEvent;
}

namespace FLP::Magic
{
	// GPU-liquid grenades / flasks keyed by EditorID (FLP_Blast_Acid,
	// FLP_BlastRef_OilFire, …) or [Magic.<key>] in FluidProbe.ini.
	// TESMagicEffectApplyEvent is hooked (ID 64150). Empty-floor grenades still
	// use the explosion-placed ACTI + TESHitEvent path — apply only fires when
	// a Magic Effect actually lands on a ref.
	//
	// Concentration is MadScience's: FLP_Stream_* / Spray / Drip pulse from
	// SpellCast, TESPlayerActiveEffectEvent (64104) hold/release, ActorMagicCaster
	// FinishCast (vtable slot 7 / FinishCastImpl) for NPC empty-air release, and
	// first-person camera look (UF GetLookPoint is yaw-only unless
	// FixUnifyingForceFirstPerson patches their extender). Unifying Force
	// (Nexus 16053) is an optional overlay — their SPELs map onto GPU liquid
	// when loaded. SetSlowTime / MoveToCross / saber throw stay in their
	// extender; we do not fork that device. RequireUnifyingForce=1 if you
	// want native streams off unless UF is present.
	// Cassiopeia Papyrus Extender (Nexus 10896) is an optional Papyrus toolkit
	// (GetCrosshairRef, GetMagicEffects, camera queries). We do not rebind
	// those natives. RequireCassiopeia=1 only warns; streams still run.
	// Dual-reagent recipes (oilfire) pulse both materials.
	// Do not detonate streams as grenades.
	//   FLP_Spray_* / FLP_Drip_* / FLP_SprayBack_*  StreamFromActor front / behind.
	//   FLP_Splash_*  SplashAt + DamageRadiusAs on apply / empty-air facing miss.
	//   FLP_React_*   splash A then React(A,B) + ReactRadius. Stem is a dual
	//                 recipe (oilfire, bleachacid) or two catalog names (oil_lava).
	// Dual-reagent FLP_Blast_* flasks splash both reagents then ReactRadius
	// on tagged meshes in the blast radius (same ReactionDelta table).
	// Dip coats bows/crossbows (kArrow / WeaponTypeBow / ma_BubMantis) with
	// a recipe smear; guns and BubMantisLaserProjectile cook the coat off
	// at the shooter. Not ExtraPoison.
	//   FLP_Break_*   DamageAtAs + DamageRadiusAs. Never BreakRef actors.
	//   FLP_Shatter_* same, then BreakRef the target if HP hits 0 (non-actors).
	//   FLP_Limb_* / FLP_Cripple_*  one-shot DamageAs / Cripple (bone stays).
	//   FLP_Grow_*    MorphTo on apply-finish, optional Shrink on removed.
	//                 Only expand=/compress=/deform= labeled nodes move
	//                 (including hit-effect art parented under the target).
	//   TESLimbCrippleEvent (64186) hides MAG Limb_ / Segment_LArm meshes
	//                 when vanilla leftAttackCondition (etc.) hits zero.
	void Start();

	// Splash + DamageRadiusAs at a world point. Dedupes the same recipe
	// near the same spot so a grenade that hits eight actors does not
	// emit eight times. Returns 0 if the name is unknown.
	std::int32_t DetonateAt(float a_x, float a_y, float a_z, std::string_view a_recipe);
	// Scaled smear for a dipped arrow / bolt. dose 1 = full grenade recipe.
	std::int32_t CoatAt(float a_x, float a_y, float a_z, std::string_view a_recipe, float a_dose);
	bool RecipeMaterials(std::string_view a_key, std::uint32_t& a_mat, std::uint32_t& a_second);

	void OnHit(const RE::TESHitEvent& a_event);
	void OnApply(const RE::TESMagicEffectApplyEvent& a_event);
	void OnApplyFinish(const RE::TESActiveEffectApplyFinishEvent& a_event);
	void OnRemoved(const RE::TESActiveEffectRemovedEvent& a_event);
	void OnCast(const RE::TESSpellCastEvent& a_event);
	void OnCastFail(const RE::TESSpellCastFailureEvent& a_event);
	void OnPlayerEffect(const RE::TESPlayerActiveEffectEvent& a_event);
	void OnLimbCripple(const RE::TESLimbCrippleEvent& a_event);
	void OnLoaded(RE::TESObjectREFR* a_ref);
	void Tick();
}
