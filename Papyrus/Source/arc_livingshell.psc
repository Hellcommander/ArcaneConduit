ScriptName arc_livingshell extends Actor
; One hollow STAT per live loaded actor. The load sweep also
; checks the reciprocal link after save restoration.
int ShellFormID = 0x805 Const
string ShellPlugin = "ArcaneConduit_LivingShips.esm" Const
int SyncTimer = 1 Const
int ArrivalTimer = 2 Const
int TailTimer = 3 Const
ObjectReference[] TailLinks
int TailEpoch = 0
bool TailRunning = false
int ArrivalRetries = 0
float SyncSeconds = 0.5 Const
float MoveTolerance = 0.05 Const
float TurnTolerance = 0.5 Const
ObjectReference Shell
bool Placing = false
SpaceshipReference Vessel
bool Following = false
int SurfaceMode = 0
int SurfaceTimer = 4 Const
float LastSurfaceStep = 0.0
float BoostUntil = 0.0
float RetryBoost = 0.0
float HelmHeading
bool SurfaceBusy = false
ObjectReference[] Stations
bool Furnishing = false
; Actor-space metres. The low port ramp is below the walkable floor.
float DeckX = -2.05 Const
float DeckY = -1.80 Const
float HullScale = 1.0
float SharkScale = 2.0 Const
float RampX = -3.49 Const
float RampY = -1.27 Const
float ReturnX
float ReturnY
float ReturnZ
float ConfirmUntil = 0.0
bool Inside = false
bool Crossing = false
bool ConfirmPilot = false
bool ConfirmSurface = false
bool ConfirmDrive = false
bool Driving = false
float NextSalvo = 0.0
Actor LastFailedMeal
Actor PendingMeal
bool FeedingRemains = false
float HelmOffsetX
float HelmOffsetY
float HelmOffsetZ
float HelmX = -1.45 Const
float HelmY = 3.55 Const
float GuestX = -2.23 Const
float GuestY = -0.43 Const
Actor Passenger
float GuestReturnX
float GuestReturnY
float GuestReturnZ

bool DragonBody = false
bool WhaleBody = false
bool MantaBody = false ; Single-pilot Manta or Scout
int MantaShell = 0
float MantaHelm = 0.0
float MantaRamp = 0.0
float MantaHatch = 0.0
bool RamBody = false
bool ScytheBody = false
bool CeratotitanBody = false
bool LeviathanBody = false
int ConfirmTransfer = 0
float DeckRange = 12.0
float GuestRange = 10.0
float FloorHeight = 4.65
string SpeciesName = "Space Shark"
string CallSign = ""

Function SetCallSign(string newName)
    CallSign = newName
EndFunction

string Function BondName()
    If CallSign != ""
        Return CallSign
    EndIf
    Return SpeciesName
EndFunction

string Function DesignerName()
    Return SpeciesName
EndFunction

bool Function CanDesign()
    Return SurfaceMode <= 0 && !Crossing && !Following && !Furnishing && !SurfaceBusy && !IsInSpace()
EndFunction

Function ConfigureCabin()
    ; The authored Shark is 24 m long. Set an absolute size on load and
    ; on bonding so repeated loads never multiply the previous scale.
    If GetBaseObject() == Game.GetFormFromFile(0x804, ShellPlugin)
        HullScale = SharkScale
        DeckRange = 12.0 * HullScale
        GuestRange = 10.0 * HullScale
        FloorHeight = 4.65 * HullScale
        If Math.Abs(GetScale() - HullScale) > 0.001
            SetScale(HullScale)
        EndIf
        If Shell && !Shell.IsDeleted() && Math.Abs(Shell.GetScale() - HullScale) > 0.001
            Shell.SetScale(HullScale)
        EndIf
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x828, ShellPlugin)
        DragonBody = true
        SpeciesName = "Biometal Dragon"
        DeckRange = 26.0
        GuestRange = 26.0
        FloorHeight = 10.65
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x830, ShellPlugin)
        WhaleBody = true
        SpeciesName = "Space Whale"
        DeckRange = 19.0
        GuestRange = 19.0
        FloorHeight = 8.0
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x838, ShellPlugin)
        LeviathanBody = true
        SpeciesName = "Leviathan"
        DeckRange = 32.0
        GuestRange = 32.0
        FloorHeight = 4.12
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x840, ShellPlugin)
        CeratotitanBody = true
        SpeciesName = "Ceratotitan"
        DeckRange = 16.0
        GuestRange = 16.0
        FloorHeight = 3.5
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x848, ShellPlugin)
        RamBody = true
        SpeciesName = "Horn Ram"
        FloorHeight = 2.3
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x850, ShellPlugin)
        ScytheBody = true
        SpeciesName = "Horn Scythe"
        DeckRange = 14.0
        FloorHeight = 5.35
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x855, ShellPlugin)
        MantaBody = true
        MantaShell = 0x856
        MantaHelm = 7.55
        MantaRamp = -7.4
        MantaHatch = 6.4
        SpeciesName = "Space Manta"
        DeckRange = 16.0
        FloorHeight = 5.35
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x85B, ShellPlugin)
        MantaBody = true
        MantaShell = 0x85C
        SpeciesName = "Manta Scout"
        MantaHelm = 3.3
        MantaRamp = -12.0
        MantaHatch = 2.15
        DeckRange = 17.0
        FloorHeight = 1.8
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x860, ShellPlugin)
        MantaShell = 0x861
        SpeciesName = "Manta Guardian"
        MantaHelm = 8.15
        MantaRamp = -15.0
        MantaHatch = 0.15
        DeckRange = 20.0
        GuestRange = 20.0
        FloorHeight = 7.55
    ElseIf GetBaseObject() == Game.GetFormFromFile(0x868, ShellPlugin)
        MantaShell = 0x869
        SpeciesName = "Manta Rift"
        MantaHelm = 5.95
        MantaRamp = -15.0
        MantaHatch = 0.15
        DeckRange = 20.0
        GuestRange = 20.0
        FloorHeight = 4.1
    EndIf
EndFunction

float Function LocalDeckX()
    If MantaShell == 0x861 || MantaShell == 0x869
        Return -1.4
    ElseIf MantaBody
        Return 0.0
    ElseIf RamBody
        Return -1.45
    ElseIf ScytheBody
        Return -1.3
    ElseIf CeratotitanBody
        Return -1.3
    ElseIf LeviathanBody
        Return 11.10
    ElseIf WhaleBody
        Return -1.4
    ElseIf DragonBody
        Return -1.6
    EndIf
    Return DeckX * HullScale
EndFunction

float Function LocalDeckY()
    If MantaShell != 0
        Return MantaHatch
    ElseIf RamBody
        Return -1.65
    ElseIf ScytheBody
        Return -2.55
    ElseIf CeratotitanBody
        Return -4.7
    ElseIf LeviathanBody
        Return -22.47
    ElseIf WhaleBody
        Return 3.4
    ElseIf DragonBody
        Return -0.5
    EndIf
    Return DeckY * HullScale
EndFunction

float Function LocalDeckZ()
    If MantaShell != 0
        Return FloorHeight + 0.05
    ElseIf RamBody
        Return 2.35
    ElseIf ScytheBody
        Return 5.4
    ElseIf CeratotitanBody
        Return 3.55
    ElseIf LeviathanBody
        Return 4.17
    ElseIf WhaleBody
        Return 8.05
    ElseIf DragonBody
        Return 10.70
    EndIf
    Return FloorHeight + 0.05
EndFunction

float Function LocalGuestX()
    If MantaShell == 0x861 || MantaShell == 0x869
        Return -1.4
    ElseIf RamBody
        Return -1.45
    ElseIf CeratotitanBody
        Return -1.4
    ElseIf LeviathanBody
        Return 11.10
    ElseIf WhaleBody
        Return 1.4
    ElseIf DragonBody
        Return -0.95
    EndIf
    Return GuestX * HullScale
EndFunction

float Function LocalGuestY()
    If MantaShell == 0x861 || MantaShell == 0x869
        Return 1.55
    ElseIf RamBody
        Return 0.0
    ElseIf CeratotitanBody
        Return -3.0
    ElseIf LeviathanBody
        Return -19.20
    ElseIf WhaleBody
        Return 3.6
    ElseIf DragonBody
        Return 1.2
    EndIf
    Return GuestY * HullScale
EndFunction

float Function LocalRampX()
    If MantaShell != 0
        Return MantaRamp
    ElseIf RamBody
        Return -7.0
    ElseIf ScytheBody
        Return -9.6
    ElseIf CeratotitanBody
        Return -8.6
    ElseIf LeviathanBody
        Return 3.45
    ElseIf WhaleBody
        Return -12.0
    ElseIf DragonBody
        Return -17.0
    EndIf
    Return RampX * HullScale
EndFunction

float Function LocalRampY()
    If MantaShell != 0
        Return MantaHatch
    ElseIf RamBody
        Return -1.65
    ElseIf ScytheBody
        Return -2.55
    ElseIf CeratotitanBody
        Return -2.25
    ElseIf LeviathanBody
        Return -20.52
    ElseIf WhaleBody
        Return 3.0
    ElseIf DragonBody
        Return 3.0
    EndIf
    Return RampY * HullScale
EndFunction

float Function LocalHelmX()
    If MantaShell != 0
        Return 0.0
    ElseIf RamBody
        Return 0.0
    ElseIf ScytheBody
        Return -1.3
    ElseIf CeratotitanBody
        Return 0.0
    ElseIf LeviathanBody
        Return 0.2
    ElseIf WhaleBody
        Return 0.0
    ElseIf DragonBody
        Return 0.0
    EndIf
    Return HelmX * HullScale
EndFunction

float Function LocalHelmY()
    If MantaShell != 0
        Return MantaHelm
    ElseIf RamBody
        Return 3.9
    ElseIf ScytheBody
        Return -1.75
    ElseIf CeratotitanBody
        Return 0.25
    ElseIf LeviathanBody
        Return 8.95
    ElseIf WhaleBody
        Return 14.1
    ElseIf DragonBody
        Return 21.0
    EndIf
    Return HelmY * HullScale
EndFunction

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
    float helmZ = LocalDeckZ()
    If LeviathanBody
        helmZ = 16.70
    EndIf
    Return Math.Abs(localX - LocalHelmX()) <= 0.55 && Math.Abs(localY - LocalHelmY()) <= 0.65 && Math.Abs(player.GetPositionZ() - Shell.GetPositionZ() - helmZ) < 0.6
EndFunction

bool Function FreeToMove(Actor guest)
    Return guest && !guest.IsDeleted() && !guest.IsDisabled() && guest.Is3DLoaded() && !guest.IsDead() && !guest.IsInCombat() && !guest.IsInScene() && !guest.IsOnMount() && !guest.IsFlying() && !guest.IsInKillMove() && guest.GetSitState() == 0 && guest.GetSleepState() == 0 && !guest.GetFurnitureUsing() && guest.IsBleedingOut() == 0
EndFunction

Struct Rider
    int formID
    int templateID
    float backX
    float backY
    float backZ
EndStruct
Rider[] Riders
int TrafficTimer = 6 Const
int NextRider = 0
int PendingRider = 0
int NextCandidate = 0
int DiscoveryDelay = 0
bool TrafficBusy = false
bool Emptying = false

bool Function Mobile(Actor who) Global
    Return who && !who.IsDeleted() && !who.IsDisabled() && !who.IsDead() && who.Is3DLoaded() && !who.IsInCombat() && !who.IsInScene() && !who.IsOnMount() && !who.IsInKillMove() && who.GetSitState() == 0 && who.GetSleepState() == 0 && !who.GetFurnitureUsing() && who.IsBleedingOut() == 0
EndFunction

; Species keywords do not establish ownership. Respect the follower wait order.
bool Function Escort(Actor who, Actor player) Global
    If !Mobile(who) || who == player || !who.IsPlayerTeammate() || who.IsHostileToActor(player) || (who as arc_livingshell)
        Return false
    EndIf
    SQ_PlayerShipScript q = Game.GetFormFromFile(0x174A2, "Starfield.esm") as SQ_PlayerShipScript
    If q && q.SQ_Followers && q.SQ_Followers.IsWaiting(who)
        Return false
    EndIf
    If Game.IsPluginInstalled("FluxSummons.esm")
        Form template = who.GetBaseObject()
        If template == Game.GetFormFromFile(0x877,"FluxSummons.esm") || template == Game.GetFormFromFile(0x874,"FluxSummons.esm")
            Return false
        EndIf
    EndIf
    Return true
EndFunction

float Function TurnRadius(Actor who) Global
    If who.GetRace() == Game.GetPlayer().GetRace()
        Return 0.32
    EndIf
    float width = Math.Max(who.GetWidth(), who.GetLength())
    If width <= 0.0
        Return 0.5
    EndIf
    Return Math.Max(0.12, width * 0.5)
EndFunction

Function RememberRider(Actor guest, float dx, float dy, float dz)
    If !Riders
        Riders = new Rider[0]
    EndIf
    Rider record = new Rider
    record.formID = guest.GetFormID()
    record.templateID = guest.GetBaseObject().GetFormID()
    record.backX = dx
    record.backY = dy
    record.backZ = dz
    Riders.Add(record)
    RegisterForRemoteEvent(guest, "OnCompanionDismiss")
EndFunction

bool Function HasRider(int guestID)
    Return Riders && Riders.FindStruct("formID",guestID) >= 0
EndFunction

bool Function GuestOnDeck()
    ; Adopt the single passenger from a pre-traffic save.
    If Passenger
        If !Passenger.IsDeleted()
            RememberRider(Passenger, GuestReturnX, GuestReturnY, GuestReturnZ)
        EndIf
        Passenger = None
    EndIf
    If TrafficBusy
        Return true
    EndIf
    If !Riders
        Return false
    EndIf
    int i = Riders.Length - 1
    While i >= 0
        Actor guest = Game.GetForm(Riders[i].formID) as Actor
        If !guest || guest.IsDeleted() || guest.IsDead() || guest.IsDisabled() || !guest.GetBaseObject() || guest.GetBaseObject().GetFormID() != Riders[i].templateID || !Shell || Shell.IsDeleted() || guest.GetParentCell() != Shell.GetParentCell() || guest.GetDistance(Shell) > GuestRange || Math.Abs(guest.GetPositionZ() - Shell.GetPositionZ() - LocalDeckZ()) > 1.5
            If guest && !guest.IsDeleted()
                UnregisterForRemoteEvent(guest,"OnCompanionDismiss")
            EndIf
            Riders.Remove(i)
        EndIf
        i -= 1
    EndWhile
    Return Riders.Length > 0
EndFunction

float[] Function Waypoint(Actor guest, int[] ids, int mode)
    float gx = LocalGuestX()
    float gy = LocalGuestY()
    float[] samples = new float[7]
    samples[0] = guest.GetPositionX()
    samples[1] = guest.GetPositionY()
    samples[2] = guest.GetPositionZ()
    samples[3] = gx
    samples[4] = gy
    samples[5] = TurnRadius(guest)
    samples[6] = guest.GetHeight()
    If samples[6] <= 0.0
        samples[6] = 1.9
    EndIf
    ; Reserve the player hatch even while the pilot is at the helm.
    samples.Add(Shell.GetPositionX()+LocalDeckX()*Math.Cos(Shell.GetAngleZ())+LocalDeckY()*Math.Sin(Shell.GetAngleZ()))
    samples.Add(Shell.GetPositionY()+LocalDeckY()*Math.Cos(Shell.GetAngleZ())-LocalDeckX()*Math.Sin(Shell.GetAngleZ()))
    samples.Add(Shell.GetPositionZ()+LocalDeckZ())
    samples.Add(0.62)
    int i = 0
    While ids && i < ids.Length
        Actor other = Game.GetForm(ids[i]) as Actor
        If other && other != guest && other != Self && !other.IsDeleted() && !other.IsDisabled() && other.GetParentCell() == Shell.GetParentCell() && Math.Abs(other.GetPositionZ() - Shell.GetPositionZ() - LocalDeckZ()) < 2.0
            samples.Add(other.GetPositionX())
            samples.Add(other.GetPositionY())
            samples.Add(other.GetPositionZ())
            samples.Add(TurnRadius(other))
        EndIf
        i += 2
    EndWhile
    Return arc_livingdesigner.DeckStep(Shell, Self, SpeciesName, samples, mode)
EndFunction

Event Actor.OnPlayerFollowerWarp(Actor akSender, ObjectReference akFollower)
    Actor guest = akFollower as Actor
    If Inside && !Emptying && guest && guest != Self
        arc_livingdesigner.PassengerChanged(guest, true)
        StartTimer(0.1, TrafficTimer)
    EndIf
EndEvent

Event Actor.OnCompanionDismiss(Actor akSender)
    If HasRider(akSender.GetFormID())
        arc_livingdesigner.PassengerChanged(akSender, false)
        StartTimer(0.1, TrafficTimer)
    EndIf
EndEvent

Function InviteFollower(Actor player)
    DiscoveryDelay = 0
    RegisterForRemoteEvent(player, "OnPlayerFollowerWarp")
    Emptying = false
    If !ScytheBody && !MantaBody
        StartTimer(0.15, TrafficTimer)
    EndIf
EndFunction

Function TrafficPulse()
    int collecting = PendingRider
    PendingRider = 0
    If !Inside || Emptying || !CabinReady() || !Shell || SurfaceMode != 0 || Crossing || Following || Placing || ScytheBody || MantaBody
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    If pilot.GetParentCell() != Shell.GetParentCell() || pilot.IsInCombat() || pilot.IsDead() || !pilot.Is3DLoaded() || pilot.GetDistance(Shell) > DeckRange
        Return
    EndIf
    bool occupied = Riders && Riders.Length > 0
    int[] events
    If collecting == 0
        events = arc_livingdesigner.PassengerArrivals()
        DiscoveryDelay -= 1
    EndIf
    bool discover = collecting == 0 && (DiscoveryDelay <= 0 || (events && events.Length > 0))
    If !discover && !occupied
        Return
    EndIf
    ; One cell enumeration for every rider. Events prioritize candidates but
    ; never bypass the same-cell, ramp, ownership or wait-order checks.
    int[] ids = arc_livingdesigner.CabinActors(Self, true)
    If discover
        DiscoveryDelay = 5
        int e = 0
        While ids && events && e < events.Length
            If !HasRider(events[e])
                int pos = ids.Find(events[e])
                If pos >= 0 && pos % 2 == 0
                    NextCandidate = pos
                EndIf
            EndIf
            e += 1
        EndWhile
    EndIf
    int checked = 0
    While discover && ids && checked < ids.Length
        If NextCandidate >= ids.Length
            NextCandidate = 0
        EndIf
        int candidate = ids[NextCandidate]
        NextCandidate += 2
        checked += 2
        Actor visitor = Game.GetForm(candidate) as Actor
        If visitor && visitor != pilot && visitor != Self && (!occupied || Riders.FindStruct("formID", candidate) < 0) && visitor.GetParentCell() == Shell.GetParentCell() && Escort(visitor, pilot)
            float dx = visitor.GetPositionX() - Shell.GetPositionX()
            float dy = visitor.GetPositionY() - Shell.GetPositionY()
            float dz = visitor.GetPositionZ() - Shell.GetPositionZ()
            float ahead = dx * Math.Cos(Shell.GetAngleZ()) - dy * Math.Sin(Shell.GetAngleZ())
            float along = dy * Math.Cos(Shell.GetAngleZ()) + dx * Math.Sin(Shell.GetAngleZ())
            ; Keep the pilot's original exit clear as well as the interior hatch.
            float separation = (dx-ReturnX)*(dx-ReturnX) + (dy-ReturnY)*(dy-ReturnY)
            If separation >= 1.44 && Math.Abs(dz) < 1.25 && ahead <= LocalRampX()+0.5 && Math.Abs(ahead - LocalRampX()) < 7.0 && Math.Abs(along - LocalRampY()) < 7.0
                float[] place = Waypoint(visitor, ids, 0)
                If place && place.Length == 3 && !Crossing && Inside && !Emptying && Escort(visitor,pilot) && visitor.GetParentCell() == Shell.GetParentCell()
                    DiscoveryDelay = 0
                    RememberRider(visitor,dx,dy,dz)
                    visitor.MoveTo(Shell, place[0], place[1], place[2], false)
                    Return
                EndIf
                ; Another companion may fit even if this one is too large.
                checked = ids.Length
            EndIf
        EndIf
    EndWhile
    If occupied
        PlanGroup(pilot,ids,collecting != 0)
    EndIf
EndFunction

Function PlanGroup(Actor pilot, int[] ids, bool poll)
    float gx = LocalGuestX()
    float gy = LocalGuestY()
    float cs = Math.Cos(Shell.GetAngleZ())
    float sn = Math.Sin(Shell.GetAngleZ())
    float deckPosx = Shell.GetPositionX()
    float deckPosy = Shell.GetPositionY()
    float deckPosz = Shell.GetPositionZ() + LocalDeckZ()
    If Math.Abs(pilot.GetPositionZ() - deckPosz) < 1.0
        float dx = pilot.GetPositionX() - deckPosx
        float dy = pilot.GetPositionY() - deckPosy
        gx = dx * cs - dy * sn
        gy = dy * cs + dx * sn - 1.4
    EndIf
    ; Form IDs keep their full integer precision. Each parallel sample is
    ; world XYZ, turning radius and height. Zero height marks an obstacle.
    int[] keys = new int[1]
    float[] samples = new float[7]
    samples[0] = gx
    samples[1] = gy
    samples[2] = deckPosx + LocalDeckX()*cs + LocalDeckY()*sn
    samples[3] = deckPosy + LocalDeckY()*cs - LocalDeckX()*sn
    samples[4] = deckPosz
    samples[5] = 0.62
    If NextRider >= Riders.Length
        NextRider = 0
    EndIf
    int i = 0
    int moving = 0
    While i < Riders.Length
        int id = Riders[(NextRider + i) % Riders.Length].formID
        Actor guest = Game.GetForm(id) as Actor
        If guest && !guest.IsDeleted() && !guest.IsDisabled() && guest.GetParentCell() == Shell.GetParentCell()
            keys.Add(id)
            samples.Add(guest.GetPositionX())
            samples.Add(guest.GetPositionY())
            samples.Add(guest.GetPositionZ())
            samples.Add(TurnRadius(guest))
            float h = 0.0
            If moving < 6 && Escort(guest,pilot)
                h = guest.GetHeight()
                If h <= 0.0
                    h = 1.9
                EndIf
                moving += 1
            EndIf
            samples.Add(h)
        EndIf
        i += 1
    EndWhile
    If moving == 0
        Return
    EndIf
    i = 0
    While ids && i < ids.Length
        Actor other = Game.GetForm(ids[i]) as Actor
        If other && other != Self && keys.Find(ids[i]) < 0 && !other.IsDeleted() && !other.IsDisabled() && other.GetParentCell() == Shell.GetParentCell() && Math.Abs(other.GetPositionZ() - deckPosz) < 2.0
            keys.Add(ids[i])
            samples.Add(other.GetPositionX())
            samples.Add(other.GetPositionY())
            samples.Add(other.GetPositionZ())
            samples.Add(TurnRadius(other))
            samples.Add(0.0)
        EndIf
        i += 2
    EndWhile
    float[] steps = arc_livingdesigner.GroupStep(Shell,Self,SpeciesName,keys,samples,poll)
    If steps && steps.Length == 1
        PendingRider = 1
        Return
    EndIf
    NextRider += 1
    i = 0
    While steps && i + 3 < steps.Length && Inside && !Crossing && !Emptying && SurfaceMode == 0
        int index = steps[i] as int
        Actor mover = Game.GetForm(keys[index]) as Actor
        If Escort(mover,pilot) && HasRider(keys[index]) && mover.GetParentCell() == Shell.GetParentCell()
            mover.TranslateTo(Shell.GetPositionX()+steps[i+1],Shell.GetPositionY()+steps[i+2],Shell.GetPositionZ()+steps[i+3],mover.GetAngleX(),mover.GetAngleY(),mover.GetAngleZ(),1.6,120.0)
        EndIf
        i += 4
    EndWhile
EndFunction

bool Function ReturnGuest()
    PendingRider = 0
    Emptying = true
    If TrafficBusy
        Return false
    EndIf
    If !GuestOnDeck()
        Return true
    EndIf
    TrafficBusy = true
    int i = Riders.Length - 1
    While i >= 0
        Rider record = Riders[i]
        Actor guest = Game.GetForm(record.formID) as Actor
        If Mobile(guest) && guest.GetParentCell() == Shell.GetParentCell()
            float clearance = Math.Max(0.85, TurnRadius(guest) + 0.45)
            If !Game.FindClosestActor(Shell.GetPositionX()+record.backX, Shell.GetPositionY()+record.backY, Shell.GetPositionZ()+record.backZ, clearance)
                guest.MoveTo(Shell,record.backX,record.backY,record.backZ,false)
            ElseIf !Inside && Escort(guest,Game.GetPlayer())
                ; Queue toward the passenger landing until the outside point clears.
                float[] step = Waypoint(guest,arc_livingdesigner.CabinActors(Self,true),2)
                If step && step.Length == 3 && Mobile(guest) && guest.GetParentCell() == Shell.GetParentCell()
                    guest.TranslateTo(Shell.GetPositionX()+step[0],Shell.GetPositionY()+step[1],Shell.GetPositionZ()+step[2],guest.GetAngleX(),guest.GetAngleY(),guest.GetAngleZ(),1.6,120.0)
                EndIf
            EndIf
        EndIf
        i -= 1
    EndWhile
    TrafficBusy = false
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
    If !Shell || Shell.IsDeleted() || player.GetParentCell() != Shell.GetParentCell() || player.GetDistance(Shell) > DeckRange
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
    Return pointX <= LocalRampX() && pointX >= LocalRampX() - 2.5 && Math.Abs(pointY - LocalRampY()) <= 1.4 && dz >= -0.75 && dz <= 2.85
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
        dx = LocalDeckX() * Math.Cos(heading) + LocalDeckY() * Math.Sin(heading)
        dy = LocalDeckY() * Math.Cos(heading) - LocalDeckX() * Math.Sin(heading)
        dz = LocalDeckZ()
    EndIf
    float pointX = Shell.GetPositionX() + dx
    float pointY = Shell.GetPositionY() + dy
    float pointZ = Shell.GetPositionZ() + dz
    If Game.FindClosestActor(pointX, pointY, pointZ, 0.9)
        Debug.Notification(SpeciesName + " hatch blocked. Try again when clear.")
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
            If LeviathanBody
                Debug.Notification("Leviathan workshop. Crouch twice at the forward rail to reach the bridge.")
            ElseIf Vessel
                Debug.Notification("Crouch twice at the forward helm to pilot, or aft to leave.")
            Else
                Debug.Notification(SpeciesName + " cabin. Crouch twice to exit.")
            EndIf
        Else
            If !ReturnGuest()
                Debug.Notification("Companion exit blocked. Clear the ramp for automatic retry.")
            EndIf
            StartTimer(SyncSeconds, SyncTimer)
        EndIf
    Else
        Debug.Notification(SpeciesName + " hatch transfer could not be confirmed.")
    EndIf
EndFunction

; Positive direction climbs from the workshop. Negative returns from the bridge.
int Function HatchDirection(Actor player)
    If !LeviathanBody || !Inside || !CabinReady() || Following || Placing
        Return 0
    EndIf
    float heading = Shell.GetAngleZ()
    float dx = player.GetPositionX() - Shell.GetPositionX()
    float dy = player.GetPositionY() - Shell.GetPositionY()
    float deckLocalX = dx * Math.Cos(heading) - dy * Math.Sin(heading)
    float deckLocalY = dx * Math.Sin(heading) + dy * Math.Cos(heading)
    float deckLocalZ = player.GetPositionZ() - Shell.GetPositionZ()
    If Math.Abs(deckLocalX - 12.65) < 0.9 && Math.Abs(deckLocalY + 19.15) < 0.76 && Math.Abs(deckLocalZ - 4.17) < 0.6
        Return 1
    ElseIf Math.Abs(deckLocalX - 0.2) < 0.5 && Math.Abs(deckLocalY - 4.25) < 0.76 && Math.Abs(deckLocalZ - 16.70) < 0.6
        Return -1
    EndIf
    Return 0
EndFunction

Function TransferDeck(Actor player, int direction)
    If !Crossing || !FreeToMove(player) || HatchDirection(player) != direction
        Return
    EndIf
    float deckLocalX = 12.65
    float deckLocalY = -19.15
    float deckLocalZ = 4.17
    If direction == 1
        deckLocalX = 0.2
        deckLocalY = 4.25
        deckLocalZ = 16.70
    EndIf
    float heading = Shell.GetAngleZ()
    float dx = deckLocalX * Math.Cos(heading) + deckLocalY * Math.Sin(heading)
    float dy = deckLocalY * Math.Cos(heading) - deckLocalX * Math.Sin(heading)
    If Game.FindClosestActor(Shell.GetPositionX()+dx, Shell.GetPositionY()+dy, Shell.GetPositionZ()+deckLocalZ, 0.8)
        Debug.Notification("Leviathan hatch blocked. Clear the landing first.")
        Return
    EndIf
    If HatchDirection(player) != direction
        Return
    EndIf
    player.MoveTo(Shell, dx, dy, deckLocalZ, false)
    If HatchDirection(player) != -direction
        Debug.Notification("Deck transfer could not be confirmed.")
    ElseIf direction == 1
        Debug.Notification("Leviathan bridge. Crouch twice at the helm to fly or here to return.")
    Else
        Debug.Notification("Leviathan workshop. Crouch twice away from the hatch to disembark.")
    EndIf
EndFunction

Event Actor.OnEnterSneaking(Actor akSender)
    If SurfaceMode > 0
        If akSender == Game.GetPlayer() && Inside && SurfaceMode == 1
            SurfaceMode = 6
            Debug.Notification("Seeking a landing spot")
        EndIf
        Return
    EndIf
    If akSender != Game.GetPlayer() || Crossing || !Shell || Shell.IsDeleted() || !Shell.Is3DLoaded()
        Return
    EndIf
    If akSender.GetParentCell() != Shell.GetParentCell() || akSender.GetDistance(Shell) > DeckRange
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
    float pitch = akSender.GetAngleX()
    bool surface = pilot && pitch >= 30.0 && pitch <= 85.0
    bool ground = pilot && (RamBody || ScytheBody) && ((pitch <= -30.0 && pitch >= -85.0) || (pitch >= 275.0 && pitch <= 330.0))
    int direction = HatchDirection(akSender)
    If ConfirmUntil <= now || ConfirmUntil > now + 3.0 || ConfirmPilot != pilot || ConfirmSurface != surface || ConfirmDrive != ground || ConfirmTransfer != direction
        ConfirmTransfer = direction
        ConfirmPilot = pilot
        ConfirmSurface = surface
        ConfirmDrive = ground
        ConfirmUntil = now + 3.0
        If direction == 1
            Debug.Notification("Crouch again to enter the Leviathan bridge.")
        ElseIf direction == -1
            Debug.Notification("Crouch again to return to the workshop.")
        ElseIf ground
            Debug.Notification("Crouch again to drive the " + SpeciesName + " on land.")
        ElseIf surface
            Debug.Notification("Crouch again to explore the surface.")
        ElseIf pilot
            Debug.Notification("Crouch again to take the pilot seat.")
        ElseIf Inside
            Debug.Notification("Crouch again to leave the " + SpeciesName + ".")
        Else
            Debug.Notification("Crouch again to board the " + SpeciesName + ".")
        EndIf
        Return
    EndIf
    ConfirmUntil = 0.0
    If ground && direction == 0
        If SurfaceMode <= 0 && BeginSurface(1, true)
            Debug.Notification("Drive with WASD. X slows, numpad 1â€“3 fire, crouch parks.")
        Else
            Debug.Notification("Park on the ground and clear the deck before driving.")
        EndIf
        Return
    EndIf
    If surface && direction == 0
        If BeginSurface(1)
            Debug.Notification("Fly with WASD, R/F up/down, Shift boost, X slow. Crouch to land.")
        Else
            Debug.Notification("Unable to launch. Check crew, terrain and the ship link.")
        EndIf
        Return
    EndIf
    Crossing = true
    If direction != 0
        TransferDeck(akSender, direction)
    ElseIf pilot
        TakeHelm(akSender)
    Else
        CrossHatch(akSender)
    EndIf
    Crossing = false
EndEvent

; Keep the entire supporting deck until every user and reservation has cleared.
bool Function CabinBusy(bool closing = false, bool launching = false)
    int i = 0
    bool busy = !launching && HoldingDeck()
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

bool Function ClearStations(bool launching = false)
    If Furnishing || CabinBusy(true, launching)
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

Function FitStation(int slot, int localID, float across, float along, float yaw)
    ObjectReference bench = Stations[slot]
    float heading = GetAngleZ()
    float dx = (across * Math.Cos(heading) + along * Math.Sin(heading)) * HullScale
    float dy = (along * Math.Cos(heading) - across * Math.Sin(heading)) * HullScale
    If !bench || bench.IsDeleted()
        Form furnitureBase
        If slot >= 3
            furnitureBase = Game.GetFormFromFile(localID, "Starfield.esm")
        Else
            furnitureBase = Game.GetFormFromFile(localID, ShellPlugin)
        EndIf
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
        If bench.IsDisabled() || Math.Abs(bench.GetPositionX() - GetPositionX() - dx) >= MoveTolerance || Math.Abs(bench.GetPositionY() - GetPositionY() - dy) >= MoveTolerance || Math.Abs(bench.GetPositionZ() - GetPositionZ() - FloorHeight) >= MoveTolerance || DeltaAngle(bench.GetAngleZ(), heading + yaw) >= TurnTolerance
            bench.BlockActivation(true, true)
            If bench.IsFurnitureInUse()
                Return
            EndIf
            bench.MoveTo(Self, dx, dy, FloorHeight, false)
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
    If !ActiveHull() || !Shell || Shell.IsDeleted()
        Return false
    EndIf
    If !Vessel
        Return true
    EndIf
    If Vessel.IsDeleted() || Vessel.IsDead() || Vessel.IsDisabled()
        Return false
    EndIf
    If !Vessel.Is3DLoaded()
        Return SurfaceMode != 0 && Vessel == Game.GetPlayerHomeSpaceShip()
    EndIf
    Return Vessel.IsLanded()
EndFunction

Function FitCabin()
    If SurfaceMode > 0 || ScytheBody || MantaBody || Furnishing || !CabinReady()
        Return
    EndIf
    Furnishing = true
    If !Stations
        Stations = new ObjectReference[3]
    EndIf
    If DragonBody
        While Stations.Length < 7
            Stations.Add(None)
        EndWhile
        ; Two metre berths along the neck corridor, outward faces against the walls.
        FitStation(3, 0x2E97C9, -1.78, 7.2, -90.0)
        FitStation(4, 0x2E97C9, 1.78, 7.2, 90.0)
        FitStation(5, 0x28B37E, -3.55, -2.8, 0.0)
        FitStation(6, 0xCC45B, -3.55, -2.8, 0.0)
    EndIf
    If MantaShell == 0x861
        FitStation(0, 0x862, 1.88, -1.75, 90.0)
        FitStation(1, 0x863, -2.1, -1.75, -90.0)
        FitStation(2, 0x864, 2.1, 1.1, 90.0)
    ElseIf MantaShell == 0x869
        FitStation(0, 0x86A, 1.88, -1.75, 90.0)
        FitStation(1, 0x86B, -2.1, -1.75, -90.0)
        FitStation(2, 0x86C, 2.1, 1.1, 90.0)
    ElseIf RamBody
        FitStation(0, 0x84A, 1.8, -4.45, 90.0)
        FitStation(1, 0x84B, -2.1, -4.0, -90.0)
        FitStation(2, 0x84C, 2.12, -1.0, 90.0)
    ElseIf CeratotitanBody
        FitStation(0, 0x842, 2.0, -6.82, 90.0)
        FitStation(1, 0x843, -1.75, -6.60, -90.0)
        FitStation(2, 0x844, 2.1, -4.3, 90.0)
    ElseIf LeviathanBody
        FitStation(0, 0x83A, 15.10, -22.07, 90.0)
        FitStation(1, 0x83B, 10.20, -20.92, -90.0)
        FitStation(2, 0x83C, 15.10, -19.55, 90.0)
    ElseIf WhaleBody
        FitStation(0, 0x832, 2.45, 1.45, 90.0)
        FitStation(1, 0x833, -2.45, 1.45, -90.0)
        FitStation(2, 0x834, -2.0, 5.55, -90.0)
    ElseIf DragonBody
        FitStation(0, 0x82A, 3.2, -1.65, 90.0)
        FitStation(1, 0x82B, -3.40, 1.5, -90.0)
        FitStation(2, 0x82C, 3.2, 1.4, 90.0)
    Else
        FitStation(0, 0x806, 0.10, -1.95, 90.0)
        FitStation(1, 0x807, -2.69, 1.18, -90.0)
        FitStation(2, 0x808, 0.48, 0.00, 90.0)
    EndIf
    Furnishing = false
    If !CabinReady()
        ClearStations()
    EndIf
EndFunction

bool Function BindShip(SpaceshipReference akShip)
    If !akShip || !akShip.IsLanded() || akShip.IsDeleted() || (Vessel && Vessel != akShip)
        Return false
    EndIf
    ConfigureCabin()
    Vessel = akShip
    WatchVessel()
    arc_shipgrowth.Ensure(Vessel, Self)
    StartTimer(0.05, SyncTimer)
    Return true
EndFunction

SpaceshipReference Function BoundShip()
    Return Vessel
EndFunction

; A ship can load at its destination while its actor is still unloaded.
Function WatchVessel()
    RegisterForRemoteEvent(Vessel, "OnLoad")
    RegisterForRemoteEvent(Vessel, "OnShipLanding")
    RegisterForRemoteEvent(Vessel, "OnShipTakeOff")
EndFunction

Function QueueArrival()
    ArrivalRetries = 10
    StartTimer(0.25, ArrivalTimer)
EndFunction

Event ObjectReference.OnLoad(ObjectReference akSender)
    If akSender == Vessel
        QueueArrival()
    EndIf
EndEvent

Event SpaceshipReference.OnShipLanding(SpaceshipReference akSender, bool abComplete)
    If akSender == Vessel && abComplete
        QueueArrival()
    EndIf
EndEvent

Event SpaceshipReference.OnShipTakeOff(SpaceshipReference akSender, bool abComplete)
    If akSender == Vessel && SurfaceMode != 0
        StopSurface()
    EndIf
    If akSender == Vessel && abComplete
        QueueArrival()
    EndIf
EndEvent

Function ResumeBody()
    If !Vessel || Vessel.IsDeleted() || Vessel.IsDead() || IsDeleted() || IsDisabled() || IsDead()
        Return
    EndIf
    Keyword species = Game.GetFormFromFile(0x800, ShellPlugin) as Keyword
    If !species || Vessel.GetLinkedRef(species) != Self
        Return
    EndIf
    If !Following && !Placing && !Furnishing && !Vessel.IsDisabled() && Vessel.Is3DLoaded()
        If ActiveHull()
            StartTimer(0.05, SyncTimer)
            Return
        EndIf
        Following = true
        RemoveShell()
        If !Shell && !HasStations() && !HoldingDeck() && Vessel.Is3DLoaded() && !Vessel.IsDisabled()
            MoveTo(Vessel)
        EndIf
        Following = false
    EndIf
    ArrivalRetries -= 1
    If ArrivalRetries > 0
        StartTimer(0.5, ArrivalTimer)
    EndIf
EndFunction

; Move only the proxy. The ship owns its interior, cargo and crew.
; Console and UI entry point. Resolve only the reciprocal home-ship bond.
bool Function SurfaceOrder(int mode) Global
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    Keyword bond = Game.GetFormFromFile(0x800, "ArcaneConduit_LivingShips.esm") as Keyword
    If !ship || !bond
        Return false
    EndIf
    arc_livingshell animal = ship.GetLinkedRef(bond) as arc_livingshell
    If animal && animal.BoundShip() == ship
        Return animal.BeginSurface(mode)
    EndIf
    Return false
EndFunction

int BondTimer = 5 Const
int Patrol = 0
Actor Pursuit
bool LookingThrough = false
InputEnableLayer RemoteLayer
float NextWarning = 0.0

bool Function AtControls()
    Return Inside || SurfaceMode == 7
EndFunction

bool Function ToggleView()
    If SurfaceMode != 1 && SurfaceMode != 7 && SurfaceMode != 6
        Return false
    EndIf
    If LookingThrough
        Game.SetCameraTarget(Game.GetPlayer())
        If Inside
            Game.ForceFirstPerson()
        EndIf
    Else
        Game.ForceThirdPerson()
        Game.SetCameraTarget(Self)
    EndIf
    LookingThrough = !LookingThrough
    Return true
EndFunction

bool Function HoverOrLand(bool land)
    If SurfaceMode == 7
        RestorePilotView()
        SurfaceMode = 3
        If land
            SurfaceMode = 5
        EndIf
        Return true
    EndIf
    If !Inside || (SurfaceMode != 1 && SurfaceMode != 6)
        Return false
    EndIf
    SurfaceMode = 1
    If land
        SurfaceMode = 6
    EndIf
    Return true
EndFunction

bool Function ReleasePossession()
    If SurfaceMode != 7
        Return false
    EndIf
    RestorePilotView()
    SurfaceMode = 3
    Return true
EndFunction

bool Function BondOrder(int choice)
    Actor pilot = Game.GetPlayer()
    If !Vessel || Vessel != Game.GetPlayerHomeSpaceShip() || !CabinReady() || GetWorldSpace() != pilot.GetWorldSpace()
        Return false
    EndIf
    If choice == 6
        If !arc_shipbond.Spend(Vessel)
            Return false
        EndIf
        int fauna = arc_shipbond.MarkNearby(Self, 0x1469CF)
        int sites = arc_shipbond.MarkNearby(Self, 0x222E03) + arc_shipbond.MarkNearby(Self, 0x2C3B5B)
        Debug.Notification(SpeciesName + " senses " + fauna + " creatures and " + sites + " resource sites.")
        Return true
    EndIf
    If Inside || choice < 1 || choice > 8
        Return false
    EndIf
    int orderMode = 2
    If choice == 1
        orderMode = 9
    ElseIf choice == 3
        orderMode = 3
    ElseIf choice == 7
        orderMode = 4
    ElseIf choice == 8
        If !FreeToMove(pilot)
            Return false
        EndIf
        orderMode = 7
    EndIf
    If !BeginSurface(orderMode)
        Return false
    EndIf
    If choice == 4 || choice == 5
        LastFailedMeal = None
        Patrol = choice
    EndIf
    Debug.Notification(BondName() + " acknowledges.")
    Return true
EndFunction

Function EatRemains(Actor meal)
    If !meal || FeedingRemains
        Return
    EndIf
    FeedingRemains = true
    If !arc_shipbond.Consume(Self, Vessel, meal)
        LastFailedMeal = meal
    Else
        LastFailedMeal = None
    EndIf
    FeedingRemains = false
EndFunction

Function Think()
    If !Vessel || SurfaceMode <= 0 || Vessel != Game.GetPlayerHomeSpaceShip() || !CabinReady()
        Return
    EndIf
    float[] v = arc_shipbond.StateOf(Vessel)
    If !v || v.Length < 8
        Return
    EndIf
    string feeling = arc_shipbond.Mood(v)
    float now = Utility.GetCurrentRealTime()
    If feeling != "Calm" && (now > NextWarning || NextWarning > now + 45.0)
        Debug.Notification(BondName() + " feels " + feeling)
        NextWarning = now + 45.0
    EndIf
    If SurfaceMode == 7 && (Game.GetPlayer().IsInCombat() || !arc_shipbond.Spend(Vessel))
        ReleasePossession()
        Debug.Notification("Your senses return to your body.")
    EndIf
    int mission = Patrol
    If mission == 4 || mission == 5
        bool hunt = mission == 5
        Actor meal = None
        If PendingMeal
            If arc_shipbond.Edible(Self, PendingMeal)
                meal = PendingMeal
            EndIf
            PendingMeal = None
        EndIf
        If !meal && hunt && !FeedingRemains && feeling != "Hurt" && feeling != "Exhausted"
            meal = arc_shipbond.NearbyMeal(Self, 0x2702C9, LastFailedMeal)
            If !meal
                meal = arc_shipbond.NearbyMeal(Self, 0x1469CF, LastFailedMeal)
            EndIf
            If !meal
                meal = arc_shipbond.NearbyMeal(Self, 0x25E194, LastFailedMeal)
            EndIf
        EndIf
        If Patrol != mission || SurfaceMode <= 0
            Return
        EndIf
        If meal
            Pursuit = None
            SurfaceMode = 2
            EatRemains(meal)
        ElseIf feeling == "Hurt" || feeling == "Exhausted" || (hunt && v[0] < 0.12) || (feeling == "Agitated" && v[3] < 0.5)
            Patrol = 0
            Pursuit = None
            SurfaceMode = 2
            Debug.Notification(SpeciesName + " breaks off and returns to you.")
        Else
            Actor enemy = arc_shipbond.FindThreat(Self, hunt)
            If Patrol != mission || SurfaceMode <= 0
                Return
            EndIf
            Pursuit = enemy
            SurfaceMode = 2
            If enemy
                SurfaceMode = 8
                float bite = 0.0
                If GetDistance(enemy) < 20.0 && HasDetectionLOS(enemy) && arc_shipbond.Threat(enemy, hunt) && Patrol == mission
                    bite = arc_shipbond.SurfaceBite(Vessel)
                EndIf
                If bite > 0.0
                    arc_livingpilot.Pulse(Self, 1)
                    enemy.DamageValue(Game.GetFormFromFile(0x2D4, "Starfield.esm") as ActorValue, bite)
                    ; Wait until the next pulse for death loot and ragdoll placement.
                    PendingMeal = enemy
                EndIf
            EndIf
        EndIf
    EndIf
    If SurfaceMode > 0
        StartTimer(3.0, BondTimer)
    EndIf
EndFunction

bool Function BeginSurface(int mode, bool onFoot = false)
    Actor pilot = Game.GetPlayer()
    If onFoot && (mode != 1 || (!RamBody && !ScytheBody) || SurfaceMode > 0)
        Return false
    EndIf
    If mode < 1 || mode > 9 || mode == 6 || mode == 8 || !Vessel || !CabinReady() || IsInSpace() || Crossing || Furnishing || Following || SurfaceBusy
        Return false
    EndIf
    If !GetParentCell() || GetParentCell().IsInterior() || pilot.GetWorldSpace() != GetWorldSpace() || pilot.GetCurrentShipRef()
        Return false
    EndIf
    If Inside
        If mode != 1 || !NearHelm(pilot) || !FreeToMove(pilot) || !ReturnGuest()
            Return false
        EndIf
    ElseIf mode == 1 || GuestOnDeck()
        Return false
    EndIf
    If mode == 7 && !arc_shipbond.Spend(Vessel)
        Return false
    EndIf
    If SurfaceMode == 7
        RestorePilotView()
    EndIf
    Patrol = 0
    Pursuit = None
    If SurfaceMode <= 0
        SurfaceMode = mode
        If !ClearStations(true)
            SurfaceMode = 0
            Return false
        EndIf
        arc_livingpilot.Track(Self, Vessel, !onFoot)
    EndIf
    Driving = onFoot
    NextSalvo = 0.0
    SurfaceMode = mode
    If mode == 7
        RemoteLayer = InputEnableLayer.Create()
        If !RemoteLayer
            StopSurface()
            Return false
        EndIf
        RemoteLayer.EnableMovement(false)
        Game.ForceThirdPerson()
        Game.SetCameraTarget(Self)
        LookingThrough = true
    ElseIf mode == 1
        LookingThrough = true
        BoostUntil = 0.0
        RetryBoost = 0.0
        HelmHeading = GetAngleZ()
        HelmOffsetX = pilot.GetPositionX() - GetPositionX()
        HelmOffsetY = pilot.GetPositionY() - GetPositionY()
        HelmOffsetZ = pilot.GetPositionZ() - GetPositionZ()
        Game.ForceThirdPerson()
        Game.SetCameraTarget(Self)
    EndIf
    StartTimer(2.0, BondTimer)
    LastSurfaceStep = Utility.GetCurrentRealTime()
    StartTimer(0.05, SurfaceTimer)
    Return true
EndFunction

Function RestorePilotView()
    If RemoteLayer
        RemoteLayer.Delete()
        RemoteLayer = None
    EndIf
    If LookingThrough
        LookingThrough = false
        Game.SetCameraTarget(Game.GetPlayer())
    EndIf
EndFunction

Function StopSurface()
    Driving = false
    RestorePilotView()
    CancelTimer(SurfaceTimer)
    CancelTimer(BondTimer)
    Patrol = 0
    Pursuit = None
    SurfaceMode = 0
    SurfaceBusy = false
    StartTimer(0.1, SyncTimer)
EndFunction

; Resources belong to the vessel so a replacement exterior can reuse them.
bool Function SpendFlightResource(string avName, float cost)
    If !Vessel || cost <= 0.0 || !arc_dynav.AppliesTo(Vessel, avName) || arc_dynav.Get(Vessel, avName) < cost
        Return false
    EndIf
    Return arc_dynav.Damage(Vessel, avName, cost)
EndFunction

Function PayBoost(float now)
    RetryBoost = now + 2.0
    ; Action 5 checks the creature before spending boost and module reserves.
    float[] paid = arc_shipbond.StateOf(Vessel, 5)
    If paid && paid.Length == 8
        BoostUntil = now + 2.0
    Else
        Debug.Notification("Boost unavailable. Check stamina, boost and module reserves.")
    EndIf
EndFunction

; The three ship systems are ShipSystemWeaponGroup1Health through Group3Health.
; Resolve on each salvo so a refit or empty group cannot fire a stale weapon.
Function FireSurfaceGroup(int groupIndex, float now)
    If groupIndex < 1 || groupIndex > 3 || now < NextSalvo || !Inside || SurfaceMode != 1
        Return
    EndIf
    NextSalvo = now + 0.8
    ActorValue systemAV = Game.GetFormFromFile(0x3A2 + groupIndex, "Starfield.esm") as ActorValue
    Weapon gun = None
    If systemAV && (Vessel.GetBaseValue(systemAV) <= 0.0 || Vessel.GetValue(systemAV) > 0.0)
        gun = Vessel.GetWeaponGroupBaseObject(systemAV)
    EndIf
    Actor victim = arc_shipbond.SurfaceTarget(Self)
    If !victim || SurfaceMode != 1 || !Inside || !Vessel || !Shell || !arc_shipbond.InFiringArc(Self, victim)
        Return
    EndIf
    float hit = arc_livingdesigner.FireGroup(Vessel, gun, groupIndex, victim)
    If hit == -2.0
        arc_livingpilot.Pulse(Self, 1)
    ElseIf hit < 0.0
        NextSalvo = now + 1.5
        Debug.Notification("Check emitter aim, clearance, cooldown and reserves.")
    EndIf
EndFunction

Function StepSurface()
    If SurfaceMode <= 0 || SurfaceBusy
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    If !CabinReady() || !Vessel || pilot.GetWorldSpace() != GetWorldSpace() || pilot.GetCurrentShipRef() || pilot.IsDead()
        StopSurface()
        Return
    EndIf
    If (SurfaceMode == 1 || SurfaceMode == 6) && (!Inside || pilot.GetDistance(Self) > DeckRange || pilot.GetFurnitureUsing())
        StopSurface()
        Return
    EndIf
    SurfaceBusy = true
    float now = Utility.GetCurrentRealTime()
    ObjectReference waypoint = Shell
    int motion = SurfaceMode
    If motion == 1 && Driving
        motion = 12
    ElseIf motion == 1 && now < BoostUntil
        motion = 10
    ElseIf motion == 1 && now < RetryBoost
        motion = 11
    ElseIf motion == 8
        If Pursuit && !Pursuit.IsDead() && Pursuit.Is3DLoaded()
            waypoint = Pursuit
        Else
            motion = 2
        EndIf
    EndIf
    float elapsed = Math.Max(0.0, Math.Min(0.12, now - LastSurfaceStep))
    ; The high bit requests a hull-framed view only while actively steering.
    int viewMotion = motion
    If LookingThrough
        viewMotion += 256
    EndIf
    int result = arc_livingpilot.Surface(Self, waypoint, Vessel, viewMotion, elapsed)
    int groupIndex = 0
    If result >= 8
        groupIndex = result / 8
        result = result % 8
    EndIf
    LastSurfaceStep = now
    If result == 0 || result == 4
        float surfaceOriginX = GetPositionX()
        float surfaceOriginY = GetPositionY()
        float surfaceOriginZ = GetPositionZ()
        If Shell.GetDistance(Self) > 0.005
            Shell.SetPosition(surfaceOriginX, surfaceOriginY, surfaceOriginZ)
        EndIf
        If Inside
            float heading = GetAngleZ()
            If SurfaceMode == 1 && DeltaAngle(heading, pilot.GetAngleZ()) > 0.5
                float turn = pilot.GetAngleZ() - heading
                If turn > 180.0
                    turn -= 360.0
                ElseIf turn < -180.0
                    turn += 360.0
                EndIf
                float limit = elapsed * 75.0
                heading += Math.Max(-limit, Math.Min(limit, turn))
                SetAngle(0.0, 0.0, heading)
                Shell.SetAngle(0.0, 0.0, heading)
            EndIf
            float spin = heading - HelmHeading
            float px = surfaceOriginX + HelmOffsetX * Math.Cos(spin) + HelmOffsetY * Math.Sin(spin)
            float py = surfaceOriginY + HelmOffsetY * Math.Cos(spin) - HelmOffsetX * Math.Sin(spin)
            float pz = surfaceOriginZ + HelmOffsetZ
            If Math.Abs(pilot.GetPositionX()-px) > 0.12 || Math.Abs(pilot.GetPositionY()-py) > 0.12 || Math.Abs(pilot.GetPositionZ()-pz) > 0.2
                pilot.SetPosition(px, py, pz)
            EndIf
            If result == 4 && SurfaceMode == 1
                PayBoost(now)
            EndIf
            If groupIndex > 0
                FireSurfaceGroup(groupIndex, now)
            EndIf
        EndIf
    ElseIf result == 3
        SurfaceMode = 5
    ElseIf result == 1
        ; Park at this location. Stay detached until a recall or native takeoff.
        RestorePilotView()
        SurfaceMode = -1
        Driving = false
        SurfaceBusy = false
        arc_livingpilot.Track(Self, Vessel, false)
        StartTimer(0.1, SyncTimer)
        Debug.Notification(BondName() + " landed")
        Return
    ElseIf result == -2
        If SurfaceMode == 6 || SurfaceMode == 1
            SurfaceMode = 1
            If GetDistance(Vessel) < 0.4
                StopSurface()
                Debug.Notification("No terrain contact. Launch cancelled.")
                Return
            EndIf
        EndIf
    Else
        StopSurface()
        Return
    EndIf
    SurfaceBusy = false
    StartTimer(0.05, SurfaceTimer)
EndFunction

bool Function FollowShip()
    If !Vessel
        Return true
    EndIf
    If SurfaceMode != 0 && CabinReady()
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
        bool transfer = GetParentCell() != Vessel.GetParentCell() && (GetWorldSpace() != Vessel.GetWorldSpace() || !GetWorldSpace())
        If transfer || GetDistance(Vessel) > MoveTolerance || DeltaAngle(GetAngleZ(), Vessel.GetAngleZ()) > TurnTolerance || DeltaAngle(GetAngleX(), Vessel.GetAngleX()) > TurnTolerance || DeltaAngle(GetAngleY(), Vessel.GetAngleY()) > TurnTolerance
            If Furnishing || CabinBusy(true)
                Following = false
                Return false
            EndIf
            If transfer
                RemoveShell()
                If Shell || HasStations()
                    Following = false
                    Return false
                EndIf
                QueueArrival()
            EndIf
            MoveTo(Vessel)
        EndIf
        arc_livingpilot.Track(Self, Vessel, flying)
        Following = false
    EndIf
    Return true
EndFunction

Form Function ShellBase()
    If MantaShell != 0
        Return Game.GetFormFromFile(MantaShell, ShellPlugin)
    ElseIf RamBody
        Return Game.GetFormFromFile(0x849, ShellPlugin)
    ElseIf ScytheBody
        Return Game.GetFormFromFile(0x851, ShellPlugin)
    ElseIf CeratotitanBody
        Return Game.GetFormFromFile(0x841, ShellPlugin)
    ElseIf LeviathanBody
        Return Game.GetFormFromFile(0x839, ShellPlugin)
    ElseIf WhaleBody
        Return Game.GetFormFromFile(0x831, ShellPlugin)
    ElseIf DragonBody
        Return Game.GetFormFromFile(0x829, ShellPlugin)
    EndIf
    Return Game.GetFormFromFile(ShellFormID, ShellPlugin)
EndFunction

bool Function ActiveHull()
    Return !IsDeleted() && !IsDisabled() && !IsDead() && Is3DLoaded()
EndFunction

bool Function OwnsShell(ObjectReference akShell)
    Return akShell == Shell && (ActiveHull() || CabinBusy())
EndFunction

bool Function HasStations()
    int i = 0
    While Stations && i < Stations.Length
        If Stations[i]
            Return true
        EndIf
        i += 1
    EndWhile
    Return false
EndFunction

bool Function OwnsStation(ObjectReference bench)
    Return Stations && Stations.Find(bench) >= 0
EndFunction

bool Function OwnsTail(ObjectReference part)
    Return TailLinks && TailLinks.Find(part) >= 0 && ActiveHull()
EndFunction

Function RetireLink(ObjectReference part)
    If part && !part.IsDeleted()
        part.DisableNoWait()
        part.SetLinkedRef(None)
        part.Delete()
    EndIf
EndFunction

Function StopTail()
    TailEpoch += 1
    TailRunning = false
    CancelTimer(TailTimer)
    ObjectReference[] old = TailLinks
    TailLinks = None
    int i = 0
    While old && i < old.Length
        RetireLink(old[i])
        i += 1
    EndWhile
EndFunction

; Take one consistent post-animation snapshot. Keep the movement loop separate
; from the deck timer so a latent placement never stalls ship following.
Function SyncTail(int epoch)
    If !LeviathanBody || !ActiveHull() || !Vessel || (!Vessel.Is3DLoaded() && SurfaceMode == 0) || !Shell
        StopTail()
        Return
    EndIf
    float[] xyz = arc_livingpilot.TailPose(Self)
    int count = 0
    If xyz
        count = xyz.Length / 3
    EndIf
    If epoch != TailEpoch
        Return
    EndIf
    If !TailLinks
        TailLinks = new ObjectReference[23]
    EndIf
    ObjectReference[] links = TailLinks
    Form solid = Game.GetFormFromFile(0x857, ShellPlugin)
    int i = 0
    While i < links.Length && epoch == TailEpoch
        ObjectReference part = links[i]
        If i >= count || !solid
            If part
                links[i] = None
                RetireLink(part)
            EndIf
        Else
            int j = i * 3
            float linkx = xyz[j]
            float linky = xyz[j+1]
            float linkz = xyz[j+2]
            If !part || part.IsDeleted() || part.GetParentCell() != GetParentCell()
                RetireLink(part)
                part = PlaceAtMe(solid, 1, false, true, true, None, None, false)
                If part
                    links[i] = part
                    part.SetLinkedRef(Self)
                EndIf
            EndIf
            If part && !part.IsDeleted()
                If part.IsDisabled() || Math.Abs(part.GetPositionX()-linkx) > 0.04 || Math.Abs(part.GetPositionY()-linky) > 0.04 || Math.Abs(part.GetPositionZ()-linkz) > 0.04
                    part.SetPosition(linkx,linky,linkz)
                EndIf
                If epoch != TailEpoch
                    RetireLink(part)
                    Return
                EndIf
                If part.IsDisabled() && !part.IsDeleted()
                    part.EnableNoWait()
                EndIf
            EndIf
        EndIf
        i += 1
    EndWhile
    If epoch == TailEpoch
        If count > 0
            StartTimer(0.05, TailTimer)
        Else
            StartTimer(0.5, TailTimer)
        EndIf
    EndIf
EndFunction

Function RemoveShell()
    If LeviathanBody
        StopTail()
    EndIf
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
        If HullScale != 1.0
            Shell = PlaceAtMe(base, 1, false, true, true, None, None, false)
            If Shell
                Shell.SetScale(HullScale)
                Shell.EnableNoWait()
            EndIf
        Else
            Shell = PlaceAtMe(base, 1, false, false, true, None, None, false)
        EndIf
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
    ; Loading and landing can retire the deck between VM calls.
    ObjectReference currentShell = Shell
    If !currentShell || currentShell.IsDeleted()
        PlaceShell()
        Return Shell != None
    EndIf
    If currentShell.GetDistance(Self) > MoveTolerance || DeltaAngle(currentShell.GetAngleZ(), GetAngleZ()) > TurnTolerance || DeltaAngle(currentShell.GetAngleX(), GetAngleX()) > TurnTolerance || DeltaAngle(currentShell.GetAngleY(), GetAngleY()) > TurnTolerance
        If Furnishing || CabinBusy(true)
            Return false
        EndIf
        If currentShell != Shell || currentShell.IsDeleted()
            Return false
        EndIf
        currentShell.MoveTo(Self)
    EndIf
    Return Shell == currentShell
EndFunction

Event OnLoad()
    ConfigureCabin()
    If Vessel
        arc_shipgrowth.Ensure(Vessel, Self)
    EndIf
    RegisterForRemoteEvent(Game.GetPlayer(), "OnPlayerLoadGame")
    PlaceShell()
    StartTimer(SyncSeconds, SyncTimer)
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    ConfigureCabin()
    PendingRider = 0
    DiscoveryDelay = 0
    RegisterForRemoteEvent(akSender, "OnPlayerFollowerWarp")
    int n = 0
    While Riders && n < Riders.Length
        Actor riderActor = Game.GetForm(Riders[n].formID) as Actor
        If riderActor && !riderActor.IsDeleted()
            RegisterForRemoteEvent(riderActor, "OnCompanionDismiss")
        EndIf
        n += 1
    EndWhile
    TrafficBusy = false
    If Inside && !Emptying
        StartTimer(1.0,TrafficTimer)
    EndIf
    FeedingRemains = false
    LastFailedMeal = None
    NextSalvo = 0.0
    ; Native bindings and real-time timestamps do not survive reload.
    If SurfaceMode != 0 && Vessel && Vessel == Game.GetPlayerHomeSpaceShip() && !Vessel.IsDeleted() && Shell && !Shell.IsDeleted() && GetWorldSpace() == akSender.GetWorldSpace() && !akSender.GetCurrentShipRef()
        SurfaceBusy = false
        BoostUntil = 0.0
        RetryBoost = 0.0
        If Inside && (SurfaceMode == 1 || SurfaceMode == 6)
            arc_livingpilot.Track(Self, Vessel, !Driving)
            LastSurfaceStep = Utility.GetCurrentRealTime()
            If LookingThrough
                Game.ForceThirdPerson()
                Game.SetCameraTarget(Self)
            EndIf
            StartTimer(0.25, SurfaceTimer)
            StartTimer(2.0, BondTimer)
        ElseIf SurfaceMode == -1
            arc_livingpilot.Track(Self, Vessel, false)
        Else
            RestorePilotView()
            SurfaceMode = 5
            arc_livingpilot.Track(Self, Vessel, true)
            LastSurfaceStep = Utility.GetCurrentRealTime()
            StartTimer(0.25, SurfaceTimer)
        EndIf
    Else
        StopSurface()
    EndIf
    If LeviathanBody
        StopTail()
    EndIf
    If Vessel
        WatchVessel()
        QueueArrival()
        arc_shipgrowth.Ensure(Vessel, Self)
    EndIf
    ConfirmUntil = 0.0
    RegisterForRemoteEvent(akSender, "OnEnterSneaking")
    StartTimer(1.0, SyncTimer)
EndEvent

Event OnUnload()
    CancelTimer(TrafficTimer)
    StopSurface()
    If Vessel
        arc_shipgrowth.Notify(Vessel)
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnDeath(ObjectReference akKiller)
    StopSurface()
    If Vessel
        arc_shipgrowth.Notify(Vessel)
        arc_livingpilot.Release(Self)
    EndIf
    RemoveShell()
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID == TrafficTimer
        If !TrafficBusy && !Crossing && Inside && !Emptying && SurfaceMode == 0
            GuestOnDeck()
            TrafficBusy = true
            TrafficPulse()
            TrafficBusy = false
        EndIf
        If Inside && !Emptying && SurfaceMode == 0 && Shell
            If PendingRider != 0
                StartTimer(0.09,TrafficTimer)
            Else
                StartTimer(0.4,TrafficTimer)
            EndIf
        EndIf
        Return
    EndIf
    If aiTimerID == BondTimer
        Think()
        Return
    EndIf
    If aiTimerID == SurfaceTimer
        StepSurface()
        Return
    EndIf
    If aiTimerID == SyncTimer && SurfaceMode > 0
        Return
    EndIf
    If aiTimerID == TailTimer
        If TailRunning
            SyncTail(TailEpoch)
        EndIf
        Return
    EndIf
    If aiTimerID == ArrivalTimer
        ResumeBody()
        Return
    EndIf
    If aiTimerID != SyncTimer
        Return
    EndIf
    If !Crossing && !TrafficBusy && GuestOnDeck()
        HoldingDeck()
        If !Inside || Emptying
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
    bool airborne = SurfaceMode == 0 && Vessel && !Vessel.IsLanded()
    If !SyncShell()
        StartTimer(SyncSeconds, SyncTimer)
        Return
    EndIf
    If LeviathanBody && !TailRunning
        TailRunning = true
        StartTimer(0.05, TailTimer)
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

