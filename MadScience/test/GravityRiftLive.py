"""Generate a temporary ModBot test copy only. No deployment and no edits to production scripts."""
from pathlib import Path

root = Path(__file__).resolve().parents[3]
src = (root / "ArcaneConduit/Papyrus/Source/arc_anchorageguide.psc").read_text(encoding="utf8")
out = root / "Build/RiftProof/arc_anchorageguide.psc"
out.parent.mkdir(parents=True, exist_ok=True)

def change(old, new):
    global src
    assert src.count(old) == 1, old
    src = src.replace(old, new)

change('bool decoded', '''SpaceshipReference auditShip
Actor[] auditCrew
bool autoAnswer
float debitFrom
float debitTo
float playerFrom
float playerTo
Location startingLocation
bool decoded''')
change('int pick = panel.Show()', '''int pick = 3
        If !autoAnswer
            pick = panel.Show()
        EndIf''')
change('If !confirm || confirm.Show() != 1','If !confirm || (!autoAnswer && confirm.Show() != 1)')
change('    float before = arc_shipbond.RiftEssence(ship, 1)', '''    playerFrom = arc_conduitbridge.GetEssence()
    float before = arc_shipbond.RiftEssence(ship, 1)
    debitTo = arc_shipbond.RiftEssence(ship)
    debitFrom = before
    playerTo = arc_conduitbridge.GetEssence()''')
src += """
string Function Audit(int op) Global
    arc_anchorageguide q = Current()
    If !q
        Return "missing guide installed=" + Game.IsPluginInstalled("ArcaneConduit_Anchorage.esm") + " form=" + Game.GetFormFromFile(0x800, "ArcaneConduit_Anchorage.esm")
    EndIf
    Return q.CheckRift(op)
EndFunction

string Function CheckRift(int op)
    Actor p = Game.GetPlayer()
    SQ_PlayerShipScript sq = arc_shipfield.PlayerShipQuest()
    If op == 0
        LC088_SpaceQuestScript setup = Game.GetFormFromFile(0x21e73c, "Starfield.esm") as LC088_SpaceQuestScript
        ObjectReference start = Game.GetFormFromFile(0x3e5e40, "Starfield.esm") as ObjectReference
        Form model = Game.GetFormFromFile(0x146, "MadScience_Biometal.esm")
        If !setup || !start || !model || !sq
            Return "missing setup " + setup + start + model + sq
        EndIf
        int rank = 0
        While rank < 4
            p.AddPerk(setup.Skill_Piloting)
            rank += 1
        EndWhile
        auditShip = start.PlaceShipAtMe(model, 4, false, true)
        If !auditShip
            Return "spawn failed"
        EndIf
        sq.AddPlayerOwnedShip(auditShip)
        sq.ResetPlayerShip(auditShip)
        sq.ResetHomeShip(auditShip)
        Return "spawn " + auditShip + " home " + Game.GetPlayerHomeSpaceShip()
    EndIf
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    If !ship && op != 5
        Return "no home " + auditShip
    EndIf
    If op == 1
        auditShip = ship
        startingLocation = ship.GetCurrentLocation()
        p.MoveTo(ship)
        sq.HandleShipTakeOff()
        Return "entered " + ship + " location " + startingLocation
    ElseIf op == 2
        If p.GetSpaceship() != ship && sq.PlayerShipPilotSeat.GetRef()
            Return "seat " + sq.PlayerShipPilotSeat.GetRef().Activate(p)
        EndIf
        Return "pilot " + p.GetSpaceship()
    ElseIf op == 3
        Actor first = sq.SQ_Crew.DebugCreateCrew(None,ship)
        Actor second = sq.SQ_Crew.DebugCreateCrew(None,ship)
        sq.LoadCrewInterior()
        Return "crew " + first + " and " + second
    ElseIf op == 4
        auditCrew = ship.GetAllCrewMembers()
        Return CrewProof()
    ElseIf op == 5
        int i = 0x25e186
        int ranks = 0
        While i <= 0x25e19e
            If i != 0x25e194 && p.HasPerk(Game.GetFormFromFile(i,"Starfield.esm") as Perk)
                ranks += 1
            EndIf
            i += 1
        EndWhile
        Return "Unity=" + Crossings(p) + " ranks=" + ranks + " NPC=" + p.HasPerk(Game.GetFormFromFile(0x12a089,"Starfield.esm") as Perk) + " faction=" + p.HasPerk(Game.GetFormFromFile(0x1d7053,"Starfield.esm") as Perk)
    ElseIf op == 6
        If ship != auditShip || AtHome() || Crossings(p) != 0
            Return "wrong initial state"
        EndIf
        autoAnswer = true
        Open()
        autoAnswer = false
        Return "ship=" + debitFrom + " -> " + debitTo + " debit=" + (debitFrom - debitTo) + " player=" + playerFrom + " -> " + playerTo
    ElseIf op == 7
        Return CrewProof()
    ElseIf op == 8
        ; Ships can retain GalaxyCell across travel. Compare the actual location
        ; to the authored system, independently of the guide's proximity test.
        Location destination = arc_kittenremote_native.FormByEditorID("Arc_Lctn_ChaosAnchorage") as Location
        Location current = ship.GetCurrentLocation()
        bool arrived = destination && startingLocation && current == destination && current != startingLocation
        Return "ship=" + ship + " location=" + current + " inside=" + AtHome() + " sameShip=" + (ship == auditShip) + " aboard=" + (p.GetCurrentShipRef() == ship || p.GetSpaceship() == ship) + " exact=" + arrived + " essence=" + arc_shipbond.RiftEssence(ship)
    ElseIf op == 9
        Return "ready=" + (ReadyShip(p) == ship) + " living=" + arc_shipgrowth.IsLiving(ship) + " space=" + ship.IsInSpace() + " landed=" + ship.IsLanded() + " docked=" + ship.IsDocked() + " fast=" + Game.IsFastTravelControlsEnabled() + " grav=" + Game.IsGravJumpControlsEnabled() + " combat=" + ship.IsInCombat() + " phase=" + arc_conduitbridge.GetAnchoragePhase()
    ElseIf op == 10
        Return "energyOK=" + (debitFrom >= 250.0 && debitFrom - debitTo == 250.0 && playerFrom == playerTo) + " player=" + arc_conduitbridge.GetEssence()
    EndIf
    Return "unknown"
EndFunction

string Function CrewProof()
    If !auditShip || !auditCrew || auditCrew.Length < 1
        Return "empty roster"
    EndIf
    Actor[] current = auditShip.GetAllCrewMembers()
    string result = ""
    int i = 0
    bool ok = current.Length == auditCrew.Length && auditShip == Game.GetPlayerHomeSpaceShip()
    While i < auditCrew.Length
        Actor a = auditCrew[i]
        bool assigned = a && current.Find(a) >= 0 && a.GetCrewAssignment() == auditShip
        bool aboard = a && !a.IsDead() && a.GetCurrentShipRef() == auditShip
        ok = ok && assigned && aboard
        result += " " + a + " assigned=" + assigned + " aboard=" + aboard
        i += 1
    EndWhile
    Return "crewOK=" + ok + " count=" + current.Length + result
EndFunction
"""
out.write_text(src, encoding='utf8')
