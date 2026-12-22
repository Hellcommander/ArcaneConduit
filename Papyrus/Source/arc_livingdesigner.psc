Scriptname arc_livingdesigner Native Hidden
; Packed effects followed by triples of art, root and signed part slot (negative for weapons).
; One float means pending. Completed groups return index/XYZ tuples.
float[] Function GroupStep(ObjectReference shell, Actor body, string species, int[] ids, float[] samples, bool poll) Global Native
Function PassengerChanged(Actor who, bool joined) Global Native
int[] Function PassengerArrivals() Global Native
; Compatibility with the single-rider script.
float[] Function RiderStep(ObjectReference shell, Actor body, string species, float[] samples, Actor mover, bool poll) Global Native
float[] Function DeckStep(ObjectReference shell, Actor body, string species, float[] samples, int mode) Global Native
int[] Function CabinActors(ObjectReference anchor, bool deck) Global Native
ObjectReference[] Function CabinFixtures(Cell cabin) Global Native
string Function Catalogue(ObjectReference ship) Global Native
string Function PartLabel(ObjectReference part) Global Native
bool Function Purchase(ObjectReference ship, string previous, string proposed) Global Native
; Restore active traits and operating costs without charging for installation.
bool Function SyncPlan(ObjectReference ship, string encoded) Global Native
Function RegisterGun(ObjectReference ship, ObjectReference mount, ObjectReference barrel, int slot) Global Native
; Positive means legacy direct damage. -2 means a projectile now owns impact.
float Function FireGroup(ObjectReference ship, Weapon gun, int groupIndex, Actor victim) Global Native
int[] Function Inspect(string plan) Global Native
; Version followed by sorted pairs of ship AVIF or service key and amount in thousandths.
int[] Function Effects(string plan) Global Native
int[] Function ActiveEffects(ObjectReference ship, string plan) Global Native
; 0 destroyed, negative for an intact but unsupported child, positive for functioning grafts.
int[] Function GraftHealth(ObjectReference ship, string plan) Global Native
Function SetStructure(ObjectReference ship, string species, float ambientGravity) Global Native
float Function TraitStrength(ObjectReference ship, int kind) Global Native
int Function GraftPulse(ObjectReference ship, string plan, float surfaceLoss, bool repair) Global Native
bool Function AttachGraft(ObjectReference owner, ObjectReference host, ObjectReference piece, string plan, int index) Global Native

int Function Trait(ObjectReference ship, int kind) Global
    int bits = arc_dynav.GetBase(ship, "Arc_DAV_LivingDesign") as int
    While kind > 1
        bits = bits / 4
        kind -= 1
    EndWhile
    Return bits % 4
EndFunction

string Function Preset(int choice) Global
    If choice == 1
        Return "1,0,2,0,0,0,0,0,0,0,100,1,0,0,0,2,1,0,0,0,0,0,0,100,1,0,0,0,4,4,0,0,0,0,0,0,50,1,0,0,0"
    ElseIf choice == 2
        Return "1,0,1,2,0,0,0,0,0,0,100,1,0,0,0,3,5,0,0,0,0,0,0,100,1,0,0,0,5,3,0,0,0,0,0,0,100,1,0,0,0"
    EndIf
    Return ""
EndFunction
