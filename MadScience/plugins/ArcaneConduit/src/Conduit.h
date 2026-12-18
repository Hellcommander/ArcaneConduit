#pragma once

#include <cstdint>

namespace RE
{
	class Actor;
}

namespace ARC::Conduit
{
	// The weapon's own capabilities, as distinct from the player's.
	//
	// Capacity is how much spell the emitter array can hold at once, and it is
	// a property of the hardware: a denser emitter lattice, a better quantum
	// stabiliser, a wider essence channel. It does not rise because the player
	// has cast a lot of spells, because nothing about a machine works that way.
	// That distinction is the whole reason this lives in its own module rather
	// than being folded into the grid -- the grid measures what a loadout
	// needs, and this measures what the device can give it.
	//
	// Rank is the gun's tier (Mk I–V). Echoes of Mystralia unlocks canvas
	// slots through relics and a skill tree; we do not. A new Conduit is a
	// few nodes on a 5x5 branching canvas. A higher mark is a better machine,
	// so it opens more sockets and a larger reservoir. Rank lives on an actor
	// value so a bench, a quest, or a console command can write it without a
	// plugin change. Kills do not add nodes.
	//
	// The world item is Arc_Weap_Conduit (craft co_Arc_Weap_Conduit). Runes
	// are the INI tray, not loot. Rank / Equipped take an Actor* so companions
	// holding the WEAP and xeno casters use their given kit string rather than
	// the player hex.

	// Resolves the rank actor value. Safe to call repeatedly; false until game
	// data is loaded or when ArcaneConduit.esm is absent.
	bool Resolve();

	// Actor-owned progression; never reads equipped weapon data or the hardware override.
	[[nodiscard]] std::uint32_t CharacterRank(RE::Actor* a_actor);

	// The installed Conduit's rank, 1-based. Returns 1 when the actor value is
	// unset or unavailable, so an un-upgraded weapon is a working weapon rather
	// than a dead one.
	[[nodiscard]] std::uint32_t Rank();
	[[nodiscard]] std::uint32_t Rank(RE::Actor* a_actor);

	// Capacity points available to a single loadout at the current rank.
	[[nodiscard]] float Capacity();
	[[nodiscard]] float Capacity(RE::Actor* a_actor);

	// Capacity available when both loadouts are fused. More than one loadout's
	// worth but well short of two: overclocking the array buys headroom, it
	// does not double the hardware.
	[[nodiscard]] float FusionCapacity();

	// Whether the hardware can resonate two spell patterns at all. Below the
	// configured rank a fused trigger pull falls back to the live loadout
	// rather than failing, so the weapon never simply stops working.
	[[nodiscard]] bool FusionUnlocked();

	// One-line readout for a HUD or the console: rank, capacity, and whether
	// fusion is available.
	[[nodiscard]] const char* RankName();

	// True while Arc_Weap_Conduit or a KW_MagitechCaster gun (wand / staff /
	// orb / device) is equipped. Dual-cast chords only steal while this is
	// true, so holstering the gun gives the keys back.
	[[nodiscard]] bool Equipped();
	[[nodiscard]] bool Equipped(RE::Actor* a_actor);

	// Occupied-rune budget for one loadout at this mark. The 5x5 is a
	// branching canvas; this is how many cells may actually hold a rune.
	[[nodiscard]] std::uint32_t MaxNodes();
}
