Scriptname arc_riftbind
{Infinite Rift bind helpers called by the plugin (RiftDungeon.cpp).}

; MoveTo through Papyrus so a persistent ref changes cell the way the engine
; expects. Used once per ref to move the old Veil Mire cave refs
; (ArcaneConduit.esm) into the cave of ArcaneConduit_Rift.esm.
Function MoveRefTo(ObjectReference akRef, ObjectReference akDest) Global
    If akRef == None || akDest == None
        Return
    EndIf
    akRef.MoveTo(akDest)
EndFunction

; The player stepped into a Rift ring (entrance in the cave, gate on a floor):
; the plugin activates that ring's console for them, so the ring is the door.
Function ActivateBy(ObjectReference akTarget, ObjectReference akBy) Global
    If akTarget == None || akBy == None
        Return
    EndIf
    akTarget.Activate(akBy)
EndFunction

; One enemy from a leveled list (or an NPC) at a floor pad marker.
Function SpawnAt(ObjectReference akPad, Form akBase) Global
    If akPad == None || akBase == None
        Return
    EndIf
    akPad.PlaceAtMe(akBase, 1, false, false, true)
EndFunction

; Remove a leftover Rift enemy when its level cell is used again.
Function Remove(ObjectReference akRef) Global
    If akRef == None
        Return
    EndIf
    akRef.Disable()
    akRef.Delete()
EndFunction

; Re-place one drawn piece of a level's pool (floor tile, stair, light):
; Disable / SetPosition / Enable so its collision moves with it.
Function Place(ObjectReference akRef, Float afX, Float afY, Float afZ) Global
    If akRef == None
        Return
    EndIf
    akRef.Disable()
    akRef.SetPosition(afX, afY, afZ)
    akRef.Enable()
EndFunction

; Show or hide one piece of a level's pool (an ore vein that is whole or mined).
Function SetOn(ObjectReference akRef, Bool abOn) Global
    If akRef == None
        Return
    EndIf
    If abOn
        akRef.Enable()
    Else
        akRef.Disable()
    EndIf
EndFunction

; Ore from a mined vein.
Function Give(ObjectReference akWho, Form akItem, Int aiCount) Global
    If akWho == None || akItem == None || aiCount <= 0
        Return
    EndIf
    akWho.AddItem(akItem, aiCount)
EndFunction
