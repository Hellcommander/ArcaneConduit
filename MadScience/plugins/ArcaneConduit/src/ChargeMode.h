#pragma once

namespace ARC::ChargeMode
{
	// The Conduit is a charge weapon only while the docked spell wants it
	// (ArcaneConduit/tools/CONDUIT_WEAPON_TYPE.md, stage 2).
	//
	// The engine's charge mechanic (WEAP WCHG, as on the vanilla MagSniper)
	// fires on trigger RELEASE and plays the grip's ChargeUp/Hold/Down clips.
	// Hold-to-channel spells (Conductor Stream, Flame Lance, Wave, ... -- every
	// module that reads Input::Held on the attack button) need the shot on
	// PRESS, so charge cannot be on for the whole weapon: it follows the root
	// branch of the compiled grid.
	//
	// In-memory charge block (TESObjectWEAPInstanceData +0x30), found by
	// dumping MagSniper/Novablast/AutoRivet/Microgun/BigBang on 1.16.244 --
	// byte for byte the WCHG subrecord:
	//   +0x10 float full-power seconds   (MagSniper 0.85)
	//   +0x14 float minimum power        (0.3)
	//   +0x18 float crit bonus           (2.0; 1.0 when off)
	//   +0x1C u8    charge attack        (1 on charge weapons)
	//   +0x1D u8    second flag          (1 on charge weapons and the Microgun spin-up)
	//
	// The original block is remembered and put back when charge goes off, so
	// an instance the player modded keeps its own values.

	void Init();

	// Frame tick: tracks how long the attack button is held and, a few times a
	// second, switches the equipped Conduit between charge and press mode.
	void Update(float a_seconds);

	// Call right before the player's trigger cast (Triggers PollFire): fixes
	// the power of this one cast from the hold time, minPower..1.
	void LatchShot();
	[[nodiscard]] float Progress();
	[[nodiscard]] bool Gathering();
	// Preview the requested second bank. Cast success still comes from Spells.
	[[nodiscard]] bool GatheringFusion();
	[[nodiscard]] bool PendingPull();
	[[nodiscard]] bool LatchedFusion();
	void CancelPull();
	// And right after it, so later casts (trigger branches, NPCs) are not scaled.
	void EndShot();

	// 1.0 outside a latched charge cast.
	[[nodiscard]] float CastPower();

	// For logs / UI: is the equipped Conduit in charge mode now.
	[[nodiscard]] bool Active();

	// Behaviour kind of the docked root spell, as last resolved (Behaviour.h Kind as int).
	[[nodiscard]] int CurrentKind();

	// After a successful player trigger cast: kind-specific follow-up, e.g. the
	// vanilla gun CastSelf clip (graph event CastSelfStart) for self casts.
	void AfterCast(bool a_cast);
}
