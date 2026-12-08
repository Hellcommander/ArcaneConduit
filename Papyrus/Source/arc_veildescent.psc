Scriptname arc_veildescent extends ObjectReference
{Mode 0: Chaos Anchorage → Veil Nursery overlay pad (GetVeilMireMarker).
 Mode 1: ArcCELLVeilMire cave → pad (GetVeilMireMarker).
 Mode 2: pad → cave (GetVeilMireCaveMarker / Arc_REFR_MireWarp).}

Int Property Mode Auto

Event OnActivate(ObjectReference akActionRef)
    Actor player = akActionRef as Actor
    If player != Game.GetPlayer()
        Return
    EndIf

    ObjectReference dest = None
    If Mode == 0 || Mode == 1
        dest = arc_conduitbridge.GetVeilMireMarker()
    ElseIf Mode == 2
        dest = arc_conduitbridge.GetVeilMireCaveMarker()
    EndIf
    If dest == None
        Debug.Notification("The lane has no far end.")
        Return
    EndIf

    Game.FadeOutGame(True, True, 0.0, 0.45, True)
    player.MoveTo(dest)
    Utility.Wait(0.35)
    Game.FadeOutGame(False, True, 0.0, 0.7)
    If Mode == 0
        Debug.Notification("Veil Nursery landing. Wet iron and cap-light.")
        If arc_conduitbridge.IsPluginActive()
            If arc_conduitbridge.IsOverlayGenHooked()
                Debug.Trace("[ArcaneConduit] " + arc_conduitbridge.DescribeOverlayGen())
            EndIf
            If arc_conduitbridge.IsPlanetHeightHooked()
                Debug.Trace("[ArcaneConduit] " + arc_conduitbridge.DescribePlanetHeight())
            EndIf
            If arc_conduitbridge.IsContinentalHeightHooked()
                Debug.Trace("[ArcaneConduit] " + arc_conduitbridge.DescribeContinentalHeight())
            EndIf
            If arc_conduitbridge.IsOceanHeightHooked()
                Debug.Trace("[ArcaneConduit] " + arc_conduitbridge.DescribeOceanHeight())
            EndIf
            Debug.Trace("[ArcaneConduit] " + arc_conduitbridge.DescribeOverlayBiome())
        EndIf
    ElseIf Mode == 1
        Debug.Notification("Nursery pad. The cave mouth waits.")
    Else
        Debug.Notification("Veil Mire. Cap-light and wet stone.")
    EndIf
EndEvent
