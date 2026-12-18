#pragma once

#include <cstddef>

namespace ARC::CreatureFlight
{
	// Cheap creature flight (user design 2026-12-15): flyers keep walking the
	// ground below them -- navmesh AI and character controller untouched --
	// and only the visible body is lifted, through a non-animated FlyOffset
	// node in the creature's skeleton (ArcaneConduit/tools/fly_offset.py puts
	// it between the rig root and Root). Lifting the node lifts the whole
	// skinned body; animation never writes it.
	//
	// Cost: a scan every fScanSeconds over loaded actors near the player. Per
	// flyer, the node is looked up once per loaded model and written only when
	// the target height changes. Nothing runs per frame per creature.
	//
	// ArcaneConduit.ini [CreatureFlight]:
	//   bEnabled=1, fScanSeconds=0.5, fScanRange=150 (m)
	//   <race EditorID>=<height in metres>   e.g. Arc_Race_FogWisp=3.0
	// Step 1 (this): fixed heights per race. Planned next (TODO.md, Creature
	// flight height): lift kind x planet factor (PlanetContext), height kept
	// from the last known non-object ground, navmeshless steering like the
	// Robo-Kitten's.

	void Init();

	// Flyers currently lifted (for a log or HUD).
	[[nodiscard]] std::size_t Count();
}
