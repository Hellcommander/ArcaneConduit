#pragma once

namespace ARC::GripArchetype
{
	// The Conduit's own animation archetype (keyword AnimArcConduit on top of
	// AnimGripHeavy; ArcaneConduit/tools/conduit_grip_archetype.py).
	//
	// A race's weapon folder stacks come from
	// Meshes\AnimTextData\GeneratedSubgraphData\<race EditorID>.txt, read by the
	// race loader (rva 0xEFCA50, called from TESRace load 0xD33AE0 with the
	// path and the race's FormID). Our rows live in our own file,
	// ArcConduit_HumanRace.txt in "ArcaneConduit - Main.ba2", so no vanilla
	// table is replaced: Init hands that file to the same loader for HumanRace
	// once the data has loaded. The loader adds rows; it does not clear the
	// race's vanilla ones (FUN_14030de10 registers each row).
	//
	// Logs whether the keyword resolves and what the loader returned.
	void Init();
}
