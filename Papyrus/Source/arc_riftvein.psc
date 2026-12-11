Scriptname arc_riftvein extends ObjectReference
{Infinite Rift ore vein (stage 2). Breaking it only disables the piece.}

; The plugin (RiftDungeon.cpp) sees the vein gone, pays out its ore, and
; remembers it as mined for this floor, so the script needs no properties.
Event OnActivate(ObjectReference akActionRef)
    If akActionRef != Game.GetPlayer()
        Return
    EndIf
    Disable(False)
EndEvent
