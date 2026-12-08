Scriptname arc_shipterminal extends ObjectReference
; A full-size ship hull in the test hall's ship yard, used as the ship picker.
; Activate it: the player goes through the hall's landing-world pad (a load
; door; scripts cannot move the player out of the hall any other way), and
; once outside that ship is landed 70 m ahead, made the home ship and ready
; to board (arc_shipfield.Spawn). Placed by ArcaneConduit/tools/build_test_cell.py.
;
; ShipID: object ID of the ship GBFM in MadScience_Biometal.esm (a small
; master ArcaneConduit.esm cannot name as a master, so it is looked up here).
; PadID: object ID of the hall pad door in ArcaneConduit.esm.
; The ref is persistent, so this script keeps running after the hall unloads.

Int Property ShipID Auto
Int Property PadID Auto

bool busy = false

Event OnActivate(ObjectReference akActionRef)
	Actor player = Game.GetPlayer()
	if akActionRef != player || busy
		return
	endif
	Form ship = Game.GetFormFromFile(ShipID, "MadScience_Biometal.esm")
	ObjectReference pad = Game.GetFormFromFile(PadID, "ArcaneConduit.esm") as ObjectReference
	if ship == None
		Debug.Notification("This ship needs MadScience_Biometal.esm.")
		return
	endif
	if pad == None
		Debug.Notification("The ship field pad is missing.")
		return
	endif
	busy = true
	Debug.Notification("Landing this ship on the ship field...")
	pad.Activate(player)
	; wait for the exterior (Utility.Wait does not count loading screens)
	int tries = 0
	while player.IsInInterior() && tries < 120
		Utility.Wait(1.0)
		tries += 1
	endwhile
	if player.IsInInterior()
		Debug.Notification("Did not reach the ship field.")
		busy = false
		return
	endif
	Utility.Wait(3.0)
	SpaceshipReference landed = arc_shipfield.Spawn(ship)
	if landed
		Debug.Notification("Your ship has landed ahead of you. Board it to fly.")
	else
		Debug.Notification("The ship could not land here.")
	endif
	busy = false
EndEvent
