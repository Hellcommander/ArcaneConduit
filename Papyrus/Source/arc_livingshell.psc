ScriptName arc_livingshell extends Actor
{Living ships: gives a ship-creature its walkable shell. Collision on the actor's own bones blocks no character
(2026-12-12), so the solid skin is a separate static (Arc_Stat_LivingSharkShell, a hollow skin-shaped collision
model with no render geometry) that this script places on the actor's pose when it loads, keeps there while it
is loaded, and deletes when it unloads. Attached to Arc_NPC_LivingShark by build_livingships_plugin.py.}

int ShellFormID = 0x805 Const
string ShellPlugin = "ArcaneConduit_LivingShips.esm" Const
int SyncTimer = 1 Const
float SyncSeconds = 0.5 Const
float MoveTolerance = 0.05 Const     ; same units as GetDistance; anything smaller is left alone
float TurnTolerance = 0.5 Const      ; degrees

ObjectReference Shell

Form Function ShellBase()
	Return Game.GetFormFromFile(ShellFormID, ShellPlugin)
EndFunction

Function PlaceShell()
	If Shell && !Shell.IsDeleted()
		Shell.MoveTo(Self)
		Return
	EndIf
	Form base = ShellBase()
	If !base
		Debug.Trace("arc_livingshell: shell base " + ShellPlugin + ":" + ShellFormID + " not found")
		Return
	EndIf
	Shell = PlaceAtMe(base, 1, false, false, true, None, None, false)
	If Shell
		Shell.MoveTo(Self)
	EndIf
EndFunction

Function RemoveShell()
	If Shell
		Shell.Delete()
		Shell = None
	EndIf
EndFunction

Function SyncShell()
	If !Shell || Shell.IsDeleted()
		PlaceShell()
		Return
	EndIf
	float turn = Math.Abs(Shell.GetAngleZ() - GetAngleZ())
	If turn > 180.0
		turn = 360.0 - turn
	EndIf
	If Shell.GetDistance(Self) > MoveTolerance || turn > TurnTolerance
		Shell.MoveTo(Self)
	EndIf
EndFunction

Event OnLoad()
	PlaceShell()
	StartTimer(SyncSeconds, SyncTimer)
EndEvent

Event OnUnload()
	CancelTimer(SyncTimer)
	RemoveShell()
EndEvent

Event OnTimer(int aiTimerID)
	If aiTimerID != SyncTimer
		Return
	EndIf
	If Is3DLoaded()
		SyncShell()
		StartTimer(SyncSeconds, SyncTimer)
	EndIf
EndEvent
