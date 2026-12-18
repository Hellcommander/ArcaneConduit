#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace RE
{
	class Actor;
}

namespace ARC::Tether
{
	// The live Anchorchain.
	//
	// Firing the chain hooks its targets and the hooks stay attached, which
	// turns one spell into a two-stage weapon: the cast wrenches the links
	// around, and then aiming down sights winches them in. A reeled body
	// ragdolls and accelerates, so it does its damage by hitting things --
	// walls, the floor, and above all other enemies. None of that damage is
	// scripted here; it is whatever Kinetics measures on impact.
	//
	// Aiming is read from the player camera rather than from an input hook. The
	// engine does publish PlayerIronSightsStartEvent, but its address is not
	// mapped in the Address Library for this build, so subscribing to it would
	// mean calling through a null offset. The camera state is a plain member
	// read and needs no hook at all.

	// Hooks a_links, replacing any chain already out. a_caster anchors it.
	//
	// a_chains is how many tethers hold each body -- the branch's projectile
	// count. Their impulses superpose, so reeling with three chains winches
	// three times as hard and lands nine times the energy.
	void Attach(RE::Actor* a_caster, const std::vector<RE::Actor*>& a_links, std::uint32_t a_chains = 1);

	// Ages the tether, drops broken links, and reels while aiming. a_seconds
	// must be a real elapsed interval.
	void Update(float a_seconds);

	[[nodiscard]] std::size_t Count();

	// Tethers per hooked body, i.e. the projectile count of the cast that made
	// the chain.
	[[nodiscard]] std::uint32_t Chains();

	// True while the chain is actively winching.
	[[nodiscard]] bool Reeling();

	// Drives reeling from something other than the sights -- a hotkey, an MCM
	// binding, a controller mapping. ORed with the iron-sights check, so both
	// can be live at once.
	void SetReelHeld(bool a_held);

	// Lets go. Safe to call with nothing attached. Does not convert leftover
	// energy -- that is CollapseWorld (DEST leftover) plus Collapse (hooks).
	void Release();

	// Drops the hooks. DEST leftover is converted by CollapseWorld before this
	// runs; leftover tension already sat on the DEST charge via StoreEnergy.
	void Collapse();

	// Set once the plugin has its own per-frame tick. Papyrus asks before
	// running the fallback tick, because ticking twice in a frame would halve
	// every interval and so double every speed the impact tracker measures.
	void SetSelfTicking(bool a_ticking);
	[[nodiscard]] bool SelfTicking();
}
