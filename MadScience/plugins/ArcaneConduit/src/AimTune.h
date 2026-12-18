#pragma once

namespace ARC::AimTune
{
	// Live tuning of the Conduit's aim data (ZOOM ZM_Arc_Conduit_IronSights,
	// ArcaneConduit/tools/conduit_zoom.py) without restarting the game.
	//
	// The in-memory layout of a ZOOM form is not mapped in CommonLibSF. Init
	// finds it from vanilla records with values no other field has:
	//   ZM_Pacifier_IronSights   ZNAM a=-0.18 b=0.0535 c=0   -> a, b, c floats in a row
	//   ZM_Standard_Scope_x10    a=-5 c=10                   -> checks that row
	//   ZM_Novablast_ReflexSight zoom=-28                    -> the zoom float
	//   ZM_PumpShotgun           zoom=-22                    -> checks it
	// and only writes when every check agrees.
	//
	// Values come from Data\SFSE\Plugins\ArcaneConduit_AimTune.ini ([AimTune] fA fB
	// fC fZoom, iKey = DirectInput code, default F11). Pressing the key re-reads the
	// file and writes the values into the record; the log and a HUD line show what
	// was applied. Whether the camera takes a change at once or only on the next
	// aim or equip is unknown: aim again after pressing the key.
	void Init();
	void Update(float a_seconds);
}
