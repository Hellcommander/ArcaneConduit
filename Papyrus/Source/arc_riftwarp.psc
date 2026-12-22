Scriptname arc_riftwarp extends ActiveMagicEffect

Event OnEffectStart(ObjectReference akTarget, Actor akCaster, MagicEffect akBaseEffect, float afMagnitude, float afDuration)
    If akTarget != Game.GetPlayer() || (akCaster && akCaster != Game.GetPlayer())
        Return
    EndIf
    arc_anchorageguide guide = arc_anchorageguide.Current()
    If !guide
        Debug.Notification("Anchorage navigation plugin unavailable.")
        Return
    EndIf
    If akBaseEffect == guide.Entry(0x801)
        Utility.Wait(0.1)
        guide.Open()
    ElseIf akBaseEffect == guide.Entry(0x802) || akBaseEffect == arc_kittenremote_native.FormByEditorID("Arc_MGEF_RiftWarp")
        guide.Warp()
    EndIf
EndEvent
