ScriptName arc_shipgrowth extends ObjectReference
string ShellPlugin = "ArcaneConduit_LivingShips.esm" Const
SpaceshipReference Vessel
Actor Body
bool Retired = false
int Lineage = -1
int BondPreset = 0
bool RefitPending = false

int Function SavedPreset()
    Return BondPreset
EndFunction
float SignatureReady = 0.0

; Cache a positive match on the vessel so a shipyard rebuild keeps its lineage.
int Function SignatureIndex()
    If Lineage >= 0 || !Vessel || !Game.IsPluginInstalled("MadScience_Biometal.esm")
        Return Lineage
    EndIf
    Form base = arc_unityegg.Original(Vessel.GetBaseObject())
    Form original = arc_unityegg.Original(Vessel.GetLeveledSpaceshipBase())
    int id = 0x146
    While id <= 0x15D
        Form templateShip = Game.GetFormFromFile(id, "MadScience_Biometal.esm")
        If templateShip && (id == BondPreset || templateShip == original || templateShip == base)
            If id <= 0x149
                Lineage = id - 0x146
            ElseIf id <= 0x14B
                Lineage = 4
            ElseIf id <= 0x14F
                Lineage = 5
            ElseIf id == 0x150 || id == 0x152 || id == 0x153 || id == 0x156 || id == 0x15A
                Lineage = 6
            ElseIf id == 0x151 || id == 0x159 || id == 0x15B || id == 0x15D
                Lineage = 7
            Else
                Lineage = 8
            EndIf
            Return Lineage
        EndIf
        id += 1
    EndWhile
    Return -1
EndFunction

float Function SignatureScale(int family)
    If family == 0 || family == 8
        Return 0.17
    ElseIf family == 1 || family == 7
        Return 0.20
    ElseIf family == 2
        Return 0.24
    ElseIf family == 5
        Return 0.36
    EndIf
    Return 0.28
EndFunction

Keyword Function OwnerKey() Global
    Return Game.GetFormFromFile(0x80C, "ArcaneConduit_LivingShips.esm") as Keyword
EndFunction

bool Function IsLiving(SpaceshipReference ship) Global
    If ship.Is3DLoaded() && ship.HasNode("Growth_Port") && ship.HasNode("Growth_Dorsal")
        Return true
    EndIf
    If !Game.IsPluginInstalled("MadScience_Biometal.esm")
        Return false
    EndIf
    Form base = arc_unityegg.Original(ship.GetBaseObject())
    Form leveled = arc_unityegg.Original(ship.GetLeveledSpaceshipBase())
    int localID = 0x140
    While localID <= 0x15D
        Form candidate = Game.GetFormFromFile(localID, "MadScience_Biometal.esm")
        If candidate && (base == candidate || leveled == candidate)
            Return true
        EndIf
        localID += 1
    EndWhile
    Return false
EndFunction

; A temporary summon has its own follow loop. Yield only movement requests
; during an active transfer or while this manager is routing that actor.
bool Function Directing(int guestID)
    arc_livingshell animal = Body as arc_livingshell
    If animal && animal.HasRider(guestID)
        Return true
    EndIf
    Return RoutingActor == guestID && TrafficRunning
EndFunction

bool Function DirectingFollower(int guestID) Global
    If !Game.IsPluginInstalled("ArcaneConduit_LivingShips.esm")
        Return false
    EndIf
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    Keyword link = OwnerKey()
    If ship && link && !ship.IsDeleted()
        arc_shipgrowth manager = ship.GetLinkedRef(link) as arc_shipgrowth
        Return manager && !manager.IsDeleted() && manager.Directing(guestID)
    EndIf
    Return false
EndFunction

Function Notify(SpaceshipReference ship) Global
    Keyword link = OwnerKey()
    If ship && link && !ship.IsDeleted()
        arc_shipgrowth manager = ship.GetLinkedRef(link) as arc_shipgrowth
        If manager
            manager.RefreshGrowth()
        EndIf
    EndIf
EndFunction

Function Ensure(SpaceshipReference ship, Actor creature = None) Global
    If !ship || ship.IsDeleted()
        Return
    EndIf
    Keyword link = OwnerKey()
    If !link
        Return
    EndIf
    arc_shipgrowth manager = ship.GetLinkedRef(link) as arc_shipgrowth
    If !manager || manager.IsDeleted()
        If manager && manager.IsDeleted()
            ship.SetLinkedRef(None, link)
        EndIf
        If !creature && !IsLiving(ship)
            Return
        EndIf
        Form controller = Game.GetFormFromFile(0x80D, "ArcaneConduit_LivingShips.esm")
        If !controller
            Return
        EndIf
        ObjectReference marker = Game.GetPlayer().PlaceAtMe(controller, 1, true, true, true, None, None, false)
        manager = marker as arc_shipgrowth
        If !manager || ship.GetLinkedRef(link)
            If marker
                marker.Delete()
            EndIf
            Return
        EndIf
        ship.SetLinkedRef(manager, link)
        manager.BindGrowth(ship, creature)
    ElseIf creature
        manager.BindGrowth(ship, creature)
    ElseIf Game.GetPlayer().GetCurrentShipRef() == ship
        manager.CheckInterior()
    Else
        manager.WatchClearance()
    EndIf
EndFunction

; Keep native builder modules and all their scripts. These arrays own only our art.
int GrowthTimer = 12 Const
int ClearanceTimer = 13 Const
int FieldTimer = 14 Const
float CabinG = 1.0
float FieldConfirm = 0.0
bool FieldPulse = false

; Only the occupied ship interior gets a field. Never touch a planet or dock neighbour.
bool Function SetField(float scale)
    Actor pilot = Game.GetPlayer()
    Cell cabin = pilot.GetParentCell()
    If Retired || !Vessel || pilot.GetCurrentShipRef() != Vessel || !cabin || !cabin.IsInterior()
        Return false
    EndIf
    If cabin.GetParentRef() && cabin.GetParentRef() != Vessel
        Return false
    EndIf
    cabin.SetGravityScale(scale)
    Return true
EndFunction

Function CycleField()
    float now = Utility.GetCurrentRealTime()
    If now >= FieldConfirm || FieldConfirm > now + 3.0
        FieldConfirm = now + 3.0
        Debug.Notification("Crouch again to change cabin gravity.")
        Return
    EndIf
    FieldConfirm = 0.0
    float nextG = 1.0
    If CabinG == 1.0
        nextG = 0.4
    ElseIf CabinG == 0.4
        nextG = 1.3
    EndIf
    If !FieldPulse && SetField(nextG)
        CabinG = nextG
        EggChanged()
        Debug.Notification("Cabin gravity " + CabinG + " g")
    EndIf
EndFunction

; Pilot-requested impulse. Leave subsequent throttle input entirely to the pilot.
bool Function GravityDrive() Global
    SpaceshipReference ship = Game.GetPlayer().GetSpaceship()
    Keyword fieldLink = OwnerKey()
    If !ship || !fieldLink || ship.IsDocked() || ship.IsLanded() || ship.IsDead() || !IsLiving(ship)
        Return false
    EndIf
    Ensure(ship)
    arc_shipgrowth control = ship.GetLinkedRef(fieldLink) as arc_shipgrowth
    If !control
        Return false
    EndIf
    Return control.PulseDrive()
EndFunction

bool Function PulseDrive()
    If FieldPulse || !Vessel || Game.GetPlayer().GetSpaceship() != Vessel || Vessel.IsDocked() || Vessel.IsLanded()
        Return false
    EndIf
    If !SetField(0.0)
        Return false
    EndIf
    FieldPulse = true
    StartTimer(3.0, FieldTimer)
    Vessel.SetForwardVelocity(1.0)
    Debug.Notification("Gravity diverted to forward thrust")
    Return true
EndFunction
int ClearanceChecks = 0
int GrowthMode = 1
int GrowthEpoch = 0
bool Growing = false
ObjectReference[] Tissue
ObjectReference[] Buds
ObjectReference[] Exceptions
int[] RoomModes
int KnownSections = 0
string CabinMap = ""
float MapX
float MapY
float MapZ
float MapHeading
bool MappedCrew
float GrowthConfirm = 0.0
bool ChoosingGrowth = false
int PendingScope = 0
ObjectReference PendingRoom
Form ExtraRoomMarker
Form ExtraLadderMarker
; Per-vessel game days. Room changes and rebuilding the art never reset these.
float HeartReady = 0.0
float LungReady = 0.0
float NestReady = 0.0
bool UsingOrgan = false
float HeartScale = 0.20 Const
float LungScale = 0.29 Const
float NestScale = 0.28 Const
float OrganMount = 1.27 Const

int BondToken = 0
int BondPage = 0
int BondGeneration = 0
bool BondBusy = false
string DesignPlan = ""
; Slot numbers are persistent within this bond. Never point an old layout
; at a different part merely because GetExteriorRefs changed order.
ObjectReference[] DesignParts
bool[] DesignWeapons
bool DesignSaving = false
string CallSign = ""
string EggIdentity = ""
string[] EggLinks
string[] EggRooms
int[] EggStyles
int UnityJourneys = 0

string Function RoomKey(ObjectReference room)
    ; Ship interior marker coordinates are local to the rebuilt cabin.
    Return (Math.Floor(room.GetPositionX() * 4.0 + 0.5) as string) + "|" + (Math.Floor(room.GetPositionY() * 4.0 + 0.5) as string) + "|" + (Math.Floor(room.GetPositionZ() * 4.0 + 0.5) as string)
EndFunction

string Function Identity()
    Return EggIdentity
EndFunction

Function MarkHatch(string token)
    If Vessel && !Retired && EggIdentity == ""
        EggIdentity = token
    EndIf
EndFunction

Event Actor.OnHomeShipSet(Actor sender, SpaceshipReference nextShip, SpaceshipReference previousShip)
    If Vessel && Vessel == nextShip && !Retired
        RefreshGrowth()
    EndIf
    If !Retired && sender == Game.GetPlayer() && Vessel == nextShip && EggIdentity != ""
        string[] selected = new string[1]
        selected[0] = EggIdentity
        arc_unityegg.Command(7, None, 0, selected)
        arc_unityegg.Deliver()
        StartTimer(2.0, EggTimer)
        StartTimer(3.0, StorageTimer)
    EndIf
    If !Retired && sender == Game.GetPlayer() && Vessel == previousShip && EggIdentity != "" && nextShip != Vessel
        arc_shipgrowth incoming = arc_unityegg.Manager(nextShip)
        If incoming && incoming.Identity() != ""
            Return
        EndIf
        string[] previous = new string[1]
        previous[0] = EggIdentity
        arc_unityegg.Command(7, None, 0, previous)
        arc_unityegg.Deliver()
    EndIf
EndEvent

bool EggDirty = false
bool EggAutoSynced = false
int EggRevision = 0
int EggTimer = 15 Const
int StorageTimer = 16 Const
int InventoryTimer = 17 Const
int LockerTimer = 18 Const
ObjectReference[] CabinBins
bool StorageBusy = false

Function WatchStore(ObjectReference box)
    If box && !box.IsDeleted()
        RegisterForRemoteEvent(box, "OnItemAdded")
        RegisterForRemoteEvent(box, "OnItemRemoved")
    EndIf
EndFunction

Event ObjectReference.OnItemAdded(ObjectReference sender, Form item, int count, ObjectReference instance, ObjectReference fromBox, int reason)
    If !Retired && !StorageBusy && EggIdentity != ""
        StartTimer(0.8, InventoryTimer)
    EndIf
EndEvent

Event ObjectReference.OnItemRemoved(ObjectReference sender, Form item, int count, ObjectReference instance, ObjectReference toBox, int reason)
    If !Retired && !StorageBusy && EggIdentity != ""
        StartTimer(0.8, InventoryTimer)
    EndIf
EndEvent

; Cache actual cabin containers even before sealing. The pilot often seals
; outdoors with the interior streamed out. Only inspect our vessel's cell.
Function DiscoverStorage()
    Actor pilot = Game.GetPlayer()
    Cell cabin = pilot.GetParentCell()
    If !Vessel || !cabin || !cabin.IsInterior() || pilot.GetCurrentShipRef() != Vessel
        Return
    EndIf
    ObjectReference[] found = arc_unityegg.CabinStorage(cabin)
    If !CabinBins
        CabinBins = new ObjectReference[0]
    EndIf
    int i = 0
    While found && i < found.Length
        ObjectReference box = found[i]
        If box && box.GetParentCell() == cabin && box.GetCurrentShipRef() == Vessel && CabinBins.Find(box) < 0
            CabinBins.Add(box)
            WatchStore(box)
        EndIf
        i += 1
    EndWhile
    arc_unityegg.RegisterLockers(Vessel, CabinBins)
EndFunction

bool Function SyncCompartment(ObjectReference box, bool fallback = false)
    bool notified = false
    While HasBond() && box && !box.IsDeleted() && !box.IsDisabled() && EggIdentity != ""
        If box != Vessel && (box.GetCurrentShipRef() != Vessel || Game.GetPlayer().GetCurrentShipRef() != Vessel)
            Return false
        EndIf
        int[] grant = arc_unityegg.StorageStep(Vessel, EggIdentity, box, box.GetItemCount() == 0, fallback)
        If !grant || grant.Length < 1
            Return false
        EndIf
        If grant[0] == 0
            Return true
        EndIf
        Form item = Game.GetForm(grant[0])
        If !item || grant.Length < 2 || grant[1] < 1
            Return false
        EndIf
        int before = box.GetItemCount(item)
        If grant.Length == 2
            box.AddItem(item, grant[1], true)
        Else
            ; Customize a separate reference so other copies are untouched.
            ObjectReference instance = Game.GetPlayer().PlaceAtMe(item, 1, false, true, false)
            If !instance
                Return false
            EndIf
            int i = 2
            While i < grant.Length
                ObjectMod attachment = Game.GetForm(grant[i]) as ObjectMod
                If !attachment || !instance.AttachMod(attachment)
                    instance.Delete()
                    Return false
                EndIf
                i += 1
            EndWhile
            box.AddItem(instance, 1, true)
        EndIf
        If box.GetItemCount(item) < before + grant[1]
            Return false
        EndIf
        If fallback && !notified
            Debug.Notification("Missing cabin storage. Your egg is returning those items to the cargo hold.")
            notified = true
        EndIf
    EndWhile
    Return false
EndFunction

Function SyncStorage()
    If StorageBusy || !Vessel || Retired
        Return
    EndIf
    StorageBusy = true
    DiscoverStorage()
    If Game.GetPlayer().GetCurrentShipRef() == Vessel
        StartTimer(10.0, LockerTimer)
    EndIf
    If EggIdentity != "" && HasBond()
        bool complete = SyncCompartment(Vessel)
        int i = 0
        While CabinBins && i < CabinBins.Length && Game.GetPlayer().GetCurrentShipRef() == Vessel
            ObjectReference box = CabinBins[i]
            If box && !box.IsDeleted() && !box.IsDisabled() && box.GetCurrentShipRef() == Vessel
                If !SyncCompartment(box)
                    complete = false
                EndIf
            EndIf
            i += 1
        EndWhile
        If !complete && HasBond()
            Debug.Notification("Some egg storage is pending. Check installed item mods and board again.")
        EndIf
    EndIf
    StorageBusy = false
EndFunction

Function TrackEgg(bool attach)
    If !Vessel || EggIdentity == ""
        Return
    EndIf
    string[] identityData = new string[1]
    identityData[0] = EggIdentity
    If !attach
        CancelTimer(LockerTimer)
        CancelTimer(InventoryTimer)
        RemoveAllInventoryEventFilters()
        CancelTimer(StorageTimer)
        CancelTimer(EggTimer)
        arc_unityegg.Command(10, Vessel, 0, identityData)
    ElseIf !Retired && !Vessel.IsDeleted() && !Vessel.IsDead() && Game.IsPlayerSpaceshipOwner(Vessel) && Vessel.GetLinkedRef(OwnerKey()) == Self
        If RefitPending
            int revision = EggRevision
            string[] saved = arc_unityegg.Command(12, Vessel, 0, identityData)
            If saved && saved.Length == 1 && saved[0] == EggIdentity && revision == EggRevision
                RefitPending = false
            Else
                StartTimer(12.0, EggTimer)
            EndIf
        Else
            arc_unityegg.Command(8, Vessel, 0, identityData)
        EndIf
    EndIf
EndFunction

Function EggChanged()
    If EggIdentity != "" && !Retired
        EggRevision += 1
        EggDirty = true
        SaveEggDesign()
    EndIf
EndFunction

Function SaveEggDesign()
    If !EggDirty || Retired || EggIdentity == ""
        Return
    EndIf
    int revision = EggRevision
    If CaptureEgg(0, true) && revision == EggRevision
        EggDirty = false
        EggAutoSynced = true
    ElseIf !Retired && HasBond()
        StartTimer(12.0, EggTimer)
    EndIf
EndFunction

bool Function SealEgg(int preset)
    DiscoverStorage()
    int initialized = Vessel.GetItemCount()
    If CaptureEgg(preset, false)
        SyncStorage()
        Return true
    EndIf
    Return false
EndFunction

bool Function CaptureEgg(int preset, bool automatic)
    If !HasBond() || DesignSaving || (!automatic && (Growing || !Vessel.IsLanded() || !Vessel.Is3DLoaded()))
        Return false
    EndIf
    int revision = EggRevision
    string[] data = new string[10]
    data[0] = DesignPlan
    data[1] = CallSign
    data[2] = GrowthMode as string
    data[3] = CabinG as string
    data[4] = EggIdentity
    data[5] = UnityJourneys as string
    float today = Utility.GetCurrentGameTime()
    data[6] = Math.Max(0.0, HeartReady - today) as string
    data[7] = Math.Max(0.0, LungReady - today) as string
    data[8] = Math.Max(0.0, NestReady - today) as string
    data[9] = Math.Max(0.0, SignatureReady - today) as string
    int roomIndex = 0
    While Exceptions && roomIndex < Exceptions.Length
        If Exceptions[roomIndex] && !Exceptions[roomIndex].IsDeleted()
            data.Add((-1 - RoomModes[roomIndex]) as string)
            data.Add(RoomKey(Exceptions[roomIndex]))
        EndIf
        roomIndex += 1
    EndWhile
    roomIndex = 0
    While EggRooms && roomIndex < EggRooms.Length
        If EggRooms[roomIndex] != ""
            data.Add((-1 - EggStyles[roomIndex]) as string)
            data.Add(EggRooms[roomIndex])
        EndIf
        roomIndex += 1
    EndWhile
    int[] meta = arc_livingdesigner.Inspect(DesignPlan)
    If !LinksPresent(meta)
        Return false
    EndIf
    int i = 3
    While i < meta.Length
        int slot = Math.Abs(meta[i]) as int
        If slot > 0
            string eggKey = arc_unityegg.PartKey(Vessel, DesignParts[slot - 1])
            If eggKey == ""
                Return false
            EndIf
            data.Add(slot as string)
            data.Add(eggKey)
        EndIf
        i += 3
    EndWhile
    If !HasBond() || DesignSaving || data[0] != DesignPlan || revision != EggRevision
        Return false
    EndIf
    If automatic
        string[] updated = arc_unityegg.Command(9, Vessel, 0, data)
        Return updated && updated.Length == 1 && updated[0] == EggIdentity
    EndIf
    string[] result = arc_unityegg.Command(1, Vessel, preset, data)
    If result && result.Length == 1
        EggIdentity = result[0]
        EggDirty = false
        EggAutoSynced = true
        RegisterForRemoteEvent(Game.GetPlayer(), "OnHomeShipSet")
        Return true
    EndIf
    Return false
EndFunction

bool Function Imprint(string[] data)
    If !HasBond() || !data || data.Length < 13 || DesignSaving || (EggIdentity != "" && EggIdentity != data[7])
        Return false
    EndIf
    EggIdentity = data[7]
    BondPreset = data[0] as int
    DesignPlan = data[3]
    CallSign = data[4]
    GrowthMode = data[5] as int
    CabinG = data[6] as float
    UnityJourneys = (data[8] as int) + 1
    float today = Utility.GetCurrentGameTime()
    HeartReady = today + (data[9] as float)
    LungReady = today + (data[10] as float)
    NestReady = today + (data[11] as float)
    SignatureReady = today + (data[12] as float)
    EggRooms = new string[0]
    EggStyles = new int[0]
    DesignParts = new ObjectReference[0]
    DesignWeapons = new bool[0]
    EggLinks = new string[0]
    int i = 13
    While i + 1 < data.Length
        int slot = data[i] as int
        If slot < 0 && slot >= -7
            EggRooms.Add(data[i + 1])
            EggStyles.Add(-1 - slot)
        ElseIf slot <= 0 || slot > 999
            Return false
        Else
            While EggLinks.Length < slot
                EggLinks.Add("")
                DesignParts.Add(None)
                DesignWeapons.Add(false)
            EndWhile
            EggLinks[slot - 1] = data[i + 1]
        EndIf
        i += 2
    EndWhile
    arc_livingshell animal = Body as arc_livingshell
    If animal
        animal.SetCallSign(CallSign)
    EndIf
    RefreshGrowth()
    Return true
EndFunction
int DesignTicket = 0

bool Function DesignAllowed()
    Actor player = Game.GetPlayer()
    If !HasBond() || player.IsDead() || player.IsInCombat() || !Vessel.IsLanded() || Retired
        Return false
    EndIf
    arc_livingshell animal = Body as arc_livingshell
    If player.GetCurrentShipRef() == Vessel
        Return !animal || !animal.Is3DLoaded() || animal.CanDesign()
    EndIf
    Return animal && animal.Is3DLoaded() && animal.CanDesign() && animal.GetWorldSpace() == player.GetWorldSpace() && animal.GetDistance(player) <= 60.0
EndFunction

bool Function LinksPresent(int[] meta)
    If !meta || meta.Length < 1
        Return false
    EndIf
    int i = 3
    While i < meta.Length
        int slot = meta[i]
        If slot != 0
            int index = Math.Abs(slot) as int
            index -= 1
            If !DesignParts || index >= DesignParts.Length || !DesignParts[index] || DesignParts[index].IsDeleted() || DesignParts[index].IsDisabled()
                Return false
            EndIf
            If slot < 0 && !DesignWeapons[index]
                Return false
            EndIf
        EndIf
        i += 3
    EndWhile
    Return true
EndFunction

; Effects are saved on this vessel's manager, never on its reusable hull template.
; Positive keys are whitelisted AVIFs, negative keys are services. Compare only keys,
; since an amount may have the same numeric value as an actor value ID.
Guard OrganGuard ProtectsFunctionLogic
int[] AppliedOrgans
int OrganTimer = 19 Const
int GraftTimer = 20 Const
bool GraftPending = false
bool GraftBusy = false
Actor SampledBody
float LastBodyHealth = -1.0

Function ScheduleGrafts()
    If !GraftPending && DesignPlan != "" && HasBond()
        GraftPending = true
        StartTimer(5.0, GraftTimer)
    EndIf
EndFunction

; Exterior gravity is independent of the cabin field setting.
Function SampleStructure()
    If !Vessel
        Return
    EndIf
    string species = ""
    arc_livingshell animal = Body as arc_livingshell
    If animal
        species = animal.DesignerName()
    EndIf
    float ambient = 0.0
    If Vessel.IsLanded()
        Planet world = Vessel.GetCurrentPlanet()
        If !world && Body
            world = Body.GetCurrentPlanet()
        EndIf
        If world
            ambient = world.GetGravity()
        Else
            ambient = 1.0
        EndIf
    EndIf
    arc_livingdesigner.SetStructure(Vessel, species, ambient)
EndFunction

Function TendGrafts()
    GraftPending = false
    If !HasBond() || DesignPlan == ""
        LastBodyHealth = -1.0
        Return
    EndIf
    If !DesignSaving && !GraftBusy
        GraftBusy = true
        bool repair = !Game.GetPlayer().IsInCombat() && !Vessel.IsInCombat()
        float loss = 0.0
        If Body && Body.Is3DLoaded() && !Body.IsDisabled() && Vessel.IsLanded()
            ActorValue healthAV = Game.GetFormFromFile(0x2D4, "Starfield.esm") as ActorValue
            float current = Body.GetValuePercentage(healthAV)
            If Body == SampledBody && LastBodyHealth > current
                loss = LastBodyHealth - current
            EndIf
            SampledBody = Body
            LastBodyHealth = current
            repair = repair && !Body.IsInCombat() && !Body.IsDead()
        Else
            LastBodyHealth = -1.0
        EndIf
        bool connected = LinksPresent(arc_livingdesigner.Inspect(DesignPlan))
        SampleStructure()
        int changed = arc_livingdesigner.GraftPulse(Vessel, DesignPlan, loss, repair && connected)
        If changed > 0 && connected
            arc_livingdesigner.SyncPlan(Vessel, DesignPlan)
            UpdateOrgans(changed == 1)
            If changed == 1
                RefreshGrowth()
                Debug.Notification("Living ship graft status changed. Review Biological check.")
            EndIf
        EndIf
        GraftBusy = false
    EndIf
    ScheduleGrafts()
EndFunction
ObjectReference[] GrownStations

; A growth refresh must not remove a workbench from underneath its user.
bool Function StationsBusy()
    bool busy = false
    int i = 0
    While GrownStations && i < GrownStations.Length
        ObjectReference bench = GrownStations[i]
        If bench && !bench.IsDeleted()
            bench.BlockActivation(true, true)
            If bench.IsFurnitureInUse()
                busy = true
            EndIf
        EndIf
        i += 1
    EndWhile
    Return busy
EndFunction

int Function OrganAmount(int[] values, int effectID)
    int i = 1
    While values && i + 1 < values.Length
        If values[i] == effectID
            Return values[i + 1]
        EndIf
        i += 2
    EndWhile
    Return 0
EndFunction

Function OrganDelta(int effectID, int amount)
    If effectID > 0 && amount != 0
        ActorValue stat = Game.GetFormFromFile(effectID, "Starfield.esm") as ActorValue
        If stat
            Vessel.ModValue(stat, amount / 1000.0)
        EndIf
    EndIf
EndFunction

Function UpdateOrgans(bool restartPulse = true)
    ScheduleGrafts()
    LockGuard OrganGuard
        If Vessel && !Vessel.IsDeleted()
            string plan = ""
            If !Retired && DesignPlan != "" && LinksPresent(arc_livingdesigner.Inspect(DesignPlan))
                plan = DesignPlan
            EndIf
            int[] wanted = arc_livingdesigner.ActiveEffects(Vessel, plan)
            If wanted && wanted.Length > 0 && wanted[0] == 1
                int i = 1
                While AppliedOrgans && i + 1 < AppliedOrgans.Length
                    int effectID = AppliedOrgans[i]
                    OrganDelta(effectID, OrganAmount(wanted, effectID) - AppliedOrgans[i + 1])
                    i += 2
                EndWhile
                i = 1
                While i + 1 < wanted.Length
                    If OrganAmount(AppliedOrgans, wanted[i]) == 0
                        OrganDelta(wanted[i], wanted[i + 1])
                    EndIf
                    i += 2
                EndWhile
                AppliedOrgans = wanted
                If restartPulse
                    CancelTimer(OrganTimer)
                    If wanted.Length > 1 && wanted[1] < 0 && HasBond()
                        StartTimer(5.0, OrganTimer)
                    EndIf
                EndIf
            EndIf
        EndIf
    EndLockGuard
EndFunction

Function OrganPulse()
    int[] pulsePlan = AppliedOrgans
    If !HasBond() || !pulsePlan
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    bool aboard = pilot.GetCurrentShipRef() == Vessel
    bool recover = aboard && !pilot.IsDead() && !pilot.IsInCombat()
    int i = 1
    bool again = false
    While i + 1 < pulsePlan.Length && pulsePlan[i] < 0
        int effectID = pulsePlan[i]
        float amount = pulsePlan[i + 1] / 1000.0
        If effectID >= -7
            again = true
        EndIf
        If effectID == -1 || (effectID == -3 && Vessel.IsDocked())
            arc_dynav.Restore(Vessel, "Arc_DAV_ShipPower", amount)
        ElseIf effectID == -2
            arc_dynav.Restore(Vessel, "Arc_DAV_BioEnergy", amount)
        ElseIf effectID == -4 && recover
            pilot.RestoreValue(Game.GetFormFromFile(0x2D4, "Starfield.esm") as ActorValue, amount)
        ElseIf effectID == -5 && recover
            pilot.RestoreValue(Game.GetFormFromFile(0x2D5, "Starfield.esm") as ActorValue, amount)
        ElseIf effectID == -6
            arc_dynav.Restore(Vessel, "Arc_DAV_Biomass", amount)
        ElseIf effectID == -7 && Vessel.IsLanded()
            arc_dynav.Restore(Vessel, "Arc_DAV_LivingShipBoost", amount)
        EndIf
        i += 2
    EndWhile
    If again && HasBond()
        StartTimer(5.0, OrganTimer)
    EndIf
EndFunction

; A zero mask means the rig isn't available for inspection yet.
int Function DesignerRoots()
    If !Body || Body.IsDead() || Body.IsDisabled() || !Body.Is3DLoaded()
        Return 0
    EndIf
    int mask = 0
    If Body.HasNode("Growth_Port")
        mask += 1
    EndIf
    If Body.HasNode("Growth_Starboard")
        mask += 2
    EndIf
    If Body.HasNode("Growth_Dorsal")
        mask += 4
    EndIf
    If Body.HasNode("Growth_Ventral")
        mask += 8
    EndIf
    If Body.HasNode("Growth_Aft")
        mask += 16
    EndIf
    If Body.HasNode("Growth_Fore")
        mask += 32
    EndIf
    Return mask
EndFunction

bool Function RootsPresent(int[] meta)
    int mask = DesignerRoots()
    If mask == 0 || mask == 63
        Return true
    EndIf
    int i = 2
    While i < meta.Length
        int rootBit = Math.Pow(2.0, meta[i]) as int
        If (mask / rootBit) % 2 == 0
            Return false
        EndIf
        i += 3
    EndWhile
    Return true
EndFunction

float Function DesignerReserve(string avName)
    If arc_dynav.Exists(avName) && arc_dynav.AppliesTo(Vessel, avName)
        Return arc_dynav.Get(Vessel, avName)
    EndIf
    Return -1.0
EndFunction

bool Function SaveDesign(string encoded)
    int[] meta = arc_livingdesigner.Inspect(encoded)
    If !LinksPresent(meta) || !DesignAllowed() || DesignSaving || GraftBusy || !RootsPresent(meta)
        Return false
    EndIf
    DesignSaving = true
    SampleStructure()
    int[] proposed = arc_livingdesigner.ActiveEffects(Vessel, encoded)
    If !proposed || proposed.Length < 1
        DesignSaving = false
        Return false
    EndIf
    int cargoChange = OrganAmount(proposed, 0x2DC) + OrganAmount(proposed, 0x2B344) - OrganAmount(AppliedOrgans, 0x2DC) - OrganAmount(AppliedOrgans, 0x2B344)
    If cargoChange < 0 && Vessel.GetWeightInContainer() > Vessel.GetShipMaxCargoWeight() + cargoChange / 1000.0
        Debug.Notification("Unload cargo before shrinking the storage organs.")
        DesignSaving = false
        Return false
    EndIf
    If !arc_livingdesigner.Purchase(Vessel, DesignPlan, encoded)
        DesignSaving = false
        Debug.Notification("Check module resources or restore automatic growth.")
        Return false
    EndIf
    DesignPlan = encoded
    UpdateOrgans()
    DesignSaving = false
    RefreshGrowth()
    Debug.Notification("Living ship design saved.")
    Return true
EndFunction

bool Function OpenDesigner()
    If !DesignAllowed()
        Debug.Notification("Land and park your living ship. Stand nearby or board it outside combat.")
        Return true
    EndIf
    BondGeneration += 1
    DesignTicket = BondGeneration
    If PublishDesign(false) && OSFUI.Open("arendeth.arcane-conduit/designer")
        Return true
    EndIf
    DesignTicket = 0
    Return DesignerFallback()
EndFunction

; Integer centimetres in the first bay frame. Keep exterior graft coordinates separate.
string Function CrewPoint(float x, float y, float z)
    float dx = x - MapX
    float dy = y - MapY
    float cs = Math.Cos(MapHeading)
    float sn = Math.Sin(MapHeading)
    Return Math.Round(100 * (dx * cs - dy * sn)) + "," + Math.Round(100 * (dy * cs + dx * sn)) + "," + Math.Round(100 * (z - MapZ))
EndFunction

; Local snapshots only. A summon may disappear before the next refresh.
string Function CreatureSurvey(ObjectReference anchor, bool deck, Actor[] crew)
    If !anchor || anchor.IsDeleted() || !anchor.Is3DLoaded()
        Return ""
    EndIf
    Actor pilot = Game.GetPlayer()
    Keyword modded
    If Game.IsPluginInstalled("G231_XenoMaster.esm")
        modded = Game.GetFormFromFile(0x989, "G231_XenoMaster.esm") as Keyword
    EndIf
    Race human = Game.GetFormFromFile(0x347D, "Starfield.esm") as Race
    float ox = anchor.GetPositionX()
    float oy = anchor.GetPositionY()
    float oz = anchor.GetPositionZ()
    float cs = Math.Cos(anchor.GetAngleZ())
    float sn = Math.Sin(anchor.GetAngleZ())
    int[] ids = arc_livingdesigner.CabinActors(anchor, deck)
    string result = ""
    int i = 0
    While ids && i + 1 < ids.Length
        Actor guest = Game.GetForm(ids[i]) as Actor
        If guest && guest != pilot && guest != Body && !guest.IsDeleted() && !guest.IsDisabled() && !guest.IsDead() && guest.GetParentCell() == anchor.GetParentCell()
            string kind = "B"
            If ids[i+1] == 1
                kind = "S"
            ElseIf modded && guest.HasKeyword(modded)
                kind = "Z"
            ElseIf guest.GetRace() == human
                kind = "N"
            EndIf
            int slot = 0
            If crew
                slot = crew.Find(guest) + 1
            EndIf
            float guestx = guest.GetPositionX()
            float guesty = guest.GetPositionY()
            float guestz = guest.GetPositionZ()
            string point = CrewPoint(guestx,guesty,guestz)
            If deck
                point = Math.Round(100 * ((guestx-ox)*cs - (guesty-oy)*sn)) + "," + Math.Round(100 * ((guestx-ox)*sn + (guesty-oy)*cs)) + "," + Math.Round(100 * (guestz-oz))
            EndIf
            int flying = 0
            If guest.IsFlying()
                flying = 1
            EndIf
            result += kind + "," + point + "," + ids[i] + "," + Math.Round(100 * guest.GetWidth()) + "," + Math.Round(100 * guest.GetLength()) + "," + Math.Round(100 * guest.GetHeight()) + "," + flying + "," + slot + ";"
        EndIf
        i += 2
    EndWhile
    Return result
EndFunction

string Function CrewSurvey()
    Actor pilot = Game.GetPlayer()
    Cell cabin = pilot.GetParentCell()
    If !MappedCrew || !cabin || !cabin.IsInterior() || pilot.GetCurrentShipRef() != Vessel || CabinMap == ""
        Return CabinMap
    EndIf
    int epoch = GrowthEpoch
    string result = CabinMap + "~P," + CrewPoint(pilot.GetPositionX(), pilot.GetPositionY(), pilot.GetPositionZ()) + ";"
    ; Include unassigned creatures and summons present in the cell. Do not interrupt AI packages.
    Actor[] crew = Vessel.GetAllCrewMembers()
    result += CreatureSurvey(pilot, false, crew)
    ObjectReference[] fixtures = arc_livingdesigner.CabinFixtures(cabin)
    SQ_PlayerShipScript questRef = Game.GetFormFromFile(0x174A2, "Starfield.esm") as SQ_PlayerShipScript
    ObjectReference seat
    If questRef && questRef.PlayerShipPilotSeat
        seat = questRef.PlayerShipPilotSeat.GetRef()
    EndIf
    int i = 0
    While fixtures && i < fixtures.Length && epoch == GrowthEpoch
        ObjectReference obj = fixtures[i]
        If obj && !obj.IsDeleted() && obj.GetParentCell() == cabin && (!Tissue || Tissue.Find(obj) < 0)
            string kind = "F"
            If obj.GetBaseObject() as Door
                kind = "D"
                If obj.IsLocked() || obj.IsDoorInaccessible()
                    kind = "X"
                EndIf
            ElseIf obj == seat
                kind = "H"
            ElseIf obj.GetBaseObject() as Container
                kind = "C"
            EndIf
            result += kind + "," + CrewPoint(obj.GetPositionX(), obj.GetPositionY(), obj.GetPositionZ()) + "," + Math.Round(100 * obj.GetWidth()) + "," + Math.Round(100 * obj.GetLength()) + "," + Math.Round(obj.GetAngleZ() - MapHeading) + ";"
        EndIf
        i += 1
    EndWhile
    If epoch != GrowthEpoch || pilot.GetParentCell() != cabin || pilot.GetCurrentShipRef() != Vessel
        Return ""
    EndIf
    Return result
EndFunction

bool Function PublishDesign(bool refresh)
    string[] info = new string[8]
    SampleStructure()
    info[6] = arc_livingdesigner.Catalogue(Vessel)
    ; Versioned check context precedes the variable-length list of part slots.
    int bays = -1
    If Game.GetPlayer().GetCurrentShipRef() == Vessel && !Growing
        bays = KnownSections
    EndIf
    int appliedCargo = OrganAmount(AppliedOrgans, 0x2DC) + OrganAmount(AppliedOrgans, 0x2B344)
    info[7] = "BC1|" + DesignerRoots() + "|" + bays + "|" + Vessel.GetWeightInContainer() + "|" + Vessel.GetShipMaxCargoWeight() + "|" + appliedCargo
    info[7] += "|" + DesignerReserve("Arc_DAV_ShipPower") + "|" + DesignerReserve("Arc_DAV_LivingShipBoost") + "|" + CabinG
    If refresh
        info[7] += "|refresh"
    Else
        info[7] += "|open"
    EndIf
    int slot = 0
    While DesignParts && slot < DesignParts.Length
        ObjectReference part = DesignParts[slot]
        If !part || part.IsDeleted() || part.IsDisabled()
            info.Add("-")
        ElseIf DesignWeapons[slot]
            info.Add("W" + arc_livingdesigner.PartLabel(part))
        Else
            info.Add("P" + arc_livingdesigner.PartLabel(part))
        EndIf
        slot += 1
    EndWhile
    info[0] = Vessel.GetFormID() as string
    info[1] = DesignTicket as string
    info[2] = "Living ship"
    arc_livingshell animal = Body as arc_livingshell
    If animal
        info[2] = animal.DesignerName()
        info[7] += "|" + animal.LocalRampX() + "|" + animal.LocalRampY()
    Else
        info[7] += "||"
    EndIf
    info[7] += "|"
    If bays >= 0
        info[7] += CrewSurvey()
    EndIf
    If animal && Body && Body.GetParentCell() == Game.GetPlayer().GetParentCell()
        info[7] += "^" + CreatureSurvey(Body, true, None)
    EndIf
    float[] vitals = arc_shipbond.StateOf(Vessel, 6)
    If vitals && vitals.Length >= 19
        int reading = 0
        While reading < vitals.Length
            info[7] += "|" + vitals[reading]
            reading += 1
        EndWhile
    EndIf
    info[3] = DesignPlan
    int[] grafts = arc_livingdesigner.GraftHealth(Vessel, DesignPlan)
    info[7] += "|GH1"
    int g = 0
    While grafts && g < grafts.Length
        info[7] += "|" + grafts[g]
        g += 1
    EndWhile
    info[4] = CallSign
    info[5] = "Mass " + (Vessel.GetMass() as int) + " · cargo " + (Vessel.GetShipMaxCargoWeight() as int) + " · jump " + (Vessel.GetGravJumpRange() as int) + " LY"
    info[5] += " · crew slots " + (Vessel.GetValue(Game.GetFormFromFile(0x2CC9EA, "Starfield.esm") as ActorValue) as int)
    info[5] += " · reactor " + (Vessel.GetValue(Game.GetFormFromFile(0x198BB8, "Starfield.esm") as ActorValue) as int)
    info[5] += " · shields " + (Vessel.GetValue(Game.GetFormFromFile(0xFEE, "Starfield.esm") as ActorValue) as int)
    info[5] += " · ship power " + (arc_dynav.Get(Vessel, "Arc_DAV_ShipPower") as int) + "/200"
    If OSFUI.IsAvailable() && BondToken <= 0
        BondToken = OSFUI.RegisterForViewActionsArgs(Self, "OnBondAction", "arendeth.arcane-conduit")
    EndIf
    Return BondToken > 0 && OSFUI.IsAvailable() && OSFUI.SetStateStrings("arendeth.arcane-conduit", "designer", info)
EndFunction

bool Function DesignerFallback()
    Message options = Game.GetFormFromFile(0x872, ShellPlugin) as Message
    If !options
        Return false
    EndIf
    int pick = options.Show()
    If pick >= 1 && pick <= 3
        If SaveDesign(arc_livingdesigner.Preset(pick))
            EggChanged()
            Return true
        EndIf
        Return false
    EndIf
    Return true
EndFunction

bool Function HasBond()
    Return !Retired && Vessel && !Vessel.IsDead() && Vessel == Game.GetPlayerHomeSpaceShip() && Vessel.GetLinkedRef(OwnerKey()) == Self
EndFunction

Function OpenBond(int page = 0)
    If !HasBond() || BondBusy
        Return
    EndIf
    arc_livingshell animal = Body as arc_livingshell
    If page == 0 && Game.GetPlayer().GetAngleX() >= 75.0 && Game.GetPlayer().GetAngleX() <= 90.0 && DesignAllowed()
        OpenDesigner()
        Return
    EndIf
    If page == 0
        If Game.GetPlayer().GetCurrentShipRef() == Vessel || (animal && animal.AtControls())
            page = 2
        Else
            page = 1
        EndIf
    EndIf
    arc_shipbond.Learn(Vessel)
    float[] v = arc_shipbond.StateOf(Vessel)
    If !v || v.Length < 8
        Debug.Notification("Ship vitals unavailable.")
        Return
    EndIf
    BondGeneration += 1
    BondPage = page
    If OSFUI.IsAvailable()
        If BondToken <= 0
            BondToken = OSFUI.RegisterForViewActionsArgs(Self, "OnBondAction", "arendeth.arcane-conduit")
        EndIf
        string[] info = new string[9]
        info[0] = page as string
        info[1] = BondGeneration as string
        info[2] = arc_shipbond.Mood(v)
        info[3] = arc_shipbond.Percent(v[0]) as string
        info[4] = arc_shipbond.Percent(v[1]) as string
        info[5] = arc_shipbond.Percent(v[2]) as string
        info[6] = arc_shipbond.Percent(v[3]) as string
        info[7] = (v[4] as int) as string
        info[8] = Vessel.GetFormID() as string
        If BondToken > 0 && OSFUI.SetStateStrings("arendeth.arcane-conduit", "bond", info) && OSFUI.Open("arendeth.arcane-conduit/bond")
            Return
        EndIf
    EndIf
    Message fallback = Game.GetFormFromFile(0x86E + page, ShellPlugin) as Message
    If fallback
        int choice = fallback.Show()
        ExecuteBond(page, choice)
    EndIf
EndFunction

Function OnBondAction(string actionName, string[] args)
    If actionName == "designRefresh"
        If DesignTicket > 0 && DesignTicket == BondGeneration && Vessel && args && args.Length == 2 && args[0] == (Vessel.GetFormID() as string) && args[1] == (DesignTicket as string) && DesignAllowed()
            PublishDesign(true)
        EndIf
        Return
    EndIf
    If actionName == "designSave" || actionName == "designCancel"
        If DesignTicket <= 0 || DesignTicket != BondGeneration || !Vessel || !args || args.Length != 4 || args[0] != (Vessel.GetFormID() as string) || args[1] != (DesignTicket as string)
            Return
        EndIf
        DesignTicket = 0
        BondGeneration += 1
        OSFUI.Close("arendeth.arcane-conduit/designer")
        If actionName == "designSave"
            If SaveDesign(args[2])
                CallSign = args[3]
                EggChanged()
                arc_livingshell animal = Body as arc_livingshell
                If animal
                    animal.SetCallSign(CallSign)
                EndIf
            Else
                Debug.Notification("Unable to apply design. Check the layout and parked ship.")
            EndIf
        EndIf
        Return
    EndIf
    If actionName != "livingOrder" || !args || args.Length != 3 || !HasBond() || (args[0] as int) != Vessel.GetFormID() || (args[1] as int) != BondGeneration
        Return
    EndIf
    BondGeneration += 1
    OSFUI.Close("arendeth.arcane-conduit/bond")
    Utility.Wait(0.1)
    ExecuteBond(BondPage, args[2] as int)
EndFunction

Function ExecuteBond(int page, int choice)
    If !HasBond() || BondBusy || choice < 1 || choice > 9
        Return
    EndIf
    If (page == 1 && choice == 9) || (page == 2 && choice == 8)
        OpenBond(3)
        Return
    EndIf
    BondBusy = true
    bool ok = DispatchBond(page, choice)
    BondBusy = false
    If !ok
        Debug.Notification("Unable to answer. Check distance, stamina and whether the deck is clear.")
    EndIf
EndFunction

bool Function DispatchBond(int page, int choice)
    If (page == 2 && choice == 7) || (page == 3 && choice == 8)
        Return OpenDesigner()
    EndIf
    arc_livingshell animal = Body as arc_livingshell
    Actor pilot = Game.GetPlayer()
    If page == 1
        If !animal
            Return false
        EndIf
        Return animal.BondOrder(choice)
    ElseIf page == 2
        If choice == 1
            FieldConfirm = Utility.GetCurrentRealTime() + 3.0
            If pilot.GetCurrentShipRef() != Vessel || FieldPulse
                Return false
            EndIf
            CycleField()
            Return true
        ElseIf choice == 2 && animal
            Return animal.BeginSurface(1)
        ElseIf choice == 3 && animal
            Return animal.HoverOrLand(false)
        ElseIf choice == 4 && animal
            Return animal.HoverOrLand(true)
        ElseIf choice == 5 && animal
            Return animal.ToggleView()
        ElseIf choice == 6
            choice = 2
        ElseIf choice == 9
            choice = 1
        Else
            Return false
        EndIf
    ElseIf page != 3
        Return false
    EndIf
    float[] v = arc_shipbond.StateOf(Vessel)
    If !v || v.Length < 8
        Return false
    EndIf
    If choice == 1
        Debug.Notification(arc_shipbond.Mood(v) + " | Hunger " + arc_shipbond.Percent(v[0]) + "% | Stamina " + arc_shipbond.Percent(v[1]) + "% | Trust " + arc_shipbond.Percent(v[3]) + "%")
        Return true
    ElseIf choice == 2
        If v[0] < 0.01
            Debug.Notification("Your ship is full.")
            Return true
        EndIf
        If pilot.GetCurrentShipRef() != Vessel && (!animal || !animal.Is3DLoaded() || pilot.GetWorldSpace() != animal.GetWorldSpace() || pilot.GetDistance(animal) > 32.0)
            Return false
        EndIf
        Form nutrient = Game.GetFormFromFile(0x777FD, "Starfield.esm")
        If !nutrient || pilot.GetItemCount(nutrient) < 1 || pilot.RemoveItem(nutrient, 1, true) != 1
            Debug.Notification("Offer one Nutrient from your inventory.")
            Return true
        EndIf
        v = arc_shipbond.StateOf(Vessel, 2)
        Debug.Notification("Your ship accepts the offering.")
        Return true
    ElseIf choice == 3
        Debug.Notification("Living ship level " + (v[4] as int) + " | " + (v[5] as int) + " XP")
        If pilot.GetCurrentShipRef() == Vessel && !pilot.IsInCombat()
            Message styles = Game.GetFormFromFile(0x812, ShellPlugin) as Message
            int styleChoice = styles.Show()
            If HasBond() && styleChoice >= 1 && styleChoice <= 6 && pilot.GetCurrentShipRef() == Vessel
                If styleChoice > 3
                    EggRooms = None
                    Exceptions = new ObjectReference[0]
                    RoomModes = new int[0]
                EndIf
                GrowthMode = (styleChoice - 1) % 3
                EggChanged()
                RefreshGrowth()
            EndIf
        EndIf
        Return true
    ElseIf choice == 4
        Return arc_shipgrowth.GravityDrive()
    ElseIf choice == 5 && animal
        Return animal.BondOrder(6)
    ElseIf choice == 6
        pilot.EquipSpell(arc_shipbond.Power(), 0)
        Return true
    ElseIf choice == 7 && animal
        Return animal.ReleasePossession()
    EndIf
    Return false
EndFunction

Function WatchGrowth()
    Actor player = Game.GetPlayer()
    AddInventoryEventFilter(None)
    WatchStore(Vessel)
    StartTimer(2.0, StorageTimer)
    RegisterForRemoteEvent(player, "OnHomeShipSet")
    RegisterForRemoteEvent(player, "OnPlayerLoadGame")
    RegisterForRemoteEvent(player, "OnPlayerSellShip")
    RegisterForRemoteEvent(Vessel, "OnLoad")
    RegisterForRemoteEvent(Vessel, "OnUnload")
    RegisterForRemoteEvent(Vessel, "OnDeath")
    RegisterForRemoteEvent(player, "OnEnterShipInterior")
    RegisterForRemoteEvent(player, "OnExitShipInterior")
    RegisterForRemoteEvent(player, "OnPlayerModifiedShip")
    RegisterForRemoteEvent(player, "OnEnterSneaking")
EndFunction

Function ClearArt(ObjectReference[] refs)
    While refs && refs.Length > 0
        int last = refs.Length - 1
        ObjectReference piece = refs[last]
        refs.Remove(last)
        If piece && !piece.IsDeleted()
            If piece.GetBaseObject() as Activator
                UnregisterForRemoteEvent(piece, "OnActivate")
            EndIf
            piece.DisableNoWait()
            piece.Delete()
        EndIf
    EndWhile
EndFunction

Function RefreshGrowth()
    GrowthEpoch += 1
    StartTimer(0.6, GrowthTimer)
EndFunction

Function CheckInterior()
    If !Growing && (!Tissue || Tissue.Length == 0)
        RefreshGrowth()
    EndIf
EndFunction

; An integration can supply a custom box marker centred on its hab.
Function SetRoomMarker(Form marker)
    ExtraRoomMarker = marker
    RefreshGrowth()
EndFunction

; Optional ladder base or FormList. Its origin must be at the lowest floor.
Function SetLadderMarker(Form marker)
    ExtraLadderMarker = marker
    RefreshGrowth()
EndFunction

ObjectReference[] Function Rooms(Actor player)
    Form marker = Game.GetFormFromFile(0x2C2A47, "Starfield.esm")
    ObjectReference[] found = new ObjectReference[0]
    If marker
        ObjectReference[] standard = player.FindAllReferencesOfType(marker, 160.0)
        If standard
            found = standard
        EndIf
    EndIf
    If ExtraRoomMarker && ExtraRoomMarker != marker
        ObjectReference[] custom = player.FindAllReferencesOfType(ExtraRoomMarker, 160.0)
        int i = 0
        While custom && i < custom.Length
            If found.Find(custom[i]) < 0
                found.Add(custom[i])
            EndIf
            i += 1
        EndWhile
    EndIf
    Return found
EndFunction

bool Function ValidRoom(ObjectReference room)
    Return room && !room.IsDeleted() && !room.IsDisabled() && room.GetParentCell() && room.GetCurrentShipRef() == Vessel
EndFunction

int Function Style(ObjectReference room)
    If room && EggRooms && EggRooms.Length > 0
        int inherited = EggRooms.Find(RoomKey(room))
        If inherited >= 0
            If !Exceptions
                Exceptions = new ObjectReference[0]
                RoomModes = new int[0]
            EndIf
            If Exceptions.Find(room) < 0
                Exceptions.Add(room)
                RoomModes.Add(EggStyles[inherited])
            EndIf
            EggRooms[inherited] = ""
        EndIf
    EndIf
    If room && Exceptions
        int slot = Exceptions.Find(room)
        If slot >= 0
            Return RoomModes[slot]
        EndIf
    EndIf
    Return GrowthMode
EndFunction

Function SelectGrowth(Actor player)
    If ChoosingGrowth || !Vessel || player.GetCurrentShipRef() != Vessel || player.IsInCombat() || player.GetFurnitureUsing()
        Return
    EndIf
    float pitch = player.GetAngleX()
    If pitch > 180.0
        pitch -= 360.0
    EndIf
    If pitch >= 30.0 && pitch <= 45.0
        GrowthConfirm = 0.0
        CycleField()
        Return
    EndIf
    FieldConfirm = 0.0
    If Math.Abs(pitch) < 55.0
        Return
    EndIf
    int scope = 1
    ObjectReference target
    If pitch > 0.0
        scope = 2
        ObjectReference[] candidates = Rooms(player)
        int i = 0
        While i < candidates.Length && !target
            If ValidRoom(candidates[i]) && candidates[i].IsInTrigger(player)
                target = candidates[i]
            EndIf
            i += 1
        EndWhile
        If !target
            Debug.Notification("No living ship room marker here.")
            Return
        EndIf
    EndIf
    float now = Utility.GetCurrentRealTime()
    If now >= GrowthConfirm || GrowthConfirm > now + 3.0 || scope != PendingScope || target != PendingRoom
        PendingScope = scope
        PendingRoom = target
        GrowthConfirm = now + 3.0
        If target
            Debug.Notification("Crouch again to open the room menu.")
        Else
            Debug.Notification("Crouch again to open ship defaults.")
        EndIf
        Return
    EndIf
    GrowthConfirm = 0.0
    PendingRoom = None
    Message picker = Game.GetFormFromFile(0x812, ShellPlugin) as Message
    If target
        picker = Game.GetFormFromFile(0x811, ShellPlugin) as Message
        If SignatureIndex() >= 0
            Message special = Game.GetFormFromFile(0x81C + Lineage, ShellPlugin) as Message
            If special
                picker = special
            EndIf
        EndIf
    EndIf
    If !picker
        Debug.Notification("Living ship menu missing. Check the LivingShips plugin version.")
        Return
    EndIf
    int revision = GrowthEpoch
    ChoosingGrowth = true
    int choice = picker.Show()
    ChoosingGrowth = false
    ; Show is latent. Do not apply a selection to a different room or rebuilt ship.
    If choice <= 0 || Retired || revision != GrowthEpoch || !Vessel || player.GetCurrentShipRef() != Vessel || player.IsInCombat()
        Return
    EndIf
    int mode = choice - 1
    If scope == 2
        If choice > 8 || !ValidRoom(target) || !target.IsInTrigger(player)
            Return
        EndIf
        If choice == 8
            If Lineage < 0
                Return
            EndIf
            mode = 6
        EndIf
        If !Exceptions
            Exceptions = new ObjectReference[0]
            RoomModes = new int[0]
        EndIf
        int slot = Exceptions.Find(target)
        If choice == 7
            If slot >= 0
                Exceptions.Remove(slot)
                RoomModes.Remove(slot)
                RefreshGrowth()
            EndIf
            Debug.Notification("This room now follows the ship default.")
            Return
        ElseIf slot < 0
            Exceptions.Add(target)
            RoomModes.Add(mode)
        Else
            RoomModes[slot] = mode
        EndIf
    Else
        If choice > 6
            Return
        EndIf
        If choice >= 4
            mode -= 3
            EggRooms = None
            Exceptions = None
            RoomModes = None
        EndIf
        GrowthMode = mode
    EndIf
    EggChanged()
    If mode == 0
        Debug.Notification("Original ship fittings.")
    ElseIf mode == 1
        Debug.Notification("Living veins.")
    ElseIf mode == 2
        Debug.Notification("Full tissue and ribs.")
    ElseIf mode == 3
        Debug.Notification("Recovery chamber. Activate the heart on the ceiling vein.")
    ElseIf mode == 4
        Debug.Notification("Respiration chamber. Activate the flux lung overhead.")
    ElseIf mode == 6
        Debug.Notification("Signature chamber grown. Activate the organ on the ceiling vein.")
    Else
        Debug.Notification("Brood chamber. Harvest membrane from the overhead nest.")
    EndIf
    RefreshGrowth()
EndFunction

Function Graft(ObjectReference room, Form art, float dx, float dy, float dz, float yaw, float size, float pitch = 0.0)
    If !art || !ValidRoom(room) || Tissue.Length >= 120
        Return
    EndIf
    ObjectReference piece = room.PlaceAtMe(art, 1, false, true, true, None, None, false)
    If piece
        Tissue.Add(piece)
        If art as Furniture
            GrownStations.Add(piece)
        EndIf
        float angle = room.GetAngleZ()
        piece.MoveTo(room, dx * Math.Cos(angle) + dy * Math.Sin(angle), dy * Math.Cos(angle) - dx * Math.Sin(angle), dz, false)
        piece.SetAngle(pitch, 0.0, angle + yaw)
        piece.SetScale(size)
        If art as Activator
            piece.BlockActivation(true, false)
            RegisterForRemoteEvent(piece, "OnActivate")
        EndIf
        piece.EnableNoWait()
    EndIf
EndFunction

Function ReportRegrowth(float days)
    int minutes = Math.Ceiling(days * 1440.0)
    Debug.Notification("Regrowing. " + minutes + " game minutes remaining.")
EndFunction

bool Function Resonance(Actor recipient, ActorValue pool, float fraction)
    If !recipient || recipient.IsDead() || recipient.IsDisabled() || recipient.IsInCombat() || recipient.GetCurrentShipRef() != Vessel
        Return false
    EndIf
    If recipient.GetValuePercentage(pool) >= 1.0
        Return false
    EndIf
    float previous = recipient.GetValue(pool)
    recipient.RestoreValue(pool, recipient.GetBaseValue(pool) * fraction)
    Return recipient.GetValue(pool) > previous
EndFunction

Function UseSignature(Actor player, float now)
    If now < SignatureReady
        ReportRegrowth(SignatureReady - now)
        Return
    EndIf
    If Lineage == 1 || Lineage == 5
        ActorValue pool = Game.GetFormFromFile(0x2D4, "Starfield.esm") as ActorValue
        float fraction = 0.20
        float hours = 6.0
        If Lineage == 5
            pool = Game.GetFormFromFile(0x2D5, "Starfield.esm") as ActorValue
            fraction = 1.0
            hours = 0.5
        EndIf
        If !pool
            Return
        EndIf
        int helped = 0
        If Resonance(player, pool, fraction)
            helped += 1
        EndIf
        Actor[] party = Game.GetPlayerFollowers()
        int i = 0
        While party && i < party.Length
            Actor ally = party[i]
            If ally && ally != player && ally.IsPlayerTeammate() && party.Find(ally) == i && Resonance(ally, pool, fraction)
                helped += 1
            EndIf
            i += 1
        EndWhile
        If helped > 0
            SignatureReady = now + hours / 24.0
            Debug.Notification("Resonance reached " + helped + " aboard.")
        Else
            Debug.Notification("No recovery needed. The chamber remains ready.")
        EndIf
        Return
    EndIf
    int product = 0
    int amount = 1
    float delay = 1.0
    If Lineage == 0
        product = 0x55A6
    ElseIf Lineage == 2
        product = 0x55AB
        delay = 0.5
    ElseIf Lineage == 3
        product = 0x55B1
        delay = 0.75
    ElseIf Lineage == 4
        product = 0x55CC
        amount = 2
        delay = 0.5
    ElseIf Lineage == 6
        product = 0x55B2
    ElseIf Lineage == 7
        product = 0x55B0
        amount = 2
    ElseIf Lineage == 8
        product = 0x777FD
        amount = 3
        delay = 0.5
    EndIf
    If product
        Form harvest = Game.GetFormFromFile(product, "Starfield.esm")
        If harvest
            SignatureReady = now + delay
            player.AddItem(harvest, amount)
        EndIf
    EndIf
EndFunction

Function UseOrgan(ObjectReference piece, Actor player)
    If !Vessel || Retired || Growing || !Tissue || Tissue.Find(piece) < 0 || !ValidRoom(piece)
        Return
    EndIf
    If player.GetCurrentShipRef() != Vessel || player.IsDead() || player.GetDistance(piece) > 3.0
        Return
    EndIf
    If player.IsInCombat()
        Debug.Notification("The ship seals its organs during combat.")
        Return
    EndIf
    float now = Utility.GetCurrentGameTime()
    Form base = piece.GetBaseObject()
    If Lineage >= 0 && base == Game.GetFormFromFile(0x813 + Lineage, ShellPlugin)
        UseSignature(player, now)
        Return
    EndIf
    If base == Game.GetFormFromFile(0x810, ShellPlugin)
        If now < NestReady
            ReportRegrowth(NestReady - now)
            Return
        EndIf
        Form membrane = Game.GetFormFromFile(0x55B0, "Starfield.esm")
        If membrane
            NestReady = now + 1.0
            player.AddItem(membrane, 1)
        EndIf
        Return
    EndIf
    bool heart = base == Game.GetFormFromFile(0x80E, ShellPlugin)
    ActorValue pool
    float fraction
    If heart
        If now < HeartReady
            ReportRegrowth(HeartReady - now)
            Return
        EndIf
        pool = Game.GetFormFromFile(0x2D4, "Starfield.esm") as ActorValue
        fraction = 0.25 + 0.10 * arc_livingdesigner.TraitStrength(Vessel, 5)
    ElseIf base == Game.GetFormFromFile(0x80F, ShellPlugin)
        If now < LungReady
            ReportRegrowth(LungReady - now)
            Return
        EndIf
        pool = Game.GetFormFromFile(0x2D5, "Starfield.esm") as ActorValue
        fraction = 0.50
    EndIf
    If !pool || player.GetValuePercentage(pool) >= 1.0
        Debug.Notification("No recovery needed.")
        Return
    EndIf
    float before = player.GetValue(pool)
    player.RestoreValue(pool, player.GetBaseValue(pool) * fraction)
    If player.GetValue(pool) > before
        If heart
            HeartReady = now + 0.25
            Debug.Notification("The heart restores your health.")
        Else
            LungReady = now + 0.25 / 24.0
            Debug.Notification("The flux lung restores your oxygen.")
        EndIf
    Else
        Debug.Notification("No recovery possible. The organ remains ready.")
    EndIf
EndFunction

Event ObjectReference.OnActivate(ObjectReference akSender, ObjectReference akActionRef)
    If !UsingOrgan && akActionRef == Game.GetPlayer()
        UsingOrgan = true
        UseOrgan(akSender, Game.GetPlayer())
        UsingOrgan = false
    EndIf
EndEvent

; Each tile represents one native 8 m bay. Store the local offsets as well as
; the world centre so Graft can use the original trigger as its parent.
Struct HabTile
    ObjectReference room
    float across
    float along
    float worldX
    float worldY
    float worldZ
    float cosine
    float sine
    int address
    bool ribLeft
    bool ribRight
    bool linkedAbove
    int upperIndex
    int organ
EndStruct

float BayPitch = 8.0 Const
float RailOffset = 1.50 Const
float VeinHeight = 1.13 Const
float RunLength = 8.08 Const
float JoinOverlap = 0.09 Const
float FitTolerance = 0.12 Const
float DeckPitch = 3.5 Const
float FloorDrop = 1.25 Const
float LadderTolerance = 0.20 Const

; Work in the first tile's heading, independent of the ship's world rotation.
; Address is a broad phase. A second distance test rejects staggered rooms.
int Function BayAddress(HabTile origin, float wx, float wy, float wz)
    float dx = wx - origin.worldX
    float dy = wy - origin.worldY
    int col = Math.Round((dx * origin.cosine - dy * origin.sine) / BayPitch)
    int row = Math.Round((dy * origin.cosine + dx * origin.sine) / BayPitch)
    int level = Math.Round(wz - origin.worldZ)
    Return col + 128 * row + 16384 * level
EndFunction

Function MapRoom(HabTile[] tiles, ObjectReference room, int mode)
    float width = room.GetWidth()
    float depth = room.GetLength()
    If width <= 0.0 || depth <= 0.0
        width = 7.0
        depth = 7.0
    EndIf
    If width < 4.0 || depth < 4.0
        Return
    EndIf
    int sections = Math.Min(6.0, Math.Max(1.0, Math.Round(depth / BayPitch))) as int
    int columns = Math.Min(6.0, Math.Max(1.0, Math.Round(width / BayPitch))) as int
    float cs = Math.Cos(room.GetAngleZ())
    float sn = Math.Sin(room.GetAngleZ())
    float ox = room.GetPositionX()
    float oy = room.GetPositionY()
    float oz = room.GetPositionZ()
    int i = 0
    While i < columns && tiles.Length < 60
        int j = 0
        While j < sections && tiles.Length < 60
            HabTile tile = new HabTile
            tile.room = room
            tile.cosine = cs
            tile.sine = sn
            tile.across = (i + 0.5 - columns * 0.5) * BayPitch
            tile.along = (j + 0.5 - sections * 0.5) * BayPitch
            tile.worldX = ox + tile.across * cs + tile.along * sn
            tile.worldY = oy + tile.along * cs - tile.across * sn
            tile.worldZ = oz
            tile.ribLeft = mode >= 2 && i == 0
            tile.ribRight = mode >= 2 && i == columns - 1
            If mode >= 3 && i == 0 && j == 0
                tile.organ = mode
            EndIf
            If tiles.Length > 0
                tile.address = BayAddress(tiles[0], tile.worldX, tile.worldY, oz)
            Else
                tile.address = 0
            EndIf
            If tiles.FindStruct("address", tile.address) < 0
                tiles.Add(tile)
            EndIf
            j += 1
        EndWhile
        i += 1
    EndWhile
EndFunction

Function JoinSide(HabTile[] tiles, int index, float side, Form vein)
    HabTile here = tiles[index]
    float wx = here.worldX + side * BayPitch * here.cosine
    float wy = here.worldY - side * BayPitch * here.sine
    int other = tiles.FindStruct("address", BayAddress(tiles[0], wx, wy, here.worldZ))
    If other < 0 || other == index || Tissue.Length > 118
        Return
    EndIf
    HabTile peer = tiles[other]
    If Math.Abs(peer.worldX - wx) > FitTolerance || Math.Abs(peer.worldY - wy) > FitTolerance || Math.Abs(peer.worldZ - here.worldZ) > FitTolerance
        Return
    EndIf
    float alignment = Math.Abs(here.cosine * peer.cosine + here.sine * peer.sine)
    float start = RailOffset
    float finish = BayPitch * 0.5
    If alignment > 0.9999
        ; Two parallel strips share one pair. Only the lower index builds it.
        If other < index
            Return
        EndIf
        finish = BayPitch - RailOffset
    ElseIf alignment > 0.01
        Return
    EndIf
    ; At a right angle the other room already reaches the seam.
    float offset = here.across + side * (start + finish) * 0.5
    float size = (finish - start + JoinOverlap * 2.0) / RunLength
    Graft(here.room, vein, offset, here.along - RailOffset, VeinHeight, 90.0, size)
    Graft(here.room, vein, offset, here.along + RailOffset, VeinHeight, -90.0, size)
EndFunction

; Match by the ladder's bottom floor instead of rounding 3.5 m deck offsets
; to the nearest address. Missing bays interrupt the chain at that storey.
Function TraceLadder(HabTile[] tiles, ObjectReference ladder, int levels, Form vein, int epoch)
    If !ValidRoom(ladder) || !ladder.Is3DLoaded()
        Return
    EndIf
    float lx = ladder.GetPositionX()
    float ly = ladder.GetPositionY()
    float baseZ = ladder.GetPositionZ() + FloorDrop
    int[] slots = new int[6]
    int i = 0
    While i < tiles.Length
        HabTile bay = tiles[i]
        If Math.Abs(bay.worldX - lx) <= LadderTolerance && Math.Abs(bay.worldY - ly) <= LadderTolerance
            int level = Math.Round((bay.worldZ - baseZ) / DeckPitch)
            If level >= 0 && level < levels && Math.Abs(bay.worldZ - baseZ - level * DeckPitch) <= LadderTolerance
                slots[level] = i + 1
            EndIf
        EndIf
        i += 1
    EndWhile
    i = 1
    While i < levels && (!vein || Tissue.Length <= 118) && epoch == GrowthEpoch
        If slots[i-1] > 0 && slots[i] > 0
            HabTile lower = tiles[slots[i-1] - 1]
            HabTile upper = tiles[slots[i] - 1]
            float dz = upper.worldZ - lower.worldZ
            float alignment = Math.Abs(lower.cosine * upper.cosine + lower.sine * upper.sine)
            bool aligned = alignment > 0.9999 || alignment < 0.01
            If !lower.linkedAbove && aligned && Math.Abs(dz - DeckPitch) <= FitTolerance && Math.Abs(upper.worldX - lower.worldX) <= FitTolerance && Math.Abs(upper.worldY - lower.worldY) <= FitTolerance
                ; Opposite corners intersect both rail pairs even if the top
                ; room turns 90 degrees. Keep the central climb path open.
                float midpoint = VeinHeight + dz * 0.5
                float size = (dz + 2.0 * JoinOverlap) / RunLength
                Graft(lower.room, vein, lower.across - RailOffset, lower.along - RailOffset, midpoint, 0.0, size, 90.0)
                Graft(lower.room, vein, lower.across + RailOffset, lower.along + RailOffset, midpoint, 180.0, size, 90.0)
                lower.linkedAbove = true
                lower.upperIndex = slots[i]
            EndIf
        EndIf
        i += 1
    EndWhile
EndFunction

Function JoinDecks(HabTile[] tiles, Form vein, int epoch)
    If tiles.Length < 2 || (vein && Tissue.Length > 118)
        Return
    EndIf
    float low = tiles[0].worldZ
    float high = low
    int i = 1
    While i < tiles.Length
        low = Math.Min(low, tiles[i].worldZ)
        high = Math.Max(high, tiles[i].worldZ)
        i += 1
    EndWhile
    If high - low < DeckPitch - FitTolerance
        Return
    EndIf
    ; The common WorkshopNoStackingOn keyword is not a ladder identifier.
    int[] bases = new int[6]
    bases[0] = 0x2CB1C9
    bases[1] = 0x1E5E8
    bases[2] = 0x2CC223
    bases[3] = 0x1033B2
    bases[4] = 0x1033B1
    bases[5] = 0x1033B0
    Actor player = Game.GetPlayer()
    i = 0
    While i <= bases.Length && (!vein || Tissue.Length <= 118) && epoch == GrowthEpoch
        Form marker = ExtraLadderMarker
        If i < bases.Length
            marker = Game.GetFormFromFile(bases[i], "Starfield.esm")
        EndIf
        If marker
            ObjectReference[] ladders = player.FindAllReferencesOfType(marker, 160.0)
            int j = 0
            While ladders && j < ladders.Length && epoch == GrowthEpoch
                int levels = i
                If i < 2
                    levels = 2
                ElseIf i == bases.Length
                    levels = 0
                    If ladders[j] && !ladders[j].IsDeleted()
                        levels = Math.Min(6.0, Math.Floor(ladders[j].GetHeight() / DeckPitch) + 1) as int
                    EndIf
                EndIf
                If levels >= 2
                    TraceLadder(tiles, ladders[j], levels, vein, epoch)
                EndIf
                j += 1
            EndWhile
        EndIf
        i += 1
    EndWhile
EndFunction

Function RenderLayout(HabTile[] tiles, Form vein, Form rib, int epoch)
    ; Grow real vanilla workstations along the cabin rails. Reserve the central aisle.
    int service = 1
    int station = 0
    While AppliedOrgans && service + 1 < AppliedOrgans.Length && AppliedOrgans[service] < -1000 && station < tiles.Length * 2 && epoch == GrowthEpoch
        HabTile bay = tiles[station / 2]
        float side = 1.0
        If station % 2 == 1
            side = -1.0
        EndIf
        Form bench = Game.GetFormFromFile(0 - AppliedOrgans[service], "Starfield.esm")
        If bench as Furniture
            Graft(bay.room, bench, bay.across + side * 2.2, bay.along + 1.8, 0.0 - FloorDrop, -90.0 * side, 1.0)
        EndIf
        service += 2
        station += 1
    EndWhile
    ; One interactive organ per chosen hab, even in a multi-bay room.
    int i = 0
    While i < tiles.Length && epoch == GrowthEpoch
        HabTile hostBay = tiles[i]
        If hostBay.organ == 6 && SignatureIndex() >= 0
            Form specialty = Game.GetFormFromFile(0x813 + Lineage, ShellPlugin)
            Graft(hostBay.room, specialty, hostBay.across - RailOffset, hostBay.along, OrganMount, 0.0, SignatureScale(Lineage), 180.0)
        ElseIf hostBay.organ >= 3 && hostBay.organ <= 5
            float scaleFactor = HeartScale
            If hostBay.organ == 4
                scaleFactor = LungScale
            ElseIf hostBay.organ == 5
                scaleFactor = NestScale
            EndIf
            Form organBase = Game.GetFormFromFile(0x80E + hostBay.organ - 3, ShellPlugin)
            Graft(hostBay.room, organBase, hostBay.across - RailOffset, hostBay.along, OrganMount, 0.0, scaleFactor, 180.0)
        EndIf
        i += 1
    EndWhile
    i = 0
    While i < tiles.Length && Tissue.Length <= 118 && epoch == GrowthEpoch
        HabTile tile = tiles[i]
        Graft(tile.room, vein, tile.across - RailOffset, tile.along, VeinHeight, 0.0, 1.0)
        Graft(tile.room, vein, tile.across + RailOffset, tile.along, VeinHeight, 180.0, 1.0)
        i += 1
    EndWhile
    i = 0
    While i < tiles.Length && Tissue.Length <= 118 && epoch == GrowthEpoch
        JoinSide(tiles, i, -1.0, vein)
        JoinSide(tiles, i, 1.0, vein)
        i += 1
    EndWhile
    If epoch == GrowthEpoch && vein
        JoinDecks(tiles, vein, epoch)
    EndIf
    i = 0
    While i < tiles.Length && Tissue.Length <= 118 && epoch == GrowthEpoch
        HabTile bay = tiles[i]
        If bay.ribLeft
            Graft(bay.room, rib, bay.across - 1.68, bay.along + 1.74, -1.25, 0.0, 1.0)
        EndIf
        If bay.ribRight
            Graft(bay.room, rib, bay.across + 1.68, bay.along - 1.74, -1.25, 180.0, 1.0)
        EndIf
        i += 1
    EndWhile
EndFunction

; A distant home ship can lose its 3D while the creature keeps flying.
; Restore weapon identities from the saved slots, without moving equipment.
Function RestoreGunSlots()
    Keyword link = Game.GetFormFromFile(0x179DD, "Starfield.esm") as Keyword
    int i = 0
    While DesignParts && i < DesignParts.Length
        ObjectReference part = DesignParts[i]
        If DesignWeapons[i] && part && !part.IsDeleted() && !part.IsDisabled()
            ObjectReference barrel = part.GetLinkedRef(link)
            If barrel && barrel.IsDeleted()
                barrel = None
            EndIf
            arc_livingdesigner.RegisterGun(Vessel, part, barrel, i + 1)
        EndIf
        i += 1
    EndWhile
EndFunction

; Use actual installed module positions in ship space. No manufacturer list.
int[] Function ModuleLoads()
    int[] loads = new int[6]
    Keyword moduleKey = Game.GetFormFromFile(0x1BB401, "Starfield.esm") as Keyword
    If !moduleKey || !Vessel.Is3DLoaded()
        RestoreGunSlots()
        Return loads
    EndIf
    Keyword weaponCategory = Game.GetFormFromFile(0x2C155B, "Starfield.esm") as Keyword
    Keyword linkedWeapon = Game.GetFormFromFile(0x179DD, "Starfield.esm") as Keyword
    Form collar = Game.GetFormFromFile(0x80B, ShellPlugin)
    ObjectReference[] parts = Vessel.GetExteriorRefs(moduleKey)
    If !parts
        parts = new ObjectReference[0]
    EndIf
    ObjectReference[] mounts = Vessel.GetExteriorRefs(weaponCategory)
    int mountIndex = 0
    While mounts && mountIndex < mounts.Length
        If mounts[mountIndex] && parts.Find(mounts[mountIndex]) < 0
            parts.Add(mounts[mountIndex])
        EndIf
        mountIndex += 1
    EndWhile
    If parts.Length == 0
        RestoreGunSlots()
        Return loads
    EndIf
    If !DesignParts
        DesignParts = new ObjectReference[0]
        DesignWeapons = new bool[0]
    EndIf
    ; During streaming an empty exterior query is not evidence of a refit.
    int[] design = arc_livingdesigner.Inspect(DesignPlan)
    int[] graftHP = arc_livingdesigner.GraftHealth(Vessel, DesignPlan)
    int previous = 0
    While parts.Length > 0 && previous < DesignParts.Length
        If DesignParts[previous] && parts.Find(DesignParts[previous]) < 0
            DesignParts[previous] = None
        EndIf
        previous += 1
    EndWhile
    float angle = Vessel.GetAngleZ()
    int i = 0
    While parts && i < parts.Length
        ObjectReference part = parts[i]
        If part && !part.IsDeleted() && !part.IsDisabled()
            bool armament = arc_livingpilot.BindPart(Vessel, part)
            ObjectReference barrel = part.GetLinkedRef(linkedWeapon)
            If barrel && barrel.IsDeleted()
                barrel = None
            EndIf
            If barrel && !barrel.IsDeleted()
                arc_livingpilot.BindPart(Vessel, barrel)
                armament = true
            EndIf
            armament = armament || part.HasKeyword(weaponCategory) || (mounts && mounts.Find(part) >= 0)
            int slot = DesignParts.Find(part)
            If slot < 0 && EggLinks && EggLinks.Length > 0
                string match = arc_unityegg.PartKey(Vessel, part)
                If match != ""
                    int saved = EggLinks.Find(match)
                    If saved >= 0 && !DesignParts[saved]
                        DesignParts[saved] = part
                        EggLinks[saved] = ""
                        slot = saved
                    EndIf
                EndIf
            EndIf
            If slot >= 0
                DesignWeapons[slot] = armament
            ElseIf DesignParts.Length < 999
                DesignWeapons.Add(armament)
                DesignParts.Add(part)
                slot = DesignParts.Length - 1
            EndIf
            ; Mirror the selected graft's tint on its actual installed source.
            If armament && slot >= 0
                arc_livingdesigner.RegisterGun(Vessel, part, barrel, slot + 1)
            EndIf
            ; Use a single sleeve even when it is also a weapon mount.
            Form sleeveArt = collar
            bool linked = false
            bool offline = false
            int linkIndex = 3
            While design && slot >= 0 && linkIndex < design.Length
                If Math.Abs(design[linkIndex]) == slot + 1
                    linked = true
                    int graftIndex = linkIndex / 3 - 1
                    offline = graftHP && graftIndex < graftHP.Length && graftHP[graftIndex] <= 0
                    int shade = design[linkIndex - 2] / 10
                    If shade > 0
                        sleeveArt = Game.GetFormFromFile(0x875 + (shade - 1) * 3, ShellPlugin)
                    EndIf
                    linkIndex = design.Length
                EndIf
                linkIndex += 3
            EndWhile
            If !offline && GrowthMode != 0 && sleeveArt && part.Is3DLoaded() && (armament || linked)
                ; Keep the muzzle clear. Only the growth controller owns the collar.
                ObjectReference sleeve = part.PlaceAtMe(sleeveArt, 1, false, true, true, None, None, false)
                If sleeve
                    Buds.Add(sleeve)
                    sleeve.SetScale(Math.Min(0.65, 0.24 + KnownSections * 0.025))
                    sleeve.AttachTo(part)
                    sleeve.EnableNoWait()
                EndIf
            EndIf
        EndIf
        If GrowthMode != 0 && part && !part.IsDeleted() && !part.IsDisabled() && part.GetParentCell() == Vessel.GetParentCell()
            float dx = part.GetPositionX() - Vessel.GetPositionX()
            float dy = part.GetPositionY() - Vessel.GetPositionY()
            float dz = part.GetPositionZ() - Vessel.GetPositionZ()
            float lateral = dx * Math.Cos(angle) - dy * Math.Sin(angle)
            float longitudinal = dx * Math.Sin(angle) + dy * Math.Cos(angle)
            If Math.Abs(dz) > Math.Max(Math.Abs(lateral), Math.Abs(longitudinal))
                If dz > 0.0
                    loads[2] += 1
                Else
                    loads[3] += 1
                EndIf
            ElseIf Math.Abs(lateral) > Math.Abs(longitudinal)
                If lateral < 0.0
                    loads[0] += 1
                Else
                    loads[1] += 1
                EndIf
            ElseIf longitudinal < -0.1
                loads[4] += 1
            ElseIf longitudinal > 0.1
                loads[5] += 1
            EndIf
        EndIf
        i += 1
    EndWhile
    Return loads
EndFunction

; Match only presets with exported bodies and clear the entire hull before pairing.
Function WatchClearance()
    If !Body && !Retired
        ClearanceChecks = 30
        StartTimer(1.0, ClearanceTimer)
    EndIf
EndFunction

Function EnsureCreature()
    If Body || Retired || !Vessel || Vessel.IsDeleted() || Vessel != Game.GetPlayerHomeSpaceShip()
        Return
    EndIf
    If !Vessel.Is3DLoaded() || Vessel.IsDisabled() || Vessel.IsDead() || !Vessel.IsLanded() || !Game.IsPluginInstalled("MadScience_Biometal.esm")
        Return
    EndIf
    Form hunter = Game.GetFormFromFile(0x141, "MadScience_Biometal.esm")
    Form breed = Game.GetFormFromFile(arc_unityegg.PresetOf(Vessel), "MadScience_Biometal.esm")
    Form dragon = Game.GetFormFromFile(0x146, "MadScience_Biometal.esm")
    bool isDragon = dragon && breed == dragon
    Form whale = Game.GetFormFromFile(0x147, "MadScience_Biometal.esm")
    bool isWhale = whale && breed == whale
    Form leviathan = Game.GetFormFromFile(0x148, "MadScience_Biometal.esm")
    bool isLeviathan = leviathan && breed == leviathan
    Form titan = Game.GetFormFromFile(0x149, "MadScience_Biometal.esm")
    bool isTitan = titan && breed == titan
    Form ram = Game.GetFormFromFile(0x14A, "MadScience_Biometal.esm")
    Form scythe = Game.GetFormFromFile(0x14B, "MadScience_Biometal.esm")
    bool isRam = ram && breed == ram
    bool isScythe = scythe && breed == scythe
    int mantaID = 0x14C
    bool isManta = false
    While mantaID <= 0x14F && !isManta
        Form manta = Game.GetFormFromFile(mantaID, "MadScience_Biometal.esm")
        isManta = manta && breed == manta
        If !isManta
            mantaID += 1
        EndIf
    EndWhile
    If !isManta && !isRam && !isScythe && !isDragon && !isWhale && !isLeviathan && !isTitan && (!hunter || breed != hunter)
        Return
    EndIf
    Keyword species = Game.GetFormFromFile(0x800, ShellPlugin) as Keyword
    If !species || Vessel.GetLinkedRef(species)
        Return
    EndIf
    Actor player = Game.GetPlayer()
    If player.Is3DLoaded() && !player.GetCurrentShipRef()
        If player.GetParentCell() == Vessel.GetParentCell() || (player.GetWorldSpace() && player.GetWorldSpace() == Vessel.GetWorldSpace())
            float distance = player.GetDistance(Vessel)
            If isDragon && distance >= 60.0
                arc_shipfield.BindDragon(Vessel)
                Return
            ElseIf isWhale && distance >= 48.0
                arc_shipfield.BindWhale(Vessel)
                Return
            ElseIf isLeviathan && distance >= 36.0
                arc_shipfield.BindLeviathan(Vessel)
                Return
            ElseIf isTitan && distance >= 18.0
                arc_shipfield.BindCeratotitan(Vessel)
                Return
            ElseIf isRam && distance >= 18.0
                arc_shipfield.BindHornRam(Vessel)
                Return
            ElseIf isScythe && distance >= 18.0
                arc_shipfield.BindHornScythe(Vessel)
                Return
            ElseIf mantaID == 0x14D && distance >= 24.0
                arc_shipfield.BindMantaScout(Vessel)
                Return
            ElseIf mantaID == 0x14E && distance >= 30.0
                arc_shipfield.BindMantaGuardian(Vessel)
                Return
            ElseIf mantaID == 0x14F && distance >= 30.0
                arc_shipfield.BindMantaRift(Vessel)
                Return
            ElseIf mantaID == 0x14C && distance >= 24.0
                arc_shipfield.BindManta(Vessel)
                Return
            ElseIf !isManta && !isDragon && !isWhale && !isLeviathan && !isTitan && !isRam && !isScythe && distance >= 18.0
                arc_shipfield.BindShark(Vessel)
                Return
            EndIf
        EndIf
        If ClearanceChecks > 0
            ClearanceChecks -= 1
            StartTimer(2.0, ClearanceTimer)
        EndIf
    EndIf
EndFunction

Function RenderDesign(ObjectReference host, string[] nodes, int epoch)
    string encoded = DesignPlan
    int[] health = arc_livingdesigner.GraftHealth(Vessel, encoded)
    int[] meta = arc_livingdesigner.Inspect(encoded)
    If !LinksPresent(meta)
        Return
    EndIf
    int i = 0
    While i * 3 + 3 < meta.Length && epoch == GrowthEpoch
        int palette = meta[1 + i * 3] / 10
        string nodeName = nodes[meta[2 + i * 3]]
        int artIndex = meta[1 + i * 3] % 10
        int artID = 0x809 + artIndex
        If artIndex == 3
            artID = 0x890 + palette
        ElseIf palette > 0
            artID = 0x873 + (palette - 1) * 3 + artIndex
        EndIf
        Form art = Game.GetFormFromFile(artID, ShellPlugin)
        If art && host && host.HasNode(nodeName) && (!health || i >= health.Length || health[i] > 0)
            ObjectReference piece = host.PlaceAtNode(nodeName, art, 1, false, false, true, true)
            If piece
                Buds.Add(piece)
                If !arc_livingdesigner.AttachGraft(Vessel, host, piece, encoded, i)
                    piece.DisableNoWait()
                    Debug.Trace("Living designer failed to bind part " + i)
                EndIf
            EndIf
        EndIf
        i += 1
    EndWhile
EndFunction

Function FitGrowth()
    If Growing
        StartTimer(0.6, GrowthTimer)
        Return
    EndIf
    Growing = true
    If Vessel
        arc_livingdesigner.AttachGraft(Vessel, None, None, "", -1)
        arc_livingpilot.BindPart(Vessel, None)
    EndIf
    WatchClearance()
    int epoch = GrowthEpoch
    If DesignPlan != ""
        SampleStructure()
    EndIf
    ClearArt(Tissue)
    GrownStations = new ObjectReference[0]
    ClearArt(Buds)
    Tissue = new ObjectReference[0]
    Buds = new ObjectReference[0]
    int[] loads
    If Vessel && !Vessel.IsDeleted() && !Retired && !IsDeleted()
        If (Vessel.Is3DLoaded() && !Vessel.IsDisabled()) || (Body && Body.Is3DLoaded() && !Body.IsDisabled())
            loads = ModuleLoads()
        EndIf
    EndIf
    UpdateOrgans()
    Actor player = Game.GetPlayer()
    If Vessel && !Vessel.IsDeleted() && !Retired && !IsDeleted()
        If player.GetCurrentShipRef() == Vessel
            If !FieldPulse
                SetField(CabinG)
            EndIf
            Form vein = Game.GetFormFromFile(0x809, ShellPlugin)
            Form rib = Game.GetFormFromFile(0x80A, ShellPlugin)
            ObjectReference[] modules = Rooms(player)
            int i = 0
            HabTile[] tiles = new HabTile[0]
            While i < modules.Length && tiles.Length < 60 && epoch == GrowthEpoch
                ObjectReference room = modules[i]
                If ValidRoom(room) && Style(room) > 0
                    MapRoom(tiles, room, Style(room))
                EndIf
                i += 1
            EndWhile
            If epoch == GrowthEpoch
                KnownSections = tiles.Length
                CabinMap = ""
                RenderLayout(tiles, vein, rib, epoch)
                ; Append untreated vanilla rooms only after allocating growth. Do not
                ; give them station capacity or grow veins during the ladder survey.
                i = 0
                While i < modules.Length && tiles.Length < 60 && epoch == GrowthEpoch
                    If ValidRoom(modules[i]) && Style(modules[i]) <= 0
                        MapRoom(tiles, modules[i], 0)
                    EndIf
                    i += 1
                EndWhile
                If tiles.Length > KnownSections || Tissue.Length > 118
                    JoinDecks(tiles, None, epoch)
                EndIf
                ; One-based upper neighbour only when TraceLadder matched both ends.
                string layout = ""
                If epoch == GrowthEpoch
                    MappedCrew = false
                EndIf
                If tiles.Length > 0 && epoch == GrowthEpoch
                    MapX = tiles[0].worldX
                    MapY = tiles[0].worldY
                    MapZ = tiles[0].worldZ - FloorDrop
                    MapHeading = tiles[0].room.GetAngleZ()
                EndIf
                i = 0
                While i < tiles.Length && epoch == GrowthEpoch
                    HabTile mapped = tiles[i]
                    layout += mapped.address + "," + mapped.upperIndex + "," + mapped.room.GetFormID() + "," + CrewPoint(mapped.worldX, mapped.worldY, mapped.worldZ - FloorDrop) + "," + Math.Round(mapped.room.GetAngleZ() - MapHeading) + "," + mapped.organ + ";"
                    i += 1
                EndWhile
                If epoch == GrowthEpoch
                    CabinMap = layout
                    MappedCrew = tiles.Length > 0
                EndIf
            EndIf
        EndIf
        If loads
            ObjectReference host = GrowthHost()
            If DesignPlan != "" && !DesignSaving
                int[] fresh = arc_livingdesigner.Inspect(DesignPlan)
                If LinksPresent(fresh)
                    arc_livingdesigner.SyncPlan(Vessel, DesignPlan)
                Else
                    arc_livingdesigner.SyncPlan(Vessel, "")
                EndIf
            EndIf
            Form pad = Game.GetFormFromFile(0x80B, ShellPlugin)
            string[] nodes = new string[6]
            nodes[0] = "Growth_Port"
            nodes[1] = "Growth_Starboard"
            nodes[2] = "Growth_Dorsal"
            nodes[3] = "Growth_Ventral"
            nodes[4] = "Growth_Aft"
            nodes[5] = "Growth_Fore"
            int j = 0
            If host && DesignPlan != ""
                RenderDesign(host, nodes, epoch)
            EndIf
            While DesignPlan == "" && host && pad && j < nodes.Length && epoch == GrowthEpoch
                If (loads[j] > 0 || j < KnownSections) && host.HasNode(nodes[j])
                    ObjectReference bud = host.PlaceAtNode(nodes[j], pad, 1, false, false, true, true)
                    If bud
                        Buds.Add(bud)
                        bud.SetScale(Math.Min(1.5, 0.48 + KnownSections * 0.06 + loads[j] * 0.12))
                    EndIf
                EndIf
                j += 1
            EndWhile
        EndIf
    EndIf
    Growing = false
    If epoch != GrowthEpoch
        StartTimer(0.6, GrowthTimer)
    EndIf
EndFunction

int TrafficTimer = 21 Const
int[] CabinEscorts
int TrafficEpoch = 0
int CrewCursor = 0
int StationCursor = 0
int TrafficCursor = 0
int ExitRetries = 0
bool TrafficRunning = false
int RoutingActor = 0

; The bonded ship owns real navmesh and load doors. Only ask for a path.
; Never pull actors through another cell, a locked door or an interrupted scene.
Function TrackParty(ObjectReference anchor, bool outside)
    If !anchor || anchor.IsDeleted() || !anchor.Is3DLoaded()
        Return
    EndIf
    If !CabinEscorts
        CabinEscorts = new int[0]
    EndIf
    int[] ids = arc_livingdesigner.CabinActors(anchor, outside)
    int i = 0
    While ids && i < ids.Length
        Actor guest = Game.GetForm(ids[i]) as Actor
        If guest && guest != Body && guest != Game.GetPlayer() && CabinEscorts.Find(ids[i]) < 0 && guest.GetParentCell() == anchor.GetParentCell() && (!outside || guest.GetDistance(anchor) < 14.0) && arc_livingshell.Escort(guest, Game.GetPlayer())
            CabinEscorts.Add(ids[i])
        EndIf
        i += 2
    EndWhile
EndFunction

ObjectReference Function OpenGangway()
    If !Vessel || !Vessel.IsLanded()
        Return None
    EndIf
    ObjectReference[] doors = Vessel.GetExteriorLoadDoors()
    int i = 0
    While doors && i < doors.Length
        ObjectReference gate = doors[i]
        If gate && !gate.IsDeleted() && !gate.IsDisabled() && !gate.IsLocked() && !gate.IsDoorInaccessible()
            Return gate
        EndIf
        i += 1
    EndWhile
    Return None
EndFunction

Function RouteParty(int epoch)
    Actor pilot = Game.GetPlayer()
    bool aboard = pilot.GetCurrentShipRef() == Vessel && pilot.GetParentCell().IsInterior()
    If !HasBond() || pilot.IsInCombat() || pilot.IsDead() || epoch != TrafficEpoch
        Return
    EndIf
    ObjectReference gate = OpenGangway()
    If aboard
        ; Drop vanished summons before refreshing the roster.
        If CabinEscorts
            int old = CabinEscorts.Length - 1
            While old >= 0 && epoch == TrafficEpoch
                Actor prior = Game.GetForm(CabinEscorts[old]) as Actor
                If !prior || prior.IsDeleted() || prior.IsDead() || !prior.IsPlayerTeammate()
                    CabinEscorts.Remove(old)
                EndIf
                old -= 1
            EndWhile
        EndIf
        TrackParty(pilot, false)
        If gate
            TrackParty(gate, true)
        EndIf
    ElseIf !gate || pilot.GetParentCell() != gate.GetParentCell()
        Return
    EndIf
    ; Serialize long path requests independently of the growth and flight timers.
    int checked = 0
    While CabinEscorts && checked < CabinEscorts.Length && epoch == TrafficEpoch
        If TrafficCursor >= CabinEscorts.Length
            TrafficCursor = 0
        EndIf
        Actor guest = Game.GetForm(CabinEscorts[TrafficCursor]) as Actor
        TrafficCursor += 1
        checked += 1
        If guest && arc_livingshell.Escort(guest,pilot)
            bool same = guest.GetParentCell() == pilot.GetParentCell()
            bool crossing = gate && !same && ((aboard && guest.GetParentCell() == gate.GetParentCell()) || (!aboard && guest.GetCurrentShipRef() == Vessel))
            float gap = arc_livingshell.TurnRadius(guest) + 1.1
            If epoch == TrafficEpoch && !pilot.IsInCombat() && (crossing || (same && aboard && guest.GetDistance(pilot) > gap + 3.0))
                RoutingActor = guest.GetFormID()
                int result = guest.PathToReference(pilot, 0.8, 1.0, gap, false)
                RoutingActor = 0
                Debug.Trace("Living ship escort path " + guest + " result " + result)
                If epoch != TrafficEpoch
                    Return
                EndIf
            EndIf
        EndIf
    EndWhile
    ; One arrival pass for assigned crew. Avoid commandeering their ordinary
    ; sandbox packages after they have approached a free grown workbench.
    If aboard && !Growing && GrownStations && StationCursor < GrownStations.Length && epoch == TrafficEpoch
        Actor[] staff = Vessel.GetAllCrewMembers()
        While staff && CrewCursor < staff.Length && StationCursor < GrownStations.Length && epoch == TrafficEpoch
            Actor worker = staff[CrewCursor]
            CrewCursor += 1
            If worker && worker != pilot && worker != Body && !worker.IsPlayerTeammate() && worker.GetParentCell() == pilot.GetParentCell() && arc_livingshell.Mobile(worker) && !worker.IsHostileToActor(pilot)
                ObjectReference bench = GrownStations[StationCursor]
                StationCursor += 1
                If bench && !bench.IsDeleted() && !bench.IsDisabled() && !bench.IsFurnitureInUse() && bench.GetParentCell() == pilot.GetParentCell() && !Growing && epoch == TrafficEpoch
                    int outcome = worker.PathToReference(bench,0.55,1.0,arc_livingshell.TurnRadius(worker)+0.75,false)
                    Debug.Trace("Living ship station path " + worker + " result " + outcome)
                EndIf
            EndIf
        EndWhile
    EndIf
EndFunction

Event Actor.OnEnterShipInterior(Actor akSender, ObjectReference akShip)
    If Vessel && akShip == Vessel
        TrafficEpoch += 1
        CabinEscorts = new int[0]
        ExitRetries = 0
        CrewCursor = 0
        StationCursor = 0
        StartTimer(1.0, TrafficTimer)
        StartTimer(2.0, StorageTimer)
        GrowthConfirm = 0.0
        FieldConfirm = 0.0
        Debug.Notification("Crouch twice looking 30-45 degrees down for gravity, straight down for tissue or up for ship defaults.")
        RefreshGrowth()
    EndIf
EndEvent

Event Actor.OnExitShipInterior(Actor akSender, ObjectReference akShip)
    If Vessel && akShip == Vessel
        TrafficEpoch += 1
        ExitRetries = 3
        StartTimer(0.5,TrafficTimer)
        GrowthConfirm = 0.0
        RefreshGrowth()
    EndIf
EndEvent

Event Actor.OnPlayerModifiedShip(Actor akSender, SpaceshipReference akShip)
    If Vessel && akShip == Vessel
        CabinBins = None
        arc_unityegg.RegisterLockers(Vessel, CabinBins)
        If EggIdentity != ""
            RefitPending = true
            EggRevision += 1
            EggDirty = true
            StartTimer(2.0, EggTimer)
        EndIf
        KnownSections = 0
        CabinMap = ""
        GrowthConfirm = 0.0
        PendingRoom = None
        ; Ship builder can replace trigger identities. Retain surviving overrides only.
        If Exceptions
            int i = Exceptions.Length - 1
            While i >= 0
                If !Exceptions[i] || Exceptions[i].IsDeleted()
                    Exceptions.Remove(i)
                    RoomModes.Remove(i)
                EndIf
                i -= 1
            EndWhile
        EndIf
        RefreshGrowth()
    EndIf
EndEvent


Function BindGrowth(SpaceshipReference ship, Actor creature)
    If !Vessel
        Vessel = ship
        BondPreset = arc_unityegg.PresetOf(ship)
        WatchGrowth()
    EndIf
    If ship == Vessel
        Body = creature
        arc_livingshell animal = creature as arc_livingshell
        If animal
            animal.SetCallSign(CallSign)
        EndIf
        arc_shipbond.Learn(ship)
        RefreshGrowth()
    EndIf
EndFunction

ObjectReference Function GrowthHost()
    If Body && !Body.IsDeleted() && !Body.IsDead() && Body.Is3DLoaded() && !Body.IsDisabled()
        Return Body
    EndIf
    If Vessel.HasNode("Growth_Port")
        Return Vessel
    EndIf
    Keyword moduleKey = Game.GetFormFromFile(0x1BB401, "Starfield.esm") as Keyword
    If moduleKey
        ObjectReference[] parts = Vessel.GetExteriorRefs(moduleKey)
        int i = 0
        While parts && i < parts.Length
            If parts[i] && parts[i].Is3DLoaded() && parts[i].HasNode("Growth_Port")
                Return parts[i]
            EndIf
            i += 1
        EndWhile
    EndIf
    Return None
EndFunction

Event Actor.OnEnterSneaking(Actor akSender)
    If !Retired && akSender == Game.GetPlayer()
        SelectGrowth(akSender)
    EndIf
EndEvent

Event Actor.OnPlayerLoadGame(Actor akSender)
    TrafficEpoch += 1
    TrafficRunning = false
    CabinEscorts = new int[0]
    If HasBond() && akSender.GetCurrentShipRef() == Vessel
        StartTimer(2.0,TrafficTimer)
    EndIf
    StorageBusy = false
    If Vessel && !Retired
        AddInventoryEventFilter(None)
        WatchStore(Vessel)
        int binIndex = 0
        While CabinBins && binIndex < CabinBins.Length
            WatchStore(CabinBins[binIndex])
            binIndex += 1
        EndWhile
        arc_unityegg.RegisterLockers(Vessel, CabinBins)
        StartTimer(4.0, StorageTimer)
    EndIf
    If Vessel && !Retired && BondPreset == 0
        BondPreset = arc_unityegg.PresetOf(Vessel)
    EndIf
    If EggIdentity != "" && !Retired
        ; Import designs changed since the last manual seal on older saves.
        If !EggAutoSynced
            EggDirty = true
        EndIf
        TrackEgg(true)
        StartTimer(3.0, EggTimer)
    EndIf
    RegisterForRemoteEvent(akSender, "OnHomeShipSet")
    DesignTicket = 0
    DesignSaving = false
    int[] designData = arc_livingdesigner.Inspect(DesignPlan)
    GraftBusy = false
    GraftPending = false
    LastBodyHealth = -1.0
    SampleStructure()
    UpdateOrgans()
    If Vessel && LinksPresent(designData)
        RestoreGunSlots()
        arc_livingdesigner.SyncPlan(Vessel, DesignPlan)
    ElseIf Vessel
        arc_livingdesigner.SyncPlan(Vessel, "")
    EndIf
    BondToken = 0
    BondBusy = false
    arc_shipbond.Learn(Vessel)
    FieldPulse = false
    FieldConfirm = 0.0
    CancelTimer(FieldTimer)
    ChoosingGrowth = false
    GrowthConfirm = 0.0
    RefreshGrowth()
EndEvent

Event ObjectReference.OnLoad(ObjectReference akSender)
    If EggIdentity != "" && !Retired
        StartTimer(2.0, EggTimer)
    EndIf
    RefreshGrowth()
EndEvent

Event ObjectReference.OnUnload(ObjectReference akSender)
    RefreshGrowth()
EndEvent

Event SpaceshipReference.OnDeath(SpaceshipReference akSender, ObjectReference akKiller)
    Retired = true
    TrackEgg(false)
    RefreshGrowth()
EndEvent

Event Actor.OnPlayerSellShip(Actor akSender, SpaceshipReference akShip)
    If akShip == Vessel
        Retired = true
        TrackEgg(false)
        RefreshGrowth()
    EndIf
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID == TrafficTimer
        If !HasBond()
            Return
        EndIf
        If TrafficRunning
            StartTimer(2.0,TrafficTimer)
            Return
        EndIf
        TrafficRunning = true
        int epoch = TrafficEpoch
        RouteParty(epoch)
        TrafficRunning = false
        If epoch == TrafficEpoch && Game.GetPlayer().GetCurrentShipRef() == Vessel
            StartTimer(4.0,TrafficTimer)
        ElseIf epoch == TrafficEpoch && ExitRetries > 0
            ExitRetries -= 1
            StartTimer(2.0,TrafficTimer)
        EndIf
        Return
    EndIf
    If aiTimerID == GraftTimer
        TendGrafts()
        Return
    EndIf
    If aiTimerID == OrganTimer
        OrganPulse()
        Return
    EndIf
    If aiTimerID == LockerTimer
        If HasBond() && Game.GetPlayer().GetCurrentShipRef() == Vessel && Game.GetPlayer().GetParentCell().IsInterior()
            If StorageBusy
                StartTimer(5.0, LockerTimer)
                Return
            EndIf
            StorageBusy = true
            int previousCount = 0
            If CabinBins
                previousCount = CabinBins.Length
            EndIf
            DiscoverStorage()
            If EggIdentity != ""
                While CabinBins && previousCount < CabinBins.Length
                    SyncCompartment(CabinBins[previousCount])
                    previousCount += 1
                EndWhile
                If !SyncCompartment(Vessel, true)
                    Debug.Notification("Some egg cargo is pending. Check installed item mods and board again.")
                EndIf
            EndIf
            StorageBusy = false
            If Game.GetPlayer().GetCurrentShipRef() == Vessel
                StartTimer(30.0, LockerTimer)
            EndIf
        EndIf
        Return
    EndIf
    If aiTimerID == InventoryTimer
        If !Retired && !StorageBusy && EggIdentity != ""
            arc_unityegg.Command(11, None, 0, None)
        EndIf
        Return
    EndIf
    If aiTimerID == StorageTimer
        SyncStorage()
        Return
    EndIf
    If aiTimerID == EggTimer
        TrackEgg(true)
        SaveEggDesign()
        Return
    EndIf
    If aiTimerID == FieldTimer
        FieldPulse = false
        SetField(CabinG)
        Return
    EndIf
    If aiTimerID == ClearanceTimer
        EnsureCreature()
        Return
    EndIf
    If aiTimerID != GrowthTimer
        Return
    EndIf
    If !Vessel || Vessel.IsDeleted()
        Retired = true
    EndIf
    If !Growing && StationsBusy()
        StartTimer(2.0, GrowthTimer)
        Return
    EndIf
    FitGrowth()
    If Retired && !Growing
        If BondToken > 0
            OSFUI.Unregister(BondToken)
            BondToken = 0
        EndIf
        Keyword link = OwnerKey()
        If link && Vessel && !Vessel.IsDeleted() && Vessel.GetLinkedRef(link) == Self
            arc_livingdesigner.SyncPlan(Vessel, "")
            Vessel.SetLinkedRef(None, link)
        EndIf
        UnregisterForAllRemoteEvents()
        Delete()
    EndIf
EndEvent
