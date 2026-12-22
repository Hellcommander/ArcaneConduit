Scriptname arc_livinghud Hidden Native

; A generation token prevents a delayed callback reopening the previous ship.
Int Function SyncSeat(Int sequence, Bool seated, ObjectReference target) Global Native
Bool Function SurfaceHelm(ObjectReference vessel) Global Native

Function Display(ObjectReference vessel, String payload, Int sequence) Global
    Actor player = Game.GetPlayer()
    SpaceshipReference ship = vessel as SpaceshipReference
    Bool seated = ship && player && player.GetSpaceship() == ship && player.GetSitState() == 3 && !ship.IsDead()
    Bool piloting = seated || (ship && player && ship == Game.GetPlayerHomeSpaceShip() && !ship.IsDead() && SurfaceHelm(ship))
    SpaceshipReference target = None
    If seated
        target = ship.GetCombatTarget()
    EndIf
    If !OSFUI.IsAvailable()
        SyncSeat(sequence, false, None)
        Return
    EndIf
    Int viewChange = SyncSeat(sequence, piloting, target)
    If viewChange < 0
        Return
    EndIf
    String modId = "arendeth.arcane-conduit"
    String viewId = "arendeth.arcane-conduit/living"
    If piloting
        OSFUI.SetState(modId, "animal", payload)
        If viewChange == 1 && !OSFUI.Open(viewId)
            SyncSeat(sequence, false, None)
        EndIf
    ElseIf viewChange == 2
        OSFUI.SetState(modId, "animal", "")
        OSFUI.Close(viewId)
    EndIf
EndFunction

