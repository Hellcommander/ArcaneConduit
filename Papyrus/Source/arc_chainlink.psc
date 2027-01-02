Scriptname arc_chainlink Native Hidden

Bool Function Alive(Int ticket, ObjectReference part) Global Native

Function PlaceById(Int ticket, Int baseID, Int anchorID, Float x, Float y, Float z) Global
    ObjectReference anchor
    If anchorID == 0x14
        anchor = Game.GetPlayer()
    Else
        anchor = Game.GetForm(anchorID) as ObjectReference
    EndIf
    If anchor && anchor.GetFormID() == anchorID
        Place(ticket,baseID,anchor,x,y,z)
    EndIf
EndFunction

; Keep the original entry for callers still using typed references.
Function Place(Int ticket, Int baseID, ObjectReference anchor, Float x, Float y, Float z) Global
    Form linkBase = Game.GetForm(baseID)
    If !anchor || !linkBase || !Alive(ticket, None)
        Return
    EndIf
    ; Spawn enabled at the joint. A disabled reference may never receive a 3D root.
    Float[] delta = new Float[3]
    delta[0] = x - anchor.GetPositionX()
    delta[1] = y - anchor.GetPositionY()
    delta[2] = z - anchor.GetPositionZ()
    If !Alive(ticket,None)
        Return
    EndIf
    ObjectReference part = anchor.PlaceAtMe(linkBase, 1, false, false, true, delta, None, false)
    If !part
        Return
    EndIf
    part.BlockActivation(true)
    ; Never publish an unready object. Polling is bounded so an unloaded
    ; cell or an expired lease cannot strand this stack in WaitFor3DLoad.
    Int attempts = 0
    While part && !part.Is3DLoaded() && attempts < 25 && Alive(ticket,None)
        attempts += 1
        If attempts == 10 && part.GetBaseObject() == linkBase
            part.Disable(false)
            part.EnableNoWait(false)
        EndIf
        Utility.Wait(0.04)
    EndWhile
    If part && part.GetBaseObject() == linkBase && part.Is3DLoaded() && Alive(ticket,None)
        part.SetMotionType(part.Motion_Dynamic,true)
        If Alive(ticket,part)
            While part && part.GetBaseObject() == linkBase && Alive(ticket,part)
                Utility.Wait(0.12)
            EndWhile
        EndIf
    EndIf
    If part && part.GetBaseObject() == linkBase
        part.Disable(false)
        part.Delete()
    EndIf
EndFunction


; DynamicForms owns the reference lifetime. Never delete or move a reused
; pooled link here, and check the exact lease again after each latent wait.
Function Wake(Int ticket, ObjectReference part) Global
    If !part || !Alive(ticket,part)
        Return
    EndIf
    part.BlockActivation(true)
    Int tries = 0
    While part && !part.Is3DLoaded() && tries < 20 && Alive(ticket,part)
        Utility.Wait(0.04)
        tries += 1
    EndWhile
    If part && part.Is3DLoaded() && Alive(ticket,part)
        part.SetMotionType(part.Motion_Dynamic,true)
    EndIf
EndFunction
