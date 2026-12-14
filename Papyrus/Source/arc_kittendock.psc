ScriptName arc_kittendock extends ObjectReference
{Kitten Dock (ArcaneConduit_RoboKitten.esm Arc_Acti_KittenDock): assembles, repairs and recalls a Robo-Kitten.}

; Design: ArcaneConduit/docs/ROBO_KITTEN.md. Built from the outpost menu (Crafting category).
; Assemble: 3 Caelumite (core), 4 Titanium + 2 Vanadium (frame), 6 Aluminum, 2 Zero Wire,
; 1 Isocentered Magnet; one kitten per dock. Repair: Titanium only, 1-4 by damage, 4 for a
; wreck (bleeding out or dead). The brain in MadScience.dll befriends the new kitten on sight.
; Forms come from GetForm / GetFormFromFile, so the record needs no script properties.

String Property PluginName = "ArcaneConduit_RoboKitten.esm" AutoReadOnly Hidden
Int Property NpcLocalID = 0x805 AutoReadOnly Hidden        ; Arc_NPC_RoboKitten
Int Property MenuLocalID = 0x809 AutoReadOnly Hidden       ; Arc_MESG_KittenDock
Int Property UpgradeMenuLocalID = 0x80B AutoReadOnly Hidden ; Arc_MESG_KittenUpgrade
Int Property RoboticsPerk = 0x002C5553 AutoReadOnly Hidden ; Skill_Robotics

Int Property Caelumite = 0x000788D6 AutoReadOnly Hidden    ; InorgUniqueCaelumite
Int Property Titanium = 0x0000556D AutoReadOnly Hidden     ; InorgRareTitanium
Int Property Vanadium = 0x0000558B AutoReadOnly Hidden     ; InorgRareVanadium
Int Property Aluminum = 0x0000557D AutoReadOnly Hidden     ; InorgCommonAluminum
Int Property ZeroWire = 0x00246B65 AutoReadOnly Hidden     ; Mfg_Tier01_ZeroWire
Int Property Magnet = 0x00246B77 AutoReadOnly Hidden       ; Mfg_Tier01_IsocenteredMagnet

Int Property WreckCost = 4 AutoReadOnly Hidden

Actor kKitten   ; the kitten this dock built (saved with the dock)

; Upgradable parts, Fallout 4 robot style (user, 2026-12-07: "so it can scale through the game"):
; marks live on the kitten itself (arc_robokitten.GetMark / SetMark), so a packed and redeployed
; kitten keeps them and any dock can upgrade it.

Event OnActivate(ObjectReference akActionRef)
    Actor player = Game.GetPlayer()
    If akActionRef != player
        Return
    EndIf
    ; A working kitten: the dock panel (OSF UI; charge, hull, repair). Its "Dock menu" button and every other
    ; case (no kitten yet, a wreck, no OSF UI) lead to the message-box menu.
    If HasKitten() && !kKitten.IsDead() && arc_robokitten_ui.OpenDock()
        Return
    EndIf
    ShowMenu()
EndEvent

Function ShowMenu()
    Actor player = Game.GetPlayer()
    Message menu = Game.GetFormFromFile(MenuLocalID, PluginName) as Message
    If !menu
        Debug.Notification("Kitten Dock: " + PluginName + " is not loaded.")
        Return
    EndIf
    Int choice = menu.Show()
    If choice == 0
        AssembleKitten(player)
    ElseIf choice == 1
        RepairKitten(player)
    ElseIf choice == 2
        RecallKitten()
    ElseIf choice == 3
        UpgradeMenu(player)
    ElseIf choice == 4
        PackKitten()
    EndIf
EndFunction

; This dock's kitten; a dock without one adopts the nearest kitten the brain knows (a deployed
; packed kitten, or one from another dock).
Bool Function HasKitten()
    If kKitten && !kKitten.IsDeleted() && !kKitten.IsDisabled()
        Return true
    EndIf
    kKitten = arc_kittenremote_native.NearestKitten()
    Return kKitten != None
EndFunction

; ---------------------------------------------------------------------------------------------
Function AssembleKitten(Actor akPlayer)
    If HasKitten() && !kKitten.IsDead()
        Debug.Notification("This dock already has a kitten. Repair or recall it instead.")
        Return
    EndIf
    ; Carrying a salvaged kitten core: rebuild that kitten (its parts, level, bond and memories) instead of a new one.
    Form core = arc_robokitten.CoreForm()
    If core && akPlayer.GetItemCount(core) > 0
        Actor rebuilt = arc_robokitten.RebuildFromCore(akPlayer, Self)
        If rebuilt
            kKitten = rebuilt
        EndIf
        Return
    EndIf
    String missing = ""
    missing += Need(akPlayer, Caelumite, 3, "Caelumite")
    missing += Need(akPlayer, Titanium, 4, "Titanium")
    missing += Need(akPlayer, Vanadium, 2, "Vanadium")
    missing += Need(akPlayer, Aluminum, 6, "Aluminum")
    missing += Need(akPlayer, ZeroWire, 2, "Zero Wire")
    missing += Need(akPlayer, Magnet, 1, "Isocentered Magnet")
    If missing != ""
        Debug.MessageBox("Not enough parts to assemble a Robo-Kitten. Missing:" + missing)
        Return
    EndIf
    ActorBase npc = Game.GetFormFromFile(NpcLocalID, PluginName) as ActorBase
    If !npc
        Debug.Notification("Kitten Dock: kitten record not found.")
        Return
    EndIf
    Take(akPlayer, Caelumite, 3)
    Take(akPlayer, Titanium, 4)
    Take(akPlayer, Vanadium, 2)
    Take(akPlayer, Aluminum, 6)
    Take(akPlayer, ZeroWire, 2)
    Take(akPlayer, Magnet, 1)
    kKitten = PlaceActorAtMe(npc, 4, None, true)
    Int i = 0
    While i < 5
        arc_robokitten.SetMark(kKitten, i, 1)
        i += 1
    EndWhile
    Debug.Notification("Robo-Kitten assembled. It boots up and comes to you.")
EndFunction

; " N more <name>" when short of a component, else "".
String Function Need(Actor akPlayer, Int aiFormID, Int aiCount, String asName)
    Form item = Game.GetForm(aiFormID)
    Int have = 0
    If item
        have = akPlayer.GetItemCount(item)
    EndIf
    If have >= aiCount
        Return ""
    EndIf
    Return "\n  " + (aiCount - have) + " more " + asName
EndFunction

Function Take(Actor akPlayer, Int aiFormID, Int aiCount)
    Form item = Game.GetForm(aiFormID)
    If item
        akPlayer.RemoveItem(item, aiCount, false, None)
    EndIf
EndFunction

; ---------------------------------------------------------------------------------------------
Function RepairKitten(Actor akPlayer)
    If !HasKitten()
        Debug.Notification("No kitten belongs to this dock yet.")
        Return
    EndIf
    arc_robokitten.Repair(akPlayer, kKitten, Self)
EndFunction

Function RecallKitten()
    If !HasKitten() || kKitten.IsDead()
        Debug.Notification("No working kitten to recall.")
        Return
    EndIf
    kKitten.MoveTo(Self, 0.0, 0.0, 0.0, true, false)
    Debug.Notification("Kitten recalled to the dock.")
EndFunction

; ---------------------------------------------------------------------------------------------
; Upgrades. Slots: 0 Plating, 1 Blades, 2 Servos, 3 Optics, 4 Core (= Arc_MESG_KittenUpgrade).
Function UpgradeMenu(Actor akPlayer)
    If !HasKitten() || kKitten.IsDead()
        Debug.Notification("Assemble or repair a kitten before upgrading it.")
        Return
    EndIf
    Message menu = Game.GetFormFromFile(UpgradeMenuLocalID, PluginName) as Message
    If !menu
        Return
    EndIf
    Int slot = menu.Show()
    If slot >= 0 && slot <= 4
        UpgradeSlot(akPlayer, slot)
    EndIf
EndFunction

Int Function MarkOf(Int aiSlot)
    Return arc_robokitten.GetMark(kKitten, aiSlot)
EndFunction

Function SetMarkOf(Int aiSlot, Int aiMark)
    arc_robokitten.SetMark(kKitten, aiSlot, aiMark)
EndFunction

String Function SlotName(Int aiSlot)
    If aiSlot == 0
        Return "Plating"
    ElseIf aiSlot == 1
        Return "Blades"
    ElseIf aiSlot == 2
        Return "Servos"
    ElseIf aiSlot == 3
        Return "Optics"
    EndIf
    Return "Core"
EndFunction

String Function MarkName(Int aiMark)
    If aiMark == 2
        Return "Mk II"
    ElseIf aiMark == 3
        Return "Mk III"
    ElseIf aiMark == 4
        Return "Mk IV"
    EndIf
    Return "Mk I"
EndFunction

; Costs, gates and the upgrade itself live in arc_robokitten (PartCost / UpgradePart), shared with the dock panel.
Function UpgradeSlot(Actor akPlayer, Int aiSlot)
    arc_robokitten.UpgradePart(akPlayer, kKitten, aiSlot)
EndFunction

; ---------------------------------------------------------------------------------------------
Function PackKitten()
    If !HasKitten() || kKitten.IsDead()
        Debug.Notification("No working kitten to pack. Repair it first.")
        Return
    EndIf
    If arc_robokitten.Pack(kKitten)
        kKitten = None
        Debug.Notification("Robo-Kitten packed into its travel shell.")
    EndIf
EndFunction
