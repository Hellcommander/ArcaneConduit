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
    If !vessel || !vessel.IsLanded() || !vessel.Is3DLoaded()
        Return None
    EndIf
    Form base = Game.GetFormFromFile(0x804, "ArcaneConduit_LivingShips.esm")
    Keyword species = Game.GetFormFromFile(0x800, "ArcaneConduit_LivingShips.esm") as Keyword
    If !base || !species
        Return None
    EndIf
    arc_livingshell existing = vessel.GetLinkedRef(species) as arc_livingshell
    If existing && !existing.IsDeleted() && !existing.IsDead()
        Return existing
    EndIf
    If vessel.GetDistance(Game.GetPlayer()) < 18.0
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
    Form hunter = Game.GetFormFromFile(0x141, "MadScience_Biometal.esm")
    If !hunter
        Return None
    EndIf
    SpaceshipReference ship = SpawnAt(hunter, 70.0, true)
    int attempts = 0
    While ship && attempts < 60 && (!ship.Is3DLoaded() || !ship.IsLanded())
        Utility.Wait(0.25)
        attempts += 1
    EndWhile
    Return BindShark(ship)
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
