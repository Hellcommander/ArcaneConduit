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
    EndIf
EndFunction
