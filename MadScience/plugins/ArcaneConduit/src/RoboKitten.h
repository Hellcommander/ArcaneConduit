#pragma once

#include <cstdint>
#include <functional>

namespace RE
{
	class Actor;
}

namespace ARC::RoboKitten
{
	// The Robo-Kitten's brain (ArcaneConduit/docs/ROBO_KITTEN.md). First version, 2026-12-07.
	//
	// Every actor of race Arc_Race_RoboKitten (ArcaneConduit_RoboKitten.esm) near the player is a
	// kitten. On first sight it is befriended (teammate, essential, off the stealth meter) and
	// SurfaceMesh starts mapping around it. Every kDecide seconds a short rule ladder picks its
	// mode, first match wins (thresholds after the user's Broodmother mod):
	//   Downed     health gone / bleeding out: hands off (repair comes later)
	//   Retreat    health < 40 % with a foe on it: break off, run to the player
	//   Distract   >= 2 foes on the player: taunt the nearest of them onto the kitten (12 s cooldown)
	//   Guard      a foe on the player within 6 m of them: go for it
	//   Harass     otherwise in a fight: hit-and-run. Strike a target that is NOT on the kitten
	//              (an opening: busy with someone else) for kStrike s, then withdraw to the player
	//              for kWithdraw s; strike again.
	//   Follow     no foes: stay with the player (slower and closer while the player sneaks)
	//   Wait       ordered to stay (command): no following
	// The ladder is a few comparisons and runs inline on the main tick; the heavy part (the surface
	// map) is SurfaceMesh's worker build. Engine actions go through the arc_robokitten Papyrus
	// globals (PathToReference / StartCombat / StopCombat / TranslateTo; Starfield has no
	// KeepOffsetFromActor), issued only on changes, never every tick.
	//
	// Bus (FormIDs and scalars only):
	//   Companion.Kitten.State    out, coalesced: form = kitten, value = Mode, other = target
	//   Companion.Kitten.Opening  out: form = kitten, other = target (strike on an opening)
	//   Companion.Kitten.Taunt    out: form = kitten, other = foe pulled onto it
	//   Companion.Kitten.Command  in : form = kitten (0 = every kitten), value = Command, other = target
	// Sounds (Audio::Play, Data/Sound/ArcaneConduit/robokitten_*.wav) are played by a listener on
	// these topics, so the brain never calls audio itself.
	enum class Mode : std::int64_t
	{
		kNone = 0,
		kFollow = 1,
		kStealth = 2,   // following a sneaking player
		kHarassStrike = 3,
		kHarassWithdraw = 4,
		kGuard = 5,
		kDistract = 6,
		kRetreat = 7,
		kDowned = 8,
		kWait = 9,
		kAttackOrder = 10,
		kScout = 11,    // stealth mission: scout ahead unseen and report
		kSnatch = 12,   // stealth mission: fetch an item from where the player aims
		kHunt = 13,     // stealth mission: stalk a target and strike while it is unaware
		kDisarm = 14,   // gadget: knock the target's weapon loose and carry it off
		kCover = 15,    // hit-and-run withdraw into cover (out of the target's sight)
		kPerch = 16,    // sitting on a top (crate, barrel, ledge) near a player who stands still
		kPounce = 17,   // gadget: leap onto the target
		kRide = 18,     // riding on the player's shoulder
		kCling = 19,    // climbing / clinging to a big foe, baiting the others to shoot at it
		kPlay = 20,     // playing with a loose weapon (stalk, pounce, bat it about)
		kDocked = 21,   // sent home: at (or walking to) its Kitten Dock, napping
		kTrick = 22,    // doing a trick (target = trick: 1 chase tail, 2 sit and stare)
		kScavenge = 23, // out sniffing for a find
		kSpot = 24,     // at (or walking to) a free creature spot the player assigned (target = the furniture ref)
		kMounted = 25,  // riding (or walking to / hopping onto) a creature the player pointed at (target = the creature)
		kSelfRepair = 26, // at 20 % health or less: hides from hostiles and repairs itself to 40 % (target = the foe it hides from)
	};

	enum class Command : std::int64_t
	{
		kFollow = 1,
		kWait = 2,
		kAttack = 3,    // other = target FormID
		kDistract = 4,  // taunt now (cooldown ignored); other = foe to taunt (0 = the brain picks)
		kComeBack = 5,  // break off whatever it is doing and run to the player now
		kHidden = 6,    // toggle "stay hidden": follow in stealth, never engage unless ordered
		kHide = 7,      // set "stay hidden" (command wheel)
		kEngage = 8,    // clear "stay hidden": free to engage (command wheel)
		kScout = 9,     // x/y/z = point to scout
		kSnatch = 10,   // other = item reference
		kHunt = 11,     // other = target
		kDisarm = 12,   // other = target
		kPounce = 13,   // other = target
		kRide = 14,     // toggle the shoulder ride
		kDock = 15,     // go home to the nearest Kitten Dock and nap there
		kTrick = 16,    // other = trick (1 chase tail, 2 sit and stare, 3 bat a toy, 4 hop up)
		kSpot = 17,     // other = a free creature spot (sleep / ambush / ledge / graze furniture ref)
		kMount = 18,    // other = a creature to ride on its Mount_Saddle / Mount_BackCargo; while riding: hop down
		kTailShot = 19, // other = target: fire the fitted ranged tail (laser burst / flamer spray) once; order only
	};

	// The Kitten Remote (Arc_Alch_KittenRemote): using it opens Arc_MESG_KittenRemote; the pick comes
	// back through the Papyrus native arc_kittenremote_native.Choose. Silent by design: no sound
	// acknowledges an order, only a short HUD line.
	void RegisterPapyrus();
	void PilotOrder(std::uint32_t id, Command command, RE::Actor* foe);

	// Game load: OSF UI registrations expire, so the command wheel is bound again on the next tick.
	void OnPreLoadGame();

	// Kitten test shared with SurfaceMesh: race EditorID Arc_Race_RoboKitten, or base NPC Arc_NPC_RoboKitten.
	[[nodiscard]] bool IsKittenActor(RE::Actor* a_actor);

	// Tail weapons (2026-12-09). The flamer is Dragon Breath cast by the kitten: its Essence cost is paid from the
	// kitten's tail reserve instead (Essence::Spend calls this for a kitten caster), and it leaves from the tail tip
	// (Muzzle::From calls TailMuzzle). False when the reserve cannot cover a_essence.
	bool SpendReserve(RE::Actor* a_kitten, float a_essence);
	[[nodiscard]] bool TailMuzzle(RE::Actor* a_kitten, RE::NiPoint3& a_out);

	// Familiar Relay rune: the kitten that should carry a relayed spell branch (nearest working kitten within
	// 40 m of the player, not packed, not downed), already turned toward its target. nullptr = cast normally.
	[[nodiscard]] RE::Actor* RelayCaster();

	// Familiar Pounce rune: hand a charged branch to the nearest working kitten. It sprints to its target (the
	// brain's, else the player's aimed actor) and calls a_fire(kitten) as it strikes, point-blank. False = no kitten
	// (cast normally). a_fire runs later on the main tick.
	bool HoldCharge(std::function<bool(RE::Actor*)> a_fire);

	// Far animation: [RoboKitten] bKeepAnimating turns off the engine's animation interpolation of small/distant actors.
	void ApplyFarAnimation();

	void Init();
	void Update(float a_seconds);
}
