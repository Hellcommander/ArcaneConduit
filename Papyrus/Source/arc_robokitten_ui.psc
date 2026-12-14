ScriptName arc_robokitten_ui
{Robo-Kitten command wheel (OSF UI view arendeth.robokitten/command): a radial menu in place of a
branching message box. MadScience.dll (ARC::RoboKitten) calls BindUi once per game session, since
OSF UI forgets registrations on load, and OpenFromRemote when the Kitten Remote is used. The pick
comes back as the view action "command" with the button code, which goes straight to the DLL
(arc_kittenremote_native.Choose), so the decision code stays native.}


Function BindUi() Global
    If OSFUI.GetVersion() <= 0
        Return
    EndIf
    OSFUI.RegisterForViewActionsArgsStatic("arc_robokitten_ui", "OnUIAction", "arendeth.robokitten")
    OSFUI.RegisterForHotkeyStatic("arc_robokitten_ui", "OnHotkey", "arendeth.robokitten", "OpenWheelKey")
EndFunction

; The remote was used. Using an aid item consumes it, so give it back silently, then open the wheel;
; without OSF UI fall back to the message box.
Function OpenFromRemote(Form akMenuForm, Form akRemote) Global
    Actor player = Game.GetPlayer()
    If akRemote && player.GetItemCount(akRemote) < 1
        player.AddItem(akRemote, 1, true)
    EndIf
    If OSFUI.GetVersion() > 0 && OSFUI.Open("arendeth.robokitten/command")
        Return
    EndIf
    arc_robokitten.ShowRemote(akMenuForm, akRemote)
EndFunction

; Hotkey (OSF Settings: OpenWheelKey, default F6).
Function OnHotkey() Global
    OSFUI.Open("arendeth.robokitten/command")
EndFunction

; ---------------------------------------------------------------------------------------------
; Dock panel (view arendeth.robokitten/dock; user 2026-12-11: "a gui that updates with charge status and other
; data when pet is charging including the option to repair it"). Opened by activating a Kitten Dock that has a
; working kitten, or from the wheel (CARE: Dock panel). The view sends "dockRefresh" twice a second while open;
; nothing runs while it is closed.
Bool Function OpenDock() Global
    If OSFUI.GetVersion() <= 0
        Return false
    EndIf
    PushDock()
    Return OSFUI.Open("arendeth.robokitten/dock")
EndFunction

; dockStatus = the brain's row (arc_kittenremote_native.DockStatus);
; dockExtra = "level|xp|xpNext|bond|bondName|plating|blades|servos|optics|core|repairCost|titanium|hasDock".
Function PushDock() Global
    Actor k = arc_kittenremote_native.DockKitten()
    String row = arc_kittenremote_native.DockStatus()
    If !k || row == ""
        OSFUI.SetViewString("arendeth.robokitten", "dockStatus", "")
        Return
    EndIf
    Float xp = k.GetValue(arc_robokitten.GrowthAV(0))
    Int lvl = arc_robokitten.LevelFor(xp)
    Int xpNext = 0
    If lvl < 20
        xpNext = (30.0 * (lvl + 1) * lvl) as Int
    EndIf
    Int bond = k.GetValue(arc_robokitten.GrowthAV(2)) as Int
    Int hasDock = 0
    If arc_kittenremote_native.DockOf(k)
        hasDock = 1
    EndIf
    String extra = lvl + "|" + (xp as Int) + "|" + xpNext + "|" + bond + "|" + arc_robokitten.BondName(bond)
    Int i = 0
    While i < 5
        extra += "|" + arc_robokitten.GetMark(k, i)
        i += 1
    EndWhile
    extra += "|" + arc_robokitten.RepairCost(k) + "|" + Game.GetPlayer().GetItemCount(Game.GetForm(0x0000556D)) + "|" + hasDock
    ; dockParts = five rows, one per part (arc_robokitten.PartRow): mark, next mark, gate, cost, affordable.
    String[] parts = new String[5]
    i = 0
    While i < 5
        parts[i] = arc_robokitten.PartRow(Game.GetPlayer(), k, i)
        i += 1
    EndWhile
    OSFUI.SetViewStrings("arendeth.robokitten", "dockParts", parts)
    OSFUI.SetViewString("arendeth.robokitten", "dockExtra", extra)
    OSFUI.SetViewString("arendeth.robokitten", "dockStatus", row)
EndFunction

Function OnDockAction(String asAction, String[] asArgs = None) Global
    If asAction == "dockRefresh"
        PushDock()
    ElseIf asAction == "dockRepair"
        Actor k = arc_kittenremote_native.DockKitten()
        If k
            arc_robokitten.Repair(Game.GetPlayer(), k, arc_kittenremote_native.DockOf(k))
        EndIf
        PushDock()
    ElseIf asAction == "dockUpgrade"
        Actor k = arc_kittenremote_native.DockKitten()
        If k && asArgs && asArgs.Length > 0
            arc_robokitten.UpgradePart(Game.GetPlayer(), k, asArgs[0] as Int)
        EndIf
        PushDock()
    ElseIf asAction == "dockSend"
        arc_kittenremote_native.Choose(18)
        PushDock()
    ElseIf asAction == "dockFollow"
        arc_kittenremote_native.Choose(0)
        PushDock()
    ElseIf asAction == "dockMenu"
        OSFUI.Close("arendeth.robokitten/dock")
        ; 2026-12-11 (user: after "Pack it for travel" the player started running by itself): the panel captured input;
        ; let the game take keys back before the message box opens, so no key press is split between the two menus.
        Utility.Wait(0.25)
        Actor k = arc_kittenremote_native.DockKitten()
        arc_kittendock dock = None
        If k
            dock = arc_kittenremote_native.DockOf(k) as arc_kittendock
        EndIf
        If dock
            dock.ShowMenu()
        EndIf
    ElseIf asAction == "dockClose"
        OSFUI.Close("arendeth.robokitten/dock")
    ElseIf asAction == "gearShow"
        arc_kittengear.PushGear(arc_kittenremote_native.DockKitten())
    ElseIf asAction == "gearMake" || asAction == "gearFit" || asAction == "gearClear" || asAction == "gearTune"
        ; Equipment block (arc_kittengear, 2026-12-11): its rows are sent on gearShow and after each change only,
        ; not with the twice-a-second refresh.
        arc_kittengear.OnAction(asAction, asArgs)
        PushDock()
    EndIf
EndFunction

; Bot test entry (ModBot cannot pass a string array): the panel's Upgrade button for one slot.
Bool Function TestUpgrade(Int aiSlot) Global
    Actor k = arc_kittenremote_native.DockKitten()
    If !k
        Return false
    EndIf
    Bool ok = arc_robokitten.UpgradePart(Game.GetPlayer(), k, aiSlot)
    PushDock()
    Return ok
EndFunction

Function OnUIAction(String asAction, String[] asArgs) Global
    If asAction == "command"
        OSFUI.Close("arendeth.robokitten/command")
        If asArgs && asArgs.Length > 0
            arc_kittenremote_native.Choose(asArgs[0] as Int)
        EndIf
    ElseIf asAction == "rename"
        OSFUI.Close("arendeth.robokitten/command")
        If asArgs && asArgs.Length > 0
            arc_kittenremote_native.Rename(asArgs[0])
        EndIf
    ElseIf asAction == "close"
        OSFUI.Close("arendeth.robokitten/command")
    ElseIf asAction == "dockPanel"
        OSFUI.Close("arendeth.robokitten/command")
        OpenDock()
    Else
        OnDockAction(asAction, asArgs)
    EndIf
EndFunction
