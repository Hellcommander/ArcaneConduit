Scriptname arc_riftwarp extends ActiveMagicEffect
{Spends essence and MoveTo's the ship onto the Chaos Anchorage warp marker.

 The plugin owns the cost and the Lockdown refusal. This script only fades
 and relocates once TryAnchorageWarp returns true.}

Event OnEffectStart(ObjectReference akTarget, Actor akCaster, MagicEffect akBaseEffect, float afMagnitude, float afDuration)
    Actor caster = akCaster
    If caster == None
        caster = Game.GetPlayer()
    EndIf
    If caster == None
        Return
    EndIf
    If !arc_conduitbridge.TryAnchorageWarp()
        If arc_conduitbridge.GetAnchoragePhase() == 3 && !arc_conduitbridge.PlayerInAnchorage()
            Debug.Notification("The lane is sealed. Chaos Anchorage is in Lockdown.")
        Else
            Debug.Notification("Not enough Arcane Essence to tear a lane.")
        EndIf
        Return
    EndIf

    ObjectReference dest = arc_conduitbridge.GetAnchorageMarker()
    If dest == None
        Debug.Notification("The warp marker is missing from the load order.")
        Return
    EndIf

    Game.FadeOutGame(True, True, 0.0, 0.45, True)
    SpaceshipReference ship = caster.GetSpaceship()
    If ship
        ship.MoveTo(dest)
    Else
        caster.MoveTo(dest)
    EndIf
    Utility.Wait(0.35)
    Game.FadeOutGame(False, True, 0.0, 0.7)
    Debug.Notification("Chaos Anchorage. The veil holds.")
EndEvent
