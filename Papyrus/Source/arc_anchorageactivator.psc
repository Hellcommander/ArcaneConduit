Scriptname arc_anchorageactivator extends ObjectReference
{Salvage wreck / rift seed / Midwife contract / bazaar / Choir.

 Enable/Disable follows the living cycle so a collapsed blossom cannot be
 harvested, and a Lockdown window hides every claim. Mode 4 (Choir) holds
 Bloom; it does not imprint a hull. Taming is Xeno Master, not this script.}

Int Property Mode Auto

Int lastPhase = -1

Event OnLoad()
    SyncPhase()
    StartTimer(6.0, 1)
EndEvent

Event OnTimer(int aiTimerID)
    SyncPhase()
    StartTimer(6.0, 1)
EndEvent

Event OnActivate(ObjectReference akActionRef)
    If (akActionRef as Actor) != Game.GetPlayer()
        Return
    EndIf

    If Mode == 4
        If !arc_conduitbridge.TryChoirSing()
            Debug.Notification("The Choir is silent this bloom.")
            Return
        EndIf
        Debug.Notification("The Choir of Veins holds the blossom open.")
        Debug.Notification(arc_conduitbridge.GetAnchorageHudLine())
        Return
    EndIf

    If Mode == 3
        Int cost = arc_conduitbridge.GetAnchorageAuctionCost()
        If arc_conduitbridge.GetAnchorageCredits() < cost
            Debug.Notification("The bazaar wants " + cost as String + " credits.")
            Return
        EndIf
    EndIf

    If !arc_conduitbridge.CanClaimAnchorage(Mode)
        Debug.Notification("Nothing answers. Wrong window, or this claim is spent.")
        Return
    EndIf
    If !arc_conduitbridge.ClaimAnchorage(Mode)
        Return
    EndIf

    Keyword hull = arc_conduitbridge.GetBiometalKeyword()
    SpaceshipReference ship = Game.GetPlayer().GetSpaceship()
    If hull != None && ship != None
        ship.AddKeyword(hull)
    EndIf

    Form loot = arc_conduitbridge.GetAnchorageSourceItem()
    If loot != None
        Game.GetPlayer().AddItem(loot, 1)
    EndIf

    If Mode == 0
        Debug.Notification("Hatchling hull imprinted from the wreck.")
    ElseIf Mode == 1
        Debug.Notification("Rift seed takes root in the hull.")
    ElseIf Mode == 2
        Debug.Notification("The Midwife gifts a Hatchling hull.")
    ElseIf Mode == 3
        Debug.Notification("Auction closed. Juvenile hull is yours.")
    EndIf
    Debug.Notification(arc_conduitbridge.GetAnchorageHudLine())
    Disable(False)
EndEvent

Function SyncPhase()
    Int phase = arc_conduitbridge.GetAnchoragePhase()
    If phase != lastPhase
        If lastPhase >= 0 && Mode == 0
            Debug.Notification(arc_conduitbridge.GetAnchorageHudLine())
        EndIf
        lastPhase = phase
    EndIf
    If arc_conduitbridge.CanClaimAnchorage(Mode)
        Enable(False)
    Else
        Disable(False)
    EndIf
EndFunction
