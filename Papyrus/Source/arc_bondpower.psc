Scriptname arc_bondpower extends ActiveMagicEffect

Event OnEffectStart(ObjectReference akTarget, Actor akCaster, MagicEffect akBaseEffect, float afMagnitude, float afDuration)
    If akCaster == Game.GetPlayer() && akTarget == akCaster
        arc_shipbond.Open()
    EndIf
EndEvent
