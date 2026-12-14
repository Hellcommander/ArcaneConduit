ScriptName arc_kittenremote_native Native Hidden
{Native side of the Kitten Remote, bound by MadScience.dll (ARC::RoboKitten). Kept apart from
arc_robokitten because a Native-flagged script cannot also hold implemented functions.}

; The button the player picked in Arc_MESG_KittenRemote (-1 = closed). The DLL turns it into a
; Companion.Kitten.Command; attack / distract targets come from the player's aim.
Function Choose(Int aiButton) Global Native
; Packed kitten (MadScience.dll keeps it in a file so it survives the Unity).
Function SavePacked(Int aiPlating, Int aiBlades, Int aiServos, Int aiOptics, Int aiCore) Global Native
Function ClearPacked() Global Native
; The kitten the brain knows that is nearest to the player (None if none).
Actor Function NearestKitten() Global Native
; The packed kitten's mark for a slot (1-4) from the DLL's file, and whether a packed kitten is on
; file at all. The file, not the player, holds them: the Unity wipes the player, and the item may come
; through the Quantum Entanglement Device or a transfer mod instead of the DLL.
Int Function GetPackedMark(Int aiSlot) Global Native
Bool Function IsPackedPending() Global Native
; Answer to arc_robokitten.CheckSeen: akBy detected the kitten. aiMode 0 = a hostile (mission spotted),
; 1 = a bystander (witness to a snatch).
Function ReportSeen(Actor akKitten, Actor akBy, Int aiMode) Global Native
; arc_robokitten.Disarm knocked a weapon loose: the DLL sends the kitten to carry it to the player.
Function ReportDisarm(Actor akKitten, ObjectReference akWeapon) Global Native
; Growth of the packed kitten (after SavePacked): experience and bond. GetPackedMark(5) / (6) read them back.
Function SavePackedGrowth(Int aiXP, Int aiBond) Global Native
; Rename (command wheel text box): the kitten's name, kept by the DLL in a prefs file and re-applied every session.
Function Rename(String asName) Global Native
; Free spots (creature furniture): is this spot held by a kitten other than akAsker?
Bool Function IsSpotTaken(ObjectReference akSpot, Actor akAsker) Global Native
; Answer to arc_robokitten.FindSpot: the free spot picked (None = none), aiKind 1 sleep 2 ambush 3 ledge 4 graze.
Function ReportSpot(Actor akKitten, ObjectReference akSpot, Int aiKind) Global Native
; Answer to arc_robokitten.UseSpot: did the kitten settle into it.
Function ReportSpotUse(Actor akKitten, ObjectReference akSpot, Bool abOk) Global Native
; Dock panel (OSF UI view arendeth.robokitten/dock). DockKitten: the kitten the panel shows (a docked one nearest
; the player, else the nearest). DockOf: the dock that kitten was sent to (None when it is not docked).
; DockStatus: "state|reserve|rate|stored|storedMax|hull|hullMax|tailKind|name" ("" = no kitten); state 0 away,
; 1 walking to the dock, 2 charging on the pad, 3 on the pad and full, 4 wreck.
Actor Function DockKitten() Global Native
ObjectReference Function DockOf(Actor akKitten) Global Native
String Function DockStatus() Global Native
; Test entries for the ModBot scenarios kitten_voice / kitten_tail_ready. TestVoice: the nearest kitten plays voice
; 1 talk, 2 meow, 3 chirp, 4 trill, 5 purr, 6 hiss, 7 growl, 8 yowl, 9 yelp (face clip and its sound), whatever the
; mute rules say. TestTailReady: it raises its tail into the ready arch for afSeconds.
Function TestVoice(Int aiVoice) Global Native
Function TestTailReady(Float afSeconds) Global Native
; Equipment (arc_kittengear.psc, 2026-12-11). FormByEditorID: any form by EditorID (vanilla mods are named, the gear
; records get whatever ids are free). GearBegin / GearAdd (a fitted object mod) / GearAddEffect (a Mod Assembly effect
; id "<OMOD EditorID>#<index>") / GearAddHull sum what the kit gives the kitten, WEAKENED (KittenGear/mods.txt);
; GearGet reads a total (0 hull, 1 armor, 2 energy, 3 EM, 4 speed, 5 carry, 6 claw, 7 claw rate, 8 bleed/s,
; 9 elemental, 10 unaware, 11 noise, 12 dock charging, 13 self-repair, 14 silent pads, 15 stored charge cap);
; GearCommit hands the totals to the brain for that kitten. GearModText / GearTotalText: what one mod / the whole kit
; gives on the kitten, as text. The dock's choices: GearFamilyCount / GearFamilyName / GearOptionCount /
; GearOptionField (0 EditorID, 1 name, 2 level, 3 research project EditorID, 4 cost, 5 item bone; family -1 = the
; item) and the cost rows GearCostCount / GearCostForm / GearCostAmount / GearCostName.
Form Function FormByEditorID(String asEditorID) Global Native
Function GearBegin() Global Native
Function GearAdd(Form akMod) Global Native
Function GearAddEffect(String asEffect) Global Native
Function GearAddHull(Float afAmount) Global Native
Float Function GearGet(Int aiStat) Global Native
Function GearCommit(Actor akKitten) Global Native
String Function GearModText(Form akMod) Global Native
String Function GearTotalText() Global Native
Int Function GearFamilyCount(Int aiSlot) Global Native
String Function GearFamilyName(Int aiSlot, Int aiFamily) Global Native
Int Function GearOptionCount(Int aiSlot, Int aiFamily) Global Native
String Function GearOptionField(Int aiSlot, Int aiFamily, Int aiIndex, Int aiField) Global Native
Int Function GearCostCount(Int aiSlot, Int aiFamily, Int aiIndex) Global Native
Form Function GearCostForm(Int aiSlot, Int aiFamily, Int aiIndex, Int aiK) Global Native
Int Function GearCostAmount(Int aiSlot, Int aiFamily, Int aiIndex, Int aiK) Global Native
String Function GearCostName(Int aiSlot, Int aiFamily, Int aiIndex, Int aiK) Global Native
