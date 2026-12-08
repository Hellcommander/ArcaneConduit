Scriptname arc_riftdungeon extends ObjectReference
{Infinite Rift controls. Entered from the Veil Mire cave (ArcaneConduit_Rift.esm).
 Mode 0 enter/resume, 1 next floor, 2 back to the cave (run kept),
 3 leave to the entrance, 4 Song Beacon regen, 5 Bloom Cache.}

Int Property Mode Auto

Event OnLoad()
    If Mode == 5
        SyncBloom()
        StartTimer(2.0, 9)
    EndIf
EndEvent

Event OnTimer(int aiTimerID)
    If aiTimerID == 9 && Mode == 5
        SyncBloom()
        StartTimer(2.0, 9)
    EndIf
EndEvent

Function SyncBloom()
    If !arc_conduitbridge.IsPluginActive() || !arc_conduitbridge.PlayerInRift()
        Disable(False)
        Return
    EndIf
    If arc_conduitbridge.CanClaimRiftBloom()
        Enable(False)
    Else
        Disable(False)
    EndIf
EndFunction

Event OnActivate(ObjectReference akActionRef)
    Actor player = akActionRef as Actor
    If player != Game.GetPlayer()
        Return
    EndIf
    If !arc_conduitbridge.IsPluginActive()
        Debug.Notification("The Rift is silent.")
        Return
    EndIf

    If Mode == 0
        Board(player)
    ElseIf Mode == 1
        Advance(player)
    ElseIf Mode == 2
        ReturnStart(player)
    ElseIf Mode == 3
        ExitSpine(player)
    ElseIf Mode == 4
        RegenFloor(player)
    ElseIf Mode == 5
        ClaimBloom(player)
    EndIf
EndEvent

Function Board(Actor player)
    If !arc_conduitbridge.CanBoardRift()
        Debug.Notification(arc_conduitbridge.GetRiftHudLine())
        Return
    EndIf
    If !arc_conduitbridge.TryBoardRift()
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetRiftFloorSpawn()
    If dest == None
        Debug.Notification("Floor spawn marker missing.")
        Return
    EndIf
    FadeTo(player, dest)
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function Advance(Actor player)
    If !arc_conduitbridge.CanAdvanceRift()
        Debug.Notification("Gate refuses — spend essence or finish this pocket.")
        Return
    EndIf
    If !arc_conduitbridge.TryAdvanceRift()
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetRiftFloorSpawn()
    If dest == None
        Return
    EndIf
    FadeTo(player, dest)
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function ReturnStart(Actor player)
    If !arc_conduitbridge.ReturnRiftToStart()
        Debug.Notification("No live run to return.")
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetRiftAnchor()
    If dest == None
        Return
    EndIf
    FadeTo(player, dest)
    Debug.Notification("Veil Mire. The Rift waits behind you.")
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function ExitSpine(Actor player)
    If !arc_conduitbridge.ExitRiftToSpine()
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetRiftSpine()
    If dest == None
        dest = arc_conduitbridge.GetAnchorageMarker()
    EndIf
    If dest == None
        Debug.Notification("Spine exterior marker missing.")
        Return
    EndIf
    FadeTo(player, dest)
    Debug.Notification("Out of the Rift. Wet stone and cap-light.")
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function RegenFloor(Actor player)
    If !arc_conduitbridge.RegenerateRiftFloor()
        Debug.Notification("Song Beacon finds nothing to retune.")
        Return
    EndIf
    ObjectReference dest = arc_conduitbridge.GetRiftFloorSpawn()
    If dest != None
        FadeTo(player, dest)
    EndIf
    Debug.Notification("Phase Drift. Floor reshaped.")
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function ClaimBloom(Actor player)
    If !arc_conduitbridge.CanClaimRiftBloom()
        If arc_conduitbridge.IsRiftBossFloor()
            Debug.Notification("The Warden still guards its cache.")
        Else
            Debug.Notification("Bloom Cache is empty this floor.")
        EndIf
        Return
    EndIf
    If !arc_conduitbridge.ClaimRiftBloom()
        Return
    EndIf

    ; Tiered, seeded loot: deeper / more corrupted / boss floors roll from the
    ; strong end of Arc_FLST_RiftRewards and grant more items.
    Int count = arc_conduitbridge.GetRiftRewardCount()
    Int i = 0
    While i < count
        Form loot = arc_conduitbridge.GetRiftRewardItem()
        If loot != None
            player.AddItem(loot, 1)
        EndIf
        i += 1
    EndWhile
    If arc_conduitbridge.IsRiftBossFloor()
        Debug.Notification("The Warden falls. Its cache splits open.")
    EndIf

    ; Prefer a seed imprint when Anchorage Bloom allows it.
    If arc_conduitbridge.CanClaimAnchorage(1)
        If arc_conduitbridge.ClaimAnchorage(1)
            Keyword hull = arc_conduitbridge.GetBiometalKeyword()
            SpaceshipReference ship = player.GetSpaceship()
            If hull != None && ship != None
                ship.AddKeyword(hull)
            EndIf
            Debug.Notification("Brood egg takes root — Hatchling imprint.")
        EndIf
    Else
        Debug.Notification("Bloom Cache opens. Seedstock secured.")
    EndIf
    Debug.Notification(arc_conduitbridge.GetRiftHudLine())
EndFunction

Function FadeTo(Actor player, ObjectReference dest)
    ; On foot: the Rift is entered from the Veil Mire cave, never by ship.
    Game.FadeOutGame(True, True, 0.0, 0.45, True)
    player.MoveTo(dest)
    Utility.Wait(0.35)
    Game.FadeOutGame(False, True, 0.0, 0.7)
EndFunction
