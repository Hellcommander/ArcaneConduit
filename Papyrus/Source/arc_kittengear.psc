ScriptName arc_kittengear
{Robo-Kitten equipment (2026-12-11). User: "upgradable equipment for the [kitten] making use of omod system of the
game and this mods enchantment system to help content scale"; "claw equipment would make sense too that takes melee
weapon mods"; "we could also just rescale mods on them to the cat ... no as in weakening it"; "after all it is a
stealth based small kitten companion with metal claws". Design: ArcaneConduit/docs/ROBO_KITTEN.md "Kitten equipment".

Five items: 0 Claws (melee WEAP: blade / handle / tuning mods), 1 Collar (helmet mods), 2 Barding (spacesuit mods),
3 Paw Guards (quality), 4 Pack (backpack mods); each also takes two kitten-only modules. The items are bought and
modded at the Kitten Dock and stay in the PLAYER's inventory (so packing, deploying or losing a kitten loses nothing);
the vanilla mods are attached to them with AttachModToInventoryItem so the game and Mod Assembly see modded items.
The kitten never wears them: what it gains is the fitted mods' numbers WEAKENED (MadScience.dll, KittenGear/mods.txt),
applied here as tracked actor-value deltas and handed to the brain for the claws, stealth and dock parts.

Ledger (dynamic actor values on the player, ArcaneConduit_RoboKitten.json): Arc_DAV_KittenGear_S<slot>Own (1 = made),
Arc_DAV_KittenGear_S<slot>F<family> (fitted option + 1, 0 = none), Arc_DAV_KittenGear_S<slot>Tune (tune steps).
Applied deltas (on the kitten): Arc_DAV_KittenGearApplied_<Health|Armor|Energy|EM|Speed|Carry|HealRate>, so a load or
a second ApplyGear never adds twice. An item that is no longer in the player's inventory (sold, dropped, left behind
by the Unity) counts as not made: its ledger is ignored until it is made again.}

; --- names -------------------------------------------------------------------------------------

String Function OwnAV(Int aiSlot) Global
    Return "Arc_DAV_KittenGear_S" + aiSlot + "Own"
EndFunction

String Function FamAV(Int aiSlot, Int aiFamily) Global
    Return "Arc_DAV_KittenGear_S" + aiSlot + "F" + aiFamily
EndFunction

String Function TuneAV(Int aiSlot) Global
    Return "Arc_DAV_KittenGear_S" + aiSlot + "Tune"
EndFunction

Form Function ItemForm(Int aiSlot) Global
    Return arc_kittenremote_native.FormByEditorID(arc_kittenremote_native.GearOptionField(aiSlot, -1, 0, 0))
EndFunction

String Function ItemName(Int aiSlot) Global
    Return arc_kittenremote_native.GearOptionField(aiSlot, -1, 0, 1)
EndFunction

ObjectMod Function OptionMod(Int aiSlot, Int aiFamily, Int aiIndex) Global
    Return arc_kittenremote_native.FormByEditorID(arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 0)) as ObjectMod
EndFunction

; --- ledger ------------------------------------------------------------------------------------

Bool Function Owns(Actor akPlayer, Int aiSlot) Global
    Form item = ItemForm(aiSlot)
    Return item && arc_dynav.Get(akPlayer, OwnAV(aiSlot)) > 0.5 && akPlayer.GetItemCount(item) > 0
EndFunction

; The fitted option of a family (-1 = none).
Int Function Fitted(Actor akPlayer, Int aiSlot, Int aiFamily) Global
    Return (arc_dynav.Get(akPlayer, FamAV(aiSlot, aiFamily)) as Int) - 1
EndFunction

Int Function Tunes(Actor akPlayer, Int aiSlot) Global
    Return arc_dynav.Get(akPlayer, TuneAV(aiSlot)) as Int
EndFunction

; Tuning past the top quality tier: one step per 10 player levels above 75, +10 hull each (scales with level 100+).
Int Function TunesAllowed(Actor akPlayer) Global
    Int lvl = akPlayer.GetLevel()
    If lvl < 85
        Return 0
    EndIf
    Return (lvl - 75) / 10
EndFunction

Bool Function TopQuality(Actor akPlayer, Int aiSlot) Global
    If arc_kittenremote_native.GearFamilyName(aiSlot, 0) != "Quality"
        Return false
    EndIf
    Int n = arc_kittenremote_native.GearOptionCount(aiSlot, 0)
    Return n > 0 && Fitted(akPlayer, aiSlot, 0) == n - 1
EndFunction

; --- costs and gates (family -1 = the item itself) ---------------------------------------------

Bool Function CanPay(Actor akPlayer, Int aiSlot, Int aiFamily, Int aiIndex) Global
    Int n = arc_kittenremote_native.GearCostCount(aiSlot, aiFamily, aiIndex)
    Int k = 0
    While k < n
        Form f = arc_kittenremote_native.GearCostForm(aiSlot, aiFamily, aiIndex, k)
        If !f || akPlayer.GetItemCount(f) < arc_kittenremote_native.GearCostAmount(aiSlot, aiFamily, aiIndex, k)
            Return false
        EndIf
        k += 1
    EndWhile
    Return true
EndFunction

Function Pay(Actor akPlayer, Int aiSlot, Int aiFamily, Int aiIndex) Global
    Int n = arc_kittenremote_native.GearCostCount(aiSlot, aiFamily, aiIndex)
    Int k = 0
    While k < n
        Form f = arc_kittenremote_native.GearCostForm(aiSlot, aiFamily, aiIndex, k)
        If f
            akPlayer.RemoveItem(f, arc_kittenremote_native.GearCostAmount(aiSlot, aiFamily, aiIndex, k), true)
        EndIf
        k += 1
    EndWhile
EndFunction

; "3 Titanium (have 5), 2 Tungsten (have 0)"
String Function CostText(Actor akPlayer, Int aiSlot, Int aiFamily, Int aiIndex) Global
    String text = ""
    Int n = arc_kittenremote_native.GearCostCount(aiSlot, aiFamily, aiIndex)
    Int k = 0
    While k < n
        Form f = arc_kittenremote_native.GearCostForm(aiSlot, aiFamily, aiIndex, k)
        Int have = 0
        If f
            have = akPlayer.GetItemCount(f)
        EndIf
        If k > 0
            text += ", "
        EndIf
        text += arc_kittenremote_native.GearCostAmount(aiSlot, aiFamily, aiIndex, k) + " " + arc_kittenremote_native.GearCostName(aiSlot, aiFamily, aiIndex, k) + " (have " + have + ")"
        k += 1
    EndWhile
    Return text
EndFunction

; "" = allowed; otherwise why not: the player level, or the game's research project for that mod (the kitten can use a
; vanilla mod once the player could craft it).
String Function GateText(Actor akPlayer, Int aiSlot, Int aiFamily, Int aiIndex) Global
    Int lvl = arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 2) as Int
    If akPlayer.GetLevel() < lvl
        Return "needs level " + lvl
    EndIf
    String rp = arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 3)
    If rp != ""
        ResearchProject project = arc_kittenremote_native.FormByEditorID(rp) as ResearchProject
        If project && !Game.IsResearchComplete(project)
            Return "needs research " + rp
        EndIf
    EndIf
    Return ""
EndFunction

; --- actions -----------------------------------------------------------------------------------

Function Hud(String asText) Global
    Debug.Notification(asText)
    Debug.Trace("arc_kittengear: " + asText)
EndFunction

; Make an item (the dock's "Make" button). The ledger of a remade item starts empty.
Bool Function Make(Actor akPlayer, Actor akKitten, Int aiSlot) Global
    Form item = ItemForm(aiSlot)
    If !item
        Hud("Kitten gear: the item is missing (kitten set without the gear records?).")
        Return false
    EndIf
    If Owns(akPlayer, aiSlot)
        Return false
    EndIf
    If !CanPay(akPlayer, aiSlot, -1, 0)
        Hud("Kitten gear: " + ItemName(aiSlot) + " needs " + CostText(akPlayer, aiSlot, -1, 0) + ".")
        Return false
    EndIf
    Pay(akPlayer, aiSlot, -1, 0)
    akPlayer.AddItem(item, 1, true)
    arc_dynav.Set(akPlayer, OwnAV(aiSlot), 1.0)
    Int f = 0
    While f < 6
        arc_dynav.Set(akPlayer, FamAV(aiSlot, f), 0.0)
        f += 1
    EndWhile
    arc_dynav.Set(akPlayer, TuneAV(aiSlot), 0.0)
    Hud("Kitten gear: " + ItemName(aiSlot) + " made.")
    ApplyGear(akKitten)
    Return true
EndFunction

Bool Function Fit(Actor akPlayer, Actor akKitten, Int aiSlot, Int aiFamily, Int aiIndex) Global
    Return FitChecked(akPlayer, akKitten, aiSlot, aiFamily, aiIndex, true)
EndFunction

Bool Function FitChecked(Actor akPlayer, Actor akKitten, Int aiSlot, Int aiFamily, Int aiIndex, Bool abGate) Global
    If !Owns(akPlayer, aiSlot)
        Hud("Kitten gear: make the " + ItemName(aiSlot) + " first.")
        Return false
    EndIf
    ObjectMod m = OptionMod(aiSlot, aiFamily, aiIndex)
    If !m
        Hud("Kitten gear: that mod is not loaded.")
        Return false
    EndIf
    If Fitted(akPlayer, aiSlot, aiFamily) == aiIndex
        Return false
    EndIf
    String why = ""
    If abGate
        why = GateText(akPlayer, aiSlot, aiFamily, aiIndex)
    EndIf
    If why != ""
        Hud("Kitten gear: " + arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 1) + " " + why + ".")
        Return false
    EndIf
    If !CanPay(akPlayer, aiSlot, aiFamily, aiIndex)
        Hud("Kitten gear: needs " + CostText(akPlayer, aiSlot, aiFamily, aiIndex) + ".")
        Return false
    EndIf
    Pay(akPlayer, aiSlot, aiFamily, aiIndex)
    Form item = ItemForm(aiSlot)
    Int old = Fitted(akPlayer, aiSlot, aiFamily)
    If old >= 0
        ObjectMod oldMod = OptionMod(aiSlot, aiFamily, old)
        If oldMod
            akPlayer.RemoveModFromInventoryItem(item, oldMod)
        EndIf
    EndIf
    arc_dynav.Set(akPlayer, FamAV(aiSlot, aiFamily), (aiIndex + 1) as Float)
    ; Shown on the item (and seen by Mod Assembly); the kitten's numbers come from the ledger either way.
    Bool shown = akPlayer.AttachModToInventoryItem(item, m)
    Debug.Trace("arc_kittengear.Fit slot " + aiSlot + " family " + aiFamily + " -> " + arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 0) + " attached to the item: " + shown)
    Hud("Kitten gear: " + arc_kittenremote_native.GearOptionField(aiSlot, aiFamily, aiIndex, 1) + " fitted to the " + ItemName(aiSlot) + ".")
    ApplyGear(akKitten)
    Return true
EndFunction

; Take a fitted mod off (no refund).
Bool Function Clear(Actor akPlayer, Actor akKitten, Int aiSlot, Int aiFamily) Global
    Int old = Fitted(akPlayer, aiSlot, aiFamily)
    If old < 0
        Return false
    EndIf
    ObjectMod oldMod = OptionMod(aiSlot, aiFamily, old)
    Form item = ItemForm(aiSlot)
    If oldMod && item
        akPlayer.RemoveModFromInventoryItem(item, oldMod)
    EndIf
    arc_dynav.Set(akPlayer, FamAV(aiSlot, aiFamily), 0.0)
    ApplyGear(akKitten)
    Return true
EndFunction

; Tune an item whose quality is at the top tier: +10 hull, the item's own cost again.
Bool Function Tune(Actor akPlayer, Actor akKitten, Int aiSlot) Global
    If !Owns(akPlayer, aiSlot) || !TopQuality(akPlayer, aiSlot)
        Hud("Kitten gear: tuning needs the top quality tier first.")
        Return false
    EndIf
    If Tunes(akPlayer, aiSlot) >= TunesAllowed(akPlayer)
        Hud("Kitten gear: the next tune needs level " + (85 + 10 * Tunes(akPlayer, aiSlot)) + ".")
        Return false
    EndIf
    If !CanPay(akPlayer, aiSlot, -1, 0)
        Hud("Kitten gear: a tune needs " + CostText(akPlayer, aiSlot, -1, 0) + ".")
        Return false
    EndIf
    Pay(akPlayer, aiSlot, -1, 0)
    arc_dynav.Set(akPlayer, TuneAV(aiSlot), (Tunes(akPlayer, aiSlot) + 1) as Float)
    ApplyGear(akKitten)
    Return true
EndFunction

; --- applying -----------------------------------------------------------------------------------

Int Function SlotOfItem(Form akItem) Global
    Int s = 0
    While s < 5
        If akItem && akItem == ItemForm(s)
            Return s
        EndIf
        s += 1
    EndWhile
    Return -1
EndFunction

; Move one actor value to afWant, remembering what was added (no double add after a load or a second call).
Function SetDelta(Actor akKitten, String asName, Int aiAVIF, Float afWant) Global
    String name = "Arc_DAV_KittenGearApplied_" + asName
    Float had = arc_dynav.Get(akKitten, name)
    Float diff = afWant - had
    If diff < 0.001 && diff > -0.001
        Return
    EndIf
    ActorValue av = Game.GetForm(aiAVIF) as ActorValue
    If !av
        Return
    EndIf
    akKitten.ModValue(av, diff)
    arc_dynav.Set(akKitten, name, afWant)
EndFunction

; Re-read the ledger (and any Mod Assembly enchantment on the kit) and apply it to this kitten. Called by the brain
; once per kitten per load, and after every change at the dock.
Function ApplyGear(Actor akKitten) Global
    If !akKitten
        Return
    EndIf
    Actor player = Game.GetPlayer()
    arc_kittenremote_native.GearBegin()
    Int s = 0
    While s < 5
        If Owns(player, s)
            Int nf = arc_kittenremote_native.GearFamilyCount(s)
            Int f = 0
            While f < nf
                Int i = Fitted(player, s, f)
                If i >= 0
                    ObjectMod m = OptionMod(s, f, i)
                    If m
                        arc_kittenremote_native.GearAdd(m)
                    EndIf
                EndIf
                f += 1
            EndWhile
            arc_kittenremote_native.GearAddHull(10.0 * Tunes(player, s))
        EndIf
        s += 1
    EndWhile
    ; Mod Assembly enchantments on the kit (sfcf_modassembly, another session's module): every effect of an assembly
    ; applied to one of our items counts, weakened like a fitted mod. Without the module the count is 0.
    Int n = sfcf_modassembly.InstanceCount()
    Int j = 0
    While j < n
        Int slot = SlotOfItem(sfcf_modassembly.InstanceItem(j))
        If slot >= 0 && Owns(player, slot)
            String asm = sfcf_modassembly.InstanceAssembly(j)
            Int ne = sfcf_modassembly.AssemblyEffectCount(asm)
            Int e = 0
            While e < ne
                arc_kittenremote_native.GearAddEffect(sfcf_modassembly.AssemblyEffectAt(asm, e))
                e += 1
            EndWhile
        EndIf
        j += 1
    EndWhile
    ; Actor values (Starfield.esm AVIFs), as tracked deltas.
    SetDelta(akKitten, "Health", 0x000002D4, arc_kittenremote_native.GearGet(0))
    SetDelta(akKitten, "Armor", 0x000002E3, arc_kittenremote_native.GearGet(1))
    SetDelta(akKitten, "Energy", 0x000002EB, arc_kittenremote_native.GearGet(2))
    SetDelta(akKitten, "EM", 0x00000392, arc_kittenremote_native.GearGet(3))
    SetDelta(akKitten, "Speed", 0x000002DA, arc_kittenremote_native.GearGet(4))
    SetDelta(akKitten, "Carry", 0x000002DC, arc_kittenremote_native.GearGet(5))
    SetDelta(akKitten, "HealRate", 0x000002D7, arc_kittenremote_native.GearGet(13))
    EngineEquip(player, akKitten)
    arc_kittenremote_native.GearCommit(akKitten)
    Debug.Trace("arc_kittengear.ApplyGear " + akKitten + ": " + arc_kittenremote_native.GearTotalText())
EndFunction

; Test switch (default off): also equip the made armor items on the kitten through the engine. Untested on this race
; (two armor addons made the body invisible on 2026-12-11); with it on, the engine applies the items' real mods ON TOP
; of the weakened ledger, so the numbers double. Turning it off brings the items back to the player.
Function SetEngineEquip(Bool abOn) Global
    Actor player = Game.GetPlayer()
    Float v = 0.0
    If abOn
        v = 1.0
    EndIf
    arc_dynav.Set(player, "Arc_DAV_KittenGear_EngineEquip", v)
    Actor k = arc_kittenremote_native.DockKitten()
    If k
        ApplyGear(k)
    EndIf
EndFunction

Function EngineEquip(Actor akPlayer, Actor akKitten) Global
    Bool on = arc_dynav.Get(akPlayer, "Arc_DAV_KittenGear_EngineEquip") > 0.5
    Int s = 1               ; armor only: the claws are never held as a weapon
    While s < 5
        Armor item = ItemForm(s) as Armor
        If item
            If on && arc_dynav.Get(akPlayer, OwnAV(s)) > 0.5 && akPlayer.GetItemCount(item) > 0 && akKitten.GetItemCount(item) == 0
                akPlayer.RemoveItem(item, 1, true, akKitten)
                akKitten.EquipItem(item, true, true)
            ElseIf !on && akKitten.GetItemCount(item) > 0
                akKitten.UnequipItem(item, false, true)
                akKitten.RemoveItem(item, -1, true, akPlayer)
            EndIf
        EndIf
        s += 1
    EndWhile
EndFunction

; --- claws ---------------------------------------------------------------------------------------

; The brain calls this for every melee hit the kitten lands while claw gear gives something (values already weakened).
; Extra damage = the kitten's unarmed damage x ((1 + claw) x (1 + rate) - 1); on a target that has not noticed it,
; x (1 + unaware bonus - noise) on top (noisy gear eats the bonus, quiet gear adds to it). A negative result (a heavy
; handle on a small cat) gives health back to the target: penalties count in full. Bleed and elemental damage tick
; four times, once a second.
Function ClawHit(Actor akKitten, Actor akVictim, Float afClaw, Float afRate, Float afBleed, Float afToxin, Float afSneak, Float afNoise) Global
    If !akKitten || !akVictim || akVictim.IsDead()
        Return
    EndIf
    ActorValue health = Game.GetHealthAV()
    Float base = akKitten.GetValue(Game.GetForm(0x000002DF) as ActorValue)   ; UnarmedDamage
    If base < 4.0
        base = 4.0
    EndIf
    Float mult = (1.0 + afClaw) * (1.0 + afRate) - 1.0
    Bool unaware = akVictim.GetCombatTarget() != akKitten && !akKitten.IsDetectedBy(akVictim)
    If unaware
        Float bonus = afSneak - afNoise
        If bonus < -0.5
            bonus = -0.5
        EndIf
        mult = (1.0 + mult) * (1.0 + bonus) - 1.0
    EndIf
    Float extra = base * mult
    If extra > 0.05
        akVictim.DamageValue(health, extra)
    ElseIf extra < -0.05
        akVictim.RestoreValue(health, -extra)
    EndIf
    Debug.Trace("arc_kittengear.ClawHit " + akVictim + " base " + base + " x " + mult + " = " + extra + " (unaware " + unaware + ")")
    Float tick = afBleed + base * afToxin
    If tick <= 0.0
        Return
    EndIf
    Int i = 0
    While i < 4
        Utility.Wait(1.0)
        If akVictim.IsDead()
            Return
        EndIf
        akVictim.DamageValue(health, tick)
        i += 1
    EndWhile
EndFunction

; --- dock panel ------------------------------------------------------------------------------------

; dockGear: one row per item, "slot|name|made 0/1|make cost|can pay 0/1|bone|on the kitten text|tunes|tune ok 0/1"
; dockGearOpts: one row per option, "slot|family|familyName|index|name|fitted 0/1|cost|can pay 0/1|gate text|on the kitten"
Function PushGear(Actor akKitten) Global
    Actor player = Game.GetPlayer()
    String[] items = new String[5]
    String[] opts = new String[128]
    Int no = 0
    Int s = 0
    While s < 5
        Bool owns = Owns(player, s)
        Int made = 0
        If owns
            made = 1
        EndIf
        Int canMake = 0
        If CanPay(player, s, -1, 0)
            canMake = 1
        EndIf
        Int tuneOk = 0
        If owns && TopQuality(player, s) && Tunes(player, s) < TunesAllowed(player)
            tuneOk = 1
        EndIf
        String gives = ""
        If owns
            Int nf0 = arc_kittenremote_native.GearFamilyCount(s)
            Int f0 = 0
            While f0 < nf0
                Int i0 = Fitted(player, s, f0)
                If i0 >= 0
                    String t = arc_kittenremote_native.GearModText(OptionMod(s, f0, i0))
                    If t != ""
                        If gives != ""
                            gives += "; "
                        EndIf
                        gives += t
                    EndIf
                EndIf
                f0 += 1
            EndWhile
        EndIf
        items[s] = s + "|" + ItemName(s) + "|" + made + "|" + CostText(player, s, -1, 0) + "|" + canMake + "|" + arc_kittenremote_native.GearOptionField(s, -1, 0, 5) + "|" + gives + "|" + Tunes(player, s) + "|" + tuneOk
        If owns
            Int nf = arc_kittenremote_native.GearFamilyCount(s)
            Int f = 0
            While f < nf
                String fam = arc_kittenremote_native.GearFamilyName(s, f)
                Int fitted = Fitted(player, s, f)
                Int nopt = arc_kittenremote_native.GearOptionCount(s, f)
                Int i = 0
                While i < nopt && no < 128
                    Int isFit = 0
                    If i == fitted
                        isFit = 1
                    EndIf
                    Int pay = 0
                    If CanPay(player, s, f, i)
                        pay = 1
                    EndIf
                    opts[no] = s + "|" + f + "|" + fam + "|" + i + "|" + arc_kittenremote_native.GearOptionField(s, f, i, 1) + "|" + isFit + "|" + CostText(player, s, f, i) + "|" + pay + "|" + GateText(player, s, f, i) + "|" + arc_kittenremote_native.GearModText(OptionMod(s, f, i))
                    no += 1
                    i += 1
                EndWhile
                f += 1
            EndWhile
        EndIf
        s += 1
    EndWhile
    ; Papyrus arrays cannot shrink: copy the used rows into one of the right size (new takes a variable size).
    Int size = no
    If size < 1
        size = 1
    EndIf
    String[] used = new String[size]
    Int c = 0
    While c < no
        used[c] = opts[c]
        c += 1
    EndWhile
    OSFUI.SetViewStrings("arendeth.robokitten", "dockGear", items)
    OSFUI.SetViewStrings("arendeth.robokitten", "dockGearOpts", used)
EndFunction

; View actions: gearShow (send the rows), gearMake (slot), gearFit (slot * 1000 + family * 100 + index),
; gearClear (slot * 10 + family), gearTune (slot).
Function OnAction(String asAction, String[] asArgs) Global
    Actor player = Game.GetPlayer()
    Actor k = arc_kittenremote_native.DockKitten()
    Int arg = 0
    If asArgs && asArgs.Length > 0
        arg = asArgs[0] as Int
    EndIf
    If asAction == "gearMake"
        Make(player, k, arg)
    ElseIf asAction == "gearFit"
        Fit(player, k, arg / 1000, (arg % 1000) / 100, arg % 100)
    ElseIf asAction == "gearClear"
        Clear(player, k, arg / 10, arg % 10)
    ElseIf asAction == "gearTune"
        Tune(player, k, arg)
    EndIf
    PushGear(k)
EndFunction

; --- bot entries (ModBot cannot pass string arrays) -------------------------------------------------

Bool Function TestMake(Int aiSlot) Global
    Return Make(Game.GetPlayer(), arc_kittenremote_native.DockKitten(), aiSlot)
EndFunction

; Fit by EditorID, paying, without the level / research gate (the bot cannot finish research projects).
Bool Function TestFit(Int aiSlot, String asOmod) Global
    Int nf = arc_kittenremote_native.GearFamilyCount(aiSlot)
    Int f = 0
    While f < nf
        Int n = arc_kittenremote_native.GearOptionCount(aiSlot, f)
        Int i = 0
        While i < n
            If arc_kittenremote_native.GearOptionField(aiSlot, f, i, 0) == asOmod
                Return FitChecked(Game.GetPlayer(), arc_kittenremote_native.DockKitten(), aiSlot, f, i, false)
            EndIf
            i += 1
        EndWhile
        f += 1
    EndWhile
    Debug.Trace("arc_kittengear.TestFit: " + asOmod + " is not a choice for slot " + aiSlot)
    Return false
EndFunction

; Undo everything the bot did: ledger cleared, items removed, deltas back to 0.
Function TestReset() Global
    Actor player = Game.GetPlayer()
    Int s = 0
    While s < 5
        Form item = ItemForm(s)
        If item && player.GetItemCount(item) > 0
            player.RemoveItem(item, -1, true)
        EndIf
        arc_dynav.Set(player, OwnAV(s), 0.0)
        Int f = 0
        While f < 6
            arc_dynav.Set(player, FamAV(s, f), 0.0)
            f += 1
        EndWhile
        arc_dynav.Set(player, TuneAV(s), 0.0)
        s += 1
    EndWhile
    Actor k = arc_kittenremote_native.DockKitten()
    If k
        ApplyGear(k)
    EndIf
EndFunction
