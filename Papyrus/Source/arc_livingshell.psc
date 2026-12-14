ScriptName arc_livingshell extends Actor
; One hollow STAT per live loaded actor. The load sweep also
; checks the reciprocal link after save restoration.
int ShellFormID = 0x805 Const
string ShellPlugin = "ArcaneConduit_LivingShips.esm" Const
int SyncTimer = 1 Const
float SyncSeconds = 0.5 Const
float MoveTolerance = 0.05 Const
float TurnTolerance = 0.5 Const
ObjectReference Shell
bool Placing = false
SpaceshipReference Vessel
bool Following = false
ObjectReference[] Stations
bool Furnishing = false

Function ClearStations()
    int i = 0
    While Stations && i < Stations.Length
        ObjectReference old = Stations[i]
        Stations[i] = None
        If old && !old.IsDeleted()
            old.DisableNoWait()
            old.Delete()
        EndIf
        i += 1
    EndWhile
EndFunction

Function FitStation(int slot, int localID, float x, float y, float yaw)
    ObjectReference bench = Stations[slot]
    float heading = GetAngleZ()
    float dx = x * Math.Cos(heading) + y * Math.Sin(heading)
    float dy = y * Math.Cos(heading) - x * Math.Sin(heading)
    If !bench || bench.IsDeleted()
        Form furnitureBase = Game.GetFormFromFile(localID, ShellPlugin)
        If !furnitureBase
            Return
        EndIf
        bench = PlaceAtMe(furnitureBase, 1, false, true, true, None, None, false)
        Stations[slot] = bench
    ElseIf Math.Abs(bench.GetPositionX() - GetPositionX() - dx) < MoveTolerance && Math.Abs(bench.GetPositionY() - GetPositionY() - dy) < MoveTolerance && Math.Abs(bench.GetPositionZ() - GetPositionZ() - 4.65) < MoveTolerance && DeltaAngle(bench.GetAngleZ(), heading + yaw) < TurnTolerance
        Return
    EndIf
    If bench
        bench.MoveTo(Self, dx, dy, 4.65, false)
        bench.SetAngle(0.0, 0.0, heading + yaw)
        If Stations[slot] == bench && ActiveHull()
            bench.EnableNoWait()
        EndIf
    EndIf
EndFunction

Function FitCabin()
    If Furnishing
        Return
    EndIf
    Furnishing = true
    If !Stations
        Stations = new ObjectReference[3]
    EndIf
    FitStation(0, 0x806, 0.10, -1.95, 90.0)
    FitStation(1, 0x807, -2.69, 1.18, -90.0)
    FitStation(2, 0x808, 0.48, 0.00, 90.0)
    If !ActiveHull() || !Shell || (Vessel && !Vessel.IsLanded())
        ClearStations()
    EndIf
    Furnishing = false
EndFunction

bool Function BindShip(SpaceshipReference akShip)
    If !akShip || !akShip.IsLanded() || akShip.IsDeleted() || (Vessel && Vessel != akShip)
        Return false
    EndIf
    Vessel = akShip
    StartTimer(0.05, SyncTimer)
    Return true
EndFunction

SpaceshipReference Function BoundShip()
    Return Vessel
EndFunction

; Move only the proxy. The ship owns its interior, cargo and crew.
bool Function FollowShip()
    If !Vessel
        Return false
    EndIf
    If Vessel.IsDeleted() || Vessel.IsDisabled() || !Vessel.Is3DLoaded()
        RemoveShell()
        arc_livingpilot.Release(Self)
        Return false
    EndIf
    bool flying = !Vessel.IsLanded()
    If !Following
        Following = true
        If GetDistance(Vessel) > MoveTolerance || DeltaAngle(GetAngleZ(), Vessel.GetAngleZ()) > TurnTolerance || DeltaAngle(GetAngleX(), Vessel.GetAngleX()) > TurnTolerance || DeltaAngle(GetAngleY(), Vessel.GetAngleY()) > TurnTolerance
            MoveTo(Vessel)
        EndIf
        arc_livingpilot.Track(Self, Vessel, flying)
        Following = false
    EndIf
    Return flying
EndFunction

Form Function ShellBase()
    Return Game.GetFormFromFile(ShellFormID, ShellPlugin)
EndFunction

bool Function ActiveHull()
    Return !IsDeleted() && !IsDisabled() && !IsDead() && Is3DLoaded()
EndFunction

bool Function OwnsShell(ObjectReference akShell)
    Return akShell == Shell && ActiveHull()
EndFunction

Function RemoveShell()
    CancelTimer(SyncTimer)
    ClearStations()
    ObjectReference oldShell = Shell
    Shell = None
    If oldShell && !oldShell.IsDeleted()
        oldShell.SetLinkedRef(None)
        oldShell.DisableNoWait()
        oldShell.Delete()
    EndIf
EndFunction

Function PlaceShell()
    If Placing || !ActiveHull()
        Return
    EndIf
    Placing = true
    Form base = ShellBase()
    If base && (!Shell || Shell.IsDeleted())
        Shell = PlaceAtMe(base, 1, false, false, true, None, None, false)
    EndIf
    If Shell && ActiveHull()
        Shell.SetLinkedRef(Self)
        Shell.MoveTo(Self)
    ElseIf !ActiveHull()
        RemoveShell()
    EndIf
    Placing = false
EndFunction

float Function DeltaAngle(float a, float b)
    float d = Math.Abs(a - b)
    If d > 180.0
        d = 360.0 - d
    EndIf
    Return Math.Abs(d)
EndFunction

Function SyncShell()
    If !Shell || Shell.IsDeleted()
        PlaceShell()
        Return
    EndIf
    If Shell.GetDistance(Self) > MoveTolerance || DeltaAngle(Shell.GetAngleZ(), GetAngleZ()) > TurnTolerance || DeltaAngle(Shell.GetAngleX(), GetAngleX()) > TurnTolerance || DeltaAngle(Shell.GetAngleY(), GetAngleY()) > TurnTolerance
        Shell.MoveTo(Self)
    EndIf
EndFunction

Event OnLoad()
    RegisterForRemoteEvent(Game.GetPlayer(), "OnPlayerLoadGame")
    PlaceShell()
    StartTimer(SyncSeconds, SyncTimer)
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    StartTimer(1.0, SyncTimer)
EndEvent

Event OnUnload()
    If Vessel
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnDeath(ObjectReference akKiller)
    If Vessel
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID != SyncTimer
        Return
    EndIf
    If !ActiveHull()
        If Vessel
            arc_livingpilot.Release(Self)
        EndIf
        RemoveShell()
        Return
    EndIf
    bool airborne = FollowShip()
    If Vessel && (Vessel.IsDeleted() || Vessel.IsDisabled() || !Vessel.Is3DLoaded())
        If !Vessel.IsDeleted()
            StartTimer(1.0, SyncTimer)
        EndIf
        Return
    EndIf
    SyncShell()
    If airborne
        If Stations && (Stations[0] || Stations[1] || Stations[2])
            ClearStations()
        EndIf
        StartTimer(0.033, SyncTimer)
    Else
        If Shell
            FitCabin()
        EndIf
        StartTimer(SyncSeconds, SyncTimer)
    EndIf
EndEvent

