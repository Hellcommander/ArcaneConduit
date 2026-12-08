Scriptname arc_riftfeature extends ObjectReference
{Floor feature props — hazards / bloom cache visibility follow rift state.

 FeatureKind:
  1 Low-grav mist HAZD
  2 Crush-grav rift HAZD
  4 Rift-teeth pull HAZD
  5 Bloom cache (only on Bloom floors while claimable)
 Song-quiet (3) deliberately leaves hazards dark.}

Int Property FeatureKind Auto

Event OnLoad()
    Sync()
    StartTimer(2.0, 1)
EndEvent

Event OnTimer(int aiTimerID)
    Sync()
    StartTimer(2.0, 1)
EndEvent

Function Sync()
    If !arc_conduitbridge.IsPluginActive() || !arc_conduitbridge.PlayerInRift()
        Disable(False)
        Return
    EndIf
    Int feat = arc_conduitbridge.GetRiftFeature()
    Int enc = arc_conduitbridge.GetRiftEncounter()
    Bool show = False
    If FeatureKind == 5
        ; Bloom floors, and boss floors once the boss pads are dead.
        show = (enc == 5 || enc == 6) && arc_conduitbridge.CanClaimRiftBloom()
    ElseIf FeatureKind == 3
        show = False
    Else
        show = (feat == FeatureKind)
    EndIf
    If show
        Enable(False)
    Else
        Disable(False)
    EndIf
EndFunction
