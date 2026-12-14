ScriptName arc_shellguard Hidden
; Run on game load and entering a location. Only the LivingShark shell
; form can be reclaimed. Check the actual owner link, not just proximity.
Function Sweep(Actor observer) Global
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
EndFunction
