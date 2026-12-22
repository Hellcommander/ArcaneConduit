Scriptname arc_anchorageguide extends Quest

bool decoded
bool listening
bool inMenu
bool moving
bool heard
bool watching
bool mapped
int lastPhase = -1
int universe = -1
SpaceshipReference sensed

arc_anchorageguide Function Current() Global
    If Game.IsPluginInstalled("ArcaneConduit_Anchorage.esm")
        Return Game.GetFormFromFile(0x800, "ArcaneConduit_Anchorage.esm") as arc_anchorageguide
    EndIf
    Return None
EndFunction

Form Function Entry(int id)
    Return Game.GetFormFromFile(id, "ArcaneConduit_Anchorage.esm")
EndFunction

Event OnQuestInit()
    StartTimer(5.0, 1)
EndEvent

Event Actor.OnPlayerLoadGame(Actor sender)
    inMenu = false
    moving = false
    sensed = None
    mapped = false
    StartTimer(3.0, 1)
EndEvent

int Function Crossings(Actor pilot)
    ActorValue count = Game.GetFormFromFile(0x219529, "Starfield.esm") as ActorValue
    If count
        Return pilot.GetValue(count) as int
    EndIf
    Return 0
EndFunction

Function Supply(Actor pilot)
    Form receiver = Entry(0x803)
    If receiver && pilot.GetItemCount(receiver) == 0
        pilot.AddItem(receiver, 1, true)
    EndIf
    If decoded
        Spell power = Entry(0x804) as Spell
        If power && !pilot.HasSpell(power)
            pilot.AddSpell(power, true)
        EndIf
    EndIf
EndFunction

bool Function AtHome()
    If arc_conduitbridge.PlayerInAnchorage()
        Return true
    EndIf
    SpaceshipReference ship = Game.GetPlayer().GetSpaceship()
    If !ship
        ship = Game.GetPlayer().GetCurrentShipRef()
    EndIf
    ObjectReference marker = arc_conduitbridge.GetAnchorageMarker()
    If !marker
        Return false
    EndIf
    If ship && marker.GetParentCell() && ship.GetParentCell() == marker.GetParentCell()
        Return true
    EndIf
    Location systemLoc = marker.GetCurrentLocation()
    If systemLoc && (Game.GetPlayer().IsInLocation(systemLoc) || (ship && ship.IsInLocation(systemLoc)))
        Return true
    EndIf
    Planet world = Game.GetPlayer().GetCurrentPlanet()
    If ship
        world = ship.GetCurrentPlanet()
    EndIf
    If systemLoc && world && world.GetLocation()
        Return systemLoc == world.GetLocation() || systemLoc.IsChild(world.GetLocation())
    EndIf
    Return false
EndFunction

; This is the actual XMRK on Veil Nursery, separate from the static warp target.
ObjectReference Function Beacon()
    ObjectReference pad = arc_kittenremote_native.FormByEditorID("Arc_REFR_VeilNurseryMapMarker") as ObjectReference
    If !pad
        pad = Game.GetFormFromFile(0x47B, "ArcaneConduit.esm") as ObjectReference
    EndIf
    Return pad
EndFunction

Function Reveal()
    ObjectReference pad = Beacon()
    If pad && !pad.IsDeleted()
        pad.AddToMap(false)
        pad.SetMarkerVisibleOnStarMap(true)
        pad.SetMarkerAllowGravJump(true)
        mapped = true
    EndIf
EndFunction

Function Decode(Actor pilot)
    If !decoded
        decoded = true
        If !IsCompleted()
            SetObjectiveCompleted(10)
            SetObjectiveDisplayed(20)
        EndIf
        Debug.Notification("Signal decoded. Rift Warp requires a Starborn power rank or a Unity crossing.")
    EndIf
    Reveal()
    Supply(pilot)
EndFunction

Event OnTimer(int id)
    If id != 1
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    If !pilot || !arc_conduitbridge.IsPluginActive() || Utility.IsGameMenuPaused()
        StartTimer(8.0, 1)
        Return
    EndIf
    If !watching
        RegisterForRemoteEvent(pilot, "OnPlayerLoadGame")
        watching = true
    EndIf
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    If ship && !pilot.IsDead()
        int nextUniverse = Crossings(pilot)
        If nextUniverse != universe
            universe = nextUniverse
            mapped = false
            heard = false
            sensed = None
            lastPhase = -1
            If universe > 0
                Decode(pilot)
            EndIf
        EndIf
        If !heard
            heard = true
            If !decoded
                SetObjectiveDisplayed(10)
                Debug.Notification("A repeating gravity pulse near Sol. Open Aid and use the Anchorage Receiver.")
            Else
                Debug.Notification("The signal has returned. Replot Chaos Anchorage with your receiver.")
            EndIf
        EndIf
        Supply(pilot)
        If !decoded || !IsCompleted()
            If AtHome()
                Decode(pilot)
                SetObjectiveCompleted(20)
                CompleteQuest()
                Debug.Notification("The Wandering Signal traced. Use the receiver to return to Sol.")
            EndIf
        EndIf
        int phase = arc_conduitbridge.GetAnchoragePhase()
        bool changed = ship != sensed
        If changed
            sensed = ship
            listening = arc_shipgrowth.IsLiving(ship)
        EndIf
        If decoded && (!mapped || (lastPhase == 3 && phase != 3))
            Reveal()
        EndIf
        If listening && (changed || lastPhase < 0 || (lastPhase == 3 && phase != 3))
            Debug.Notification("Your living ship senses Chaos Anchorage. Look down and use Living Ship Bond to plot home.")
        EndIf
        lastPhase = phase
    EndIf
    StartTimer(15.0, 1)
EndEvent

Function Open(bool bond = false)
    Actor pilot = Game.GetPlayer()
    If !pilot || moving || inMenu || pilot.IsDead()
        Return
    EndIf
    inMenu = true
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    bool living = ship && arc_shipgrowth.IsLiving(ship)
    Message panel = Entry(0x805) as Message
    If living
        panel = Entry(0x806) as Message
    EndIf
    If panel && (!bond || living)
        Decode(pilot)
        int pick = panel.Show()
        If pick == 0 || pick == 1
            Location dest
            If pick == 1
                dest = Game.GetFormFromFile(0x1B735, "Starfield.esm") as Location
            Else
                ; Resolve the planet again, never cache a cycle's coordinates.
                dest = arc_kittenremote_native.FormByEditorID("Arc_Lctn_VeilNursery") as Location
                If !dest
                    ObjectReference marker = Beacon()
                    If marker
                        dest = marker.GetCurrentLocation()
                    EndIf
                EndIf
            EndIf
            If dest && (!bond || ship == Game.GetPlayerHomeSpaceShip())
                Game.ShowGalaxyStarMapMenuAndPlotToLocation(dest)
            Else
                Debug.Notification("No route lock. Check the home ship and Anchorage records.")
            EndIf
        ElseIf pick == 2
            Debug.MessageBox(arc_conduitbridge.GetAnchorageHudLine())
        ElseIf living && pick == 3
            GravityRift(pilot, ship)
        EndIf
    EndIf
    inMenu = false
EndFunction

SpaceshipReference Function ReadyShip(Actor pilot)
    SpaceshipReference ship = pilot.GetSpaceship()
    If !ship
        ship = pilot.GetCurrentShipRef()
    EndIf
    If !ship || ship != Game.GetPlayerHomeSpaceShip() || ship.IsDead() || ship.IsLanded() || ship.IsDocked() || !ship.IsInSpace()
        Return None
    EndIf
    If pilot.IsDead() || ship.IsInCombat() || pilot.IsInCombat() || !Game.IsFastTravelControlsEnabled() || !Game.IsGravJumpControlsEnabled()
        Return None
    EndIf
    Return ship
EndFunction

; The receiver is usable even without the player power or a weapon equipped.
; Keep inMenu set until the transfer settles so the two routes cannot overlap.
Function GravityRift(Actor pilot, SpaceshipReference ship)
    If !inMenu || moving || !ship || !arc_shipgrowth.IsLiving(ship)
        Return
    EndIf
    If AtHome()
        Debug.Notification("Already in Chaos Anchorage. Use Return to Sol to leave.")
        Return
    EndIf
    If ReadyShip(pilot) != ship
        Debug.Notification("Board your undocked living home ship in orbit and leave combat.")
        Return
    EndIf
    If arc_conduitbridge.GetAnchoragePhase() == 3
        Debug.Notification("Lockdown has closed the rift. You can still plot a grav jump.")
        Return
    EndIf
    float available = arc_shipbond.RiftEssence(ship)
    If available < 0.0
        Debug.Notification("Cannot sense this ship's essence reserve.")
        Return
    ElseIf available < 250.0
        Debug.Notification("Ship essence " + (available as int) + "/250 required. Let the ship recover.")
        Return
    EndIf
    Message confirm = Entry(0x808) as Message
    If !confirm || confirm.Show() != 1
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetAnchorageMarker()
    Cell origin = ship.GetParentCell()
    If !dest || !origin || dest.IsDisabled() || dest.IsDeleted() || !dest.GetParentCell()
        Debug.Notification("No destination lock. Ship essence preserved.")
        Return
    EndIf
    Cell destination = dest.GetParentCell()
    If !destination || destination == origin || !arc_shipgrowth.IsLiving(ship) || AtHome() || ReadyShip(pilot) != ship || origin != ship.GetParentCell()
        Debug.Notification("Travel conditions changed. Rift cancelled.")
        Return
    EndIf
    moving = true
    float before = arc_shipbond.RiftEssence(ship, 1)
    ; Missing native methods also fail closed (Papyrus defaults to zero).
    If before < 250.0
        Debug.Notification("Rift closed. Check the signal, Lockdown and ship essence.")
        moving = false
        Return
    EndIf
    ship.MoveTo(dest)
    int tries = 0
    ; Streaming can temporarily detach a ship from both cells.
    While tries < 8 && ship.GetParentCell() != destination && !AtHome()
        Utility.Wait(1.0)
        tries += 1
    EndWhile
    If ship.GetParentCell() == destination || (ReadyShip(pilot) == ship && AtHome())
        Debug.Notification("Your ship returns to Chaos Anchorage. 250 ship essence spent.")
    ElseIf ship.GetParentCell() == origin
        ; Always credit the original vessel, even if the active home changes.
        If arc_shipbond.RiftEssence(ship, 2, before) >= 0.0
            Debug.Notification("The rift collapsed. Ship essence restored.")
        Else
            Debug.Notification("The rift collapsed. Could not restore ship essence.")
        EndIf
    Else
        Debug.Notification("Transit detected. Check the star map to confirm arrival.")
    EndIf
    moving = false
EndFunction

Function Warp()
    If moving || inMenu || !decoded
        Return
    EndIf
    moving = true
    Actor pilot = Game.GetPlayer()
    SpaceshipReference ship = ReadyShip(pilot)
    Message prompt = Entry(0x807) as Message
    If AtHome()
        Debug.Notification("Already in Chaos Anchorage. Plot Sol using the Anchorage Receiver.")
    ElseIf !ship
        Debug.Notification("Board your undocked home ship in orbit and leave combat before opening a rift.")
    ElseIf prompt && prompt.Show() == 1
        ObjectReference dest = arc_conduitbridge.GetAnchorageMarker()
        Cell origin = ship.GetParentCell()
        ActorValue reserve = arc_kittenremote_native.FormByEditorID("Arc_AV_Essence") as ActorValue
        float before = arc_conduitbridge.GetEssence()
        If !origin || !dest || !dest.GetParentCell() || dest.IsDisabled() || dest.IsDeleted()
            Debug.Notification("No Anchorage marker. No essence spent.")
        ElseIf ReadyShip(pilot) != ship || AtHome()
            Debug.Notification("Travel conditions changed. Rift cancelled.")
        ElseIf !arc_conduitbridge.TryAnchorageWarp()
            Debug.Notification("Rift closed. Check Starborn status, Lockdown and Arcane Essence.")
        Else
            float paid = before - arc_conduitbridge.GetEssence()
            ship.MoveTo(dest)
            int tries = 0
            While tries < 8 && !AtHome()
                Utility.Wait(1.0)
                tries += 1
            EndWhile
            If AtHome()
                Debug.Notification("Chaos Anchorage. The veil holds.")
            ElseIf reserve && paid > 0 && origin == ship.GetParentCell() && ReadyShip(pilot) == ship
                ; Only reverse a failed jump that left the same ship in its original cell.
                ; Preserve any regeneration that already replaced this cast's cost.
                float current = arc_conduitbridge.GetEssence()
                If current < before && pilot.GetValue(reserve) == current
                    If current + paid < before
                        pilot.SetValue(reserve, current + paid)
                    Else
                        pilot.SetValue(reserve, before)
                    EndIf
                EndIf
                Debug.Notification("Rift failed to move the ship. Replot using the receiver.")
            Else
                Debug.Notification("Arrival unconfirmed. Check your map or replot using the receiver.")
            EndIf
        EndIf
    EndIf
    moving = false
EndFunction
