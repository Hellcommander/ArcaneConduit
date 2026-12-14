ScriptName arc_robokitten
{Robo-Kitten actuators. Plain globals called from MadScience.dll (ARC::RoboKitten) through
DispatchStaticCall, the same split as arc_conduitcast: C++ decides, Papyrus executes engine
calls that have no mapped native. Starfield has no KeepOffsetFromActor, so following uses
PathToReference (a new request interrupts the previous one) and short darts use TranslateTo.}

; Make a freshly met kitten a companion: teammate (no favours, no XP share), essential so it
; powers down instead of dying (repair design), off the stealth meter so it does not give the
; player away while sneaking.
Function Befriend(Actor akKitten) Global
    If !akKitten
        Return
    EndIf
    akKitten.SetPlayerTeammate(true, false, false)
    ; Companion health: the race came from the spell's swarm rat (base 50), one punch dropped it. Base 150,
    ; plating upgrades add +45 per mark on top (ModValue). Only raised, never lowered.
    ActorValue hp = Game.GetHealthAV()
    If akKitten.GetBaseValue(hp) < 150.0
        akKitten.SetValue(hp, 150.0)
        akKitten.RestoreValue(hp, 100000.0)
    EndIf
    akKitten.SetEssential(true)
    akKitten.SetNotShowOnStealthMeter(true)
    ActorValue since = GrowthAV(8)
    If since && akKitten.GetValue(since) <= 0.0
        akKitten.SetValue(since, Utility.GetCurrentGameTime())   ; journal: days together
    EndIf
    ; FollowerState 8 = self-managed (the race carries it too): FollowerFixes.dll never teleports it; the brain
    ; has its own catch-up that knows when it is on a mission, riding or perched.
    ActorValue fs = Game.GetForm(0x00000344) as ActorValue
    If fs
        akKitten.SetValue(fs, 8.0)
    EndIf
    akKitten.EvaluatePackage(false)
EndFunction

; Walk / run to the player and stop within afRadius metres. Latent; a later request
; interrupts it, so repeated calls do not pile up.
Function FollowPlayer(Actor akKitten, Float afSpeed, Float afRadius) Global
    If !akKitten
        Return
    EndIf
    akKitten.PathToReference(Game.GetPlayer(), afSpeed, 1.0, afRadius, false)
EndFunction

; Own follow package on/off (2026-12-09). Arc_Pack_KittenFollowPlayer (the kitten's first AI package) runs only
; while Arc_AV_KittenFollowOn (0x82C) is 1: the brain turns it on to follow the player, off while it sends the kitten
; somewhere itself; the fallback package then keeps it standing.
Function SetFollow(Actor akKitten, Bool abOn) Global
    If !akKitten
        Return
    EndIf
    ActorValue av = Game.GetFormFromFile(0x82C, "ArcaneConduit_RoboKitten.esm") as ActorValue
    If !av
        Return
    EndIf
    Float v = 0.0
    If abOn
        v = 1.0
    EndIf
    If akKitten.GetValue(av) != v
        akKitten.SetValue(av, v)
        akKitten.EvaluatePackage(false)
    EndIf
    TracePackage(akKitten, "SetFollow " + abOn)
EndFunction

; Test aid: which AI package the kitten runs, its follow switch and distance to the player (Papyrus log).
; Bot aid (2026-12-12 pathing hunt): the same facts as TracePackage, returned so ModBot's call step records them
; (the Papyrus log is not flushed before a bot run quits).
String Function PackageInfo(Actor akKitten) Global
    If !akKitten
        Return "no kitten"
    EndIf
    ActorValue av = Game.GetFormFromFile(0x82C, "ArcaneConduit_RoboKitten.esm") as ActorValue
    ActorValue speed = Game.GetFormFromFile(0x2DA, "Starfield.esm") as ActorValue
    String out = "package " + akKitten.GetCurrentPackage() + " followOn " + akKitten.GetValue(av) + " teammate " + akKitten.IsPlayerTeammate() + " dist " + akKitten.GetDistance(Game.GetPlayer()) + " AI " + akKitten.IsAIEnabled() + " 3D " + akKitten.Is3DLoaded()
    If speed
        out += " speedmult " + akKitten.GetValue(speed)
    EndIf
    Return out
EndFunction

Function TracePackage(Actor akKitten, String asWhy) Global
    If !akKitten
        Return
    EndIf
    ActorValue av = Game.GetFormFromFile(0x82C, "ArcaneConduit_RoboKitten.esm") as ActorValue
    Debug.Trace("arc_robokitten.TracePackage " + asWhy + ": " + akKitten + " package " + akKitten.GetCurrentPackage() +         " followOn " + akKitten.GetValue(av) + " teammate " + akKitten.IsPlayerTeammate() + " dist " + akKitten.GetDistance(Game.GetPlayer()) +         " AI " + akKitten.IsAIEnabled())
EndFunction

; ---------------------------------------------------------------------------------------------
; Tail pieces (2026-12-09, ROBO_KITTEN.md "Tail weapon armor"): 0 bare, 1 blade, 2 laser, 3 flamer, 4 siphon.
; Fitted from the command wheel's TAIL branch. A piece is paid for once (player's resources), then the kitten keeps
; it and swaps for free. State lives in dynamic actor values (sidecar), not plugin records:
; Arc_DAV_KittenTailKind (fitted) and Arc_DAV_KittenTailOwned (bit mask 1 blade, 2 laser, 4 flamer, 8 siphon).
; The brain (MadScience) reads them: laser/flamer fire only on the player's "Tail shot" order.
String Function TailName(Int aiKind) Global
    If aiKind == 1
        Return "blade tail"
    ElseIf aiKind == 2
        Return "laser tail"
    ElseIf aiKind == 3
        Return "flamer tail"
    ElseIf aiKind == 4
        Return "siphon tail"
    EndIf
    Return "bare tail"
EndFunction

Int Function TailBit(Int aiKind) Global
    If aiKind == 1
        Return 1
    ElseIf aiKind == 2
        Return 2
    ElseIf aiKind == 3
        Return 4
    ElseIf aiKind == 4
        Return 8
    EndIf
    Return 0
EndFunction

; Cost of a piece: up to 3 (form, count, name) entries; unused entries have form 0.
Function TailCost(Int aiKind, Int[] ids, Int[] counts, String[] names) Global
    If aiKind == 1          ; blade: a hard edge over the stock stab
        ids[0] = 0x0000556D
        counts[0] = 3
        names[0] = "Titanium"
        ids[1] = 0x0000556B
        counts[1] = 2
        names[1] = "Tungsten"
    ElseIf aiKind == 2      ; laser: emitter, coil and the wiring through the tail
        ids[0] = 0x0000557D
        counts[0] = 4
        names[0] = "Aluminum"
        ids[1] = 0x00246B65
        counts[1] = 2
        names[1] = "Zero Wire"
        ids[2] = 0x00246B77
        counts[2] = 1
        names[2] = "Isocentered Magnet"
    ElseIf aiKind == 3      ; flamer: nozzle and a heat-proof tip
        ids[0] = 0x0000556D
        counts[0] = 2
        names[0] = "Titanium"
        ids[1] = 0x0000557D
        counts[1] = 3
        names[1] = "Aluminum"
        ids[2] = 0x0000556B
        counts[2] = 2
        names[2] = "Tungsten"
    ElseIf aiKind == 4      ; siphon: a draining probe, coils to pull power back up the tail
        ids[0] = 0x0000557D
        counts[0] = 3
        names[0] = "Aluminum"
        ids[1] = 0x00246B65
        counts[1] = 2
        names[1] = "Zero Wire"
        ids[2] = 0x00246B77
        counts[2] = 2
        names[2] = "Isocentered Magnet"
    EndIf
EndFunction

Function FitTail(Actor akPlayer, Actor akKitten, Int aiKind) Global
    If !akPlayer || !akKitten || akKitten.IsDead() || aiKind < 0 || aiKind > 4
        Return
    EndIf
    Int owned = arc_dynav.Get(akKitten, "Arc_DAV_KittenTailOwned") as Int
    Int bit = TailBit(aiKind)
    If bit > 0 && (owned / bit) % 2 == 0     ; not owned yet (no bitwise ops in Starfield Papyrus)
        Int[] ids = new Int[3]
        Int[] counts = new Int[3]
        String[] names = new String[3]
        TailCost(aiKind, ids, counts, names)
        String missing = ""
        Int i = 0
        While i < 3
            If ids[i] != 0
                Form item = Game.GetForm(ids[i])
                Int have = 0
                If item
                    have = akPlayer.GetItemCount(item)
                EndIf
                If have < counts[i]
                    missing += " " + (counts[i] - have) + " " + names[i] + ","
                EndIf
            EndIf
            i += 1
        EndWhile
        If missing != ""
            Debug.Notification("Kitten " + TailName(aiKind) + " needs" + missing + " more.")
            Return
        EndIf
        i = 0
        While i < 3
            If ids[i] != 0
                akPlayer.RemoveItem(Game.GetForm(ids[i]), counts[i], true, None)
            EndIf
            i += 1
        EndWhile
        arc_dynav.Set(akKitten, "Arc_DAV_KittenTailOwned", (owned + bit) as Float)
    EndIf
    arc_dynav.Set(akKitten, "Arc_DAV_KittenTailKind", aiKind as Float)
    Debug.Notification("Kitten: " + TailName(aiKind) + " fitted.")
EndFunction

; Fight this target (preferred target).
Function Attack(Actor akKitten, Actor akTarget) Global
    If !akKitten || !akTarget || akTarget.IsDead()
        Return
    EndIf
    akKitten.StartCombat(akTarget, true)
EndFunction

; The taunt: make a foe go for the kitten instead of the player.
Function Taunt(Actor akFoe, Actor akKitten) Global
    If !akFoe || !akKitten || akFoe.IsDead()
        Return
    EndIf
    akFoe.StartCombat(akKitten, true)
EndFunction

; Break off: stop fighting (withdraw phase of hit-and-run, retreat, commands).
; Hold order (the DLL): restrained in place while holding, so the default package list does not walk it about.
Function HoldPlace(Actor akKitten, Bool abHold) Global
    If !akKitten
        Return
    EndIf
    akKitten.SetRestrained(abHold)
    If !abHold
        akKitten.EvaluatePackage(false)
    EndIf
EndFunction

; Self-repair step (the DLL calls it every 0.25 s while the kitten hides at low health): restore health points.
Function SelfRepairHeal(Actor akKitten, Float afAmount) Global
    If akKitten && !akKitten.IsDead() && afAmount > 0.0
        akKitten.RestoreValue(Game.GetHealthAV(), afAmount)
    EndIf
EndFunction

; Bot entry: drop the nearest kitten to a share of its full health (0.15 = 15 %) without downing it.
Bool Function TestHurt(Float afShare) Global
    Actor k = arc_kittenremote_native.NearestKitten()
    If !k
        Return false
    EndIf
    ActorValue hp = Game.GetHealthAV()
    Float target = k.GetBaseValue(hp) * afShare
    Float now = k.GetValue(hp)
    If now > target
        k.DamageValue(hp, now - target)
    EndIf
    Return true
EndFunction

Function Calm(Actor akKitten) Global
    If !akKitten
        Return
    EndIf
    akKitten.StopCombat()
EndFunction

; A short dart or leap to a point (metres, world). afSpeed in units/s like DashCaster.
Function Dart(Actor akKitten, Float afX, Float afY, Float afZ, Float afSpeed) Global
    If !akKitten || afSpeed <= 0.0
        Return
    EndIf
    akKitten.TranslateTo(afX, afY, afZ, akKitten.GetAngleX(), akKitten.GetAngleY(), akKitten.GetAngleZ(), afSpeed, 0.0)
EndFunction

; The Kitten Remote was used (the DLL saw the equip). Using an aid item consumes it, so give it back
; silently first, then show the silent command menu and hand the pick to the DLL.
Function ShowRemote(Form akMenuForm, Form akRemote) Global
    Message akMenu = akMenuForm as Message
    If !akMenu
        Return
    EndIf
    Actor player = Game.GetPlayer()
    If akRemote && player.GetItemCount(akRemote) < 1
        player.AddItem(akRemote, 1, true)
    EndIf
    Int button = akMenu.Show()
    arc_kittenremote_native.Choose(button)
EndFunction

; Each kitten comes with a remote: hand one over (silently) if the player has none.
Function GiveRemote(Form akRemote) Global
    If !akRemote
        Return
    EndIf
    Actor player = Game.GetPlayer()
    If player.GetItemCount(akRemote) < 1
        player.AddItem(akRemote, 1, true)
    EndIf
EndFunction

; Hit reaction (called on every hit, at most once per 0.9 s): set the graph's stagger inputs, then play
; vanilla ActionStaggerStart, which runs the kitten's stagger_f/b/l/r clip. afDirection 0..1 = where the
; hit came from relative to its facing (0 front, clockwise); afMagnitude small = a flinch.
Function HitReact(Actor akKitten, Form akStaggerAction, Float afDirection, Float afMagnitude) Global
    Action stagger = akStaggerAction as Action
    If !akKitten || !stagger || akKitten.IsDead()
        Return
    EndIf
    akKitten.SetAnimationVariableFloat("staggerDirection", afDirection)
    akKitten.SetAnimationVariableFloat("staggerMagnitude", afMagnitude)
    akKitten.PlayIdleAction(stagger, None)
EndFunction

; ---------------------------------------------------------------------------------------------
; Part marks (upgrades). Slot 0 Plating, 1 Blades, 2 Servos, 3 Optics, 4 Core; mark 1-4.
; Stored as actor values Arc_AV_KittenMk* (ArcaneConduit_RoboKitten.esm 0x80C-0x810): on a kitten
; = its parts, on the player = the packed kitten's parts (0 = nothing packed).

ActorValue Function MarkAV(Int aiSlot) Global
    Return Game.GetFormFromFile(0x80C + aiSlot, "ArcaneConduit_RoboKitten.esm") as ActorValue
EndFunction

Int Function GetMark(Actor akActor, Int aiSlot) Global
    ActorValue av = MarkAV(aiSlot)
    If !akActor || !av
        Return 1
    EndIf
    Int m = akActor.GetValue(av) as Int
    If m < 1
        Return 1
    EndIf
    Return m
EndFunction

Function SetMark(Actor akActor, Int aiSlot, Int aiMark) Global
    ActorValue av = MarkAV(aiSlot)
    If akActor && av
        akActor.SetValue(av, aiMark as Float)
    EndIf
EndFunction

; Plating look (2026-12-08): the DLL (RoboKitten.cpp ApplyPlatingSkin) sets the kitten's skin from its plating mark
; (Arc_FLST_KittenPlatingSkins) on its next decision tick and calls this to reload the 3D with the new skin.
; History: AttachMod of the Mk OMODs returned true but did not stay on the live kitten; Cassiopeia Papyrus Extender's
; UpdateAppearance (full appearance rebuild) worked but stalled the game for seconds per call (bot test: 14 fps).
; Disable/Enable without fades only reloads the kitten's 3D.
; Plating is worn like humanoid armor (2026-12-08): each Mk II-IV plating is an ARMO filling the BODY slot (BO64 bit 3)
; with an ARMA for Arc_Race_RoboKitten, the same shape as a jumpsuit over a human's skin. Equipping it swaps the body
; through the actor's biped, so no 3D reload is needed (Disable/Enable left the kitten invisible in the bot test).
; aiMark 1 takes every plating off (bare Mk I body from the race skin). List: Arc_FLST_KittenPlatingSkins (0x82B).
Function EquipPlating(Actor akKitten, Int aiMark) Global
    If !akKitten || akKitten.IsDead()
        Return
    EndIf
    FormList platings = Game.GetFormFromFile(0x0000082B, "ArcaneConduit_RoboKitten.esm") as FormList
    If !platings
        Debug.Trace("arc_robokitten.EquipPlating: plating list missing")
        Return
    EndIf
    Armor wanted = None
    If aiMark >= 2 && aiMark <= platings.GetSize()
        wanted = platings.GetAt(aiMark - 1) as Armor
    EndIf
    Int i = 1
    While i < platings.GetSize()
        Armor other = platings.GetAt(i) as Armor
        If other && other != wanted && akKitten.GetItemCount(other) > 0
            akKitten.UnequipItem(other, false, true)
            akKitten.RemoveItem(other, -1, true)
        EndIf
        i += 1
    EndWhile
    If wanted
        If akKitten.GetItemCount(wanted) == 0
            akKitten.AddItem(wanted, 1, true)
        EndIf
        akKitten.EquipItem(wanted, true, true)
    EndIf
    Debug.Trace("arc_robokitten.EquipPlating " + akKitten + " Mk " + aiMark + " -> " + wanted)
EndFunction

Function RefreshLook(Actor akKitten) Global
    If !akKitten || akKitten.IsDead()
        Return
    EndIf
    akKitten.Disable(false)
    akKitten.Enable(false)
    Debug.Trace("arc_robokitten.RefreshLook " + akKitten + " 3D reloaded")
EndFunction

; One mark's worth of modifiers (Starfield.esm AVIFs).
Function ApplyMarkStep(Actor akKitten, Int aiSlot) Global
    If aiSlot == 0
        ModAV(akKitten, 0x000002D4, 45.0)     ; Health
        ModAV(akKitten, 0x000002E3, 15.0)     ; DamageResist
        ModAV(akKitten, 0x000002EB, 10.0)     ; EnergyResist
        akKitten.RestoreValue(Game.GetHealthAV(), 100000.0)
    ElseIf aiSlot == 1
        ModAV(akKitten, 0x000002DF, 4.0)      ; UnarmedDamage (claw swipe and tail stab)
    ElseIf aiSlot == 2
        ModAV(akKitten, 0x000002DA, 20.0)     ; SpeedMult
    ElseIf aiSlot == 3
        ModAV(akKitten, 0x000002C3, 2.0)      ; Perception
    Else
        ModAV(akKitten, 0x000002D7, 0.5)      ; HealRate: self-repair
        ModAV(akKitten, 0x00000392, 10.0)     ; ElectromagneticDamageResist
    EndIf
EndFunction

Function ModAV(Actor akActor, Int aiAVIF, Float afAmount) Global
    ActorValue av = Game.GetForm(aiAVIF) as ActorValue
    If akActor && av
        akActor.ModValue(av, afAmount)
    EndIf
EndFunction

; Pack a kitten into its travel shell: marks move onto the player, the actor goes away, the player
; gets the Packed Robo-Kitten item and the DLL keeps a copy outside the save for the Unity.
Bool Function Pack(Actor akKitten) Global
    Actor player = Game.GetPlayer()
    Form packed = Game.GetFormFromFile(0x811, "ArcaneConduit_RoboKitten.esm")
    If !akKitten || !packed || akKitten.IsDead()
        Return false
    EndIf
    If player.GetItemCount(packed) > 0
        Debug.Notification("You already carry a packed kitten.")
        Return false
    EndIf
    Int[] marks = new Int[5]
    Int i = 0
    While i < 5
        marks[i] = GetMark(akKitten, i)
        SetMark(player, i, marks[i])
        i += 1
    EndWhile
    Int xp = akKitten.GetValue(GrowthAV(0)) as Int
    Int bond = akKitten.GetValue(GrowthAV(2)) as Int
    akKitten.Disable(false)
    akKitten.Delete()
    player.AddItem(packed, 1, false)
    arc_kittenremote_native.SavePacked(marks[0], marks[1], marks[2], marks[3], marks[4])
    arc_kittenremote_native.SavePackedGrowth(xp, bond)
    Return true
EndFunction

; The Packed Robo-Kitten was used (the DLL saw it): unfold it next to the player with its parts.
; Marks come from the DLL's file. With no packed kitten on file the shell is a spare copy (say the
; Quantum Entanglement Device or a transfer mod brought one and the DLL's fallback another): it is
; used up empty, so one packed kitten never turns into two.
Function Deploy(Form akPacked) Global
    Actor player = Game.GetPlayer()
    If !arc_kittenremote_native.IsPackedPending()
        Debug.Notification("This travel shell is empty: your kitten was already unpacked.")
        Return
    EndIf
    ActorBase npc = Game.GetFormFromFile(0x805, "ArcaneConduit_RoboKitten.esm") as ActorBase
    If !npc
        Return
    EndIf
    Actor kitten = player.PlaceActorAtMe(npc, 4, None, true)
    If !kitten
        Return
    EndIf
    Int i = 0
    While i < 5
        Int m = arc_kittenremote_native.GetPackedMark(i)
        Int step = 2
        While step <= m
            ApplyMarkStep(kitten, i)
            step += 1
        EndWhile
        SetMark(kitten, i, m)
        SetMark(player, i, 0)
        i += 1
    EndWhile
    ; Growth (experience -> level bonuses again, bond) from the DLL's file.
    AddXP(kitten, arc_kittenremote_native.GetPackedMark(5) as Float, "")
    kitten.SetValue(GrowthAV(2), arc_kittenremote_native.GetPackedMark(6) as Float)
    arc_kittenremote_native.ClearPacked()
    Debug.Notification("Robo-Kitten unfolds and boots up.")
EndFunction

; New universe after the Unity (the DLL saw PlayerUnityTimesEntered go up with a packed kitten on
; file): give the packed kitten back with its marks.
Function RestorePacked(Form akPacked, Int aiPlating, Int aiBlades, Int aiServos, Int aiOptics, Int aiCore) Global
    Actor player = Game.GetPlayer()
    If !akPacked
        Return
    EndIf
    SetMark(player, 0, aiPlating)
    SetMark(player, 1, aiBlades)
    SetMark(player, 2, aiServos)
    SetMark(player, 3, aiOptics)
    SetMark(player, 4, aiCore)
    If player.GetItemCount(akPacked) < 1
        player.AddItem(akPacked, 1, false)
    EndIf
    Debug.Notification("Your packed Robo-Kitten came through the Unity with you.")
EndFunction

; ---------------------------------------------------------------------------------------------
; Kitten core (user, 2026-12-12: "when the robo kitten dies it should drop its module that is used to rebuild it
; with its saved data / bonds etc intact"; chosen: the powered-down wreck stays and its core can be salvaged out of
; it; any Kitten Dock rebuilds the kitten from a core, for parts). Using a wreck (the DLL catches the activation)
; opens WreckMenu: Repair here / Salvage the core / Leave. Salvaging moves everything that is the kitten's own onto
; the player (part marks as for a packed kitten, growth / bond / journal values, tail), removes the wreck and gives
; Arc_Misc_KittenCore (0x848). The name and the fitted gear are kept already (prefs file, player ledger). The DLL's
; Unity file gets the marks, experience and bond too, so a core carried into the Unity comes back as a travel shell.

Form Function CoreForm() Global
    Return Game.GetFormFromFile(0x848, "ArcaneConduit_RoboKitten.esm")
EndFunction

Bool Function IsWreck(Actor akKitten) Global
    If !akKitten
        Return false
    EndIf
    Return akKitten.IsDead() || akKitten.IsBleedingOut() != 0 || akKitten.GetValue(Game.GetHealthAV()) <= 0.0
EndFunction

Function WreckMenu(Actor akKitten) Global
    If !IsWreck(akKitten)
        Return
    EndIf
    Message menu = Game.GetFormFromFile(0x849, "ArcaneConduit_RoboKitten.esm") as Message
    If !menu
        Return
    EndIf
    Int choice = menu.Show()
    If choice == 0
        Repair(Game.GetPlayer(), akKitten, None)
    ElseIf choice == 1
        SalvageCore(akKitten)
    EndIf
EndFunction

Bool Function SalvageCore(Actor akKitten) Global
    Actor player = Game.GetPlayer()
    Form core = CoreForm()
    Form packed = Game.GetFormFromFile(0x811, "ArcaneConduit_RoboKitten.esm")
    If !akKitten || !core || !IsWreck(akKitten)
        Return false
    EndIf
    If player.GetItemCount(core) > 0 || (packed && player.GetItemCount(packed) > 0)
        Debug.Notification("You already carry a kitten core or travel shell.")
        Return false
    EndIf
    Int[] marks = new Int[5]
    Int i = 0
    While i < 5
        marks[i] = GetMark(akKitten, i)
        SetMark(player, i, marks[i])
        i += 1
    EndWhile
    i = 0
    While i < 9
        ActorValue g = GrowthAV(i)
        If g
            player.SetValue(g, akKitten.GetValue(g))
        EndIf
        i += 1
    EndWhile
    arc_dynav.Set(player, "Arc_DAV_KittenTailOwned", arc_dynav.Get(akKitten, "Arc_DAV_KittenTailOwned"))
    arc_dynav.Set(player, "Arc_DAV_KittenTailKind", arc_dynav.Get(akKitten, "Arc_DAV_KittenTailKind"))
    arc_kittenremote_native.SavePacked(marks[0], marks[1], marks[2], marks[3], marks[4])
    arc_kittenremote_native.SavePackedGrowth(akKitten.GetValue(GrowthAV(0)) as Int, akKitten.GetValue(GrowthAV(2)) as Int)
    akKitten.Disable(false)
    akKitten.Delete()
    player.AddItem(core, 1, false)
    Debug.Notification("You pull the core out of the wreck. Any Kitten Dock can rebuild your kitten from it.")
    Return true
EndFunction

; Rebuild parts: the frame again (the core is the Caelumite part, so none of that), more Titanium for every
; mark above Mk I the core remembers.
Int Function RebuildTitanium(Actor akPlayer) Global
    Int extra = 0
    Int i = 0
    While i < 5
        Int m = akPlayer.GetValue(MarkAV(i)) as Int
        If m > 1
            extra += m - 1
        EndIf
        i += 1
    EndWhile
    Return 4 + extra
EndFunction

Actor Function RebuildFromCore(Actor akPlayer, ObjectReference akDock) Global
    Form core = CoreForm()
    If !akPlayer || !akDock || !core || akPlayer.GetItemCount(core) < 1
        Return None
    EndIf
    Form titanium = Game.GetForm(0x0000556D)
    Form vanadium = Game.GetForm(0x0000558B)
    Form aluminum = Game.GetForm(0x0000557D)
    Form zeroWire = Game.GetForm(0x00246B65)
    Int ti = RebuildTitanium(akPlayer)
    String missing = ""
    If akPlayer.GetItemCount(titanium) < ti
        missing += " " + (ti - akPlayer.GetItemCount(titanium)) + " Titanium,"
    EndIf
    If akPlayer.GetItemCount(vanadium) < 2
        missing += " " + (2 - akPlayer.GetItemCount(vanadium)) + " Vanadium,"
    EndIf
    If akPlayer.GetItemCount(aluminum) < 3
        missing += " " + (3 - akPlayer.GetItemCount(aluminum)) + " Aluminum,"
    EndIf
    If akPlayer.GetItemCount(zeroWire) < 1
        missing += " 1 Zero Wire,"
    EndIf
    If missing != ""
        Debug.Notification("Rebuilding your kitten needs" + missing + " more.")
        Return None
    EndIf
    ActorBase npc = Game.GetFormFromFile(0x805, "ArcaneConduit_RoboKitten.esm") as ActorBase
    If !npc
        Return None
    EndIf
    akPlayer.RemoveItem(titanium, ti, true, None)
    akPlayer.RemoveItem(vanadium, 2, true, None)
    akPlayer.RemoveItem(aluminum, 3, true, None)
    akPlayer.RemoveItem(zeroWire, 1, true, None)
    akPlayer.RemoveItem(core, 1, true, None)
    Actor kitten = akDock.PlaceActorAtMe(npc, 4, None, true)
    If !kitten
        akPlayer.AddItem(core, 1, true)
        Return None
    EndIf
    Int i = 0
    While i < 5
        Int m = akPlayer.GetValue(MarkAV(i)) as Int
        If m < 1
            m = 1
        EndIf
        Int step = 2
        While step <= m
            ApplyMarkStep(kitten, i)
            step += 1
        EndWhile
        SetMark(kitten, i, m)
        SetMark(akPlayer, i, 0)
        i += 1
    EndWhile
    ; Experience through AddXP so the level bonuses come back; the rest as it was.
    AddXP(kitten, akPlayer.GetValue(GrowthAV(0)), "")
    i = 2
    While i < 9
        ActorValue g = GrowthAV(i)
        If g
            kitten.SetValue(g, akPlayer.GetValue(g))
        EndIf
        i += 1
    EndWhile
    i = 0
    While i < 9
        If GrowthAV(i)
            akPlayer.SetValue(GrowthAV(i), 0.0)
        EndIf
        i += 1
    EndWhile
    arc_dynav.Set(kitten, "Arc_DAV_KittenTailOwned", arc_dynav.Get(akPlayer, "Arc_DAV_KittenTailOwned"))
    arc_dynav.Set(kitten, "Arc_DAV_KittenTailKind", arc_dynav.Get(akPlayer, "Arc_DAV_KittenTailKind"))
    arc_dynav.Set(akPlayer, "Arc_DAV_KittenTailOwned", 0.0)
    arc_dynav.Set(akPlayer, "Arc_DAV_KittenTailKind", 0.0)
    arc_kittenremote_native.ClearPacked()
    Debug.Notification("The dock rebuilds your kitten around its core (" + ti + " Titanium). It remembers you.")
    Return kitten
EndFunction

; Bot entries: knock the nearest kitten down without killing it, and salvage / rebuild without the menus.
Bool Function TestWreck() Global
    Actor k = arc_kittenremote_native.NearestKitten()
    If !k
        Return false
    EndIf
    k.DamageValue(Game.GetHealthAV(), k.GetValue(Game.GetHealthAV()) + 50.0)
    Return true
EndFunction

Bool Function TestSalvage() Global
    Return SalvageCore(arc_kittenremote_native.NearestKitten())
EndFunction

; Rebuild at the Kitten Dock nearest the player (within 30 m), as the dock's Assemble would with a core.
Bool Function TestRebuild() Global
    Actor player = Game.GetPlayer()
    Form dockBase = Game.GetFormFromFile(0x808, "ArcaneConduit_RoboKitten.esm")
    ObjectReference dock = Game.FindClosestReferenceOfTypeFromRef(dockBase, player, 30.0)
    Return RebuildFromCore(player, dock) != None
EndFunction

; ---------------------------------------------------------------------------------------------
; Stealth missions (orders from the wheel's STEALTH branch; the DLL runs them, these execute).

; Walk to a point: a temporary marker there and PathToReference (latent; a later call interrupts).
Function GoTo(Actor akKitten, Float afX, Float afY, Float afZ, Float afSpeed) Global
    If !akKitten
        Return
    EndIf
    ObjectReference marker = akKitten.PlaceAtMe(Game.GetForm(0x0000003B), 1, false, false, true)   ; XMarker
    If !marker
        Return
    EndIf
    marker.SetPosition(afX, afY, afZ)
    ; Let the moved marker settle before asking for a path: called straight after SetPosition, PathToReference
    ; answered "Could not build path" for the kitten and the Thornquill Rat alike, in our test range and in vanilla
    ; QASmoke (bot pathing_probe, Papyrus log 2026-12-07 20:24 / 20:32).
    Utility.Wait(0.2)
    Float before = akKitten.GetDistance(marker)
    Debug.Trace("arc_robokitten.GoTo " + akKitten + " start, distance " + before + ", speed " + afSpeed)
    Int result = akKitten.PathToReference(marker, afSpeed, 1.0, 0.8, false)
    ; 0 success, 1 failure, 2 stopped, 3 cleared (Actor.psc). Papyrus log, for the pathing probes.
    Debug.Trace("arc_robokitten.GoTo " + akKitten + " result " + result + " distance " + before + " -> " + akKitten.GetDistance(marker))
    marker.Delete()
EndFunction

; Pathing check (bot scenario pathing_probe): path straight to the player, no marker involved.
; Test helper (ModBot pathing probes): make a hostile creature unaggressive and drop its fight, so a GoTo is not
; overridden by its combat AI. Aggression 0 = Unaggressive.
Function PacifyTest(Actor akActor) Global
    If akActor
        akActor.SetValue(Game.GetAggressionAV(), 0.0)
        akActor.StopCombat()
        akActor.StopCombatAlarm()
        akActor.EvaluatePackage()
    EndIf
EndFunction

; Test helper (ModBot chase probe): make a creature attack the player, so its own combat AI has to walk it over.
Function AttackPlayerTest(Actor akActor) Global
    If akActor
        akActor.SetValue(Game.GetAggressionAV(), 2.0)
        akActor.StartCombat(Game.GetPlayer())
        Debug.Trace("arc_robokitten.AttackPlayerTest " + akActor + " in combat " + akActor.IsInCombat() + " distance " + akActor.GetDistance(Game.GetPlayer()))
        Utility.Wait(3.0)
        Debug.Trace("arc_robokitten.AttackPlayerTest +3s " + akActor + " combat " + akActor.IsInCombat() + " state " + akActor.GetCombatState() + " target " + akActor.GetCombatTarget() + " AI " + akActor.IsAIEnabled() + " hostile " + akActor.IsHostileToActor(Game.GetPlayer()) + " aggression " + akActor.GetValue(Game.GetAggressionAV()) + " distance " + akActor.GetDistance(Game.GetPlayer()))
    EndIf
EndFunction

; Bot aid (2026-12-12): PathToPlayerTest with the result returned (ModBot call step). PathToReference waits until
; the actor arrives or the path fails; the result and both distances tell "no path" from "walked".
String Function PathResult(Actor akActor, Float afSpeed) Global
    If !akActor
        Return "no actor"
    EndIf
    Actor player = Game.GetPlayer()
    Float before = akActor.GetDistance(player)
    Int result = akActor.PathToReference(player, afSpeed, 1.0, 1.0, false)
    Return "result " + result + " distance " + before + " -> " + akActor.GetDistance(player)
EndFunction

Function PathToPlayerTest(Actor akActor, Float afSpeed) Global
    If akActor
        Actor player = Game.GetPlayer()
        Float before = akActor.GetDistance(player)
        Int result = akActor.PathToReference(player, afSpeed, 1.0, 1.0, false)
        Debug.Trace("arc_robokitten.PathToPlayerTest " + akActor + " result " + result + " distance " + before + " -> " + akActor.GetDistance(player))
    EndIf
EndFunction

; The kitten reached the item: it goes into the player's pack, silently. An owned item is a theft
; (it keeps its owner, so it shows as stolen); if a bystander saw the kitten (akWitness, from the
; DLL's detection checks) the owner raises the alarm against the player, whose tool the kitten is.
Function Snatch(Actor akKitten, ObjectReference akItem, Actor akWitness) Global
    If !akItem || akItem.IsDisabled()
        Return
    EndIf
    Actor player = Game.GetPlayer()
    Bool owned = akItem.GetActorOwner() || akItem.GetFactionOwner() || akItem.GetActorRefOwner()
    If owned && akWitness && !akWitness.IsDead()
        akItem.SendStealAlarm(player)
        player.AddItem(akItem, 1, true)
        Debug.Notification("Kitten: snatched it, but someone saw. Stolen!")
        Return
    EndIf
    player.AddItem(akItem, 1, true)
    Debug.Notification("Kitten: snatched it. It's in your pack.")
EndFunction

; Detection question from the DLL: does akBy detect the kitten? (Answer only when yes.)
Function CheckSeen(Actor akKitten, Actor akBy, Int aiMode) Global
    If !akKitten || !akBy || akBy.IsDead()
        Return
    EndIf
    If akKitten.IsDetectedBy(akBy)
        arc_kittenremote_native.ReportSeen(akKitten, akBy, aiMode)
    EndIf
EndFunction

; Scout report: make a hostile glow with the Recon targeting effect (Starfield.esm ReconTargetingFXS).
Function MarkFoe(Actor akFoe, Float afSeconds) Global
    EffectShader fx = Game.GetForm(0x0029591B) as EffectShader
    If fx && akFoe && !akFoe.IsDead()
        fx.Play(akFoe, afSeconds)
    EndIf
EndFunction

; Goals: 0 Ghost Run (unseen scouting runs), 1 Silent Paws (strikes on unaware foes),
; 2 Light Paws (items snatched unseen). Counters are player actor values Arc_AV_KittenGoal*
; (ArcaneConduit_RoboKitten.esm 0x812-0x814). Ranks at 3, 6, 10, 15, 21, ... (each rank needs
; one more than the last); each rank pays XP and credits that grow with the rank.
String Function GoalName(Int aiGoal) Global
    If aiGoal == 0
        Return "Ghost Run"
    ElseIf aiGoal == 1
        Return "Silent Paws"
    EndIf
    Return "Light Paws"
EndFunction

Int Function GoalTarget(Int aiRank) Global
    ; total needed to reach rank aiRank (1-based): 3, 6, 10, 15, 21, ...
    Return ((aiRank + 1) * (aiRank + 2)) / 2
EndFunction

Int Function GoalRank(Int aiCount) Global
    Int rank = 0
    While GoalTarget(rank + 1) <= aiCount
        rank += 1
    EndWhile
    Return rank
EndFunction

Function MissionProgress(Int aiGoal) Global
    Actor player = Game.GetPlayer()
    ActorValue av = Game.GetFormFromFile(0x812 + aiGoal, "ArcaneConduit_RoboKitten.esm") as ActorValue
    If !av
        Return
    EndIf
    Int before = player.GetValue(av) as Int
    Int now = before + 1
    player.SetValue(av, now as Float)
    Int rank = GoalRank(now)
    If rank > GoalRank(before)
        Game.RewardPlayerXP(100 * rank, false)
        player.AddItem(Game.GetForm(0x0000000F), 250 * rank, false)   ; Credits
        Debug.Notification("Kitten goal " + GoalName(aiGoal) + " rank " + rank + " reached.")
    Else
        Debug.Notification(GoalName(aiGoal) + ": " + now + " / " + GoalTarget(rank + 1))
    EndIf
EndFunction

Function ShowMissionLog() Global
    Actor player = Game.GetPlayer()
    String text = "Robo-Kitten stealth missions\n"
    Int g = 0
    While g < 3
        ActorValue av = Game.GetFormFromFile(0x812 + g, "ArcaneConduit_RoboKitten.esm") as ActorValue
        Int n = 0
        If av
            n = player.GetValue(av) as Int
        EndIf
        Int rank = GoalRank(n)
        text += "\n" + GoalName(g) + ": rank " + rank + ", " + n + " / " + GoalTarget(rank + 1)
        g += 1
    EndWhile
    text += "\n\nGhost Run: scout a spot and come back unseen.\nSilent Paws: strike a foe that has not noticed you.\nLight Paws: snatch an item without being spotted."
    Debug.Notification(text)   ; MessageBox shows nothing in this build
EndFunction

; ---------------------------------------------------------------------------------------------
; Disarm (wheel GADGETS; user, 2026-12-07: "commands like disarm a target", "play with the weapons
; that drop"). The kitten rakes the weapon hand: 35% base, +15% per Blades mark above I, +25% on an
; unaware target. On success the target drops its weapon and the DLL sends the kitten to fetch it.
Function Disarm(Actor akKitten, Actor akTarget, Bool abUnaware) Global
    If !akKitten || !akTarget || akTarget.IsDead()
        Return
    EndIf
    Weapon w = akTarget.GetEquippedWeapon(0)
    If !w
        Debug.Notification("Kitten: nothing to disarm.")
        Return
    EndIf
    Int chance = 35 + 15 * (GetMark(akKitten, 1) - 1)
    If abUnaware
        chance += 25
    EndIf
    If Utility.RandomInt(1, 100) > chance
        Debug.Notification("Kitten: the grab missed.")
        Return
    EndIf
    akTarget.UnequipItem(w, false, true)
    ObjectReference dropped = akTarget.DropObject(w, 1)
    If dropped
        ; Bat it away from its owner so it cannot just pick it up again (2-3 m, away from the target).
        Float dx = dropped.GetPositionX() - akTarget.GetPositionX()
        Float dy = dropped.GetPositionY() - akTarget.GetPositionY()
        Float len = Math.Sqrt(dx * dx + dy * dy)
        If len < 0.01
            dx = akTarget.GetPositionX() - akKitten.GetPositionX()
            dy = akTarget.GetPositionY() - akKitten.GetPositionY()
            len = Math.Sqrt(dx * dx + dy * dy)
        EndIf
        If len > 0.01
            dropped.ApplyHavokImpulse(dx / len, dy / len, 0.35, 25.0)
        EndIf
        Debug.Notification("Kitten knocked the weapon loose!")
        arc_kittenremote_native.ReportDisarm(akKitten, dropped)
    EndIf
EndFunction

; Pounce (wheel GADGETS): the DLL leaps the kitten onto the target; this lands the blow. Not a big
; damage dealer (user's design): a stagger plus 8 damage, +4 per Blades mark above I, doubled on
; an unaware target.
Function Pounce(Actor akKitten, Actor akTarget, Bool abUnaware) Global
    If !akKitten || !akTarget || akTarget.IsDead()
        Return
    EndIf
    Float damage = 8.0 + 4.0 * (GetMark(akKitten, 1) - 1)
    If abUnaware
        damage *= 2.0
    EndIf
    Action stagger = Game.GetForm(0x000138D2) as Action   ; ActionStaggerStart
    If stagger
        akTarget.SetAnimationVariableFloat("staggerMagnitude", 0.6)
        akTarget.PlayIdleAction(stagger, None)
    EndIf
    akTarget.DamageValue(Game.GetHealthAV(), damage)
EndFunction

; ---------------------------------------------------------------------------------------------
; Ankle slash (design "Ankle-biter"): the DLL calls this for every melee hit the kitten lands and
; times the slow (Hobble). Sneak attack: a victim that is not fighting the kitten and cannot see it
; takes bonus damage (6, +3 per Blades mark above I) and always staggers; otherwise 15% stagger.
Function AnkleSlash(Actor akKitten, Actor akVictim) Global
    If !akKitten || !akVictim || akVictim.IsDead()
        Return
    EndIf
    Bool unaware = akVictim.GetCombatTarget() != akKitten && !akKitten.IsDetectedBy(akVictim)
    If unaware
        akVictim.DamageValue(Game.GetHealthAV(), 6.0 + 3.0 * (GetMark(akKitten, 1) - 1))
    EndIf
    If unaware || Utility.RandomInt(1, 100) <= 15
        Action stagger = Game.GetForm(0x000138D2) as Action   ; ActionStaggerStart
        If stagger
            akVictim.SetAnimationVariableFloat("staggerMagnitude", 0.4)
            akVictim.PlayIdleAction(stagger, None)
        EndIf
    EndIf
EndFunction

; Hobble: SpeedMult down by afAmount for afSeconds. The wait lives on this Papyrus stack, which
; the save keeps, so a save in between still gives the speed back.
Function Hobble(Actor akVictim, Float afAmount, Float afSeconds) Global
    ActorValue speed = Game.GetForm(0x000002DA) as ActorValue   ; SpeedMult
    If !akVictim || !speed
        Return
    EndIf
    akVictim.ModValue(speed, -afAmount)
    Utility.Wait(afSeconds)
    akVictim.ModValue(speed, afAmount)
EndFunction

; Play: a paw swat on a loose weapon, pushed along (afX, afY) with a little lift.
Function Bat(Actor akKitten, ObjectReference akItem, Float afX, Float afY, Float afForce) Global
    If !akKitten || !akItem || akItem.IsDisabled()
        Return
    EndIf
    akItem.ApplyHavokImpulse(afX, afY, 0.35, afForce)
EndFunction

; Walk cycle while the DLL steers it over the surface map (SetPosition alone slides). Speed in m/s.
Function SetGait(Actor akKitten, Float afSpeed) Global
    If akKitten
        akKitten.SetAnimationVariableFloat("Speed", afSpeed)
    EndIf
EndFunction

; Stuck follower, last resort (the DLL calls it only when the player is not looking): 1.5 m behind
; the player.
Function CatchUp(Actor akKitten) Global
    Actor player = Game.GetPlayer()
    If !akKitten || !player
        Return
    EndIf
    Float a = player.GetAngleZ()
    akKitten.MoveTo(player, -1.5 * Math.Sin(a), -1.5 * Math.Cos(a), 0.0, true)
    akKitten.EvaluatePackage(false)
EndFunction

; ---------------------------------------------------------------------------------------------
; Growth and bond (user, 2026-12-07, SIKU comparison). Experience from kills (20), assists (5), new worlds (40) and
; missions (25), sent by the DLL. Levels 1-20: reaching level L takes 30 * L * (L - 1) XP (level 20 = 11400). Each
; level: +10 health, +4 damage resist, +1 unarmed damage. Bond 0-100: petting once a game day +8, days without
; petting -3 each; the DLL reads it (low bond: sometimes ignores an order; high: bolder).
ActorValue Function GrowthAV(Int aiIndex) Global      ; 0 XP, 1 Level, 2 Bond, 3 LastPet
    Return Game.GetFormFromFile(0x817 + aiIndex, "ArcaneConduit_RoboKitten.esm") as ActorValue
EndFunction

Int Function LevelFor(Float afXP) Global
    Int lvl = 1
    While lvl < 20 && afXP >= 30.0 * (lvl + 1) * lvl
        lvl += 1
    EndWhile
    Return lvl
EndFunction

Function AddXP(Actor akKitten, Float afAmount, String asWhy) Global
    ActorValue xpAV = GrowthAV(0)
    ActorValue lvAV = GrowthAV(1)
    If !akKitten || !xpAV || !lvAV
        Return
    EndIf
    Float xp = akKitten.GetValue(xpAV) + afAmount
    akKitten.SetValue(xpAV, xp)
    ; journal counters
    If asWhy == "kill"
        akKitten.ModValue(GrowthAV(4), 1.0)
    ElseIf asWhy == "new world"
        akKitten.ModValue(GrowthAV(5), 1.0)
    ElseIf asWhy == "mission"
        akKitten.ModValue(GrowthAV(6), 1.0)
    EndIf
    Int applied = akKitten.GetValue(lvAV) as Int
    If applied < 1
        applied = 1
    EndIf
    Int target = LevelFor(xp)
    ActorValue resist = Game.GetForm(0x000002E3) as ActorValue   ; DamageResist
    ActorValue unarmed = Game.GetForm(0x000002DF) as ActorValue  ; UnarmedDamage
    While applied < target
        applied += 1
        akKitten.ModValue(Game.GetHealthAV(), 10.0)
        If resist
            akKitten.ModValue(resist, 4.0)
        EndIf
        If unarmed
            akKitten.ModValue(unarmed, 1.0)
        EndIf
        Debug.Notification("Kitten reached level " + applied + "!")
    EndWhile
    akKitten.SetValue(lvAV, applied as Float)
EndFunction

; Petting (wheel "Pet"). Returns 1 when it counted (the DLL purrs), 0 when already petted today.
Int Function Pet(Actor akKitten) Global
    ActorValue bondAV = GrowthAV(2)
    ActorValue lastAV = GrowthAV(3)
    If !akKitten || !bondAV || !lastAV
        Return 0
    EndIf
    Float today = Utility.GetCurrentGameTime()
    Float last = akKitten.GetValue(lastAV)
    Float bond = akKitten.GetValue(bondAV)
    If last > 0.0 && today - last < 1.0
        Debug.Notification("Kitten leans into your hand. (Already petted today.)")
        Return 0
    EndIf
    If last > 0.0 && today - last >= 2.0
        bond -= 3.0 * Math.Floor(today - last - 1.0)   ; days missed
    EndIf
    bond += 8.0
    If bond < 0.0
        bond = 0.0
    ElseIf bond > 100.0
        bond = 100.0
    EndIf
    akKitten.SetValue(bondAV, bond)
    akKitten.SetValue(lastAV, today)
    Debug.Notification("Kitten purrs. Bond: " + BondName(bond as Int) + " (" + (bond as Int) + ")")
    Return 1
EndFunction

String Function BondName(Int aiBond) Global
    If aiBond >= 75
        Return "Devoted"
    ElseIf aiBond >= 50
        Return "Loyal"
    ElseIf aiBond >= 25
        Return "Friendly"
    EndIf
    Return "Wary"
EndFunction

Function ShowStatus(Actor akKitten, String asName) Global
    If !akKitten
        Return
    EndIf
    Float xp = akKitten.GetValue(GrowthAV(0))
    Int lvl = LevelFor(xp)
    String nextText = "max"
    If lvl < 20
        nextText = ((30.0 * (lvl + 1) * lvl - xp) as Int) + " XP to next"
    EndIf
    Int bond = akKitten.GetValue(GrowthAV(2)) as Int
    ; Debug.MessageBox shows nothing in this build (bot run 2026-12-07): one HUD line each.
    Debug.Notification(asName + ": level " + lvl + " (" + (xp as Int) + " XP, " + nextText + ")")
    Debug.Notification("Bond: " + BondName(bond) + " (" + bond + "/100)")
    Debug.Notification("Parts: Plating " + GetMark(akKitten, 0) + ", Blades " + GetMark(akKitten, 1) + ", Servos " + GetMark(akKitten, 2) + ", Optics " + GetMark(akKitten, 3) + ", Core " + GetMark(akKitten, 4))
EndFunction

; ---------------------------------------------------------------------------------------------
; Part upgrades (dock menu and dock panel, 2026-12-11). Slots: 0 Plating, 1 Blades, 2 Servos, 3 Optics, 4 Core;
; marks I-IV live on the kitten (GetMark / SetMark). Moved here from arc_kittendock so the panel can show the
; cost of the next mark and upgrade without the message boxes (Debug.MessageBox shows nothing in this build, so
; a failed upgrade at the dock gave no reason).
String Function PartName(Int aiSlot) Global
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

String Function MarkLabel(Int aiMark) Global
    If aiMark == 2
        Return "Mk II"
    ElseIf aiMark == 3
        Return "Mk III"
    ElseIf aiMark >= 4
        Return "Mk IV"
    EndIf
    Return "Mk I"
EndFunction

Function SetPartCost(Int[] ids, Int[] counts, String[] names, Int i, Int aiForm, Int aiCount, String asName) Global
    ids[i] = aiForm
    counts[i] = aiCount
    names[i] = asName
EndFunction

; Cost of raising aiSlot to aiMark: up to 3 (form, count, name) entries; unused entries have form 0.
; Common metals early, rare and exotic ones and manufactured parts later, Caelumite for the core.
Function PartCost(Int aiSlot, Int aiMark, Int[] ids, Int[] counts, String[] names) Global
    If aiSlot == 0          ; Plating: the Ti-V frame, then tungsten and tantalum armour
        If aiMark == 2
            SetPartCost(ids, counts, names, 0, 0x0000556D, 4, "Titanium")
            SetPartCost(ids, counts, names, 1, 0x0000558B, 2, "Vanadium")
        ElseIf aiMark == 3
            SetPartCost(ids, counts, names, 0, 0x0000556D, 6, "Titanium")
            SetPartCost(ids, counts, names, 1, 0x0000556B, 3, "Tungsten")
            SetPartCost(ids, counts, names, 2, 0x00246B6A, 1, "Adaptive Frame")
        Else
            SetPartCost(ids, counts, names, 0, 0x0000556D, 8, "Titanium")
            SetPartCost(ids, counts, names, 1, 0x0000556F, 3, "Tantalum")
            SetPartCost(ids, counts, names, 2, 0x00246B7C, 2, "Austenitic Manifold")
        EndIf
    ElseIf aiSlot == 1      ; Blades: claws and tail
        If aiMark == 2
            SetPartCost(ids, counts, names, 0, 0x0000556D, 3, "Titanium")
            SetPartCost(ids, counts, names, 1, 0x0000556B, 2, "Tungsten")
        ElseIf aiMark == 3
            SetPartCost(ids, counts, names, 0, 0x0000556B, 4, "Tungsten")
            SetPartCost(ids, counts, names, 1, 0x0000558B, 2, "Vanadium")
            SetPartCost(ids, counts, names, 2, 0x00246B77, 1, "Isocentered Magnet")
        Else
            SetPartCost(ids, counts, names, 0, 0x0000556F, 4, "Tantalum")
            SetPartCost(ids, counts, names, 1, 0x00246B69, 1, "Supercooled Magnet")
            SetPartCost(ids, counts, names, 2, 0x000788D6, 1, "Caelumite")
        EndIf
    ElseIf aiSlot == 2      ; Servos: legs
        If aiMark == 2
            SetPartCost(ids, counts, names, 0, 0x00246B65, 2, "Zero Wire")
            SetPartCost(ids, counts, names, 1, 0x00246B77, 1, "Isocentered Magnet")
            SetPartCost(ids, counts, names, 2, 0x0000557D, 3, "Aluminum")
        ElseIf aiMark == 3
            SetPartCost(ids, counts, names, 0, 0x00246B69, 2, "Supercooled Magnet")
            SetPartCost(ids, counts, names, 1, 0x00246B66, 2, "Zero-G Gimbal")
        Else
            SetPartCost(ids, counts, names, 0, 0x00246B73, 2, "Paramagnon Conductor")
            SetPartCost(ids, counts, names, 1, 0x00246B5F, 1, "Microsecond Regulator")
        EndIf
    ElseIf aiSlot == 3      ; Optics
        If aiMark == 2
            SetPartCost(ids, counts, names, 0, 0x000057D9, 2, "Beryllium")
            SetPartCost(ids, counts, names, 1, 0x00246B6F, 1, "Reactive Gauge")
        ElseIf aiMark == 3
            SetPartCost(ids, counts, names, 0, 0x00246B6D, 2, "Semimetal Wafer")
            SetPartCost(ids, counts, names, 1, 0x00246B64, 1, "Comm Relay")
        Else
            SetPartCost(ids, counts, names, 0, 0x00203EB4, 2, "Indicite Wafer")
            SetPartCost(ids, counts, names, 1, 0x00246B5F, 1, "Microsecond Regulator")
        EndIf
    Else                    ; Core: Caelumite
        If aiMark == 2
            SetPartCost(ids, counts, names, 0, 0x000788D6, 1, "Caelumite")
            SetPartCost(ids, counts, names, 1, 0x00246B71, 1, "Positron Battery")
        ElseIf aiMark == 3
            SetPartCost(ids, counts, names, 0, 0x000788D6, 2, "Caelumite")
            SetPartCost(ids, counts, names, 1, 0x00246B5C, 1, "Power Circuit")
        Else
            SetPartCost(ids, counts, names, 0, 0x000788D6, 3, "Caelumite")
            SetPartCost(ids, counts, names, 1, 0x00203EAF, 1, "Tasine Superconductor")
        EndIf
    EndIf
EndFunction



; Player level a mark needs (Mk III and IV also need the Robotics skill).
Int Function PartNeedLevel(Int aiMark) Global
    If aiMark == 3
        Return 25
    ElseIf aiMark >= 4
        Return 40
    EndIf
    Return 10
EndFunction

Bool Function PartGateOk(Actor akPlayer, Int aiMark) Global
    If akPlayer.GetLevel() < PartNeedLevel(aiMark)
        Return false
    EndIf
    If aiMark >= 3
        Perk robotics = Game.GetForm(0x002C5553) as Perk     ; Skill_Robotics
        If robotics && !akPlayer.HasPerk(robotics)
            Return false
        EndIf
    EndIf
    Return true
EndFunction

; One row for the dock panel: "name|mark|next mark (0 = Mk IV already)|level needed|skill needed 0/1|
; gate met 0/1|cost text|affordable 0/1". Cost text: "4 Titanium (have 2), 2 Vanadium (have 5)".
String Function PartRow(Actor akPlayer, Actor akKitten, Int aiSlot) Global
    Int mark = GetMark(akKitten, aiSlot)
    If mark >= 4
        Return PartName(aiSlot) + "|" + mark + "|0|0|0|1||0"
    EndIf
    Int nextMark = mark + 1
    Int[] ids = new Int[3]
    Int[] counts = new Int[3]
    String[] names = new String[3]
    PartCost(aiSlot, nextMark, ids, counts, names)
    String cost = ""
    Int affordable = 1
    Int i = 0
    While i < 3
        If ids[i] != 0
            Form item = Game.GetForm(ids[i])
            Int have = 0
            If item
                have = akPlayer.GetItemCount(item)
            EndIf
            If cost != ""
                cost += ", "
            EndIf
            cost += counts[i] + " " + names[i] + " (have " + have + ")"
            If have < counts[i]
                affordable = 0
            EndIf
        EndIf
        i += 1
    EndWhile
    Int skill = 0
    If nextMark >= 3
        skill = 1
    EndIf
    Int gate = 0
    If PartGateOk(akPlayer, nextMark)
        gate = 1
    EndIf
    Return PartName(aiSlot) + "|" + mark + "|" + nextMark + "|" + PartNeedLevel(nextMark) + "|" + skill + "|" + gate + "|" + cost + "|" + affordable
EndFunction

; Raise one part by a mark: gates, cost, the stat step, the mark. HUD lines say why it did not happen.
Bool Function UpgradePart(Actor akPlayer, Actor akKitten, Int aiSlot) Global
    If !akPlayer || !akKitten || akKitten.IsDead() || aiSlot < 0 || aiSlot > 4
        Debug.Notification("Assemble or repair a kitten before upgrading it.")
        Return false
    EndIf
    Int mark = GetMark(akKitten, aiSlot)
    If mark >= 4
        Debug.Notification(PartName(aiSlot) + " is already Mk IV.")
        Return false
    EndIf
    Int nextMark = mark + 1
    If !PartGateOk(akPlayer, nextMark)
        String req = "level " + PartNeedLevel(nextMark)
        If nextMark >= 3
            req += " and the Robotics skill"
        EndIf
        Debug.Notification(PartName(aiSlot) + " " + MarkLabel(nextMark) + " needs " + req + ".")
        Return false
    EndIf
    Int[] ids = new Int[3]
    Int[] counts = new Int[3]
    String[] names = new String[3]
    PartCost(aiSlot, nextMark, ids, counts, names)
    String missing = ""
    Int i = 0
    While i < 3
        If ids[i] != 0
            Form item = Game.GetForm(ids[i])
            Int have = 0
            If item
                have = akPlayer.GetItemCount(item)
            EndIf
            If have < counts[i]
                missing += " " + (counts[i] - have) + " " + names[i] + ","
            EndIf
        EndIf
        i += 1
    EndWhile
    If missing != ""
        Debug.Notification(PartName(aiSlot) + " " + MarkLabel(nextMark) + " needs" + missing + " more.")
        Return false
    EndIf
    i = 0
    While i < 3
        If ids[i] != 0
            akPlayer.RemoveItem(Game.GetForm(ids[i]), counts[i], true, None)
        EndIf
        i += 1
    EndWhile
    ApplyMarkStep(akKitten, aiSlot)
    SetMark(akKitten, aiSlot, nextMark)
    Debug.Notification("Kitten " + PartName(aiSlot) + " upgraded to " + MarkLabel(nextMark) + ".")
    Return true
EndFunction

; Repair (dock menu and dock panel): Titanium only, 1-4 by damage, 4 for a wreck (bleeding out or dead).
; 0 = undamaged.
Int Function RepairCost(Actor akKitten) Global
    If !akKitten
        Return 0
    EndIf
    If akKitten.IsDead() || akKitten.IsBleedingOut() != 0
        Return 4
    EndIf
    Float hp = akKitten.GetValuePercentage(Game.GetHealthAV())
    If hp >= 0.99
        Return 0
    EndIf
    Int cost = Math.Ceiling((1.0 - hp) * 4.0) as Int
    If cost < 1
        cost = 1
    EndIf
    Return cost
EndFunction

; Pays the Titanium and restores the kitten. A wreck is rebooted on akDock when one is given.
Bool Function Repair(Actor akPlayer, Actor akKitten, ObjectReference akDock) Global
    If !akPlayer || !akKitten
        Return false
    EndIf
    Int cost = RepairCost(akKitten)
    If cost <= 0
        Debug.Notification("Your kitten is undamaged.")
        Return false
    EndIf
    Bool wreck = akKitten.IsDead() || akKitten.IsBleedingOut() != 0
    Form titaniumForm = Game.GetForm(0x0000556D)
    Int have = akPlayer.GetItemCount(titaniumForm)
    If have < cost
        Debug.Notification("Repairing your kitten needs " + cost + " Titanium (you have " + have + ").")
        Return false
    EndIf
    akPlayer.RemoveItem(titaniumForm, cost, true, None)
    If akKitten.IsDead()
        akKitten.Resurrect()
    EndIf
    If wreck && akDock
        akKitten.MoveTo(akDock, 0.0, 0.0, 0.0, true, false)
    EndIf
    akKitten.RestoreValue(Game.GetHealthAV(), 100000.0)
    akKitten.EvaluatePackage(false)
    If wreck
        Debug.Notification("Kitten rebooted (" + cost + " Titanium).")
    Else
        Debug.Notification("Kitten repaired (" + cost + " Titanium).")
    EndIf
    Return true
EndFunction

; Send to dock: walk there and stay (not a teammate while docked; the own follow package is switched off too).
Function GoToDock(Actor akKitten, ObjectReference akDock) Global
    If !akKitten || !akDock
        Return
    EndIf
    ; Do not re-evaluate packages after the walk has started. The brain switches off Follow.
    akKitten.SetPlayerTeammate(false, false, false)
EndFunction

; Aim for the near side of the pedestal. Only the temporary target is snapped to navmesh.
Function WalkToDock(Actor akKitten, ObjectReference akDock, Float afX, Float afY, Float afZ) Global
    If !akKitten || !akDock
        Return
    EndIf
    ObjectReference marker = akKitten.PlaceAtMe(Game.GetForm(0x0000003B), 1, false, false, true)
    If !marker
        Return
    EndIf
    marker.SetPosition(afX, afY, afZ)
    marker.MoveToNearestNavmeshLocation()
    If marker.GetDistance(akDock) < 1.5
        Int result = akKitten.PathToReference(marker, 0.85, 1.0, 0.25, false)
        If result == 1
            ; The dock is a persistent alternative if the temporary marker could not be routed.
            akKitten.PathToReference(akDock, 0.85, 1.0, 0.8, false)
        EndIf
    Else
        akKitten.PathToReference(akDock, 0.85, 1.0, 0.8, false)
    EndIf
    marker.Delete()
EndFunction

; ---------------------------------------------------------------------------------------------
; Scavenging (SIKU "digs up credits, digipicks, med packs"; kitten version: drags back loot, spare parts, a Caelumite
; fleck now and then). The DLL sends it on a short sniff around while things are calm; this rolls the find and puts
; it in its chassis compartment (its inventory). Optics marks find more; level unlocks the rare finds.
Function Scavenge(Actor akKitten) Global
    If !akKitten || akKitten.IsDead()
        Return
    EndIf
    Int optics = GetMark(akKitten, 3)
    Int lvl = LevelFor(akKitten.GetValue(GrowthAV(0)))
    If Utility.RandomInt(1, 100) <= 40 - 8 * (optics - 1)
        Debug.Notification("Kitten sniffed around and found nothing.")
        Return
    EndIf
    Int roll = Utility.RandomInt(1, 100)
    Int id = 0
    Int count = 1
    String what = ""
    If roll <= 35
        id = 0x0000000F
        count = Utility.RandomInt(15, 60) + 5 * lvl
        what = count + " credits"
    ElseIf roll <= 60
        Int pick = Utility.RandomInt(0, 2)
        If pick == 0
            id = 0x0000556E
            what = "iron"
        ElseIf pick == 1
            id = 0x0000557D
            what = "aluminum"
        Else
            id = 0x00005572
            what = "nickel"
        EndIf
        count = Utility.RandomInt(1, 3)
        what = count + " " + what
    ElseIf roll <= 73
        id = 0x0000000A
        what = "a digipick"
    ElseIf roll <= 85
        id = 0x0000ABF9
        what = "a med pack"
    ElseIf roll <= 95 || lvl < 5
        If Utility.RandomInt(0, 1) == 0
            id = 0x0000556D
            what = "titanium"
        Else
            id = 0x0000558B
            what = "vanadium"
        EndIf
    Else
        id = 0x000788D6
        what = "a Caelumite fleck"
    EndIf
    Form item = Game.GetForm(id)
    If !item
        Return
    EndIf
    akKitten.AddItem(item, count, true)
    akKitten.ModValue(GrowthAV(7), 1.0)
    Debug.Notification("Kitten brings back " + what + ". (In its compartment.)")
EndFunction

; The chassis compartment (SIKU's dog bag): the kitten's own inventory.
Function OpenCompartment(Actor akKitten) Global
    If akKitten
        akKitten.OpenInventory(true)
    EndIf
EndFunction

; Journal (SIKU "journals that track your life together").
Function ShowJournal(Actor akKitten, String asName) Global
    If !akKitten
        Return
    EndIf
    Int days = 0
    Float since = akKitten.GetValue(GrowthAV(8))
    If since > 0.0
        days = (Utility.GetCurrentGameTime() - since) as Int
    EndIf
    Int lvl = LevelFor(akKitten.GetValue(GrowthAV(0)))
    Int bond = akKitten.GetValue(GrowthAV(2)) as Int
    Int ups = GetMark(akKitten, 0) + GetMark(akKitten, 1) + GetMark(akKitten, 2) + GetMark(akKitten, 3) + GetMark(akKitten, 4) - 5
    Debug.Notification(asName + " - journal: together " + days + " days, level " + lvl + ", bond " + BondName(bond))
    Debug.Notification("Kills " + (akKitten.GetValue(GrowthAV(4)) as Int) + ", new worlds " + (akKitten.GetValue(GrowthAV(5)) as Int) + ", mission goals " + (akKitten.GetValue(GrowthAV(6)) as Int))
    Debug.Notification("Finds " + (akKitten.GetValue(GrowthAV(7)) as Int) + ", upgrades fitted " + ups)
EndFunction

; Familiar Pounce: the kitten glows while it carries a spell charge (effect shader picked in ArcaneConduit.ini
; [RoboKitten] iChargeShader; default ArtifactPower_InnerDemonFXS).
Function ChargeGlow(Actor akKitten, Form akShader, Bool abOn) Global
    EffectShader fx = akShader as EffectShader
    If !akKitten || !fx
        Return
    EndIf
    If abOn
        fx.Play(akKitten, 20.0)
    Else
        fx.Stop(akKitten)
    EndIf
EndFunction

; ---------------------------------------------------------------------------------------------
; Free spots (2026-12-07, user: "a means to assign to markers in game that are not in use yet"): creature
; furniture the kitten has clips for (its race's Furniture.agx rows): sleep, ambush, ambush jump-down, graze.
; Keyword IDs are Starfield.esm's AnimFurnSleep / AnimFurnAmbush / AnimFurnAmbushJumpDown / AnimFurnGraze.
; The keyword test runs here, not in the DLL, so no unverified form layout is read.

Keyword Function SpotKeyword(Int aiKind) Global
    If aiKind == 1
        Return Game.GetForm(0x00245558) as Keyword   ; AnimFurnSleep
    ElseIf aiKind == 2
        Return Game.GetForm(0x0021E738) as Keyword   ; AnimFurnAmbush
    ElseIf aiKind == 3
        Return Game.GetForm(0x000231F2) as Keyword   ; AnimFurnAmbushJumpDown
    ElseIf aiKind == 4
        Return Game.GetForm(0x0021ED60) as Keyword   ; AnimFurnGraze
    EndIf
    Return None
EndFunction

; A creature spot nobody uses: not in use by any actor, not held by another kitten (asked from the DLL).
Bool Function SpotFree(ObjectReference akSpot, Actor akKitten) Global
    If !akSpot || akSpot.IsDisabled() || akSpot.IsDeleted()
        Return False
    EndIf
    If akSpot.IsFurnitureInUse(false) && akKitten.GetFurnitureUsing() != akSpot
        Return False
    EndIf
    Return !arc_kittenremote_native.IsSpotTaken(akSpot, akKitten)
EndFunction

; Pick the free spot for the kitten: with abAimed, the one nearest the point (within 3 m); otherwise, or when
; nothing is near the aim, the one nearest the player within 25 m. The answer goes to ReportSpot (None = none).
Function FindSpot(Actor akKitten, Float afX, Float afY, Float afZ, Bool abAimed) Global
    If !akKitten
        Return
    EndIf
    Actor player = Game.GetPlayer()
    ObjectReference best = None
    Int bestKind = 0
    Int pass = 0
    If !abAimed
        pass = 1
    EndIf
    While pass < 2 && !best
        Float cx = afX
        Float cy = afY
        Float cz = afZ
        If pass == 1
            cx = player.GetPositionX()
            cy = player.GetPositionY()
            cz = player.GetPositionZ()
        EndIf
        Float bestD = 1000000.0
        Int kind = 1
        While kind <= 4
            Keyword kw = SpotKeyword(kind)
            If kw
                ObjectReference[] refs = player.FindAllReferencesWithKeyword(kw, 25.0)
                Int j = 0
                While j < refs.Length
                    ObjectReference r = refs[j]
                    If SpotFree(r, akKitten)
                        Float dx = r.GetPositionX() - cx
                        Float dy = r.GetPositionY() - cy
                        Float dz = r.GetPositionZ() - cz
                        Float d = dx * dx + dy * dy + dz * dz
                        If (pass == 1 || d <= 9.0) && d < bestD
                            bestD = d
                            best = r
                            bestKind = kind
                        EndIf
                    EndIf
                    j += 1
                EndWhile
            EndIf
            kind += 1
        EndWhile
        pass += 1
    EndWhile
    arc_kittenremote_native.ReportSpot(akKitten, best, bestKind)
EndFunction

; "Free spots" on the wheel: how many of each kind are free within 25 m.
Function CountSpots(Actor akKitten) Global
    Actor player = Game.GetPlayer()
    Int[] n = new Int[5]
    Int kind = 1
    While kind <= 4
        Keyword kw = SpotKeyword(kind)
        If kw
            ObjectReference[] refs = player.FindAllReferencesWithKeyword(kw, 25.0)
            Int j = 0
            While j < refs.Length
                If SpotFree(refs[j], akKitten)
                    n[kind] = n[kind] + 1
                EndIf
                j += 1
            EndWhile
        EndIf
        kind += 1
    EndWhile
    Debug.Notification("Free kitten spots here: " + n[1] + " sleep, " + n[2] + " ambush, " + n[3] + " ledge, " + n[4] + " graze.")
EndFunction

; Arrived next to its spot: settle into it (not a teammate while there, so the follow package does not pull it
; out). The result goes back to the DLL (ReportSpotUse).
Function UseSpot(Actor akKitten, ObjectReference akSpot) Global
    If !akKitten || !akSpot
        Return
    EndIf
    If !SpotFree(akSpot, akKitten)
        arc_kittenremote_native.ReportSpotUse(akKitten, akSpot, False)
        Return
    EndIf
    SetFollow(akKitten, false)
    akKitten.SetPlayerTeammate(false, false, false)
    Bool ok = akKitten.SnapIntoInteraction(akSpot)
    If !ok
        akKitten.SetPlayerTeammate(true, false, false)
    EndIf
    arc_kittenremote_native.ReportSpotUse(akKitten, akSpot, ok)
EndFunction

; Get up from the spot (an order, or a fight near the player) and be a teammate again.
Function LeaveSpot(Actor akKitten) Global
    If !akKitten
        Return
    EndIf
    If akKitten.GetFurnitureUsing()
        akKitten.MoveTo(akKitten, 0.0, 0.0, 0.05, true)
    EndIf
    akKitten.SetPlayerTeammate(true, false, false)
    akKitten.EvaluatePackage(false)
EndFunction
