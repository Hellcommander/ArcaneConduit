Scriptname arc_spellart Native Hidden

; The C++ registry owns the lifetime. Do not suspend with temporary references in locals.
Bool Function Check(Int ticket, Int objectID, Bool bindNow) Global Native

Function Spawn(Int ticket, Int localID, Int ownerID, Float x, Float y, Float z) Global
    If !Check(ticket, 0, false) || !Game.IsPluginInstalled("ArcaneConduit_SpellVisuals.esm")
        Return
    EndIf
    Static model = Game.GetFormFromFile(localID, "ArcaneConduit_SpellVisuals.esm") as Static
    Actor owner = Game.GetForm(ownerID) as Actor
    If !model || !owner || !owner.Is3DLoaded()
        Return
    EndIf
    ObjectReference art = owner.PlaceAtMe(model, 1, false, true, false)
    owner = None
    If !art
        Return
    EndIf
    Int objectID = art.GetFormID()
    art.SetPosition(x, y, z)
    If Check(ticket, objectID, true)
        art.Enable(false)
        While art && Check(ticket, objectID, false)
            art = None
            Utility.Wait(0.10)
            art = Game.GetForm(objectID) as ObjectReference
            If art && art.GetBaseObject() != model
                Return
            EndIf
        EndWhile
    EndIf
    If art
        art.Disable(false)
        art.Delete()
    EndIf
EndFunction
