Scriptname arc_unityegg Hidden Native

; Commands 0 inspect, 1 seal, 2 cycle, 3 reserve, 4 confirm, 5 release, 6 rest.
string[] Function LayoutCommand(int action, ObjectReference vessel, int preset, string[] fields, Form leveled) Global Native
Form Function HatchBase(string token) Global Native
Form Function Original(Form candidate) Global Native
ObjectReference[] Function CabinStorage(Cell cabin) Global Native
Function RegisterLockers(ObjectReference vessel, ObjectReference[] bins) Global Native
int[] Function StorageStep(ObjectReference vessel, string token, ObjectReference destination, bool empty, bool fallback) Global Native

string[] Function Command(int requestID, ObjectReference vessel, int preset, string[] fields) Global
    SpaceshipReference ship = vessel as SpaceshipReference
    Form leveled
    If ship
        leveled = ship.GetLeveledSpaceshipBase()
    EndIf
    Return LayoutCommand(requestID, vessel, preset, fields, leveled)
EndFunction
string Function PartKey(ObjectReference vessel, ObjectReference part) Global Native
bool Function Incoming(ObjectReference body, float radius) Global Native

Form Function Item() Global
    Return Game.GetFormFromFile(0x87C, "ArcaneConduit_LivingShips.esm")
EndFunction

Keyword Function Link() Global
    Return Game.GetFormFromFile(0x87F, "ArcaneConduit_LivingShips.esm") as Keyword
EndFunction

int Function PresetOf(SpaceshipReference ship) Global
    If !ship || !Game.IsPluginInstalled("MadScience_Biometal.esm")
        Return 0
    EndIf
    arc_shipgrowth bond = Manager(ship)
    If bond && bond.SavedPreset() > 0
        Return bond.SavedPreset()
    EndIf
    Form base = Original(ship.GetBaseObject())
    Form sourceHull = Original(ship.GetLeveledSpaceshipBase())
    int id = 0x140
    While id <= 0x15D
        Form candidate = Game.GetFormFromFile(id, "MadScience_Biometal.esm")
        If candidate && (base == candidate || sourceHull == candidate)
            Return id
        EndIf
        id += 1
    EndWhile
    Return 0
EndFunction

int Function BodyIndex(int preset) Global
    If preset >= 0x146 && preset <= 0x14F
        Return preset - 0x145
    EndIf
    Return 0
EndFunction

arc_shipgrowth Function Manager(SpaceshipReference ship) Global
    Keyword eggKey = arc_shipgrowth.OwnerKey()
    If eggKey && ship
        Return ship.GetLinkedRef(eggKey) as arc_shipgrowth
    EndIf
    Return None
EndFunction

Function Describe(string[] data) Global
    If data && data.Length >= 13
        string label = data[4]
        If label == ""
            string[] names = new string[11]
            names[0] = "Shark"
            names[1] = "Biometal Dragon"
            names[2] = "Space Whale"
            names[3] = "Leviathan"
            names[4] = "Ceratotitan"
            names[5] = "Horn Ram"
            names[6] = "Horn Scythe"
            names[7] = "Space Manta"
            names[8] = "Manta Scout"
            names[9] = "Manta Guardian"
            names[10] = "Manta Rift"
            label = names[BodyIndex(data[0] as int)]
            If (data[0] as int) >= 0x150
                label = "Fauna " + data[0]
            EndIf
        EndIf
        If data[2] == "1"
            label += " (resting)"
        EndIf
        Debug.Notification(label + " | Level " + data[1] + " | Unity hatches " + data[8])
    EndIf
EndFunction

Function Deliver() Global
    Actor player = Game.GetPlayer()
    If !player || player.IsDead() || !player.Is3DLoaded() || !Game.IsPluginInstalled("ArcaneConduit_LivingShips.esm")
        Return
    EndIf
    Form egg = Item()
    Keyword eggKey = Link()
    Spell power = arc_shipbond.Power()
    If !egg || !eggKey || !power
        Return
    EndIf
    string[] data = Command(0, None, 0, None)
    arc_eggescort old = player.GetLinkedRef(eggKey) as arc_eggescort
    If !data || data.Length < 8
        If old
            old.Dismiss()
        EndIf
        Return
    EndIf
    If player.GetItemCount(egg) < 1
        player.AddItem(egg, 1, true)
        Debug.Notification("Your living ship remembers you. Look up and use Living Ship Bond to open its egg.")
    EndIf
    If !player.HasSpell(power)
        player.AddSpell(power, true)
    EndIf
    arc_shipgrowth home = Manager(Game.GetPlayerHomeSpaceShip())
    bool follow = data[2] == "0" && (!home || home.Identity() != data[7])
    Form shape = Game.GetFormFromFile(0x880 + BodyIndex(data[0] as int), "ArcaneConduit_LivingShips.esm")
    If old && follow && shape && !old.IsDead() && old.GetBaseObject() != shape
        old.ChangeForm(shape)
        Return
    EndIf
    If old && (!follow || !shape || old.IsDead())
        old.Dismiss()
        old = None
    EndIf
    If !follow || !shape
        Return
    EndIf
    If !old && !player.GetLinkedRef(eggKey)
        arc_eggescort fresh = player.PlaceAtMe(shape, 1, true, true, false) as arc_eggescort
        If fresh && !player.GetLinkedRef(eggKey)
            player.SetLinkedRef(fresh, eggKey)
            old = fresh
        ElseIf fresh
            fresh.Dismiss()
        EndIf
    EndIf
    If old
        old.Wake()
    EndIf
EndFunction

Function Seal() Global
    Actor player = Game.GetPlayer()
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    int preset = PresetOf(ship)
    If !preset || !ship || !ship.IsLanded() || !ship.Is3DLoaded() || !Game.IsPlayerSpaceshipOwner(ship) || player.IsInCombat()
        Debug.Notification("Land your living home ship and leave combat before sealing an egg.")
        Return
    EndIf
    Message prompt = Game.GetFormFromFile(0x87D, "ArcaneConduit_LivingShips.esm") as Message
    If !prompt || prompt.Show() != 1 || player.IsInCombat() || Game.GetPlayerHomeSpaceShip() != ship
        Return
    EndIf
    arc_shipgrowth.Ensure(ship)
    arc_shipgrowth bond = Manager(ship)
    If bond && bond.SealEgg(preset)
        Deliver()
        Debug.Notification("Living ship sealed. Your egg will remember growth and design changes automatically.")
    Else
        Debug.Notification("Egg not sealed. Check the saved character, linked modules and growth activity.")
    EndIf
EndFunction

; Only the vessel belongs in the fleet. A travelling morph has no ownership.
SpaceshipReference Function FleetMember(string token) Global
    SpaceshipReference[] fleet = Game.GetPlayerOwnedShips()
    int i = 0
    While token != "" && fleet && i < fleet.Length
        SpaceshipReference member = fleet[i]
        arc_shipgrowth controller = Manager(member)
        If controller && controller.Identity() == token && !member.IsDeleted() && !member.IsDead() && Game.IsPlayerSpaceshipOwner(member)
            Return member
        EndIf
        i += 1
    EndWhile
    Return None
EndFunction

bool Function SetFleetHome(SpaceshipReference member) Global
    Actor pilot = Game.GetPlayer()
    If member != Game.GetPlayerHomeSpaceShip()
        If pilot.IsDead() || pilot.IsInCombat() || pilot.IsInSpace() || pilot.IsInInterior() || pilot.GetCurrentShipRef() || pilot.GetFurnitureUsing()
            Return false
        EndIf
        If !Game.TrySetPlayerHomeSpaceShip(member)
            Return false
        EndIf
        int tries = 0
        While tries < 40 && Game.GetPlayerHomeSpaceShip() != member
            Utility.Wait(0.25)
            tries += 1
        EndWhile
    EndIf
    If member != Game.GetPlayerHomeSpaceShip()
        Return false
    EndIf
    arc_shipgrowth.Ensure(member)
    Deliver()
    Return true
EndFunction

Function Menu() Global
    string[] data = Command(0, None, 0, None)
    If !data || data.Length < 8
        Seal()
        Return
    EndIf
    Describe(data)
    Message prompt = Game.GetFormFromFile(0x87E, "ArcaneConduit_LivingShips.esm") as Message
    If !prompt
        Return
    EndIf
    int pick = prompt.Show()
    If pick == 4
        Seal()
    ElseIf pick == 1 || pick == 2
        int requestID = 2
        If pick == 2
            requestID = 6
        EndIf
        Describe(Command(requestID, None, 0, None))
        Deliver()
    ElseIf pick == 3
        SpaceshipReference member = FleetMember(data[7])
        If member && !SetFleetHome(member)
            Debug.Notification("Use the ship technician to make this living ship your home ship.")
            Return
        EndIf
        string[] token = new string[1]
        token[0] = data[7]
        string[] lease = Command(3, None, 0, token)
        If !lease || lease.Length < 8
            If member
                Debug.Notification("Your living ship is the home ship.")
            Else
                Debug.Notification("This egg must cross the Unity before hatching.")
            EndIf
            Return
        EndIf
        If !Hatch(lease, token)
            Command(5, None, 0, token)
            Debug.Notification("Egg retained. Check open terrain, the fleet and your landed ship, then retry.")
        EndIf
    EndIf
EndFunction

bool Function Hatch(string[] data, string[] token) Global
    Actor player = Game.GetPlayer()
    Form egg = Item()
    If !egg || player.GetItemCount(egg) < 1 || player.IsDead() || player.IsInCombat() || player.IsInInterior() || player.IsInSpace() || player.GetCurrentShipRef() || player.GetFurnitureUsing()
        Return false
    EndIf
    int preset = data[0] as int
    Form hull = Game.GetFormFromFile(preset, "MadScience_Biometal.esm")
    If !hull
        Return false
    EndIf
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    arc_shipgrowth bond = Manager(ship)
    If !bond || bond.Identity() != token[0]
        SpaceshipReference[] owned = Game.GetPlayerOwnedShips()
        If !owned || owned.Length >= 10
            Return false
        EndIf
        int i = 0
        While i < owned.Length
            arc_shipgrowth other = Manager(owned[i])
            If other && other.Identity() == token[0]
                Debug.Notification("Make the matching ship your home ship to resume hatching.")
                Return false
            EndIf
            i += 1
        EndWhile
        hull = HatchBase(token[0])
        If !hull
            Debug.Notification("Cannot rebuild the saved layout. Check installed ship parts and MadScience.")
            Return false
        EndIf
        ship = arc_shipfield.SpawnAt(hull, 100.0, true)
        If !ship
            Return false
        EndIf
        ; Mark the new hull before waiting for streaming. A retry can resume this
        ; specific hatch without taking over an existing ship of the same type.
        arc_shipgrowth.Ensure(ship)
        bond = Manager(ship)
        If bond
            bond.MarkHatch(token[0])
        EndIf
        Utility.Wait(6.0)
        SpaceshipReference rebuilt = Game.GetPlayerHomeSpaceShip()
        If rebuilt && rebuilt != ship && owned.Find(rebuilt) < 0 && PresetOf(rebuilt) == preset
            ship = rebuilt
        EndIf
        int attempts = 0
        While attempts < 60 && (!ship.IsLanded() || !ship.Is3DLoaded() || ship != Game.GetPlayerHomeSpaceShip())
            Utility.Wait(0.25)
            attempts += 1
        EndWhile
    EndIf
    If !ship || !ship.IsLanded() || !ship.Is3DLoaded() || ship != Game.GetPlayerHomeSpaceShip() || !Game.IsPlayerSpaceshipOwner(ship) || PresetOf(ship) != preset
        Return false
    EndIf
    arc_shipgrowth.Ensure(ship)
    bond = Manager(ship)
    If !bond || !bond.Imprint(data)
        Return false
    EndIf
    string[] done = Command(4, ship, preset, token)
    If !done || done.Length != 1
        Return false
    EndIf
    Deliver()
    bond.SyncStorage()
    Debug.Notification("Your living ship has hatched. Board it to restore cabin storage.")
    Return true
EndFunction
