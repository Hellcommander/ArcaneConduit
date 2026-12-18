#pragma once

#include <string_view>

// Living Conduit: MaterialID strip / barrel-rails tint while Arc_Weap_Conduit
// is equipped, plus energy-reactive scale on Conduit_* mesh nodes (FLP absorb /
// expand / compress tags). Spell-mod VisualFx rides on top of that dry mesh
// (warp, rod spin, EFSH grade). Hydra armed = turret charge on weave/rods,
// not a different gun mesh. Authored fire/idle clips are CALUMI .af.

namespace RE { class SpellItem; }
namespace ARC::ConduitVisuals
{
	// Registers the equip sink and the bus subscriptions that feed Update.
	// Call once after data load.
	void Install();

	void Update(float a_seconds);
	void CancelCast();
	void ReportCharge(float fraction);

	// Fire-sequence pulse. a_energy is 0..1 (capacity load). a_material /
	// a_school are Catalog + physics-school tags from the compiled branch.
	enum class Pattern { Outward, Self, Ward, Cloak, Channel, Place, Creature, Turret };
	Pattern SummonPattern(RE::SpellItem* spell, Pattern fallback);
	void Pulse(float a_energy, std::string_view a_material, std::string_view a_school,
		Pattern a_pattern = Pattern::Outward, std::string_view a_partner = {}, bool a_fused = false);
}
