Scriptname arc_conduitcast Hidden
{Cast executor for ArcaneConduit.dll.

 The plugin decides *what* to cast and *who* it hits -- it compiles the spell
 grid, folds the essence cost, resolves every SPEL, and picks a hostile (or the
 caster, for self-tagged spells) -- then calls into here to actually apply it.
 The split exists because the engine's "apply a spell" entry point is not in
 the Address Library, while Papyrus has DoCombatSpellApply as a supported API.

 This mirrors how EchoIntercept conjures its orbs, so both plugins use the same
 C++-decides / Papyrus-executes pattern.

 This script must be deployed as arc_conduitcast.pex in Data\Scripts or the
 plugin's dispatch fails and it logs a one-time warning.}

; Called from ArcaneConduit.dll (VmBridge::CastSpell) once per spell in a branch.
;
; akTarget is already resolved by the plugin: a hostile for offensive spells,
; the caster for Arc_Behavior_Self. A None target falls back to the caster so
; a missed lookup cannot silently no-op a heal.
Function CastSpellFromCaster(Actor akCaster, Spell akSpell, ObjectReference akTarget) Global
    If !akCaster || !akSpell
        Return
    EndIf

    ; No target means nothing to hit. It used to fall back to the caster, which put
    ; fire bolts and hazards on the player; self spells pass the caster explicitly.
    If akTarget == None
        Return
    EndIf

    akCaster.DoCombatSpellApply(akSpell, akTarget)
EndFunction

; Gravitic yank used by Anchorchain, both for the initial wrench and for every
; reel pulse. The impulse magnitude is solved plugin-side from the tethered
; body's mass, the stretch, and how many chains are pulling; this only aims it.
Function YankVictim(Actor akVictim, ObjectReference akToward, Float afForce) Global
    If !akVictim || !akToward || afForce <= 0.0
        Return
    EndIf

    Float dx = akToward.GetPositionX() - akVictim.GetPositionX()
    Float dy = akToward.GetPositionY() - akVictim.GetPositionY()
    Float dz = akToward.GetPositionZ() - akVictim.GetPositionZ()
    Float len = Math.sqrt((dx * dx) + (dy * dy) + (dz * dz))
    If len < 1.0
        Return
    EndIf

    akVictim.ApplyHavokImpulse(dx / len, dy / len, dz / len, afForce)
EndFunction

; Boostpack dash. Motion::Push will not carry the player -- SetPosition
; fights the camera -- so the body is flown with the engine's own
; TranslateTo interpolation. StopDash cancels it on hover, starve, or dump.
Function DashCaster(Actor akCaster, Float afX, Float afY, Float afZ, Float afSpeed) Global
    If !akCaster || afSpeed <= 0.0
        Return
    EndIf
    akCaster.TranslateTo(afX, afY, afZ, akCaster.GetAngleX(), akCaster.GetAngleY(), akCaster.GetAngleZ(), afSpeed, 0.0)
EndFunction

Function StopDash(Actor akCaster) Global
    If !akCaster
        Return
    EndIf
    akCaster.StopTranslation()
EndFunction

; Harvestbloom belt-and-suspenders. ResetFloraEffect re-grows the plant;
; SPower_EHarvest_Bloom also calls SetHarvested(false). Both together.
Function SetFloraHarvested(ObjectReference akFlora, Bool abHarvested) Global
    If !akFlora
        Return
    EndIf
    akFlora.SetHarvested(abHarvested)
EndFunction

; Cell-wide gravity. TESObjectCELL::SetGravityScale interiors-only native.
; The plugin prefers the C++ setter (ID 62781); this is the fallback when
; that prologue does not match the running exe.
Function SetCellGravity(Form akCell, Float afScale) Global
    If !akCell
        Return
    EndIf
    Cell c = akCell as Cell
    If !c
        Return
    EndIf
    c.SetGravityScale(afScale)
EndFunction

; Goes limp, so the tether can actually throw the body.
;
; A living actor's movement is driven by its animation graph, which largely
; overrides Havok -- impulses on an actor still on its feet mostly do nothing.
; Pushing an actor away from itself is the engine's own idiom for ragdolling in
; place (see SFBGS00DDR01SlipTriggerScript), and once it is ragdolled the reel
; impulses take effect.
Function RagdollVictim(Actor akVictim) Global
    If !akVictim
        Return
    EndIf

    akVictim.PushActorAway(akVictim, 1.0)
EndFunction

; EM knockout. Non-Lethal Framework's restrain perk keys off IsUnconscious
; the same way it keys off an EM pistol drop, so this is the whole integration
; from Papyrus: stop the fight and put them under. The plugin has already
; drained ElectromagneticHealth; this is the state change the engine's own
; weapon pipeline would have done.
Function KnockOutVictim(Actor akVictim) Global
    If !akVictim || akVictim.IsDead()
        Return
    EndIf

    akVictim.StopCombat()
    akVictim.StopCombatAlarm()
    akVictim.SetUnconscious(True)
    akVictim.PushActorAway(akVictim, 0.5)
EndFunction

; Momentum handed to whatever a thrown body hits. akFrom is the body; akActor is
; what it slammed into, and gets knocked away from it. The plugin sizes afForce
; from the mass ratio, so a light body bouncing off a heavy one barely moves it.
Function ShoveVictim(ObjectReference akFrom, Actor akActor, Float afForce) Global
    If !akFrom || !akActor || afForce <= 0.0
        Return
    EndIf

    akFrom.PushActorAway(akActor, afForce)
EndFunction

; The tether's only visual.
;
; Starfield ships no RFCT records, so there is no VisualEffect form that could
; be played facing the player to draw a beam -- an effect shader on the hooked
; body is the whole vocabulary available without authoring a mesh. The plugin
; plays Arc_EFSH_Hooked for as long as a body is on the chain and Arc_EFSH_Reel
; on top of it while the winch is actually pulling.
;
; The shader arrives as a FormID rather than a typed form so the plugin never
; has to convince the VM that its pointer is an EffectShader; the cast below is
; the VM's own check, and a wrong form simply yields None.
Function PlayShader(Int aiShader, ObjectReference akTarget, Float afDuration) Global
    If aiShader == 0 || !akTarget
        Return
    EndIf

    EffectShader fx = Game.GetForm(aiShader) as EffectShader
    If fx
        fx.Play(akTarget, afDuration)
    EndIf
EndFunction

; Stops a shader started by PlayShader. An effect shader plays until something
; stops it, so every Play needs a matching Stop or a body that survives the
; chain keeps glowing for the rest of the save.
Function StopShader(Int aiShader, ObjectReference akTarget) Global
    If aiShader == 0 || !akTarget
        Return
    EndIf

    EffectShader fx = Game.GetForm(aiShader) as EffectShader
    If fx
        fx.Stop(akTarget)
    EndIf
EndFunction

; Emberbloom's detonation.
;
; The explosion record is the sight and sound only -- build.py zeroes its damage
; and force, because the plugin measures the blast and applies both itself. If
; the record kept its own numbers the engine would apply them silently, on top,
; and no log would say so.
;
; PlaceAtMe puts the explosion at akAt, so the plugin passes the nearest body
; caught in the blast. That is where the bolt made contact, which is as close to
; the true centre as an engine that needs a reference will allow.
Function PlaceExplosion(Int aiExplosion, ObjectReference akAt) Global
    If aiExplosion == 0 || !akAt
        Return
    EndIf

    Explosion xpl = Game.GetForm(aiExplosion) as Explosion
    If xpl
        akAt.PlaceAtMe(xpl, 1, false, false, true)
    EndIf
EndFunction

; The visual for a field or a well.
;
; A zone is a position, a radius and a clock held in the plugin, so it renders
; nothing on its own. A HAZD is the engine's own persistent-zone record and many
; of them carry a serialised particle system, which is the only route to real
; particles a mod has -- the component cannot be authored, but it clones intact.
;
; deleteWhenAble is set for the same reason as the explosion above: the hazard
; then tidies itself up once the engine is done with it, so the plugin never has
; to hold a reference across a cell change or a save.
;
; The zone's own lifetime is the plugin's; this record's is whatever vanilla
; gave it. The two are not guaranteed to match, so the visual may outlast or
; underrun the gameplay slightly.
Function PlaceHazard(Int aiHazard, ObjectReference akAt) Global
    If aiHazard == 0 || !akAt
        Return
    EndIf

    ; Not named "hazard": Hazard is a script type in Starfield's Papyrus and the
    ; compiler rejects a variable that shadows one.
    Hazard hazardForm = Game.GetForm(aiHazard) as Hazard
    If hazardForm
        akAt.PlaceAtMe(hazardForm, 1, false, false, true)
    EndIf
EndFunction

; Electric Orb capacitor mesh. deleteWhenAble is off so the plugin can
; SetPosition the HAZD with the orb and FLP::Morph::DetachSegment Shell_*
; plates. BindElectricOrbMesh hands the REFR back once PlaceAtMe returns.
Function PlaceTrackedHazard(Int aiHazard, ObjectReference akAt) Global
    If aiHazard == 0 || !akAt
        Return
    EndIf

    Hazard hazardForm = Game.GetForm(aiHazard) as Hazard
    If !hazardForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(hazardForm, 1, false, false, false)
    If placed
        arc_conduitbridge.BindElectricOrbMesh(placed)
    EndIf
EndFunction

; Places the DEST body for a live spell. deleteWhenAble is off: this reference
; has to outlive the PlaceAtMe call so gunfire and DamageObject can find it.
; BindConstruct hands the new ref back to the plugin once PlaceAtMe returns it.
Function PlaceConstruct(Int aiForm, ObjectReference akAt) Global
    If aiForm == 0 || !akAt
        Return
    EndIf

    Form placedForm = Game.GetForm(aiForm)
    If !placedForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(placedForm, 1, false, false, false)
    If placed
        arc_conduitbridge.BindConstruct(placed)
    EndIf
EndFunction

; DEST construct body at a point (2026-12-07). PlaceConstruct puts the body on
; akAt, which for a caster means inside the player's capsule; this places it
; disabled on akAt, moves it to the point, then enables it there.
Function PlaceConstructAt(Int aiForm, ObjectReference akAt, Float afX, Float afY, Float afZ) Global
    If aiForm == 0 || !akAt
        Return
    EndIf

    Form placedForm = Game.GetForm(aiForm)
    If !placedForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(placedForm, 1, false, true, false)
    If placed
        placed.SetPosition(afX, afY, afZ)
        placed.Enable(false)
        arc_conduitbridge.BindConstruct(placed)
    EndIf
EndFunction

; Hazard at a point (2026-12-07): fields and wells put their HAZD where the
; zone is, not on the caster (PlaceHazard on the player is refused).
Function PlaceHazardAt(Int aiHazard, ObjectReference akAt, Float afX, Float afY, Float afZ) Global
    If aiHazard == 0 || !akAt
        Return
    EndIf

    Hazard hazardForm = Game.GetForm(aiHazard) as Hazard
    If hazardForm
        ObjectReference placed = akAt.PlaceAtMe(hazardForm, 1, false, true, true)
        If placed
            placed.SetPosition(afX, afY, afZ)
            placed.Enable(false)
        EndIf
    EndIf
EndFunction

; Tracked hazard at a point (2026-12-07): like PlaceTrackedHazard (the plugin
; may bind and move it), but placed disabled, moved to the point, then enabled.
Function PlaceTrackedHazardAt(Int aiHazard, ObjectReference akAt, Float afX, Float afY, Float afZ) Global
    If aiHazard == 0 || !akAt
        Return
    EndIf

    Hazard hazardForm = Game.GetForm(aiHazard) as Hazard
    If !hazardForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(hazardForm, 1, false, true, false)
    If placed
        placed.SetPosition(afX, afY, afZ)
        placed.Enable(false)
        arc_conduitbridge.BindElectricOrbMesh(placed)
    EndIf
EndFunction

; Generic PlaceAtMe for non-DEST props (Myconidra egg sacs). persist=true.
Function PlaceForm(Int aiForm, ObjectReference akAt) Global
    If aiForm == 0 || !akAt
        Return
    EndIf

    Form placedForm = Game.GetForm(aiForm)
    If !placedForm
        Return
    EndIf

    akAt.PlaceAtMe(placedForm, 1, false, false, true)
EndFunction

; Overlay landing STAT/ACTI. persist=true. SetPosition is the engine path
; that updates Havok; C++ OBJ_REFR.location does not. BindOverlayProp tracks
; the REFR so ClearOverlayProps can Delete it. afX/afY match overlay Ext (0,0).
Function PlaceOverlayProp(Int aiForm, ObjectReference akAt, Float afX, Float afY, Float afZ, Float afYaw) Global
    If aiForm == 0 || !akAt
        Return
    EndIf

    Form placedForm = Game.GetForm(aiForm)
    If !placedForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(placedForm, 1, false, false, true)
    If placed
        placed.SetAngle(0.0, 0.0, afYaw)
        placed.SetPosition(afX, afY, afZ)
        arc_conduitbridge.BindOverlayProp(placed)
    EndIf
EndFunction

; Runtime frost wall collider. PlaceAtMe a STAT/ACTI with authored box
; collision (no kinematic primitive exists). BindFrostwallCollider hands
; the REFR back so the plugin can PoseBarrier it onto the wall.
Function PlaceBarrier(Int aiForm, ObjectReference akAt) Global
    If aiForm == 0 || !akAt
        Return
    EndIf

    Form placedForm = Game.GetForm(aiForm)
    If !placedForm
        Return
    EndIf

    ObjectReference placed = akAt.PlaceAtMe(placedForm, 1, false, false, false)
    If placed
        arc_conduitbridge.BindFrostwallCollider(placed)
    EndIf
EndFunction

; Relocate a PlaceAtMe barrier so its Havok collision sits on the wall.
; SetPosition/SetAngle/SetScale are the engine path that updates the body;
; writing OBJ_REFR.location from C++ does not.
Function PoseBarrier(ObjectReference akRef, Float afX, Float afY, Float afZ, Float afYaw, Float afScale) Global
    If !akRef
        Return
    EndIf
    If afScale > 0.01
        akRef.SetScale(afScale)
    EndIf
    akRef.SetAngle(0.0, 0.0, afYaw)
    akRef.SetPosition(afX, afY, afZ)
EndFunction

; DEST health. Same API the engine uses for windows and tanks.
Function DamageConstruct(ObjectReference akRef, Float afDamage) Global
    If !akRef || afDamage <= 0.0
        Return
    EndIf

    akRef.DamageObject(afDamage)
EndFunction

; HUD line. DebugNotification is a stub in this CommonLibSF build, so the
; plugin dispatches here instead of calling it from C++.
Function NotifyHud(String asText) Global
    If asText
        Debug.Notification(asText)
    EndIf
EndFunction

; Dump inventory onto the ground. Carrionweld no longer calls this: the
; plugin spills loot natively so Delete cannot race the drop. Kept as a
; console / script fallback. RemoveAllItems(None) would destroy items.
Function DropAllItems(ObjectReference akFrom) Global
    If !akFrom
        Return
    EndIf

    Int safety = 512
    While safety > 0
        ObjectReference dropped = akFrom.DropFirstObject(false)
        If !dropped
            Return
        EndIf
        safety -= 1
    EndWhile
EndFunction

; Loadout swap: the leftover conversion already happened plugin-side. This
; only removes the DEST body so a swapped spell does not leave a shootable
; wreck behind.
Function DeleteConstruct(ObjectReference akRef) Global
    If !akRef
        Return
    EndIf

    akRef.Disable(false)
    akRef.Delete()
EndFunction
