Scriptname arc_shipfield Hidden
; Ship field helpers: land a whole ship (a GBFM ship form, e.g. from
; MadScience_Biometal.esm) ahead of the player on an exterior, make it the
; player's home ship, board it and take off. Global functions, so they work
; from the console (cgf "arc_shipfield.Spawn" <form>) and from ModBot `call`.
;
; Same calls as the vanilla debug quest BEDebug (BEDebugScript.SetHomeShip):
; PlaceShipAtMe on a ship landing marker, SQ_PlayerShip.ResetHomeShip, then the
; marker linked with CurrentInteractionLinkedRefKeyword so take-off and landing
; know where the ship stands. Needs an exterior: a ship cannot land indoors.
; Keep long notes in ; comments - a docstring over ~4 KB crashes the loader.

SQ_PlayerShipScript Function PlayerShipQuest() global
	return Game.GetFormFromFile(0x000174A2, "Starfield.esm") as SQ_PlayerShipScript
EndFunction

; Lands akShip afDistance metres ahead of the player. Returns the ship or None.
SpaceshipReference Function SpawnAt(Form akShip, float afDistance, bool abMakeHome) global
	if akShip == None
		Debug.Trace("arc_shipfield.Spawn: no ship form", 2)
		return None
	endif
	Actor player = Game.GetPlayer()
	Form markerBase = Game.GetFormFromFile(0x00007145, "Starfield.esm")   ; ShipLandingMarker_80m_Large
	Keyword linkKw = Game.GetFormFromFile(0x0001940B, "Starfield.esm") as Keyword  ; CurrentInteractionLinkedRefKeyword
	float[] ahead = new float[6]
	ahead[1] = afDistance
	ObjectReference marker = player.PlaceAtMe(markerBase, 1, true, false, false, ahead, None, false)
	if marker == None
		Debug.Trace("arc_shipfield.Spawn: landing marker not placed", 2)
		return None
	endif
	marker.SetAngle(0.0, 0.0, player.GetAngleZ())
	SpaceshipReference ship = marker.PlaceShipAtMe(akShip, 4, false, true, true, false)
	if ship == None
		Debug.Trace("arc_shipfield.Spawn: PlaceShipAtMe returned None for " + akShip, 2)
		return None
	endif
	SQ_PlayerShipScript sq = PlayerShipQuest()
	if sq
		sq.AddPlayerOwnedShip(ship)
		if abMakeHome
			sq.ResetHomeShip(ship)
			sq.ResetPlayerShip(ship)
		endif
	else
		Game.AddPlayerOwnedShip(ship)
	endif
	ship.SetLinkedRef(marker, linkKw)
	ship.Enable()
	Debug.Trace("arc_shipfield.Spawn: " + akShip + " -> " + ship + " landed=" + ship.IsLanded() + " home=" + (Game.GetPlayerHomeSpaceShip() == ship))
	return ship
EndFunction

SpaceshipReference Function Spawn(Form akShip) global
	return SpawnAt(akShip, 70.0, true)
EndFunction

; Moves the player into the player ship's pilot seat and sits them down.
bool Function Board() global
	SQ_PlayerShipScript sq = PlayerShipQuest()
	if sq == None
		return false
	endif
	ObjectReference seat = sq.PlayerShipPilotSeat.GetRef()
	if seat == None
		Debug.Trace("arc_shipfield.Board: player ship has no pilot seat alias", 2)
		return false
	endif
	Actor player = Game.GetPlayer()
	player.MoveTo(seat)
	return seat.Activate(player)
EndFunction

bool Function TakeOff() global
	SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
	if ship == None || !ship.IsLanded()
		return false
	endif
	ship.TakeOff()
	return true
EndFunction

; 1 = player owns a home ship, +2 = it is landed, +4 = player is inside it.
int Function ShipState() global
	SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
	if ship == None
		return 0
	endif
	int s = 1
	if ship.IsLanded()
		s += 2
	endif
	if Game.GetPlayer().GetCurrentShipRef() == ship
		s += 4
	endif
	return s
EndFunction

; Optional proof path for the hunter only. Do not change ownership or board
; automatically when binding a ship the player already owns.
Actor Function BindShark(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x804, 18.0)
EndFunction

Actor Function BindDragon(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x828, 60.0)
EndFunction

Actor Function BindWhale(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x830, 48.0)
EndFunction

Actor Function BindLeviathan(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x838, 36.0)
EndFunction

Actor Function BindCeratotitan(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x840, 18.0)
EndFunction

Actor Function BindHornScythe(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x850, 18.0)
EndFunction

Actor Function BindManta(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x855, 24.0)
EndFunction

Actor Function BindMantaScout(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x85B, 24.0)
EndFunction

Actor Function BindMantaGuardian(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x860, 30.0)
EndFunction

Actor Function BindMantaRift(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x868, 30.0)
EndFunction

Actor Function BindHornRam(SpaceshipReference vessel) global
    Return BindCreature(vessel, 0x848, 18.0)
EndFunction

Actor Function BindCreature(SpaceshipReference vessel, int actorID, float clearance) global
    If !vessel || !vessel.IsLanded() || !vessel.Is3DLoaded()
        Return None
    EndIf
    Form base = Game.GetFormFromFile(actorID, "ArcaneConduit_LivingShips.esm")
    Keyword species = Game.GetFormFromFile(0x800, "ArcaneConduit_LivingShips.esm") as Keyword
    If !base || !species
        Return None
    EndIf
    arc_livingshell existing = vessel.GetLinkedRef(species) as arc_livingshell
    If existing && !existing.IsDeleted() && !existing.IsDead()
        Return existing
    EndIf
    If vessel.GetDistance(Game.GetPlayer()) < clearance
        Return None
    EndIf
    arc_livingshell body = vessel.PlaceAtMe(base, 1, true, false, true, None, None, false) as arc_livingshell
    If body && body.BindShip(vessel)
        vessel.SetLinkedRef(body, species)
        Return body
    EndIf
    If body
        body.DisableNoWait()
        body.Delete()
    EndIf
    Return None
EndFunction

Actor Function SpawnLivingShark() global
    Return SpawnLivingBody(0x141, 0x804, 18.0)
EndFunction

Actor Function SpawnLivingDragon() global
    Return SpawnLivingBody(0x146, 0x828, 60.0)
EndFunction

Actor Function SpawnLivingWhale() global
    Return SpawnLivingBody(0x147, 0x830, 48.0)
EndFunction

Actor Function SpawnLivingLeviathan() global
    Return SpawnLivingBody(0x148, 0x838, 36.0)
EndFunction

Actor Function SpawnLivingCeratotitan() global
    Return SpawnLivingBody(0x149, 0x840, 18.0)
EndFunction

Actor Function SpawnLivingHornScythe() global
    Return SpawnLivingBody(0x14B, 0x850, 18.0)
EndFunction

Actor Function SpawnLivingManta() global
    Return SpawnLivingBody(0x14C, 0x855, 24.0)
EndFunction

Actor Function SpawnLivingMantaScout() global
    Return SpawnLivingBody(0x14D, 0x85B, 24.0)
EndFunction

Actor Function SpawnLivingMantaGuardian() global
    Return SpawnLivingBody(0x14E, 0x860, 30.0)
EndFunction

Actor Function SpawnLivingMantaRift() global
    Return SpawnLivingBody(0x14F, 0x868, 30.0)
EndFunction

Actor Function SpawnLivingHornRam() global
    Return SpawnLivingBody(0x14A, 0x848, 18.0)
EndFunction

Actor Function SpawnLivingBody(int templateID, int actorID, float clearance) global
    Form preset = Game.GetFormFromFile(templateID, "MadScience_Biometal.esm")
    If !preset
        Return None
    EndIf
    SpaceshipReference ship = SpawnAt(preset, 70.0, true)
    ; ResetHomeShip can rebuild the reference after PlaceShipAtMe first reports landed.
    If !ship
        Return None
    EndIf
    Utility.Wait(6.0)
    int attempts = 0
    int stable = 0
    While attempts < 80 && stable < 8
        Utility.Wait(0.25)
        SpaceshipReference home = Game.GetPlayerHomeSpaceShip()
        If home && home == ship && home.Is3DLoaded() && home.IsLanded() && !home.IsDisabled()
            stable += 1
        Else
            stable = 0
            If home && (home.GetBaseObject() == preset || home.GetLeveledSpaceshipBase() == preset)
                ship = home
            EndIf
        EndIf
        attempts += 1
    EndWhile
    If stable < 8
        Return None
    EndIf
    Return BindCreature(ship, actorID, clearance)
EndFunction

; Commands 2 launch, 3 recall, 4 stow, 5 cockpit, 6/7 cabin perches.
bool Function KittenMode(int command) global
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    Keyword species = Game.GetFormFromFile(0x800, "ArcaneConduit_LivingShips.esm") as Keyword
    If !ship || !species || command < 2 || command > 7
        Return false
    EndIf
    arc_livingshell body = ship.GetLinkedRef(species) as arc_livingshell
    If !body || !body.ActiveHull() || body.BoundShip() != ship || (command == 2 && ship.IsLanded())
        Return false
    EndIf
    arc_livingpilot.Pulse(body, command)
    Return true
EndFunction
