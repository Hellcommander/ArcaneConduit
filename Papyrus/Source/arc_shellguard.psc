ScriptName arc_shellguard Hidden
; Run on game load and entering a location. Only a matched living shell
; form can be reclaimed. Check the actual owner link, not just proximity.
Function Sweep(Actor observer) Global
    If observer == Game.GetPlayer()
        arc_shipgrowth.Ensure(Game.GetPlayerHomeSpaceShip())
    EndIf
    SweepBody(observer, 0x804, 0x805)
    SweepBody(observer, 0x828, 0x829)
    SweepBody(observer, 0x830, 0x831)
    SweepBody(observer, 0x838, 0x839)
    SweepBody(observer, 0x840, 0x841)
    SweepBody(observer, 0x848, 0x849)
    SweepBody(observer, 0x850, 0x851)
    SweepBody(observer, 0x855, 0x856)
    SweepBody(observer, 0x85B, 0x85C)
    SweepBody(observer, 0x860, 0x861)
    SweepBody(observer, 0x868, 0x869)
    Form solid = Game.GetFormFromFile(0x857, "ArcaneConduit_LivingShips.esm")
    If solid
        ObjectReference[] links = observer.FindAllReferencesOfType(solid, 180.0)
        int k = 0
        While links && k < links.Length
            ObjectReference part = links[k]
            If part && !part.IsDeleted() && !part.IsDisabled()
                arc_livingshell owner = part.GetLinkedRef() as arc_livingshell
                If !owner || !owner.OwnsTail(part)
                    part.DisableNoWait()
                    part.Delete()
                EndIf
            EndIf
            k += 1
        EndWhile
    EndIf
EndFunction

Function SweepBody(Actor observer, int actorID, int shellID) Global
    Form shellBase = Game.GetFormFromFile(shellID, "ArcaneConduit_LivingShips.esm")
    Form sharkBase = Game.GetFormFromFile(actorID, "ArcaneConduit_LivingShips.esm")
    If !shellBase || !sharkBase
        Return
    EndIf
    ObjectReference[] shells = observer.FindAllReferencesOfType(shellBase, 150.0)
    int i = 0
    While i < shells.Length
        ObjectReference candidate = shells[i]
        If candidate && !candidate.IsDeleted() && candidate.GetBaseObject() == shellBase
            ObjectReference[] actors = candidate.FindAllReferencesOfType(sharkBase, 150.0)
            int j = 0
            arc_livingshell linked = candidate.GetLinkedRef() as arc_livingshell
            bool owned = linked && linked.OwnsShell(candidate)
            While j < actors.Length && !owned
                arc_livingshell shark = actors[j] as arc_livingshell
                If shark && shark.OwnsShell(candidate)
                    owned = true
                EndIf
                j += 1
            EndWhile
            If !owned
                candidate.DisableNoWait()
                candidate.Delete()
            EndIf
        EndIf
        i += 1
    EndWhile
    If shellID == 0x851 || shellID == 0x856 || shellID == 0x85C ; Pilot-only cabin
        Return
    EndIf
    SweepStation(observer, shellID + 1)
    SweepStation(observer, shellID + 2)
    SweepStation(observer, shellID + 3)
EndFunction

; Only reclaim tagged furniture whose shark no longer lists it.
; Legacy unlinked benches are adopted by FitStation on the next landed tick.
Function SweepStation(Actor observer, int localID) Global
    Form furnitureBase = Game.GetFormFromFile(localID, "ArcaneConduit_LivingShips.esm")
    If !furnitureBase
        Return
    EndIf
    ObjectReference[] nearby = observer.FindAllReferencesOfType(furnitureBase, 150.0)
    int i = 0
    While nearby && i < nearby.Length
        ObjectReference bench = nearby[i]
        If bench && !bench.IsDeleted() && bench.GetBaseObject() == furnitureBase
            arc_livingshell owner = bench.GetLinkedRef() as arc_livingshell
            If owner && !owner.OwnsStation(bench) && !bench.IsFurnitureInUse()
                bench.BlockActivation(true, true)
                If !bench.IsFurnitureInUse() && !owner.OwnsStation(bench)
                    bench.SetLinkedRef(None)
                    bench.DisableNoWait()
                    bench.Delete()
                EndIf
            EndIf
        EndIf
        i += 1
    EndWhile
EndFunction
