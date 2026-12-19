ScriptName arc_shellguard Hidden
; Run on game load and entering a location. Only the LivingShark shell
; form can be reclaimed. Check the actual owner link, not just proximity.
Function Sweep(Actor observer) Global
    If observer == Game.GetPlayer()
        arc_shipgrowth.Ensure(Game.GetPlayerHomeSpaceShip())
    EndIf
    Form shellBase = Game.GetFormFromFile(0x805, "ArcaneConduit_LivingShips.esm")
    Form sharkBase = Game.GetFormFromFile(0x804, "ArcaneConduit_LivingShips.esm")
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
    SweepStation(observer, 0x806)
    SweepStation(observer, 0x807)
    SweepStation(observer, 0x808)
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
