#pragma once

#include "Config.h"  // TriggerKind

#include <cstdint>
#include <string>
#include <string_view>

namespace RE
{
	class Actor;
    class TESObjectREFR;
}

namespace ARC::Spells
{
	// Casting layer over the spell grid.
	//
	// Grid::Compile() decides *what* a cast is; this decides whether it may
	// happen (essence) and drives it over time (trigger branches). The cast
	// itself is executed through Papyrus DoCombatSpellApply, the same
	// C++-decides / Papyrus-executes split EchoIntercept already uses.

	// Prepares the rune tables and sizes the grid. Call after kPostDataLoad.
	void Init();
	void EnsureStarter();

	[[nodiscard]] float       CurrentCost();
	[[nodiscard]] std::string Describe();
	[[nodiscard]] bool        CanCast();

	// Spends essence and fires the root branch. Trigger branches are queued and
	// fire later via Update() or NotifyImpact(). Returns false without spending
	// when the grid is invalid or the reservoir is too low.
	bool Cast();
    bool CastMouth(RE::Actor* body,RE::TESObjectREFR* ship,float dt,bool pressed,bool down);
    void CancelMouth();

	// NPC / companion / xeno path. Compiles that actor's kit string, spends
	// their essence, and fires the root branch only (no hanging triggers, no
	// player overheat / parts / fusion). Player actors fall through to Cast().
	bool Cast(RE::Actor* a_caster);

	// Advances self-evaluated branches: delay, periodic, spawn-distance and
	// low-essence. The physics tick drives this when SFSE gave us a task;
	// Papyrus is the fallback, same split as the tether.
	void Update(float a_seconds);

	void SetSelfTicking(bool a_self);
	[[nodiscard]] bool SelfTicking();

	// Reports a game event, firing every branch waiting on that trigger kind.
	// The SFSE tick raises impact/kill/damaged itself; Papyrus NotifyTrigger
	// is ignored while that tick is live so trigger-mod casts are not doubled.
	void Notify(TriggerKind a_kind);
	bool NotifyPellet(std::uint64_t ticket, RE::Actor* caster);
	void NotifyProjectile(std::string_view recipe, RE::Actor* caster);

	// Drops every queued branch, e.g. on load or when the grid is edited.
	void ClearPending();

	// Forgets the anti-spam timestamp. Load / new game. Not a cooldown.
	void ResetCadence();

	// Branches still waiting on a trigger. Lets the Papyrus tick run a fast
	// timer only while something is actually in flight.
	[[nodiscard]] std::uint32_t PendingCount();

	// True while FireBranch is running a non-root (trigger) branch, including
	// nested OnCast children. The hanging spell is a real cast: own mesh and
	// audio unless it is a flavor of the same base (Shard Burst / Frostbind).
	// Audio::Play ignores parent Armed() tags here so a proc'd Meteorite is
	// not hydra-tinted by the root shot. Frenzy targeting and Sway::Fire for
	// Crossfire also read this; root tap stays hostile-only.
	[[nodiscard]] bool TriggerBranch();
}
