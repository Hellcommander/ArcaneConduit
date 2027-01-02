#pragma once

#include <string>
#include <string_view>

#include <cstdint>

namespace RE
{
	class Actor;
    class PlayerCharacter;
	class TBO_InstanceData;
	class TESObjectWEAP;
	namespace BSScript
	{
		class IVirtualMachine;
	}
}

// Dual wielding of one-handed melee weapons (MadScience.dll, plugins/DualWield).
//
// Starfield has a LeftHand equip slot but nothing in the game uses it: no off-hand
// weapon logic and no left-hand weapon animations. So this module builds it:
//
//   - The player picks an off-hand weapon (a carried one-handed melee weapon) in the
//     Dual Wield tab of the Arcane Conduit's F7 view. It stays in the inventory; only
//     the choice is stored (per save, SaveSidecar section "DualWield").
//   - The Starborn power slot holds either the power or the left-hand weapon;
//     Alt+Z ([Keys] LeftHandKey + PowerKey) switches it. With the weapon in the slot,
//     Z is held back from the game (ARC::Input::Defer) and the bound attack button
//     ([Keys] AttackKey, mouse button 4) swings the left-hand weapon, while a
//     one-handed melee weapon is in the right hand. Left Alt held while equipping a
//     one-handed melee weapon puts it in the left hand.
//   - A swing plays the right-hand weapon's own attack mirrored onto the left arm:
//     "MadScience_DualWield - Main.ba2" patches Player_Melee / 1stPerson_Melee with a
//     mirror switch (tools/dualwield_graphs.py); the DLL sends DW_MirrorOn, then
//     MeleeAttackStart, then DW_MirrorOff. Fallback: an unarmed punch idle
//     (MadScience_DualWield.esm, DW_Swing1P_* / DW_Swing3P_*). After [Swing]
//     HitDelay picks the actor in front within reach and hurts it with the off-hand
//     weapon's base damage (script sfcf_dualwield_act: StartCombat / Kill / DamageValue).
//
// Not done yet: the off-hand weapon is invisible (no left-hand meshes), damage is the
// base weapon damage (no mods, perks, resistances, damage types), no oxygen cost.

namespace DW
{
	bool RequiresBothHands(RE::TESObjectWEAP* weapon);
	void OnDataLoaded();
	void RegisterPapyrus();

	// Native left-hand equip experiment (NativeEquip.cpp): RetagOneHanded, EquipLeft,
	// UnequipLeft, LeftProbe on sfcf_dualwield.
	void RegisterNativeEquip(RE::BSScript::IVirtualMachine* a_vm);

	// Native left hand (NativeEquip.cpp). Main thread only, except SetLeftHitWindow.
	namespace Lens
	{
		// Scope-lens proof: a second camera + render view on the world (LensProbe.cpp).
		bool        Install();
		std::string Create(float a_fovDeg, bool a_target);
		bool        SetOn(bool a_on);
		std::string MakeOutput();
		std::string Dump();
	}

	namespace Akimbo
	{
		// Akimbo pose: two pistols drawn -> left arm + WeaponLeft mirror the right side
		// after every camera update (Akimbo.cpp). Plus the probe natives.
		struct Settings
		{
			bool  enabled{ true };
			float spreadFirst{ 0.28f };   // m, least sideways gap: left wrist left of the right one (1st person)
			float spreadThird{ 0.20f };   // m, same in 3rd person (only acts if the hands cross)
			float sightDropDeg{ 35.0f };  // left arm lowered while aiming down sights
			float sightBlend{ 0.15f };    // s, blend in/out of that
		};
		void        Configure(const Settings& a_s);
		void        SetWanted(bool a_on);
		void        SetHoldRight(bool a_on);
		[[nodiscard]] bool PoseOn();
		void        GunsShown(bool& a_right, bool& a_left);  // 3rd-person WEAPON / WeaponLeft hold a model
		bool        Install(bool enableBarrels);
        unsigned PlateViews();
        void TickPlate(RE::PlayerCharacter* player);
		std::string Report();
		bool        Test(float a_seconds, int a_mode);
	}

	namespace Native
	{
		// Hand of an equipped inventory item from its flags: 0 right, 1 left, -1 none.
		[[nodiscard]] int HandOf(std::uint32_t a_flags);
		// One-handed melee weapons (BothHands) and pistols (BothHandsLeftOptional,
		// AnimGripPistol) in a_actor's inventory -> RightHand.
		int RetagInventory(RE::Actor* a_actor);
		bool Equip(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap, bool a_left);
		bool Unequip(RE::Actor* a_actor, RE::TESObjectWEAP* a_weap, bool a_left);
		// HitFrameHandler hook: while the window is on, the player's HitFrame runs the
		// engine attack for hand 1 (the left weapon) instead of the right one.
		bool InstallHitHook();
		[[nodiscard]] bool HitHookInstalled();
		// WeaponFireHandler hook: while the window is on, the player's weapon-fire event
		// fires hand 1 (the left pistol).
		bool InstallFireHook();
		[[nodiscard]] bool FireHookInstalled();
		// ReloadCompleteHandler hook: counts the player's completed reloads.
		bool InstallReloadHook();
		[[nodiscard]] int ReloadsDone();
		// Player graph float variable (e.g. ReloadSpeedMult). False when unavailable.
		bool SetGraphFloat(RE::Actor* a_actor, const char* a_name, float a_value);

		// Dual-pistol aim penalty: each pistol's aim model swapped for a scaled copy in a
		// DW_AimPool slot while both are out, restored afterwards.
		struct AimPenalty
		{
			float cone{ 1.6f };      // cone sizes and growth
			float recoil{ 1.8f };    // kick per shot
			float recovery{ 1.5f };  // spring / stability divided by this
		};
		bool CalibrateAimPool();
		bool ApplyAimPenalty(RE::TESObjectWEAP* a_weap, RE::TBO_InstanceData* a_data, const AimPenalty& a_p);
		void RestoreAimModels();
		[[nodiscard]] bool AimPenaltyActive();
		void SetLeftHitWindow(bool a_on);
	}

	// The chosen off-hand weapon, null when none is set or its plugin is gone.
	[[nodiscard]] RE::TESObjectWEAP* Offhand();

	// Picks the off-hand weapon by item key ("Plugin.esm:LLLLLL"). Empty clears it.
	// Returns "" on success, otherwise why it was refused.
	[[nodiscard]] std::string SetOffhand(std::string_view a_key);

	// One swing now, as if the key had been tapped. False when dual wielding is not
	// possible right now (the reason goes to the log).
	bool SwingNow();

	// JSON state for the F7 Dual Wield tab.
	[[nodiscard]] std::string UiState();
}
