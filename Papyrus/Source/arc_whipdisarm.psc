Scriptname arc_whipdisarm Hidden

; The VM can run after a weapon swap. Never substitute the current weapon.
Function ReleaseGrip(Actor wielder, Actor foe, Form expected, Int hand) Global
    If !wielder || !foe || !expected || wielder != Game.GetPlayer() || wielder == foe
        Return
    EndIf
    If hand < 0 || hand > 1 || foe.IsDead() || foe.IsDisabled() || foe.IsDeleted() || !foe.IsWeaponDrawn()
        Return
    EndIf
    If !foe.IsHostileToActor(wielder) || foe.IsPlayerTeammate() || foe.GetParentCell() != wielder.GetParentCell()
        Return
    EndIf
    ; DropObject addresses a base form. With duplicates we cannot safely
    ; distinguish the equipped instance from a differently modified spare.
    If foe.GetEquippedWeapon(hand) != expected || foe.GetItemCount(expected) != 1
        Return
    EndIf
    foe.UnequipItem(expected, false, true)
    If foe.IsEquipped(expected) || foe.GetItemCount(expected) != 1
        Return
    EndIf
    ObjectReference loose = foe.DropObject(expected, 1)
    If loose
        Float dx = wielder.GetPositionX() - foe.GetPositionX()
        Float dy = wielder.GetPositionY() - foe.GetPositionY()
        Float span = Math.Sqrt(dx*dx + dy*dy)
        If span > 0.01
            loose.ApplyHavokImpulse(dx/span, dy/span, 0.28, 8.0)
        EndIf
        Debug.Notification("Weapon disarmed")
    ElseIf !foe.IsDead() && !foe.GetEquippedWeapon(hand) && foe.GetItemCount(expected) == 1
        foe.EquipItem(expected, false, true)
    EndIf
EndFunction
