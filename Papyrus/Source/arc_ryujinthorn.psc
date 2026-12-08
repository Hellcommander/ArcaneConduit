Scriptname arc_ryujinthorn extends ObjectReference
{Ryujin Thorn Patent drop uplink.

 Mode 0 — Transmit: spend Thorn Sac Glands for an encrypted payout.
 Mode 1 — Purge: destroy the contract slate, keep the glands.}

Int Property Mode Auto

Int Function RequiredGlands()
    Return 3
EndFunction

Event OnActivate(ObjectReference akActionRef)
    Actor player = akActionRef as Actor
    If player != Game.GetPlayer()
        Return
    EndIf

    Form sac = arc_conduitbridge.GetThornSac()
    Form contract = arc_conduitbridge.GetRyujinContract()
    Form payout = arc_conduitbridge.GetRyujinPayout()
    If !sac || !contract
        Debug.Notification("Uplink dead. No patent thread.")
        Return
    EndIf

    Int stage = arc_conduitbridge.GetRyujinThornStage()
    If stage >= 2
        If stage == 2
            Debug.Notification("Thread closed. Ryujin already paid.")
        Else
            Debug.Notification("Thread cold. You purged the uplink.")
        EndIf
        Return
    EndIf

    If Mode == 1
        Int held = player.GetItemCount(contract)
        If held > 0
            player.RemoveItem(contract, held, True)
        EndIf
        arc_conduitbridge.SetRyujinThornStage(3)
        Debug.Notification("Uplink purged. The glands stay yours.")
        Return
    EndIf

    ; Mode 0 — transmit
    Int n = player.GetItemCount(sac)
    Int need = RequiredGlands()
    If n < need
        Debug.Notification("Need " + need + " Thorn Sac Glands. Holding " + n + ".")
        Return
    EndIf

    player.RemoveItem(sac, need, True)
    If payout
        player.AddItem(payout, 1, False)
    EndIf
    Int cHeld = player.GetItemCount(contract)
    If cHeld > 0
        player.RemoveItem(contract, cHeld, True)
    EndIf
    arc_conduitbridge.SetRyujinThornStage(2)
    Debug.Notification("Transfer sealed. Ryujin owns the patent thread.")
EndEvent
