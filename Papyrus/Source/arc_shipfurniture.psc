ScriptName arc_shipfurniture extends ObjectReference
{Usable furniture inside a biometal hull (ship_usables.py FURN records).

The hulls' hollows have no navmesh, so when the player gets up the engine can
put them on the nearest navmesh instead: in the test yard that is the arena,
55 m away (user, 2026-12-05: "it also moved the player after"). After the
engine's own exit placement this puts the player back on their feet in front
of the prop. Our props face their local -y; StandOff is how far from the
reference's origin that front standing spot is (set per record).}

Float Property StandOff = 0.9 Auto Const
{metres from the origin, along the prop's front (local -y)}

Event OnExitFurniture(ObjectReference akActionRef)
	Actor player = Game.GetPlayer()
	If akActionRef != player
		Return
	EndIf
	Utility.Wait(0.2)
	; heading a (degrees): local +y points along (sin a, cos a), so the front (-y) is the opposite
	Float a = GetAngleZ()
	Float dx = -Math.Sin(a) * StandOff
	Float dy = -Math.Cos(a) * StandOff
	player.MoveTo(Self, dx, dy, 0.15, True)
EndEvent
