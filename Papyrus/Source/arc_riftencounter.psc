Scriptname arc_riftencounter extends Actor
{Show/hide this pad when Infinite Rift rolls a matching encounter.

 EncounterKind: 1 Wisp, 2 Shardback, 3 Riftling, 4 Leviathan.
 Bloom floors (5) keep wisps + shards as light fauna.
 Boss floors (6) field the Riftling + Leviathan pads; the plugin has already
 scaled their Health / damage for the floor before this enables them.}

Int Property EncounterKind Auto

Event OnLoad()
    Sync()
    StartTimer(2.5, 1)
EndEvent

Event OnTimer(int aiTimerID)
    Sync()
    StartTimer(2.5, 1)
EndEvent

Function Sync()
    If !arc_conduitbridge.IsPluginActive() || !arc_conduitbridge.PlayerInRift()
        Disable(False)
        Return
    EndIf
    Int enc = arc_conduitbridge.GetRiftEncounter()
    Bool show = False
    If enc == EncounterKind
        show = True
    ElseIf enc == 5 && EncounterKind <= 2
        show = True
    ElseIf enc == 6 && EncounterKind >= 3
        show = True
    EndIf
    If show
        If IsDisabled()
            Enable(False)
            If IsDead()
                Resurrect()
            EndIf
        EndIf
    Else
        If !IsDisabled()
            Disable(False)
        EndIf
    EndIf
EndFunction
