Scriptname arc_myconidra extends Actor
{Hunger registration, death spores, and feed notify for the Veilcrawler.

 Combat graph stays on the race. The plugin owns the feeding clock.}

Event OnLoad()
    arc_conduitbridge.RegisterMyconidra(Self)
EndEvent

Event OnDeath(ObjectReference akKiller)
    arc_conduitbridge.NotifyMyconidraDeath(Self)
    Form spore = arc_conduitbridge.GetSporeCluster()
    If spore
        PlaceAtMe(spore, 3, False, False, True)
    EndIf
    Actor player = Game.GetPlayer()
    If player && player.GetDistance(Self) <= 300.0
        Debug.Notification("Spore mist. The mire tastes of iron.")
        If arc_conduitbridge.OfferRyujinThornContract()
            Debug.Notification("Encrypted Ryujin uplink. They want Thorn Sac Glands.")
        EndIf
    EndIf
EndEvent

Event OnCombatStateChanged(ObjectReference akTarget, int aeCombatState)
    If aeCombatState == 1 && arc_conduitbridge.GetMyconidraHunger(Self) >= 2
        Debug.Notification("The cap goes dark. The Veilcrawler is starving.")
    EndIf
EndEvent
