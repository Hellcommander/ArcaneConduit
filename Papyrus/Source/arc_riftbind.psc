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

; A Venworks Dynamic Scenes Engine scene for the next floor, staged in its
; level cell before the player arrives (RiftDungeon.cpp StageDseScene). The
; manager is DSE's own CellOnLoad activator with its default spawn group
; (random faction, Scene A); every marker is linked back to it with DSE's
; linked-ref keywords, so DSE spawns the scene when the cell loads. All DSE
; forms come in as arguments (the plugin finds them by EditorID): this
; script has no DSE dependency and DSE stays optional.
Function StageDseScene(ObjectReference akCenter, ObjectReference akBoss, ObjectReference akMin0, ObjectReference akMin1, ObjectReference akMin2, ObjectReference akMin3, ObjectReference akChest, Form akManager, Form akCenterBase, Form akMapBase, Form akBossBase, Form akMinionBase, Form akChestBase, Keyword kwCenter, Keyword kwMap, Keyword kwBoss, Keyword kwMinion, Keyword kwChest) Global
    If akCenter == None || akManager == None
        Return
    EndIf
    ObjectReference mgr = akCenter.PlaceAtMe(akManager, 1, true, false, false)
    If mgr == None
        Return
    EndIf
    LinkNew(akCenter, akCenterBase, mgr, kwCenter)
    LinkNew(akCenter, akMapBase, mgr, kwMap)
    LinkNew(akBoss, akBossBase, mgr, kwBoss)
    LinkNew(akMin0, akMinionBase, mgr, kwMinion)
    LinkNew(akMin1, akMinionBase, mgr, kwMinion)
    LinkNew(akMin2, akMinionBase, mgr, kwMinion)
    LinkNew(akMin3, akMinionBase, mgr, kwMinion)
    LinkNew(akChest, akChestBase, mgr, kwChest)
EndFunction

; One marker at akAt, linked to akManager with akKw (marker -> manager).
Function LinkNew(ObjectReference akAt, Form akBase, ObjectReference akManager, Keyword akKw) Global
    If akAt == None || akBase == None || akManager == None || akKw == None
        Return
    EndIf
    ObjectReference m = akAt.PlaceAtMe(akBase, 1, true, false, false)
    If m != None
        m.SetLinkedRef(akManager, akKw)
    EndIf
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
