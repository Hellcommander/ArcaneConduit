Scriptname arc_hydromeycel extends Actor
{Mist Crawler registration and death notify.

 Combat and the Rest/Alert/Mist/Hunt mist FSM live in the plugin
 (Hydromeycel.cpp scans KW_HydromeycelSpecies). This script is the same
 OnLoad / OnDeath hook Myconidra uses so a placed ACHR is in the live
 set before the first scan, and death VFX does not wait on the tick.}

Event OnLoad()
    arc_conduitbridge.RegisterHydromeycel(Self)
EndEvent

Event OnDeath(ObjectReference akKiller)
    arc_conduitbridge.NotifyHydromeycelDeath(Self)
EndEvent
