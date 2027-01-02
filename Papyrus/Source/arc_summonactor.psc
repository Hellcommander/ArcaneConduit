Scriptname arc_summonactor Native Hidden

; -1 retires this specific actor, 0 is idle, other values are hostile form IDs.
Int Function Command(Int ticket, ObjectReference body, Bool bindNow) Global Native

; Summon bodies are temporary references and are not in the save. A stack suspended in a Wait
; with one in a variable logs "failed to get object from variable" when a save is loaded, so the
; loops keep the body's form ID and look the actor up again after every wait (None after a load).
Actor Function BodyOf(Int bodyID) Global
    If bodyID == 0
        Return None
    EndIf
    Return Game.GetForm(bodyID) as Actor
EndFunction

; PathToReference can suspend. Keep it off the lifetime/cleanup stack.
Function Follow(Int bodyID, Actor owner, Int ticket) Global
    Actor body = BodyOf(bodyID)
    If !body
        Return
    EndIf
    Bool probe = Game.IsPluginInstalled("FluxSummons.esm") && body.GetBaseObject() == Game.GetFormFromFile(0x874, "FluxSummons.esm")
    body = None
    Utility.Wait(1.25)
    body = BodyOf(bodyID)
    While body && owner && !body.IsDead() && !owner.IsDead()
        Int order = Command(ticket, body, false)
        If order == -1
            Return
        EndIf
        If !body.GetPlayerControls() && !body.IsInCombat() && (order == 0 || probe) && body.GetDistance(owner) > 4.0 && (owner != Game.GetPlayer() || !arc_shipgrowth.DirectingFollower(bodyID))
            body.PathToReference(owner, 0.9, 1.0, 2.5)
        EndIf
        body = None
        Utility.Wait(0.75)
        body = BodyOf(bodyID)
    EndWhile
EndFunction

; Identify the Flux actor once. Light-plugin IDs can be negative in Papyrus.
Int Function FluxAuraID(ActorBase templateActor) Global
    If !templateActor || !Game.IsPluginInstalled("FluxSummons.esm")
        Return 0
    EndIf
    Int slotID = templateActor.GetFormID() % 4096
    If slotID < 0
        slotID += 4096
    EndIf
    If slotID < 0x804 || slotID > 0xE14 || Game.GetFormFromFile(slotID, "FluxSummons.esm") != templateActor
        Return 0
    EndIf
    If slotID == 0x804 || slotID == 0x808 || slotID == 0xE03
        Return 0x714CA ; Earthbound
    ElseIf slotID == 0x80B || slotID == 0x81A
        Return 0x1454E1 ; Reactive shield
    ElseIf slotID == 0x80E || slotID == 0x823
        Return 0x199E21 ; Frost
    ElseIf slotID == 0x81D || slotID == 0x820 || slotID == 0x826 || slotID == 0x82C
        Return 0x1722C4 ; Reanimation
    ElseIf slotID == 0x82F || slotID == 0x835 || slotID == 0x838 || slotID == 0x868
        Return 0x3BF230 ; Apparition
    ElseIf slotID == 0x829
        Return 0x141504 ; Inner demon
    ElseIf slotID == 0x83B
        Return 0x15C59D ; Life force
    ElseIf slotID == 0x83E || slotID == 0x862 || slotID == 0x885 || slotID == 0xE0B
        Return 0x2452E0 ; Solar flare
    ElseIf slotID == 0x832 || slotID == 0x841 || slotID == 0x844 || slotID == 0x86B
        Return 0xEF400 ; Quantum essence
    ElseIf slotID == 0x865 || slotID == 0xE14
        Return 0x29634D ; Particle beam
    ElseIf slotID == 0x86E || slotID == 0x871 || slotID == 0x874
        Return 0x25267 ; Precognition
    ElseIf slotID == 0x87A || slotID == 0x87F || slotID == 0x882
        Return 0x3BEFB0 ; Healing aura
    ElseIf slotID == 0x877
        Return 0x49DAE ; Parallel self
    EndIf
    Return 0
EndFunction

; Only called after the base form has been verified against FluxSummons.
Int Function ManifestSlot(Int runtimeID) Global
    Int localID = runtimeID % 4096
    If localID < 0
        localID += 4096
    EndIf
    If localID == 0x804
        Return 0x800
    ElseIf localID == 0x808
        Return 0x803
    ElseIf localID == 0x80B
        Return 0x806
    ElseIf localID == 0x80E
        Return 0x809
    ElseIf localID == 0x81A
        Return 0x80C
    ElseIf localID == 0x81D
        Return 0x80F
    ElseIf localID == 0x820
        Return 0x812
    ElseIf localID == 0x823
        Return 0x815
    ElseIf localID == 0x826
        Return 0x818
    ElseIf localID == 0x829
        Return 0x81B
    ElseIf localID == 0x82C
        Return 0x81E
    ElseIf localID == 0x82F
        Return 0x821
    ElseIf localID == 0x832
        Return 0x824
    ElseIf localID == 0x835
        Return 0x827
    ElseIf localID == 0x838
        Return 0x82A
    ElseIf localID == 0x83B
        Return 0x82D
    ElseIf localID == 0x83E
        Return 0x830
    ElseIf localID == 0x841
        Return 0x833
    ElseIf localID == 0x844
        Return 0x836
    ElseIf localID == 0x862
        Return 0x839
    ElseIf localID == 0x865
        Return 0x83C
    ElseIf localID == 0x868
        Return 0x83F
    ElseIf localID == 0x86B
        Return 0x842
    ElseIf localID == 0x86E
        Return 0x845
    ElseIf localID == 0x871
        Return 0x848
    ElseIf localID == 0x874
        Return 0x84B
    ElseIf localID == 0x877
        Return 0x84E
    ElseIf localID == 0x87A
        Return 0x851
    ElseIf localID == 0x87F
        Return 0x854
    ElseIf localID == 0x882
        Return 0x857
    ElseIf localID == 0x885
        Return 0x85A
    ElseIf localID == 0xE03
        Return 0x85D
    ElseIf localID == 0xE0B
        Return 0x860
    ElseIf localID == 0xE14
        Return 0x863
    EndIf
    Return 0
EndFunction

Function Spawn(Actor owner, Int baseID, Int ticket, Float x, Float y, Float z, Float size, Float life) Global
    ActorBase templateActor = Game.GetForm(baseID) as ActorBase
    If !owner || owner.IsDead() || !templateActor
        Return
    EndIf
    Actor body = owner.PlaceAtMe(templateActor, 1, false, true, false) as Actor
    If !body
        Return
    EndIf
    If Command(ticket, body, true) == -1
        body.Delete()
        Return
    EndIf
    Bool decoy = false
    Bool scanner = false
    If Game.IsPluginInstalled("FluxSummons.esm")
        decoy = templateActor == Game.GetFormFromFile(0x877, "FluxSummons.esm")
        scanner = templateActor == Game.GetFormFromFile(0x874, "FluxSummons.esm")
    EndIf
    ; Xeno Master may catch the other Flux summons (FluxSummons_XenoMaster.esm). The decoy and
    ; the scanner only work through this ticket, so Xeno Master is made to refuse them itself.
    Bool xenoMaster = Game.IsPluginInstalled("G231_XenoMaster.esm")
    If xenoMaster && (decoy || scanner)
        body.SetEssential(true)
    EndIf
    body.RemoveFromAllFactions()
    body.SetAttackActorOnSight(false)
    body.SetRelationshipRank(owner, 3)
    Bool friendly = owner == Game.GetPlayer()
    If friendly
        body.SetPlayerTeammate(true, false, false)
        arc_livingdesigner.PassengerChanged(body,true)
    ElseIf owner.GetGroupFaction()
        body.AddToFaction(owner.GetGroupFaction())
    EndIf
    body.SetCanDoCommand(false)
    body.SetScale(size)
    body.SetPosition(x,y,z)
    body.Enable(false)
    body.MoveToNearestNavmeshLocation()
    body.EvaluatePackage()
    Int bodyID = body.GetFormID()
    If !decoy
        Var[] args = new Var[3]
        args[0] = bodyID
        args[1] = owner
        args[2] = ticket
        Utility.CallGlobalFunctionNoWait("arc_summonactor", "Follow", args)
    EndIf
    ; Starfield.esm shaders apply only to the temporary instance.
    EffectShader arrival = Game.GetFormFromFile(0x2E54D, "Starfield.esm") as EffectShader
    EffectShader bond = Game.GetFormFromFile(0x49DAE, "Starfield.esm") as EffectShader
    EffectShader departure = Game.GetFormFromFile(0x2E550, "Starfield.esm") as EffectShader
    ; Only the temporary actor receives these effects. No spell or placed emitter.
    Int auraID = FluxAuraID(templateActor)
    EffectShader aura = None
    EffectShader surge = None
    If auraID != 0 && !decoy
        aura = Game.GetFormFromFile(auraID, "Starfield.esm") as EffectShader
    EndIf
    ; Substitute a complete set or retain the previous vanilla shaders.
    If auraID != 0 && Game.IsPluginInstalled("FluxManifest.esm")
        Int firstFX = ManifestSlot(templateActor.GetFormID())
        If firstFX != 0
            EffectShader riseFX = Game.GetFormFromFile(firstFX, "FluxManifest.esm") as EffectShader
            EffectShader bodyFX = Game.GetFormFromFile(firstFX + 1, "FluxManifest.esm") as EffectShader
            EffectShader returnFX = Game.GetFormFromFile(firstFX + 2, "FluxManifest.esm") as EffectShader
            If riseFX && bodyFX && returnFX
                arrival = riseFX
                departure = returnFX
                If decoy
                    bond = bodyFX
                Else
                    aura = bodyFX
                    surge = Game.GetFormFromFile(firstFX + 256, "FluxManifest.esm") as EffectShader
                EndIf
            EndIf
        EndIf
    EndIf
    Float pulseIn = 0.0
    Float pulseTime = 0.0
    Bool wasEngaged = false
    Bool seen = false
    Bool playing = false
    Float distract = 0.0

    ; Extra time is a watchdog if the plugin stops ticking. It also covers the 10 s a
    ; Xeno Master capture device can add once (FluxRuntime kCaptureGrace).
    Float left = life + 13.0
    While left > 0.0 && body && owner && !body.IsDead() && !owner.IsDead()
        Int order = Command(ticket, body, false)
        If order == -1
            left = 0.0
        Else
            ; Keep the original projection on decoys, unknown actors and missing assets.
            If !body.Is3DLoaded()
                playing = false
            ElseIf !playing
                If !seen && arrival
                    arrival.Play(body, 0.55)
                EndIf
                If aura
                    If seen
                        aura.Stop(body)
                        If surge
                            surge.Stop(body)
                        EndIf
                        pulseIn = 0.25
                    Else
                        pulseIn = 0.75
                    EndIf
                    pulseTime = 0.0
                ElseIf bond
                    If seen
                        bond.Stop(body)
                    EndIf
                    bond.Play(body, left)
                EndIf
                seen = true
                playing = true
            ElseIf aura
                pulseIn -= 0.25
                pulseTime -= 0.25
                Bool engaged = order != 0
                ; Reuse the ticket tick. A new order may advance one pulse after a quiet period.
                If engaged && !wasEngaged && pulseTime <= -2.0
                    pulseIn = 0.0
                EndIf
                If pulseIn <= 0.0
                    If engaged
                        pulseTime = 0.85
                        pulseIn = 4.5
                    Else
                        pulseTime = 1.35
                        pulseIn = 7.0
                    EndIf
                    If engaged && surge
                        surge.Play(body, pulseTime)
                    Else
                        aura.Play(body, pulseTime)
                    EndIf
                EndIf
                wasEngaged = engaged
            EndIf
            Actor enemy = None
            If order != 0
                enemy = Game.GetForm(order) as Actor
            EndIf
            Actor current = body.GetCombatTarget()
            If current && (current == owner || !current.IsHostileToActor(owner))
                body.StopCombat()
            EndIf
            distract -= 0.25
            If !body.GetPlayerControls() && enemy && enemy != body && enemy != owner && !enemy.IsDead() && enemy.IsHostileToActor(owner)
                If decoy
                    ; Only redirect an existing hostile. Leave factions and relationships alone.
                    If distract <= 0.0 && enemy.GetCombatTarget() != body && enemy.GetDistance(body) <= 14.0
                        enemy.StartCombat(body)
                        distract = 1.25
                    EndIf
                ElseIf !scanner && enemy != current
                    body.StartCombat(enemy)
                EndIf
            EndIf
            enemy = None
            current = None
            body = None
            Utility.Wait(0.25)
            left -= 0.25
            body = BodyOf(bodyID)
        EndIf
    EndWhile
    If body
        If friendly
            body.SetPlayerTeammate(false, false, false)
            arc_livingdesigner.PassengerChanged(body,false)
        EndIf
        If seen && surge
            surge.Stop(body)
        EndIf
        If seen && aura
            aura.Stop(body)
        ElseIf seen && bond
            bond.Stop(body)
        EndIf
        If seen && arrival
            arrival.Stop(body)
        EndIf
        If !body.IsDead()
            body.StopCombat()
        EndIf
        Float hold = 0.0
        If body.IsDead() && xenoMaster
            ; A Xeno Master catch kills the summon (its own disintegrate effect) and then copies
            ; it into a slot actor. Give that copy time to read the body before it is deleted.
            hold = 8.0
        ElseIf seen && departure && body.Is3DLoaded()
            departure.Play(body, 0.55)
            hold = 0.55
        ElseIf body.IsDead()
            hold = 1.5
        EndIf
        If hold > 0.0
            body = None
            Utility.Wait(hold)
            body = BodyOf(bodyID)
        EndIf
        If body
            If hold == 0.55
                departure.Stop(body)
            EndIf
            body.Disable(false)
            body.Delete()
        EndIf
    EndIf
EndFunction
