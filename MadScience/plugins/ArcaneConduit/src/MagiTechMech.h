#pragma once

namespace ARC::MagiTechMech
{
	// Piloted Magi-Tech chassis. CreatureMount boards the NPC; this module
	// is the FormController: F on foot deploys from a mech core, F mounted
	// Essence-gates form swaps from MagiTechMechs.json, dismount recalls the
	// core, form abilities Fire() existing Conduit modules, hull HP bleed-
	// through to the pilot (fBleedThrough), and a cockpit seal (O2 / EnvDmg
	// / CO2 restored on the player; leak becomes hull HP). Mechs are
	// vehicles, not player transformations.

	void Init();
	void Update(float a_seconds);
	void Clear();
}
