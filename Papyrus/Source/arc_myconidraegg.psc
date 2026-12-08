Scriptname arc_myconidraegg extends ObjectReference
{Egg sac. Hatches a juvenile after 720 in-game minutes, or burns if struck.}

Event OnLoad()
    StartTimer(30.0, 1)
EndEvent

Event OnTimer(int aiTimerID)
    If arc_conduitbridge.MyconidraEggReady(Self)
        ActorBase juvenile = arc_conduitbridge.GetMyconidraJuvenile()
        If juvenile
            PlaceAtMe(juvenile as Form, 1, False, False, True)
            Debug.Notification("An egg sac splits. Something wet stands up.")
        EndIf
        arc_conduitbridge.NotifyMyconidraEggHatch(Self)
        Disable(False)
        Return
    EndIf
    StartTimer(30.0, 1)
EndEvent

Event OnActivate(ObjectReference akActionRef)
    If (akActionRef as Actor) != Game.GetPlayer()
        Return
    EndIf
    arc_conduitbridge.NotifyMyconidraEggDestroyed(Self)
    Debug.Notification("The sac bursts empty. No hatch.")
    Disable(False)
EndEvent
