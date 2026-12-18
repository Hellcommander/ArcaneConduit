#pragma once

#include "SpellGrid.h"

#include <cstddef>
#include <cstdint>
#include <string>

namespace ARC::DualCast
{
	// Two combat loadouts on one weapon, and what happens when you run both.
	//
	// The live hex is the current loadout. The stored hex is the 2nd: Switch
	// swaps those two, it does not walk a bank list. Dual-cast (hold modifier,
	// fire) is not "cast A and also cast B". It mutates the live compile with
	// the inactive hex: live supplies the element, stored supplies the
	// delivery, so fusing a fire loadout into a chain one gives you chains
	// that burn rather than a chain and a separate fireball. The mutation
	// costs extra essence and heat. Two casts together would just be a louder
	// trigger pull; a mutation is a spell neither loadout could produce alone.
	//
	// It works without authoring a single hybrid record because the grid
	// already keeps those two things apart. A delivery is a spell carrying a
	// behaviour keyword that a module in this plugin flies or hooks; an element
	// is a payload spell applied to whatever that delivery touches. Fusing
	// re-points the second at the first. Fifty spells would need well over a
	// thousand hand-authored pairs to cover the same ground, and every one of
	// them would need retuning whenever a spell changed.
	//
	// The mutation is directional, which is worth knowing while playing: the
	// live loadout is the element and the stored one is the shape, so tapping
	// the switch key and fusing the same two loadouts the other way round is a
	// genuinely different spell.
	//
	// One honest limit. "Chains inherit fire damage" is delivered by casting
	// the fire payload on every hooked body, not by editing the chain's own
	// damage type -- a SPEL's magnitude lives in its MagicEffects and has no
	// supported runtime edit, which is the same constraint modifiers already
	// work around. The victims burn, and they burn because a burn spell was
	// applied to them.
	//
	// Water is the exception that is mixed as matter. Fusing a hydromancy
	// loadout into another delivery stamps the water (ice/mist/blood/acid)
	// as a reagent: GPU SPH particles ride the shape, MixOf blends when the
	// catalog has a composite, and hits soak. The TES payload still hangs;
	// the water itself is in the spell, not only a second CastSpell.

	// Registers the configured keys with the input layer. Call once after
	// config load; safe to call again after a reload to pick up rebindings.
	void Init();

	// Polls the bindings. Handles the switch-key tap, so it must run every
	// frame for the chord to feel responsive.
	void Update(float a_seconds);

	// Whether the modifier has been held long enough that the next shot should
	// fuse. False when dual casting is disabled or the hardware cannot do it.
	[[nodiscard]] bool FusionRequested();

	// True when the player is asking for fusion but the Conduit's rank is too
	// low to resonate two patterns. Worth distinguishing from "not asking", so
	// the refusal can say why.
	[[nodiscard]] bool FusionDenied();

	[[nodiscard]] std::size_t Live();
	[[nodiscard]] std::size_t Stored();

	// Makes a_bank live. Dumps leftover energy from whatever the previous
	// loadout still had in the world. No-ops if a_bank is already live.
	std::size_t Select(std::size_t a_bank);

	// Makes a_bank live without dumping in-flight spells. Spell pages use this
	// so a stance swap is not a CollapseWorld. Previous live becomes stored.
	std::size_t Address(std::size_t a_bank);

	// Fusion partner without changing the live bank. Ignored when a_bank is
	// the live bank or out of range.
	void SetStored(std::size_t a_bank);

	// Favorite slot 0..7: live bank (Grid A / element) plus optional stored
	// bank (Grid B / delivery). stored -1 means "whatever was live before".
	[[nodiscard]] std::size_t FavoriteCount();
	[[nodiscard]] std::int32_t FavoriteLive(std::size_t a_slot);
	[[nodiscard]] std::int32_t FavoriteStored(std::size_t a_slot);
	bool SetFavorite(std::size_t a_slot, std::int32_t a_live, std::int32_t a_stored);
	bool ClearFavorite(std::size_t a_slot);
	[[nodiscard]] std::string DescribeFavorite(std::size_t a_slot);

	// Applies the mapping for a_slot: live bank + stored partner, then dumps
	// leftover energy if the live bank actually changed.
	std::size_t ApplyFavorite(std::size_t a_slot);

	// Swaps the current loadout with the stored 2nd. Returns the new live bank.
	std::size_t Switch();

	// Builds the mutated spell. Invalid with .error set when there is nothing
	// to fuse -- an empty second loadout, or a combined capacity the array
	// cannot hold -- so the caller can fall back to a plain cast rather than
	// eating the trigger pull.
	[[nodiscard]] Grid::CompiledSpell Mutate();

	// Same graft as Mutate(), for a pair that is not currently live. Templates
	// use this to preview a fuse pair without applying it. Cell lists are the
	// two hexes being fused so Unique copies cannot sneak in across banks.
	[[nodiscard]] Grid::CompiledSpell Mutate(
		const Grid::CompiledSpell&     a_element,
		const Grid::CompiledSpell&     a_shape,
		const std::vector<Grid::Cell>& a_elementCells,
		const std::vector<Grid::Cell>& a_shapeCells);

	// Payload spells the mutation grafts onto the delivery, in the order they
	// should be applied. Empty when the fusion is a pure behaviour swap.
	[[nodiscard]] std::string DescribeMutation();

	// Human-readable binding summary, for the log and any HUD.
	[[nodiscard]] std::string DescribeBindings();

	// Forgets held-key state. For a load.
	void Reset();
}
