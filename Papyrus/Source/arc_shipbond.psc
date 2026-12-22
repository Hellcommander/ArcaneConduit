Scriptname arc_shipbond Native Hidden

; 0 reads vessel essence, 1 spends 250 and returns the old balance, 2 reverses a failed transfer.
; Negative results mean unavailable (-1), Lockdown (-2) or debit refused (-3).
float Function RiftEssence(ObjectReference ship, int action = 0, float before = 0.0) Global Native

; Hunger, stamina, hull, trust, level, experience, instability and hit reaction.
; Action 4 returns only paid surface bite damage, or an empty array on failure.
float[] Function StateOf(ObjectReference ship, int action = 0) Global Native

float Function SurfaceBite(SpaceshipReference ship) Global
    float[] hit = StateOf(ship, 4)
    If hit && hit.Length == 1
        Return hit[0]
    EndIf
    Return 0.0
EndFunction

Spell Function Power() Global
    Return Game.GetFormFromFile(0x86E, "ArcaneConduit_LivingShips.esm") as Spell
EndFunction

Function Learn(SpaceshipReference ship) Global
    If !ship || ship != Game.GetPlayerHomeSpaceShip()
        Return
    EndIf
    Actor pilot = Game.GetPlayer()
    Spell bondSpell = Power()
    If bondSpell && !pilot.HasSpell(bondSpell)
        pilot.AddSpell(bondSpell, true)
        If !pilot.GetEquippedSpell(0)
            pilot.EquipSpell(bondSpell, 0)
        EndIf
        Debug.Notification("Living Ship Bond learned. Use the power to call your ship.")
    EndIf
EndFunction

Function Open() Global
    Actor player = Game.GetPlayer()
    float pitch = player.GetAngleX()
    If pitch > 180.0
        pitch -= 360.0
    EndIf
    If pitch >= 65.0
        arc_anchorageguide guide = arc_anchorageguide.Current()
        SpaceshipReference home = Game.GetPlayerHomeSpaceShip()
        If guide && home && arc_shipgrowth.IsLiving(home)
            guide.Open(true)
            Return
        EndIf
    EndIf
    If pitch <= -65.0
        arc_unityegg.Menu()
        Return
    EndIf
    SpaceshipReference ship = Game.GetPlayerHomeSpaceShip()
    Keyword link = arc_shipgrowth.OwnerKey()
    If ship && link && !ship.IsDead()
        arc_shipgrowth manager = ship.GetLinkedRef(link) as arc_shipgrowth
        If !manager && arc_shipgrowth.IsLiving(ship)
            arc_shipgrowth.Ensure(ship)
            manager = ship.GetLinkedRef(link) as arc_shipgrowth
        EndIf
        If manager
            manager.OpenBond()
            Return
        EndIf
    EndIf
    Debug.Notification("No living home ship answers.")
EndFunction

string Function Mood(float[] vitals) Global
    If !vitals || vitals.Length < 8
        Return "Quiet"
    ElseIf vitals[2] < 0.30 || vitals[7] > 0.12
        Return "Hurt"
    ElseIf vitals[6] > 0.8
        Return "Agitated"
    ElseIf vitals[1] < 0.20
        Return "Exhausted"
    ElseIf vitals[0] > 0.75
        Return "Hungry"
    EndIf
    Return "Calm"
EndFunction

int Function Percent(float fraction) Global
    Return (fraction * 100.0 + 0.5) as int
EndFunction

bool Function Spend(SpaceshipReference ship) Global
    float[] after = StateOf(ship, 1)
    Return after && after.Length == 8
EndFunction

; Only use real inventory. Death loot, including rolled harvest materials,
; must never be synthesized from a race or a leveled list a second time.
int[] Function SalvageForms(Actor remains) Global Native
int Function SalvageCount(int count, float weight, float free) Global Native

bool Function Edible(Actor body, Actor remains) Global
    If !remains || remains == body || remains == Game.GetPlayer() || !remains.IsDead() || remains.IsDeleted() || remains.IsDisabled() || !remains.Is3DLoaded()
        Return false
    EndIf
    If remains.GetWorldSpace() != body.GetWorldSpace() || remains.GetDistance(body) > 20.0 || remains.IsChild() || remains.IsPlayerTeammate() || remains.IsEssential() || remains.IsQuestItem() || remains.HasOwner()
        Return false
    EndIf
    ActorBase base = remains.GetLeveledActorBase()
    If !base || base.IsProtected() || base.IsUnique()
        Return false
    EndIf
    bool organic = remains.HasKeyword(Game.GetFormFromFile(0x1469CF, "Starfield.esm") as Keyword) || remains.HasKeyword(Game.GetFormFromFile(0x25E194, "Starfield.esm") as Keyword)
    Return (organic || remains.HasKeyword(Game.GetFormFromFile(0x2702C9, "Starfield.esm") as Keyword)) && body.HasDetectionLOS(remains)
EndFunction

Actor Function NearbyMeal(Actor body, int keywordID, Actor skip) Global
    ObjectReference[] nearby = body.FindAllReferencesWithKeyword(Game.GetFormFromFile(keywordID, "Starfield.esm") as Keyword, 20.0)
    int i = 0
    While nearby && i < nearby.Length && i < 32
        Actor candidate = nearby[i] as Actor
        If candidate != skip && Edible(body, candidate)
            Return candidate
        EndIf
        i += 1
    EndWhile
    Return None
EndFunction

bool Function Consume(Actor body, SpaceshipReference ship, Actor remains) Global
    If !ship || ship != Game.GetPlayerHomeSpaceShip() || body.IsInSpace() || !Edible(body, remains)
        Return false
    EndIf
    bool robot = remains.HasKeyword(Game.GetFormFromFile(0x2702C9, "Starfield.esm") as Keyword)
    ; Ask the engine to populate any lazy inventory before taking the snapshot.
    int[] ids
    If remains.GetItemCount() > 0
        ids = SalvageForms(remains)
    EndIf
    int i = 0
    int stored = 0
    int dropped = 0
    arc_livingpilot.Pulse(body, 1)
    While ids && i < ids.Length && remains.IsDead() && !remains.IsDisabled() && ship == Game.GetPlayerHomeSpaceShip()
        Form item = Game.GetForm(ids[i])
        If item
            int count = remains.GetItemCount(item)
            float free = ship.GetShipMaxCargoWeight() - ship.GetWeightInContainer()
            float weight = item.GetWeight()
            int fit = SalvageCount(count, weight, free)
            If fit > 0
                remains.RemoveItem(item, fit, true, ship)
            EndIf
            int left = remains.GetItemCount(item)
            stored += count - left
            If left > 0
                remains.DropObject(item, left)
                dropped += left - remains.GetItemCount(item)
            EndIf
        EndIf
        i += 1
    EndWhile
    ; Never hide a quest item, a failed drop, or delayed death loot.
    If remains.GetItemCount() > 0 || !Edible(body, remains) || ship != Game.GetPlayerHomeSpaceShip()
        Return false
    EndIf
    remains.Disable(false)
    If !remains.IsDisabled()
        Return false
    EndIf
    If robot
        arc_dynav.Restore(ship, "Arc_DAV_ShipPower", 40.0)
        arc_dynav.Restore(ship, "Arc_DAV_LivingShipBoost", 10.0)
    Else
        arc_dynav.Restore(ship, "Arc_DAV_ShipPower", 15.0)
        arc_dynav.Restore(ship, "Arc_DAV_LivingShipBoost", 25.0)
        arc_dynav.Restore(ship, "Arc_DAV_Biomass", 10.0)
    EndIf
    StateOf(ship, 3)
    Debug.Notification("Living ship fed. Cargo +" + stored + ", spat out " + dropped + ".")
    Return true
EndFunction

bool Function Threat(Actor other, bool wildlifeOnly) Global
    Actor pilot = Game.GetPlayer()
    If !other || other == pilot || other.IsDead() || other.IsDisabled() || !other.Is3DLoaded() || other.IsPlayerTeammate() || other.IsChild() || other.IsEssential() || other.IsGhost() || !other.IsHostileToActor(pilot)
        Return false
    EndIf
    If wildlifeOnly
        Return other.HasKeyword(Game.GetFormFromFile(0x1469CF, "Starfield.esm") as Keyword) && !other.HasKeyword(Game.GetFormFromFile(0x25E194, "Starfield.esm") as Keyword)
    EndIf
    Return other.GetCombatTarget() == pilot || (pilot.IsInCombat() && pilot.GetCombatTarget() == other)
EndFunction

bool Function InFiringArc(Actor animal, Actor candidate) Global
    Return candidate && candidate != animal && candidate.GetWorldSpace() == animal.GetWorldSpace() && Threat(candidate, false) && animal.GetDistance(candidate) <= 90.0 && Math.Abs(animal.GetHeadingAngle(candidate)) <= 25.0 && animal.HasDetectionLOS(candidate)
EndFunction

Actor Function SurfaceTarget(Actor animal) Global
    Actor candidate = Game.GetPlayer().GetCombatTarget()
    If InFiringArc(animal, candidate)
        Return candidate
    EndIf
    candidate = ScanArc(animal, 0x1469CF)
    If !candidate
        candidate = ScanArc(animal, 0x13794)
    EndIf
    If !candidate
        candidate = ScanArc(animal, 0x2702C9)
    EndIf
    Return candidate
EndFunction

Actor Function ScanArc(Actor animal, int keywordID) Global
    ObjectReference[] nearby = animal.FindAllReferencesWithKeyword(Game.GetFormFromFile(keywordID, "Starfield.esm") as Keyword, 90.0)
    int i = 0
    While nearby && i < nearby.Length && i < 32
        Actor candidate = nearby[i] as Actor
        If InFiringArc(animal, candidate)
            Return candidate
        EndIf
        i += 1
    EndWhile
    Return None
EndFunction

Actor Function FindThreat(Actor animal, bool hunt) Global
    Actor candidate = Game.GetPlayer().GetCombatTarget()
    If Threat(candidate, hunt) && candidate != animal && candidate.GetDistance(animal) <= 65.0
        Return candidate
    EndIf
    int keywordID = 0x13794
    If hunt
        keywordID = 0x1469CF
    EndIf
    ObjectReference[] nearby = animal.FindAllReferencesWithKeyword(Game.GetFormFromFile(keywordID, "Starfield.esm") as Keyword, 60.0)
    int i = 0
    While nearby && i < nearby.Length && i < 32
        candidate = nearby[i] as Actor
        If candidate != animal && Threat(candidate, hunt)
            Return candidate
        EndIf
        i += 1
    EndWhile
    Return None
EndFunction

int Function MarkNearby(ObjectReference anchor, int keywordID) Global
    EffectShader sense = Game.GetFormFromFile(0x2C9404, "Starfield.esm") as EffectShader
    ObjectReference[] nearby = anchor.FindAllReferencesWithKeyword(Game.GetFormFromFile(keywordID, "Starfield.esm") as Keyword, 85.0)
    int count = 0
    int i = 0
    While sense && nearby && i < nearby.Length && i < 48 && count < 12
        ObjectReference target = nearby[i]
        If target && target != anchor && target != Game.GetPlayer() && target.Is3DLoaded() && !target.IsDisabled()
            sense.Play(target, 12.0)
            count += 1
        EndIf
        i += 1
    EndWhile
    Return count
EndFunction
