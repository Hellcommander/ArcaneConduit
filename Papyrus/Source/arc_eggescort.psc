Scriptname arc_eggescort extends Actor
; A visual companion only. No ship AI, weapons, boarding or cabin scripts.
bool Busy = false
bool Gone = false
bool SpaceMode = false
float DodgeUntil = 0.0
float Side = 1.0
bool Emerging = false

; Swap incompatible skeletons only after the old form has withdrawn.
Function ChangeForm(Form shape)
    If Gone || !shape
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    Keyword eggKey = arc_unityegg.Link()
    If !eggKey || pilot.GetLinkedRef(eggKey) != Self
        Return
    EndIf
    arc_eggescort fresh = pilot.PlaceAtMe(shape, 1, true, true, false) as arc_eggescort
    If !fresh
        Return
    EndIf
    CancelTimer(1)
    If !IsDisabled() && Is3DLoaded()
        StopTranslation()
        float original = GetScale()
        int n = 5
        While n > 0 && !Gone
            SetAlpha(n / 6.0)
            SetScale(original * (0.4 + n * 0.1))
            Utility.Wait(0.06)
            n -= 1
        EndWhile
    EndIf
    If Gone || pilot.GetLinkedRef(eggKey) != Self
        fresh.Dismiss()
        Return
    EndIf
    pilot.SetLinkedRef(fresh, eggKey)
    Dismiss()
    fresh.Wake(true)
EndFunction

Function Dismiss()
    Gone = true
    CancelTimer(1)
    Keyword eggKey = arc_unityegg.Link()
    Actor pilot = Game.GetPlayer()
    If eggKey && pilot.GetLinkedRef(eggKey) == Self
        pilot.SetLinkedRef(None, eggKey)
    EndIf
    StopTranslation()
    DisableNoWait()
    Delete()
EndFunction

Function Wake(bool morph = false)
    If Gone || Busy
        Return
    EndIf
    SetGhost(true)
    SetNotShowOnStealthMeter(true)
    IgnoreFriendlyHits(true)
    SetAttackActorOnSight(false)
    EnableAI(false)
    BlockActivation(true)
    If morph
        Emerging = true
    EndIf
    StartTimer(0.1, 1)
EndFunction

Event OnTimer(int timerID)
    If Busy || Gone
        Return
    EndIf
    Busy = true
    Step()
    Busy = false
    If !Gone
        StartTimer(0.2, 1)
    EndIf
EndEvent

Function Step()
    Actor pilot = Game.GetPlayer()
    Keyword eggKey = arc_unityegg.Link()
    If !eggKey || pilot.GetLinkedRef(eggKey) != Self
        Dismiss()
        Return
    EndIf
    ObjectReference anchor = pilot
    SpaceshipReference craft = pilot.GetSpaceship()
    bool space = craft && !craft.IsLanded() && craft.Is3DLoaded() && pilot.GetSitState() == 3
    If space
        anchor = craft
    ElseIf pilot.IsInInterior() || pilot.GetCurrentShipRef() || pilot.IsInSpace() || pilot.IsDead()
        If !IsDisabled()
            StopTranslation()
            DisableNoWait()
        EndIf
        Return
    EndIf
    float lateral = 9.0
    float back = 12.0
    float lift = 8.0
    float speed = 36.0
    float radius = 6.0
    float size = 0.18
    If space
        lateral = 85.0
        back = 75.0
        lift = 40.0
        speed = 420.0
        radius = 35.0
        size = 1.0
    EndIf
    If IsDisabled() || space != SpaceMode || GetWorldSpace() != anchor.GetWorldSpace() || (!anchor.GetWorldSpace() && GetParentCell() != anchor.GetParentCell()) || GetDistance(anchor) > back * 8.0
        SpaceMode = space
        StopTranslation()
        MoveTo(anchor, lateral, -back, lift)
        If Emerging
            SetAlpha(0.0)
            SetScale(size * 0.4)
        Else
            SetScale(size)
        EndIf
        EnableNoWait()
        Return
    EndIf
    If !Is3DLoaded()
        Return
    EndIf
    If Emerging
        Emerging = false
        int n = 1
        While n <= 6 && !Gone
            SetScale(size * (0.4 + n * 0.1))
            SetAlpha(n / 6.0)
            Utility.Wait(0.06)
            n += 1
        EndWhile
        Return
    EndIf
    If IsInCombat()
        StopCombat()
    EndIf
    float now = Utility.GetCurrentRealTime()
    If now >= DodgeUntil || DodgeUntil > now + 2.0
        DodgeUntil = 0.0
        If arc_unityegg.Incoming(Self, radius)
            Side = -Side
            DodgeUntil = now + 1.2
        EndIf
    EndIf
    If DodgeUntil > now
        lift += radius * 1.5
        speed *= 2.0
    EndIf
    float yaw = anchor.GetAngleZ()
    lateral *= Side
    float dx = lateral * Math.Cos(yaw) - back * Math.Sin(yaw)
    float dy = -lateral * Math.Sin(yaw) - back * Math.Cos(yaw)
    TranslateTo(anchor.GetPositionX()+dx, anchor.GetPositionY()+dy, anchor.GetPositionZ()+lift, 0.0, 0.0, yaw, speed, 160.0)
EndFunction
