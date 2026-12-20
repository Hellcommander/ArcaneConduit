ScriptName arc_shipgrowth extends ObjectReference
string ShellPlugin = "ArcaneConduit_LivingShips.esm" Const
SpaceshipReference Vessel
Actor Body
bool Retired = false
int Lineage = -1
float SignatureReady = 0.0

; Cache a positive match on the vessel so a shipyard rebuild keeps its lineage.
int Function SignatureIndex()
    If Lineage >= 0 || !Vessel || !Game.IsPluginInstalled("MadScience_Biometal.esm")
        Return Lineage
    EndIf
    Form base = Vessel.GetBaseObject()
    Form original = Vessel.GetLeveledSpaceshipBase()
    int id = 0x146
    While id <= 0x15D
        Form templateShip = Game.GetFormFromFile(id, "MadScience_Biometal.esm")
        If templateShip && (templateShip == original || templateShip == base)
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
    Form base = ship.GetBaseObject()
    Form leveled = ship.GetLeveledSpaceshipBase()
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
    EndIf
EndFunction

; Keep native builder modules and all their scripts. These arrays own only our art.
int GrowthTimer = 12 Const
int GrowthMode = 1
int GrowthEpoch = 0
bool Growing = false
ObjectReference[] Tissue
ObjectReference[] Buds
ObjectReference[] Exceptions
int[] RoomModes
int KnownSections = 0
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

Function WatchGrowth()
    Actor player = Game.GetPlayer()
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
            Exceptions = None
            RoomModes = None
        EndIf
        GrowthMode = mode
    EndIf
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
        fraction = 0.25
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
    While i < levels && Tissue.Length <= 118 && epoch == GrowthEpoch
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
            EndIf
        EndIf
        i += 1
    EndWhile
EndFunction

Function JoinDecks(HabTile[] tiles, Form vein, int epoch)
    If tiles.Length < 2 || Tissue.Length > 118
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
    While i <= bases.Length && Tissue.Length <= 118 && epoch == GrowthEpoch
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

; Use actual installed module positions in ship space. No manufacturer list.
int[] Function ModuleLoads()
    int[] loads = new int[6]
    Keyword moduleKey = Game.GetFormFromFile(0x1BB401, "Starfield.esm") as Keyword
    If !moduleKey || GrowthMode == 0 || !Vessel.Is3DLoaded()
        Return loads
    EndIf
    ObjectReference[] parts = Vessel.GetExteriorRefs(moduleKey)
    float angle = Vessel.GetAngleZ()
    int i = 0
    While parts && i < parts.Length
        ObjectReference part = parts[i]
        If part && !part.IsDeleted() && !part.IsDisabled() && part.GetParentCell() == Vessel.GetParentCell()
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

Function FitGrowth()
    If Growing
        StartTimer(0.6, GrowthTimer)
        Return
    EndIf
    Growing = true
    int epoch = GrowthEpoch
    ClearArt(Tissue)
    ClearArt(Buds)
    Tissue = new ObjectReference[0]
    Buds = new ObjectReference[0]
    Actor player = Game.GetPlayer()
    If Vessel && !Vessel.IsDeleted() && !Retired && !IsDeleted()
        If player.GetCurrentShipRef() == Vessel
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
            KnownSections = tiles.Length
            RenderLayout(tiles, vein, rib, epoch)
        EndIf
        If Vessel.Is3DLoaded() && !Vessel.IsDisabled()
            ObjectReference host = GrowthHost()
            int[] loads = ModuleLoads()
            Form pad = Game.GetFormFromFile(0x80B, ShellPlugin)
            string[] nodes = new string[6]
            nodes[0] = "Growth_Port"
            nodes[1] = "Growth_Starboard"
            nodes[2] = "Growth_Dorsal"
            nodes[3] = "Growth_Ventral"
            nodes[4] = "Growth_Aft"
            nodes[5] = "Growth_Fore"
            int j = 0
            While host && pad && j < nodes.Length && epoch == GrowthEpoch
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

Event Actor.OnEnterShipInterior(Actor akSender, ObjectReference akShip)
    If Vessel && akShip == Vessel
        GrowthConfirm = 0.0
        Debug.Notification("Look down and crouch twice for room tissue, up for the entire ship.")
        RefreshGrowth()
    EndIf
EndEvent

Event Actor.OnExitShipInterior(Actor akSender, ObjectReference akShip)
    If Vessel && akShip == Vessel
        GrowthConfirm = 0.0
        RefreshGrowth()
    EndIf
EndEvent

Event Actor.OnPlayerModifiedShip(Actor akSender, SpaceshipReference akShip)
    If Vessel && akShip == Vessel
        KnownSections = 0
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
        WatchGrowth()
    EndIf
    If ship == Vessel
        Body = creature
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
    ChoosingGrowth = false
    GrowthConfirm = 0.0
    RefreshGrowth()
EndEvent

Event ObjectReference.OnLoad(ObjectReference akSender)
    RefreshGrowth()
EndEvent

Event ObjectReference.OnUnload(ObjectReference akSender)
    RefreshGrowth()
EndEvent

Event SpaceshipReference.OnDeath(SpaceshipReference akSender, ObjectReference akKiller)
    Retired = true
    RefreshGrowth()
EndEvent

Event Actor.OnPlayerSellShip(Actor akSender, SpaceshipReference akShip)
    If akShip == Vessel
        Retired = true
        RefreshGrowth()
    EndIf
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID != GrowthTimer
        Return
    EndIf
    If !Vessel || Vessel.IsDeleted()
        Retired = true
    EndIf
    FitGrowth()
    If Retired && !Growing
        Keyword link = OwnerKey()
        If link && Vessel && !Vessel.IsDeleted() && Vessel.GetLinkedRef(link) == Self
            Vessel.SetLinkedRef(None, link)
        EndIf
        UnregisterForAllRemoteEvents()
        Delete()
    EndIf
EndEvent
