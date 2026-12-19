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
; Actor-space metres. The low port ramp is below the walkable floor.
float DeckX = -2.05 Const
float DeckY = -1.80 Const
float DeckZ = 4.70 Const
float RampX = -3.49 Const
float RampY = -1.27 Const
float ReturnX
float ReturnY
float ReturnZ
float ConfirmUntil = 0.0
bool Inside = false
bool Crossing = false
bool ConfirmPilot = false
float HelmX = -1.45 Const
float HelmY = 3.55 Const
float GuestX = -2.23 Const
float GuestY = -0.43 Const
Actor Passenger
float GuestReturnX
float GuestReturnY
float GuestReturnZ

SQ_PlayerShipScript Function ShipQuest()
    Return Game.GetFormFromFile(0x174A2, "Starfield.esm") as SQ_PlayerShipScript
EndFunction

bool Function NearHelm(Actor player)
    If !Inside || !Vessel || !CabinReady()
        Return false
    EndIf
    float heading = Shell.GetAngleZ()
    float dx = player.GetPositionX() - Shell.GetPositionX()
    float dy = player.GetPositionY() - Shell.GetPositionY()
    float localX = dx * Math.Cos(heading) - dy * Math.Sin(heading)
    float localY = dx * Math.Sin(heading) + dy * Math.Cos(heading)
    Return Math.Abs(localX - HelmX) <= 0.55 && Math.Abs(localY - HelmY) <= 0.65 && Math.Abs(player.GetPositionZ() - Shell.GetPositionZ() - DeckZ) < 0.6
EndFunction

bool Function FreeToMove(Actor guest)
    Return guest && !guest.IsDeleted() && !guest.IsDisabled() && guest.Is3DLoaded() && !guest.IsDead() && !guest.IsInCombat() && !guest.IsInScene() && !guest.IsOnMount() && !guest.IsFlying() && !guest.IsInKillMove() && guest.GetSitState() == 0 && guest.GetSleepState() == 0 && !guest.GetFurnitureUsing() && guest.IsBleedingOut() == 0
EndFunction

Function InviteFollower(Actor player)
    SQ_PlayerShipScript questRef = ShipQuest()
    If Passenger || !questRef || !questRef.SQ_Followers || !CabinReady()
        Return
    EndIf
    Actor[] party = questRef.SQ_Followers.GetFollowers(true, false)
    int i = 0
    While party && i < party.Length
        Actor guest = party[i]
        If guest && guest != player && guest != Self && guest.IsPlayerTeammate() && guest.GetRace() == player.GetRace() && guest.GetParentCell() == Shell.GetParentCell() && guest.GetDistance(Shell) < 9.0 && FreeToMove(guest)
            float dx = guest.GetPositionX() - Shell.GetPositionX()
            float dy = guest.GetPositionY() - Shell.GetPositionY()
            float dz = guest.GetPositionZ() - Shell.GetPositionZ()
            float heading = Shell.GetAngleZ()
            float targetX = GuestX * Math.Cos(heading) + GuestY * Math.Sin(heading)
            float targetY = GuestY * Math.Cos(heading) - GuestX * Math.Sin(heading)
            float separation = (dx - ReturnX) * (dx - ReturnX) + (dy - ReturnY) * (dy - ReturnY)
            If separation >= 1.44 && Math.Abs(dz) < 1.0 && dx * Math.Cos(heading) - dy * Math.Sin(heading) < RampX && !Game.FindClosestActor(Shell.GetPositionX() + targetX, Shell.GetPositionY() + targetY, Shell.GetPositionZ() + DeckZ, 0.9)
                GuestReturnX = dx
                GuestReturnY = dy
                GuestReturnZ = dz
                Passenger = guest
                guest.MoveTo(Shell, targetX, targetY, DeckZ, false)
                Return
            EndIf
        EndIf
        i += 1
    EndWhile
EndFunction

; Never pull a follower back from a native warp or a different cell.
bool Function GuestOnDeck()
    If !Passenger
        Return false
    EndIf
    If Passenger.IsDeleted() || Passenger.IsDead() || Passenger.IsDisabled() || !Shell || Shell.IsDeleted() || Passenger.GetParentCell() != Shell.GetParentCell() || Passenger.GetDistance(Shell) > 10.0 || Math.Abs(Passenger.GetPositionZ() - Shell.GetPositionZ() - DeckZ) > 1.5
        Passenger = None
    EndIf
    Return Passenger != None
EndFunction

bool Function ReturnGuest()
    If !GuestOnDeck()
        Return true
    EndIf
    If !FreeToMove(Passenger) || Game.FindClosestActor(Shell.GetPositionX() + GuestReturnX, Shell.GetPositionY() + GuestReturnY, Shell.GetPositionZ() + GuestReturnZ, 0.8)
        Return false
    EndIf
    Passenger.MoveTo(Shell, GuestReturnX, GuestReturnY, GuestReturnZ, false)
    Return !GuestOnDeck()
EndFunction

ObjectReference Function PilotSeat()
    If !Vessel || !CabinReady() || Game.GetPlayerHomeSpaceShip() != Vessel || GetDistance(Vessel) > MoveTolerance
        Return None
    EndIf
    ObjectReference[] doors = Vessel.GetExteriorLoadDoors()
    If !doors || doors.Length == 0 || !doors[0] || doors[0].IsLocked() || doors[0].IsDoorInaccessible() || doors[0].IsDisabled()
        Return None
    EndIf
    SQ_PlayerShipScript questRef = ShipQuest()
    If !questRef || !questRef.PlayerShipPilotSeat
        Return None
    EndIf
    ObjectReference seat = questRef.PlayerShipPilotSeat.GetRef()
    If !seat || seat.IsDeleted() || seat.IsDisabled() || !seat.GetParentCell() || seat.GetCurrentShipRef() != Vessel || seat.IsActivationBlocked() || seat.IsFurnitureInUse()
        Return None
    EndIf
    Return seat
EndFunction

Function TakeHelm(Actor player)
    If !Crossing || player != Game.GetPlayer() || !NearHelm(player) || !FreeToMove(player)
        Return
    EndIf
    ObjectReference seat = PilotSeat()
    If !seat
        Debug.Notification("Pilot seat unavailable. Move aft to exit.")
        Return
    EndIf
    If !ReturnGuest() || PilotSeat() != seat
        Debug.Notification("Unable to clear the cabin. Try again.")
        Return
    EndIf
    player.MoveTo(seat)
    If player.GetCurrentShipRef() != Vessel
        Debug.Notification("Unable to enter the bound ship.")
        Return
    EndIf
    Inside = false
    If Game.GetPlayerHomeSpaceShip() != Vessel || seat.IsFurnitureInUse() || !seat.Activate(player)
        Debug.Notification("Aboard the ship. Use the pilot seat manually.")
    EndIf
    StartTimer(SyncSeconds, SyncTimer)
EndFunction

bool Function HoldingDeck()
    If Crossing
        Return true
    EndIf
    If !Inside
        Return GuestOnDeck()
    EndIf
    Actor player = Game.GetPlayer()
    If !player.Is3DLoaded()
        Return true
    EndIf
    ; Release a stale visit after fast travel or another external transfer.
    If !Shell || Shell.IsDeleted() || player.GetParentCell() != Shell.GetParentCell() || player.GetDistance(Shell) > 12.0
        Inside = false
        ConfirmUntil = 0.0
    EndIf
    Return Inside || GuestOnDeck()
EndFunction

bool Function AtRamp(Actor player)
    If !CabinReady() || Following || Placing || IsInSpace() || Shell.GetDistance(Self) > MoveTolerance
        Return false
    EndIf
    If DeltaAngle(Shell.GetAngleX(), 0.0) > TurnTolerance || DeltaAngle(Shell.GetAngleY(), 0.0) > TurnTolerance
        Return false
    EndIf
    float heading = Shell.GetAngleZ()
    float dx = player.GetPositionX() - Shell.GetPositionX()
    float dy = player.GetPositionY() - Shell.GetPositionY()
    float dz = player.GetPositionZ() - Shell.GetPositionZ()
    float pointX = dx * Math.Cos(heading) - dy * Math.Sin(heading)
    float pointY = dx * Math.Sin(heading) + dy * Math.Cos(heading)
    Return pointX <= RampX && pointX >= RampX - 2.5 && Math.Abs(pointY - RampY) <= 1.4 && dz >= -0.75 && dz <= 2.85
EndFunction

Function CrossHatch(Actor player)
    If !Crossing || player != Game.GetPlayer() || !Shell || Shell.IsDeleted() || player.GetParentCell() != Shell.GetParentCell()
        Return
    EndIf
    float dx = ReturnX
    float dy = ReturnY
    float dz = ReturnZ
    If !Inside
        float heading = Shell.GetAngleZ()
        dx = DeckX * Math.Cos(heading) + DeckY * Math.Sin(heading)
        dy = DeckY * Math.Cos(heading) - DeckX * Math.Sin(heading)
        dz = DeckZ
    EndIf
    float pointX = Shell.GetPositionX() + dx
    float pointY = Shell.GetPositionY() + dy
    float pointZ = Shell.GetPositionZ() + dz
    If Game.FindClosestActor(pointX, pointY, pointZ, 0.9)
        Debug.Notification("Space Shark hatch blocked. Try again when clear.")
        Return
    EndIf
    If !Inside
        If !AtRamp(player)
            Return
        EndIf
        ReturnX = player.GetPositionX() - Shell.GetPositionX()
        ReturnY = player.GetPositionY() - Shell.GetPositionY()
        ReturnZ = player.GetPositionZ() - Shell.GetPositionZ()
    EndIf
    player.MoveTo(Shell, dx, dy, dz, false)
    If Math.Abs(player.GetPositionX() - pointX) < 0.7 && Math.Abs(player.GetPositionY() - pointY) < 0.7 && Math.Abs(player.GetPositionZ() - pointZ) < 0.7
        Inside = !Inside
        If Inside
            InviteFollower(player)
            If Vessel
                Debug.Notification("Crouch twice at the forward helm to pilot, or aft to leave.")
            Else
                Debug.Notification("Space Shark cabin. Crouch twice to exit.")
            EndIf
        Else
            If !ReturnGuest()
                Debug.Notification("Companion exit blocked. Clear the ramp for automatic retry.")
            EndIf
            StartTimer(SyncSeconds, SyncTimer)
        EndIf
    Else
        Debug.Notification("Space Shark hatch transfer could not be confirmed.")
    EndIf
EndFunction

Event Actor.OnEnterSneaking(Actor akSender)
    If akSender != Game.GetPlayer() || Crossing || !Shell || Shell.IsDeleted() || !Shell.Is3DLoaded()
        Return
    EndIf
    If akSender.GetParentCell() != Shell.GetParentCell() || akSender.GetDistance(Shell) > 12.0
        Return
    EndIf
    If !Inside && (GuestOnDeck() || !AtRamp(akSender) || akSender.IsInCombat() || akSender.IsFlying())
        Return
    EndIf
    If akSender.IsDead() || akSender.IsOnMount() || akSender.GetSitState() != 0 || akSender.GetSleepState() != 0 || akSender.GetFurnitureUsing() || akSender.IsInKillMove()
        Return
    EndIf
    float now = Utility.GetCurrentRealTime()
    bool pilot = NearHelm(akSender)
    If ConfirmUntil <= now || ConfirmUntil > now + 3.0 || ConfirmPilot != pilot
        ConfirmPilot = pilot
        ConfirmUntil = now + 3.0
        If pilot
            Debug.Notification("Crouch again to take the pilot seat.")
        ElseIf Inside
            Debug.Notification("Crouch again to leave the Space Shark.")
        Else
            Debug.Notification("Crouch again to board the Space Shark.")
        EndIf
        Return
    EndIf
    ConfirmUntil = 0.0
    Crossing = true
    If pilot
        TakeHelm(akSender)
    Else
        CrossHatch(akSender)
    EndIf
    Crossing = false
EndEvent

; Keep the entire supporting deck until every user and reservation has cleared.
bool Function CabinBusy(bool closing = false)
    int i = 0
    bool busy = HoldingDeck()
    While Stations && i < Stations.Length
        ObjectReference bench = Stations[i]
        If bench && !bench.IsDeleted()
            If closing && !bench.IsActivationBlocked()
                bench.BlockActivation(true, true)
            EndIf
            If bench.IsFurnitureInUse()
                busy = true
            EndIf
        EndIf
        i += 1
    EndWhile
    Return busy
EndFunction

bool Function ClearStations()
    If Furnishing || CabinBusy(true)
        StartTimer(SyncSeconds, SyncTimer)
        Return false
    EndIf
    int i = 0
    While Stations && i < Stations.Length
        ObjectReference old = Stations[i]
        Stations[i] = None
        If old && !old.IsDeleted()
            old.SetLinkedRef(None)
            old.DisableNoWait()
            old.Delete()
        EndIf
        i += 1
    EndWhile
    Return true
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
    ElseIf bench.IsFurnitureInUse()
        Return
    EndIf
    If bench
        If bench.GetLinkedRef() != Self
            bench.SetLinkedRef(Self)
        EndIf
        If bench.IsDisabled() || Math.Abs(bench.GetPositionX() - GetPositionX() - dx) >= MoveTolerance || Math.Abs(bench.GetPositionY() - GetPositionY() - dy) >= MoveTolerance || Math.Abs(bench.GetPositionZ() - GetPositionZ() - 4.65) >= MoveTolerance || DeltaAngle(bench.GetAngleZ(), heading + yaw) >= TurnTolerance
            bench.BlockActivation(true, true)
            If bench.IsFurnitureInUse()
                Return
            EndIf
            bench.MoveTo(Self, dx, dy, 4.65, false)
            bench.SetAngle(0.0, 0.0, heading + yaw)
        EndIf
        If Stations[slot] == bench && CabinReady()
            If bench.IsActivationBlocked()
                bench.BlockActivation(false)
            EndIf
            If bench.IsDisabled()
                bench.EnableNoWait()
            EndIf
        EndIf
    EndIf
EndFunction

bool Function CabinReady()
    Return ActiveHull() && Shell && !Shell.IsDeleted() && (!Vessel || (!Vessel.IsDeleted() && !Vessel.IsDisabled() && Vessel.Is3DLoaded() && Vessel.IsLanded()))
EndFunction

Function FitCabin()
    If Furnishing || !CabinReady()
        Return
    EndIf
    Furnishing = true
    If !Stations
        Stations = new ObjectReference[3]
    EndIf
    FitStation(0, 0x806, 0.10, -1.95, 90.0)
    FitStation(1, 0x807, -2.69, 1.18, -90.0)
    FitStation(2, 0x808, 0.48, 0.00, 90.0)
    Furnishing = false
    If !CabinReady()
        ClearStations()
    EndIf
EndFunction

bool Function BindShip(SpaceshipReference akShip)
    If !akShip || !akShip.IsLanded() || akShip.IsDeleted() || (Vessel && Vessel != akShip)
        Return false
    EndIf
    Vessel = akShip
    arc_shipgrowth.Ensure(Vessel, Self)
    StartTimer(0.05, SyncTimer)
    Return true
EndFunction

SpaceshipReference Function BoundShip()
    Return Vessel
EndFunction

; Move only the proxy. The ship owns its interior, cargo and crew.
bool Function FollowShip()
    If !Vessel
        Return true
    EndIf
    If Following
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
            If Furnishing || CabinBusy(true)
                Following = false
                Return false
            EndIf
            MoveTo(Vessel)
        EndIf
        arc_livingpilot.Track(Self, Vessel, flying)
        Following = false
    EndIf
    Return true
EndFunction

Form Function ShellBase()
    Return Game.GetFormFromFile(ShellFormID, ShellPlugin)
EndFunction

bool Function ActiveHull()
    Return !IsDeleted() && !IsDisabled() && !IsDead() && Is3DLoaded()
EndFunction

bool Function OwnsShell(ObjectReference akShell)
    Return akShell == Shell && (ActiveHull() || CabinBusy())
EndFunction

bool Function HasStations()
    Return Stations && (Stations[0] || Stations[1] || Stations[2])
EndFunction

bool Function OwnsStation(ObjectReference bench)
    Return Stations && Stations.Find(bench) >= 0
EndFunction

Function RemoveShell()
    CancelTimer(SyncTimer)
    If !ClearStations()
        Return
    EndIf
    ObjectReference oldShell = Shell
    Shell = None
    UnregisterForRemoteEvent(Game.GetPlayer(), "OnEnterSneaking")
    ConfirmUntil = 0.0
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
        RegisterForRemoteEvent(Game.GetPlayer(), "OnEnterSneaking")
    EndIf
    If Shell && ActiveHull() && !CabinBusy()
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

bool Function SyncShell()
    If !Shell || Shell.IsDeleted()
        PlaceShell()
        Return Shell != None
    EndIf
    If Shell.GetDistance(Self) > MoveTolerance || DeltaAngle(Shell.GetAngleZ(), GetAngleZ()) > TurnTolerance || DeltaAngle(Shell.GetAngleX(), GetAngleX()) > TurnTolerance || DeltaAngle(Shell.GetAngleY(), GetAngleY()) > TurnTolerance
        If Furnishing || CabinBusy(true)
            Return false
        EndIf
        Shell.MoveTo(Self)
    EndIf
    Return true
EndFunction

Event OnLoad()
    If Vessel
        arc_shipgrowth.Ensure(Vessel, Self)
    EndIf
    RegisterForRemoteEvent(Game.GetPlayer(), "OnPlayerLoadGame")
    PlaceShell()
    StartTimer(SyncSeconds, SyncTimer)
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    If Vessel
        arc_shipgrowth.Ensure(Vessel, Self)
    EndIf
    ConfirmUntil = 0.0
    RegisterForRemoteEvent(akSender, "OnEnterSneaking")
    StartTimer(1.0, SyncTimer)
EndEvent

Event OnUnload()
    If Vessel
        arc_shipgrowth.Notify(Vessel)
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnDeath(ObjectReference akKiller)
    If Vessel
        arc_shipgrowth.Notify(Vessel)
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID != SyncTimer
        Return
    EndIf
    If !Crossing && Passenger
        HoldingDeck()
        If !Inside && Passenger
            Crossing = true
            ReturnGuest()
            Crossing = false
        EndIf
    EndIf
    If !ActiveHull()
        If Vessel
            arc_livingpilot.Release(Self)
        EndIf
        RemoveShell()
        Return
    EndIf
    If Vessel && !Vessel.IsDeleted() && Vessel.Is3DLoaded() && !Vessel.IsLanded() && (HasStations() || HoldingDeck())
        If !ClearStations()
            Return
        EndIf
    EndIf
    If !FollowShip()
        If Vessel && !Vessel.IsDeleted()
            StartTimer(SyncSeconds, SyncTimer)
        EndIf
        Return
    EndIf
    bool airborne = Vessel && !Vessel.IsLanded()
    If !SyncShell()
        StartTimer(SyncSeconds, SyncTimer)
        Return
    EndIf
    If airborne
        If HasStations() && !ClearStations()
            Return
        EndIf
        StartTimer(0.033, SyncTimer)
    Else
        If Shell
            FitCabin()
        EndIf
        StartTimer(SyncSeconds, SyncTimer)
    EndIf
EndEvent

