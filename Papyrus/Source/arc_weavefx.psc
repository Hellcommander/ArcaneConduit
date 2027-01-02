Scriptname arc_weavefx Native Hidden

; The VM owns only temporary visual references. The DLL owns the cast,
; motion, collision, energy, and the token's lifetime.
Bool Function Attach(Int ticket, ObjectReference visual) Global Native
Float Function ReadPose(Int ticket, Int axis) Global Native

Function Spawn(Int ticket, Int localID, ObjectReference anchor) Global
    If !anchor || ReadPose(ticket, 3) < 0
        Return
    EndIf
    Form asset = Game.GetFormFromFile(localID, "AstralWeave.esm")
    If !asset
        Return
    EndIf
    ObjectReference visual = anchor.PlaceAtMe(asset, 1, false, true, false)
    If !visual
        Return
    EndIf
    Bool lightSource = localID >= 2051
    Bool shown = false
    Float heartbeat = -1.0
    Float lastX = 0
    Float lastY = 0
    Float lastZ = 0
    Int remaining = 220
    If Attach(ticket, visual)
        While remaining > 0
            Float size = ReadPose(ticket, 3)
            If size < 0
                remaining = 0
            Else
                If size > 0
                    If lightSource || !shown
                        Float x = ReadPose(ticket, 0)
                        Float y = ReadPose(ticket, 1)
                        Float z = ReadPose(ticket, 2)
                        If ReadPose(ticket, 3) < 0
                            visual.Disable(false)
                            visual.Delete()
                            Return
                        EndIf
                        If !shown || x != lastX || y != lastY || z != lastZ
                            visual.SetPosition(x, y, z)
                            lastX = x
                            lastY = y
                            lastZ = z
                        EndIf
                    EndIf
                    ; Native TickLights applies scale on the game thread.
                    If !shown
                        If !lightSource
                            visual.SetScale(size)
                        EndIf
                        visual.Enable(false)
                        shown = true
                    EndIf
                ElseIf shown
                    visual.Disable(false)
                    shown = false
                EndIf
                remaining -= 1
                If lightSource
                    ; Renew only while a producer is publishing poses.
                    Float mark = ReadPose(ticket, 4)
                    If mark >= 0 && mark != heartbeat
                        heartbeat = mark
                        remaining = 220
                    EndIf
                    Utility.Wait(0.02)
                Else
                    Utility.Wait(0.08)
                EndIf
            EndIf
        EndWhile
    EndIf
    visual.Disable(false)
    visual.Delete()
EndFunction
