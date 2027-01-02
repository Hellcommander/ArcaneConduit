Scriptname arc_conduitcontroller extends Quest
{Arcane Essence reservoir for the Arcane Conduit.

 The Conduit is crafted at an industrial workbench from exotic materials. Load
 standard Particle Fuse Light cells as engine ammo -- the arcane pool pays most
 of each shot; the plugin rebates cells so net use is low (uCellShotsPerConsume
 in the INI). The real casting limit is Arc_AV_Essence, a stamina bar that
 passively refills from equipped spell grids and oxygen.

 Model
   * Arc_AV_Essence is the reservoir, 0 .. MaxEssence.
   * Passive refill is computed in the SFSE plugin: R_grid + optional
     R_consumable + R_env, scaled by f(O2), draining oxygen as it fills.
   * No condensing essence into magazine charges: RefillUpTo is 0.
   * CastStrain on the script-only fallback path only.

 Attach this to a start-game-enabled quest and fill the properties. The SFSE
 module owns the reservoir arithmetic when present.

 API basis (verified against Data\Scripts\Source\Base):
   * Actor.OnPlayerFireWeapon(Form akBaseObject)  -- Actor.psc
     received remotely, matching CompanionAffinityEventsScript's idiom:
         RegisterForRemoteEvent(PlayerRef, "OnPlayerFireWeapon")
         Event Actor.OnPlayerFireWeapon(Actor akSender, Form akBaseObject)
   * ScriptObject.StartTimer(float afInterval, int aiTimerID) / Event OnTimer
   * ObjectReference.GetValue / SetValue / ModValue(ActorValue, float)
   * ObjectReference.AddItem / GetItemCount(Form)}

;======================================================================
;  PROPERTIES  (fill these in the Creation Kit / via VMAD)
;======================================================================

ActorValue Property EssenceAV Auto Const Mandatory
{The reservoir. Point at Arc_AV_Essence.}

Ammo Property EssenceCharge Auto Const Mandatory
{Vanilla fuse cell (AmmoParticleFuseLight). Engine ammo for the Conduit.}

Weapon Property ConduitWeapon Auto Const Mandatory
{The casting device. Point at Arc_Weap_Conduit.}

Float Property MaxEssence = 100.0 Auto Const
{Reservoir ceiling.}

Float Property RegenPerTick = 4.0 Auto Const
{Essence recovered each tick.}

Float Property TickInterval = 5.0 Auto Const
{Seconds between regeneration ticks. Keep this comfortably above 1.0; a busy
 Papyrus VM will not honour aggressive timers.}

Float Property EssencePerCharge = 10.0 Auto Const
{Reservoir cost to condense one castable charge.}

Float Property CastStrain = 6.0 Auto Const
{Reservoir cost per cast, on top of the charge the engine consumes.}

Int Property RefillUpTo = 0 Auto Const
{Legacy magazine condensing. 0 = stamina model; essence is not turned into cells.}

Bool Property VerboseLogging = False Auto Const
{Emit [ArcConduit] trace lines to the Papyrus log.}

String Property OSF_MOD = "arendeth.arcane-conduit" AutoReadOnly Hidden
String Property OSF_TEMPLATES = "arendeth.arcane-conduit/templates" AutoReadOnly Hidden
String Property OSF_GRID = "arendeth.arcane-conduit/grid" AutoReadOnly Hidden

;======================================================================
;  STATE
;======================================================================

Actor playerRef
Int Property TIMER_REGEN = 1 AutoReadOnly Hidden
Int Property TIMER_SPELL = 2 AutoReadOnly Hidden
Int Property TIMER_TETHER = 3 AutoReadOnly Hidden

; Trigger kinds understood by arc_conduitbridge.NotifyTrigger. Only the
; event-driven ones appear here; delay / periodic / lowessence / spawn /
; distance are detected inside the plugin and need no script involvement.
Int Property TRIGGER_IMPACT = 1 AutoReadOnly Hidden
Int Property TRIGGER_KILL = 2 AutoReadOnly Hidden
Int Property TRIGGER_DAMAGED = 3 AutoReadOnly Hidden

; Delay-triggered spell branches need finer resolution than the regen tick, so
; they get their own timer. It only runs while branches are actually in flight,
; which keeps the idle cost at zero.
Float Property SpellTickInterval = 0.5 Auto Const
{Resolution for delay-triggered spell branches, in seconds.}

Bool spellTimerRunning = False

; Anchorchain leaves its hooks attached so the player can reel them in, which
; the plugin normally drives from its own per-frame tick. This timer is the
; fallback for a load order where SFSE hands it no task interface: the plugin
; ignores the call otherwise, so it is safe either way. Reeling at this
; resolution is coarse, but it works.
Float Property TetherTickInterval = 0.2 Auto Const
{Fallback resolution for chain reeling, in seconds. Unused when the plugin ticks
 itself, which is the normal case.}

Bool tetherTimerRunning = False

; True when ArcaneConduit.dll is present and healthy. The plugin owns the
; reservoir arithmetic when available so that gameplay and any HUD read
; identical numbers; otherwise this script does the maths itself and the mod
; stays fully playable without the DLL.
Bool useNative = False

; Spell-picker indices the player hid, as ",3,17,". Saved with the game;
; the grid view only filters its list by it, nothing else reads it.
String hiddenSpells = ""

Int osfActionToken = 0
Int osfRequestToken = 0
Int osfHotkeyToken = 0
; These references serialize with this quest instance, independently of native spell state.
Race beforeDruidForm
Race ownedDruidForm
Int druidRetry = 0
Bool druidSyncing = False
Bool druidYielded = False

; Drive the actual creature. Its skin, grafts, equipment and graph stay on their owner.
Actor pilotBody
Int pilotID
Bool pilotGhost
Bool pilotFirst
Bool pilotHidden
Bool pilotMenu
String Property OSF_PILOT = "arendeth.arcane-conduit/possess" AutoReadOnly Hidden

Function ClosePilotMenu()
    If pilotMenu
        pilotMenu = False
        arc_conduitbridge.PossessFavorites(0,-2,0)
        OSFUI.Close(OSF_PILOT)
    EndIf
EndFunction

Function LeaveCompanion(Actor p)
    If pilotID == 0
        Return
    EndIf
    ClosePilotMenu()
    If pilotBody
        pilotBody.SetPlayerControls(False)
    EndIf
    p.SetPlayerControls(True)
    Game.SetCameraTarget(p)
    If pilotHidden
        p.SetAlpha(1.0, False)
        If !pilotGhost
            p.SetGhost(False)
        EndIf
        If pilotFirst
            Game.ForceFirstPerson()
        EndIf
    EndIf
    pilotHidden = False
    pilotBody = None
    pilotID = 0
EndFunction

Function DriveCompanion(Actor p, Int hostID)
    Actor body = Game.GetForm(hostID) as Actor
    If !body || body == p || body.IsDead() || body.IsDisabled() || !body.Is3DLoaded() || p.IsOnMount() || p.IsInScene()
        arc_conduitbridge.PossessPilot(hostID, False)
        LeaveCompanion(p)
        Return
    EndIf
    If pilotID == 0
        If body.GetPlayerControls()
            arc_conduitbridge.PossessPilot(hostID, False)
            Return
        EndIf
        pilotBody = body
        pilotID = hostID
        pilotGhost = p.IsGhost()
        p.SetPlayerControls(False)
        body.SetPlayerControls(True)
        If body.GetPlayerControls()
            pilotFirst = arc_conduitbridge.PossessPilot(hostID, True)
            pilotHidden = True
            If !pilotGhost
                p.SetGhost(True)
            EndIf
            p.SetAlpha(0.0, False)
            Game.ForceThirdPerson()
            Game.SetCameraTarget(body)
        EndIf
    EndIf
    If !body.GetPlayerControls() || body != pilotBody
        arc_conduitbridge.PossessPilot(hostID, False)
        LeaveCompanion(p)
        Return
    EndIf
    Int pilotAction = arc_conduitbridge.PossessAction(hostID, False)
    If pilotAction == 2
        If pilotMenu
            ClosePilotMenu()
        ElseIf OSFUI.GetVersion() > 0 && OSFUI.Open(OSF_PILOT)
            pilotMenu = True
            OSFUI.SetViewString(OSF_MOD,"possessBar",arc_conduitbridge.PossessFavorites(0,-1,0))
        Else
            Debug.Notification("Creature favorites require OSF UI.")
        EndIf
    ElseIf pilotAction != 0
        Actor foe = Game.GetForm(arc_conduitbridge.PossessAction(hostID, True)) as Actor
        If foe && foe != p && foe != body && !foe.IsDead() && foe.IsHostileToActor(p)
            If pilotAction == 1
                body.StartCombat(foe, True)
            Else
                Spell power = Game.GetForm(pilotAction) as Spell
                If power
                    power.Cast(body, foe)
                EndIf
            EndIf
        EndIf
    EndIf
EndFunction

Function SyncDruidForm(Bool forceExit = False)
    If druidSyncing
        Return
    EndIf
    Actor p = Game.GetPlayer()
    If !p
        Return
    EndIf
    druidSyncing = True
    Int shape = 0
    If !forceExit && useNative && !p.IsDead()
        shape = arc_conduitbridge.DruidForm()
    EndIf
    If pilotID != 0 && shape != pilotID
        LeaveCompanion(p)
    EndIf
    If shape != 0 && shape != 1 && shape != 2
        If ownedDruidForm || druidYielded
            arc_conduitbridge.PossessPilot(shape, False)
        Else
            DriveCompanion(p, shape)
        EndIf
        druidSyncing = False
        Return
    EndIf
    If shape == 0
        druidYielded = False
    ElseIf druidYielded
        druidSyncing = False
        Return
    EndIf
    If shape != 0 || ownedDruidForm || beforeDruidForm || druidRetry > 0 || forceExit
        Race bear = Game.GetFormFromFile(0x00000FD0, "ArcaneConduit.esm") as Race
        Race gale = Game.GetFormFromFile(0x00000FD8, "ArcaneConduit.esm") as Race
        Race current = p.GetRace()
        Race wanted = None
        If shape == 1
            wanted = bear
        ElseIf shape == 2
            wanted = gale
        EndIf
        ; Another mod owns an unrelated race switch. Do not overwrite it on exit.
        If ownedDruidForm && current != ownedDruidForm && current != beforeDruidForm && current != bear && current != gale
            beforeDruidForm = None
            ownedDruidForm = None
            druidRetry = 0
            wanted = None
            druidYielded = True
        EndIf
        If wanted && current
            If !ownedDruidForm && current != bear && current != gale
                beforeDruidForm = current
            EndIf
            If wanted != ownedDruidForm || (current != wanted && druidRetry <= 0)
                ownedDruidForm = wanted
                druidRetry = 12
                p.SetRace(wanted)
            EndIf
        ElseIf current && (current == bear || current == gale || (ownedDruidForm && current == ownedDruidForm))
            If forceExit || druidRetry <= 0 || current == ownedDruidForm
                ownedDruidForm = None
                druidRetry = 12
                p.SetRace(beforeDruidForm)
            EndIf
        ElseIf druidRetry <= 0
            ownedDruidForm = None
            beforeDruidForm = None
        EndIf
    EndIf
    If druidRetry > 0
        druidRetry -= 1
    EndIf
    druidSyncing = False
EndFunction

;======================================================================
;  LIFECYCLE
;======================================================================

Event OnQuestInit()
    StartTimer(0.25, 4817)
	playerRef = Game.GetPlayer()
	If playerRef == None
		Log("OnQuestInit: no player yet; aborting setup.")
		Return
	EndIf

	RegisterForRemoteEvent(playerRef, "OnPlayerFireWeapon")

	; Feed the event-driven spell triggers. These are the only way the plugin can
	; learn about hits and kills, since the engine exposes them to scripts only.
	;
	; Hits use their own registration rather than RegisterForRemoteEvent: actors
	; cannot generate remote OnHit events, and an unregistered object receives no
	; hit events at all.
	RegisterForHitEvent(playerRef)
	RegisterForRemoteEvent(playerRef, "OnKill")

	useNative = arc_conduitbridge.IsPluginActive()

	; Start a new game / new install with a full reservoir so the first
	; crafted Conduit is immediately usable.
	If useNative
		arc_conduitbridge.RefillEssence()
	Else
		playerRef.SetValue(EssenceAV, MaxEssence)
	EndIf

	RegisterForRemoteEvent(playerRef, "OnPlayerLoadGame")
    RefreshCraftProgress()
	RegisterForRemoteEvent(playerRef, "OnLocationChange")
	BindOsfUi()

	StartTimer(TickInterval, TIMER_REGEN)
	SamplePlanetClimate()
	SampleOverlayLanding()
	Log("Initialised. Native reservoir=" + useNative + ", seeded to " + ReadEssence())
EndEvent

Event OnQuestShutdown()
    CancelTimer(4817)
    druidSyncing = False
    SyncDruidForm(True)
	UnbindOsfUi()
	If playerRef != None
		UnregisterForRemoteEvent(playerRef, "OnPlayerFireWeapon")
		UnregisterForRemoteEvent(playerRef, "OnPlayerLoadGame")
		UnregisterForRemoteEvent(playerRef, "OnLocationChange")
	EndIf
EndEvent

; OSF UI registrations are session-scoped and do not survive a save load.
; Restore the per-save layout before rebinding so the overlay reads live banks.
Event Actor.OnPlayerLoadGame(Actor akSender)
    RefreshCraftProgress()
    druidSyncing = False
    SyncDruidForm(True)
    StartTimer(0.25, 4817)
	StartTimer(4.0, 4805)
	useNative = arc_conduitbridge.IsPluginActive()
	If useNative
		arc_conduitbridge.RestoreSession()
	EndIf
	BindOsfUi()
	SamplePlanetClimate()
	SampleOverlayLanding()
EndEvent

Event Actor.OnLocationChange(Actor akSender, Location akOldLoc, Location akNewLoc)
	StartTimer(4.0, 4805)
	SamplePlanetClimate()
	SampleOverlayLanding()
EndEvent

;======================================================================
;  CASTING
;======================================================================

Event Actor.OnPlayerFireWeapon(Actor akSender, Form akBaseObject)
	If akBaseObject != ConduitWeapon as Form
		Return
	EndIf

	; Firing the Conduit casts whatever the spell grid currently compiles to.
	; The plugin owns the cost, so it is charged there rather than here -- the
	; flat CastStrain only applies on the script-only fallback path, where there
	; is no grid to price.
	If useNative
		; The SFSE tick owns the trigger pull when it is running (ammo drop on
		; the same frame as the shot). CastSpell no-ops in that case so this
		; late Papyrus event cannot double-fire. When the tick is missing, this
		; is still the only way a shot becomes a cast.
		If arc_conduitbridge.CastSpell()
			PumpSpellTimer()
			PumpTetherTimer()
			Log("Cast " + arc_conduitbridge.GetLoadoutDescription())
		Else
			Log("Cast refused: " + arc_conduitbridge.GetLoadoutDescription())
		EndIf
		Return
	EndIf

	DrainReservoir(CastStrain)
EndEvent

;======================================================================
;  SPELL TRIGGERS
;
;  These forward engine events the plugin cannot see for itself. Each one is
;  cheap: the natives return immediately when no branch is waiting on that kind.
;======================================================================

; Registered against the player via RegisterForHitEvent, so this fires when the
; player is the one being hit.
Event OnHit(ObjectReference akTarget, ObjectReference akAggressor, Form akSource, \
		Projectile akProjectile, Bool abPowerAttack, Bool abSneakAttack, \
		Bool abBashAttack, Bool abHitBlocked, String asMaterialName)
	; NativeNotifyTrigger no-ops while the SFSE tick is raising OnDamaged from
	; the health sample. This call is the fallback when that tick is missing.
	arc_conduitbridge.NotifyTrigger(TRIGGER_DAMAGED)
EndEvent

Event Actor.OnKill(Actor akSender, ObjectReference akVictim)
	arc_conduitbridge.NotifyTrigger(TRIGGER_KILL)
EndEvent

; Impact reporting comes from the spell's own payload rather than the player, so
; it is exposed as a public entry point for a magic-effect script to call.
Function ReportSpellImpact()
	arc_conduitbridge.NotifyTrigger(TRIGGER_IMPACT)
EndFunction

;======================================================================
;  REGENERATION
;======================================================================

Event OnTimer(Int aiTimerID)
    If aiTimerID == 4817
        SyncDruidForm()
        StartTimer(0.25, 4817)
        Return
    EndIf
	If aiTimerID == 4805
		arc_shellguard.Sweep(Game.GetPlayer())
		Return
	EndIf
	If aiTimerID == TIMER_TETHER
		arc_conduitbridge.UpdateTether(TetherTickInterval)
		; One timer drives every physics system on the fallback path, so it has
		; to keep running while any of them still has work.
		If arc_conduitbridge.GetTetherCount() > 0 || arc_conduitbridge.GetFlyingBodyCount() > 0 || arc_conduitbridge.GetBloomCount() > 0 || arc_conduitbridge.GetFieldCount() > 0 || arc_conduitbridge.GetFlailCount() > 0 || arc_conduitbridge.GetFlightCount() > 0 || arc_conduitbridge.GetWaveCount() > 0 || arc_conduitbridge.GetPortalCount() > 0
			StartTimer(TetherTickInterval, TIMER_TETHER)
		Else
			tetherTimerRunning = False
		EndIf
		Return
	EndIf

	If aiTimerID == TIMER_SPELL
		arc_conduitbridge.UpdateSpells(SpellTickInterval)
		; Keep ticking only while work remains; stopping lets PumpSpellTimer
		; restart it on the next cast.
		If arc_conduitbridge.GetPendingBranchCount() > 0
			StartTimer(SpellTickInterval, TIMER_SPELL)
		Else
			spellTimerRunning = False
		EndIf
		Return
	EndIf

	If aiTimerID != TIMER_REGEN
		Return
	EndIf

	If playerRef == None
		playerRef = Game.GetPlayer()
	EndIf
	If playerRef != None
		RefreshCraftProgress(False)
		Regenerate()
		CondenseCharges()
		SamplePlanetClimate()
	EndIf

	; A cast may have queued delay-triggered branches since the last tick.
	PumpSpellTimer()

	; Self-rescheduling: one timer at a time, so a slow VM cannot pile up ticks.
	StartTimer(TickInterval, TIMER_REGEN)
EndEvent

; Runs only while the plugin has branches waiting, so an idle player pays
; nothing for a timer that would have no work to do.
Function PumpSpellTimer()
	If !useNative || spellTimerRunning
		Return
	EndIf
	If arc_conduitbridge.GetPendingBranchCount() <= 0
		Return
	EndIf
	spellTimerRunning = True
	StartTimer(SpellTickInterval, TIMER_SPELL)
EndFunction

; Same idea for the physics systems. Only runs while a chain is hooked or a
; bolt is in the air, and does nothing at all in the normal case where the
; plugin ticks itself -- UpdateTether returns immediately then, so the timer
; just stops.
;
; Note that Emberbloom is badly served by this path: a bolt covers a few
; hundred units per fallback tick, and although the plugin sweeps the whole step
; so it cannot tunnel through anyone, the blast still lands at whichever point
; of the step it detected contact. The native tick is what makes it precise.
Function PumpTetherTimer()
	If !useNative || tetherTimerRunning
		Return
	EndIf
	If arc_conduitbridge.GetTetherCount() <= 0 && arc_conduitbridge.GetBloomCount() <= 0 && arc_conduitbridge.GetFieldCount() <= 0 && arc_conduitbridge.GetFlailCount() <= 0 && arc_conduitbridge.GetPortalCount() <= 0
		Return
	EndIf
	tetherTimerRunning = True
	StartTimer(TetherTickInterval, TIMER_TETHER)
EndFunction

Function SamplePlanetClimate()
	If !useNative || playerRef == None
		Return
	EndIf
	Planet world = playerRef.GetCurrentPlanet()
	Float planetG = 0.0
	Float pressure = 0.0
	Float temperature = 0.0
	Keyword atmo = None
	If world
		planetG = world.GetGravity()
		pressure = world.GetPressure()
		temperature = world.GetTemperature()
		atmo = world.GetAtmosphereType()
	EndIf
	arc_conduitbridge.SetPlanetClimate(planetG, pressure, temperature, atmo)
	Float abund = 0.0
	If world
		Keyword[] floraAb = world.GetKeywordTypeList(47)
		Keyword[] floraPr = world.GetKeywordTypeList(42)
		If floraAb
			abund += floraAb.Length as Float
		EndIf
		If floraPr
			abund += (floraPr.Length as Float) * 0.5
		EndIf
	EndIf
	arc_conduitbridge.SetPlanetFlora(abund, world as Form)
EndFunction

; Option A: when the height intercept is live, dump the player's overlay
; BIOM (akWhere=None → Arc landing world). No-op off-landing / unhooked.
Function SampleOverlayLanding()
	If !useNative
		Return
	EndIf
	If !arc_conduitbridge.IsOverlayGenHooked()
		Return
	EndIf
	String biom = arc_conduitbridge.DescribeOverlayBiome()
	If biom == "" || biom == "overlay-biome none"
		Return
	EndIf
	Log("Overlay " + biom)
	Log("OverlayGen " + arc_conduitbridge.DescribeOverlayGen())
EndFunction

Function Regenerate()
	If useNative
		; The plugin scales by elapsed seconds and clamps internally.
		arc_conduitbridge.TickEssence(TickInterval)
		Return
	EndIf

	Float current = playerRef.GetValue(EssenceAV)
	If current >= MaxEssence
		Return
	EndIf
	Float updated = current + RegenPerTick
	If updated > MaxEssence
		updated = MaxEssence
	EndIf
	playerRef.SetValue(EssenceAV, updated)
EndFunction

; Convert reservoir into castable charges, but only while the player actually
; carries the Conduit -- otherwise essence would silently become inventory
; clutter for someone who has not built the device yet.
Function CondenseCharges()
	If playerRef.GetItemCount(ConduitWeapon as Form) <= 0
		Return
	EndIf

	Int held = playerRef.GetItemCount(EssenceCharge as Form)
	If held >= RefillUpTo
		Return
	EndIf

	Int wanted = RefillUpTo - held
	Float available = ReadEssence()
	Int affordable = (available / EssencePerCharge) as Int
	If affordable <= 0
		Return
	EndIf

	Int granted = wanted
	If affordable < granted
		granted = affordable
	EndIf

	playerRef.AddItem(EssenceCharge as Form, granted, True)
	DrainReservoir(granted * EssencePerCharge)
	Log("Condensed " + granted + " charge(s); reservoir now " + ReadEssence())
EndFunction

;======================================================================
;  UTIL
;======================================================================

; Reservoir accessors. These are the only places that choose between the native
; and script-only paths, so the rest of the script reads the same either way.

Float Function ReadEssence()
	If useNative
		Return arc_conduitbridge.GetEssence()
	EndIf
	If playerRef == None
		Return 0.0
	EndIf
	Return playerRef.GetValue(EssenceAV)
EndFunction

Function DrainReservoir(Float afAmount)
	If afAmount <= 0.0
		Return
	EndIf
	If useNative
		arc_conduitbridge.DrainEssence(afAmount)
		Return
	EndIf
	If playerRef == None
		Return
	EndIf
	Float current = playerRef.GetValue(EssenceAV) - afAmount
	If current < 0.0
		current = 0.0
	EndIf
	playerRef.SetValue(EssenceAV, current)
EndFunction

;======================================================================
;  TETHER
;
;  The plugin reels while the player is aiming, with no script involvement.
;  These are for binding reeling to something else instead -- a hotkey mod, an
;  MCM toggle, a controller mapping. Both are ORed with the plugin's own aim
;  detection, so they add a way to reel rather than replacing it.
;======================================================================

Function SetReeling(Bool abHeld)
	If useNative
		arc_conduitbridge.SetReelHeld(abHeld)
		PumpTetherTimer()
	EndIf
EndFunction

Function ReleaseChain()
	If useNative
		arc_conduitbridge.ReleaseTether()
	EndIf
EndFunction

; Public helper so a future MCM / console debug path can top the player up.
Function RefillReservoir()
	If useNative
		arc_conduitbridge.RefillEssence()
		Return
	EndIf
	If playerRef != None
		playerRef.SetValue(EssenceAV, MaxEssence)
	EndIf
EndFunction

Function Log(String asMessage)
	If VerboseLogging
		Debug.Trace("[ArcConduit] " + asMessage)
	EndIf
EndFunction

;======================================================================
;  OSF UI  (template browser, hex grid, live conduit readout)
;
;  Views live under Data/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/.
;  Every call fails soft when OSF UI is absent (GetVersion() == 0).
;  Papyrus requires locals declared before other statements in a function.
;======================================================================

Function BindOsfUi()
	If OSFUI.GetVersion() == 0
		Return
	EndIf
	UnbindOsfUi()
	osfActionToken = OSFUI.ListenForViewActions(Self, OSF_MOD)
	osfRequestToken = OSFUI.ListenForViewRequests(Self, OSF_MOD)
	osfHotkeyToken = OSFUI.RegisterForHotkey(Self, "OnOsfHotkey", OSF_MOD, "")
	PublishOsfState()
EndFunction

Function UnbindOsfUi()
	If osfActionToken != 0
		OSFUI.Unregister(osfActionToken)
		osfActionToken = 0
	EndIf
	If osfRequestToken != 0
		OSFUI.Unregister(osfRequestToken)
		osfRequestToken = 0
	EndIf
	If osfHotkeyToken != 0
		OSFUI.Unregister(osfHotkeyToken)
		osfHotkeyToken = 0
	EndIf
EndFunction

Function OnOsfHotkey(String asModId, String asKey)
	If asModId != OSF_MOD
		Return
	EndIf
	; A key press replayed for another mod on the same key is not ours.
	If arc_keyconflicts.IsReplayActive()
		Return
	EndIf
	If asKey == "OpenTemplatesKey" || asKey == "Templates.OpenKey"
		OSFUI.OpenMenu(OSF_TEMPLATES)
		PublishOsfState()
	ElseIf asKey == "OpenGridKey" || asKey == "Templates.OpenGridKey"
		OSFUI.OpenMenu(OSF_GRID)
		PublishOsfState()
	EndIf
EndFunction

Function OnOSFUIViewAction(String actionName, String[] args)
	String id
	String source
	Bool personal
	Bool fusion
	Int x
	Int y
	Int w
	Int h
	Int slot
	If !useNative
		Return
	EndIf

    If actionName == "gyreRead"
        OSFUI.SetViewString(OSF_MOD, "gyreMoves", arc_gyre.Moves(""))
        Return
    ElseIf actionName == "gyreApply" && args.Length == 1
        OSFUI.SetViewString(OSF_MOD, "gyreMoves", arc_gyre.Moves(ArgAt(args, 0)))
        Return
    EndIf

    If actionName == "possessClose"
        ClosePilotMenu()
        Return
    ElseIf actionName == "possessRead" && pilotMenu
        OSFUI.SetViewString(OSF_MOD,"possessBar",arc_conduitbridge.PossessFavorites(0,-1,0))
        Return
    ElseIf actionName == "possessAssign" && pilotMenu && args.Length == 3
        x = ArgAt(args,0) as Int
        y = ArgAt(args,1) as Int
        slot = ArgAt(args,2) as Int
        If x > 0 && y >= 0 && y < 8
            OSFUI.SetViewString(OSF_MOD,"possessBar",arc_conduitbridge.PossessFavorites(x,y,slot))
        EndIf
        Return
    EndIf
	If actionName == "refresh"
		PublishOsfState()
		Return
	EndIf

	; A button for another mod that sits on the same key as this menu.
	If actionName == "replayKey"
		slot = ArgAt(args, 0) as Int
		OSFUI.CloseMenu(OSF_GRID)
		arc_keyconflicts.Replay(slot)
		Return
	EndIf

	If actionName == "apply"
		id = ArgAt(args, 0)
		source = ArgAt(args, 1)
		If source == "suggested"
			PushTemplateResult(arc_conduitbridge.ApplySuggested(id))
		Else
			PushTemplateResult(arc_conduitbridge.ApplyTemplate(id, source == "personal"))
		EndIf
		Return
	EndIf

	If actionName == "keepSuggested"
		PushTemplateResult(arc_conduitbridge.KeepSuggested(ArgAt(args, 0)))
		Return
	EndIf

	If actionName == "save"
		fusion = ArgAt(args, 2) == "fusion"
		PushTemplateResult(arc_conduitbridge.SaveTemplate(ArgAt(args, 0), ArgAt(args, 1), fusion))
		Return
	EndIf

	If actionName == "delete"
		PushTemplateResult(arc_conduitbridge.DeleteTemplate(ArgAt(args, 0)))
		Return
	EndIf

	If actionName == "rename"
		PushTemplateResult(arc_conduitbridge.RenameTemplate(ArgAt(args, 0), ArgAt(args, 1)))
		Return
	EndIf

	If actionName == "bindHotkey"
		slot = ArgAt(args, 0) as Int
		id = ArgAt(args, 1)
		personal = ArgAt(args, 2) == "personal"
		PushTemplateResult(arc_conduitbridge.SetTemplateHotkey(slot, id, personal))
		Return
	EndIf

	If actionName == "clearHotkey"
		slot = ArgAt(args, 0) as Int
		PushTemplateResult(arc_conduitbridge.ClearTemplateHotkey(slot))
		Return
	EndIf

	; ---- Arcane Brewing (Brewing mode of the Spell Grid view) ----
	If actionName == "brewRefresh"
		PublishBrewing()
		Return
	EndIf

	If actionName == "brewPick"
		arc_conduitbridge.SetBrewPick(ArgAt(args, 0) as Int, ArgAt(args, 1) as Int)
		PublishBrewing()
		Return
	EndIf

	If actionName == "brewPurify"
		arc_conduitbridge.SetBrewPurify(ArgAt(args, 0) == "1")
		PublishBrewing()
		Return
	EndIf

	If actionName == "brewClear"
		arc_conduitbridge.ClearBrewPicks()
		PublishBrewing()
		Return
	EndIf

	If actionName == "brew"
		slot = arc_conduitbridge.BrewNow(ArgAt(args, 0) as Int)
		OSFUI.SetViewString(OSF_MOD, "brewResult", slot as String)
		PublishBrewing()
		Return
	EndIf

	; ---- Enchanting (Mod Assembly tab of the Spell Grid view, enchant.js) ----
	If actionName == "maRefresh"
		PublishEnchanting()
		Return
	EndIf

	If actionName == "ma"
		sfcf_modassembly.UiSetResult(sfcf_modassembly.UiAction(ArgAt(args, 0), ArgAt(args, 1), ArgAt(args, 2), ArgAt(args, 3)))
		PublishEnchanting()
		Return
	EndIf

	; ---- Dual Wield (Dual Wield tab of the Spell Grid view, dualwield.js) ----
	If actionName == "dwRefresh"
		PublishDualWield()
		Return
	EndIf

	If actionName == "dw"
		sfcf_dualwield.UiAction(ArgAt(args, 0), ArgAt(args, 1))
		PublishDualWield()
		Return
	EndIf

	If actionName == "reload"
		arc_conduitbridge.ReloadTemplates()
		PublishOsfState()
		Return
	EndIf

	If actionName == "export"
		PushTemplateResult(arc_conduitbridge.ExportTemplate(ArgAt(args, 0)))
		Return
	EndIf

	If actionName == "importDropped"
		PushTemplateResult(arc_conduitbridge.ImportDroppedTemplates())
		Return
	EndIf

	If actionName == "openFolder"
		slot = ArgAt(args, 0) as Int
		arc_conduitbridge.OpenTemplateFolder(slot)
		PublishOsfState()
		Return
	EndIf

	If actionName == "setBank"
		arc_conduitbridge.SetActiveLoadout(ArgAt(args, 0) as Int)
		PublishOsfState()
		Return
	EndIf

	If actionName == "setStored"
		arc_conduitbridge.SetStoredLoadout(ArgAt(args, 0) as Int)
		PublishOsfState()
		Return
	EndIf

	If actionName == "bindFavorite"
		slot = ArgAt(args, 0) as Int
		PushTemplateResult(arc_conduitbridge.SetFavoriteMap(slot, arc_conduitbridge.GetActiveLoadout(), arc_conduitbridge.GetStoredLoadout()))
		Return
	EndIf

	If actionName == "clearFavorite"
		slot = ArgAt(args, 0) as Int
		PushTemplateResult(arc_conduitbridge.ClearFavoriteMap(slot))
		Return
	EndIf

	If actionName == "applyFavorite"
		slot = ArgAt(args, 0) as Int
		PushTemplateResult(arc_conduitbridge.ApplyFavorite(slot))
		Return
	EndIf

	If actionName == "craftRefresh"
        PublishSpellCatalog()
        Return
    EndIf

    If actionName == "gunCraftRefresh"
        OSFUI.SetViewString(OSF_MOD, "gunRecipes", arc_conduitbridge.GetConduitGunRecipes())
        Return
    EndIf

    If actionName == "gunCraftApply"
        OSFUI.SetViewString(OSF_MOD, "gunCraftStatus", arc_conduitbridge.BuildCustomConduit(ArgAt(args, 0)))
        OSFUI.SetViewString(OSF_MOD, "gunRecipes", arc_conduitbridge.GetConduitGunRecipes())
        Return
    EndIf

    If actionName == "craftApply"
        RefreshCraftProgress()
        OSFUI.SetViewString(OSF_MOD, "craftStatus", arc_conduitbridge.CraftApply(ArgAt(args, 0), ArgAt(args, 1)))
        PublishGrid()
        PublishBanks()
        PublishLiveState()
        Return
    EndIf

    If actionName == "setCell"
		arc_conduitbridge.SetCell(ArgAt(args, 0) as Int, ArgAt(args, 1) as Int, ArgAt(args, 2) as Int, ArgAt(args, 3) as Int)
		PublishLiveState()
		PublishBanks()
		Return
	EndIf

	If actionName == "setRelay"
		arc_conduitbridge.SetRelay(ArgAt(args, 0) as Int, ArgAt(args, 1) as Int, ArgAt(args, 2) as Int, ArgAt(args, 3) as Int, ArgAt(args, 4) as Int, ArgAt(args, 5) as Int)
		OSFUI.SetViewString(OSF_MOD, "gridRelays", arc_conduitbridge.GetRelays())
		PublishLiveState()
		PublishBanks()
		Return
	EndIf

	If actionName == "setHidden"
		hiddenSpells = ArgAt(args, 0)
		OSFUI.SetViewString(OSF_MOD, "hiddenSpells", hiddenSpells)
		Return
	EndIf

	If actionName == "clearRings"
		; Hex UI keeps the north-edge spell and clears the sockets.
		x = 0
		y = 0
		w = arc_conduitbridge.GetGridWidth()
		h = arc_conduitbridge.GetGridHeight()
		While y < h
			x = 0
			While x < w
				If !(x == 1 && y == 0)
					arc_conduitbridge.SetCell(x, y, 0, -1)
				EndIf
				x += 1
			EndWhile
			y += 1
		EndWhile
		arc_conduitbridge.ClearRelays()
		PublishOsfState()
		Return
	EndIf

	If actionName == "rerollLinks"
		arc_conduitbridge.RerollLinks()
		PublishOsfState()
		Return
	EndIf
	If actionName == "shuffleWeights"
		arc_conduitbridge.ShuffleWeights()
		PublishOsfState()
		Return
	EndIf
	If actionName == "rebuildTopology"
		arc_conduitbridge.RebuildTopology()
		PublishOsfState()
		Return
	EndIf
	If actionName == "chaosReroll"
		arc_conduitbridge.ChaosReroll()
		PublishOsfState()
		Return
	EndIf
	If actionName == "stableReroll"
		arc_conduitbridge.StableReroll()
		PublishOsfState()
		Return
	EndIf
	If actionName == "clearLinkage"
		arc_conduitbridge.ClearLinkage()
		PublishOsfState()
		Return
	EndIf

	If actionName == "dumpConstructs"
		Log("dumpConstructs from OSF UI (leftover essence stays on live bodies).")
	EndIf
EndFunction

Function OnOSFUIViewRequest(String request, String[] args, String replyToken)
	If request == "listTemplates"
		OSFUI.ReplyViewStrings(replyToken, BuildTemplateRows())
		Return
	EndIf
	If request == "describeBanks"
		OSFUI.ReplyViewStrings(replyToken, BuildBankRows())
		Return
	EndIf
	OSFUI.RejectViewRequest(replyToken, "unknown", request)
EndFunction

Function PushTemplateResult(Bool abOk)
	String err
	If abOk
		OSFUI.SetViewString(OSF_MOD, "status", "ok")
	Else
		err = arc_conduitbridge.GetLastTemplateError()
		If err == ""
			err = "failed"
		EndIf
		OSFUI.SetViewString(OSF_MOD, "status", err)
	EndIf
	OSFUI.SetViewString(OSF_MOD, "warnings", arc_conduitbridge.GetLastTemplateWarnings())
	PublishOsfState()
EndFunction

Function PublishOsfState()
	If OSFUI.GetVersion() == 0
		Return
	EndIf
	PublishTemplates()
	PublishHotkeys()
	PublishFavorites()
	PublishShareFolders()
	PublishBanks()
	PublishGrid()
	PublishLiveState()
	PublishBrewing()
	PublishKeyConflicts()
EndFunction

; keyConflicts: one row per other mod bound to a key that opens our menus.
Function PublishKeyConflicts()
	Int n = arc_keyconflicts.Refresh()
	Int i = 0
	String[] rows = new String[0]
	If n > 0
		If n > 16
			n = 16
		EndIf
		rows = new String[n]
		While i < n
			rows[i] = arc_keyconflicts.GetRow(i)
			i += 1
		EndWhile
	EndIf
	OSFUI.SetViewStrings(OSF_MOD, "keyConflicts", rows)
EndFunction

Function PublishTemplates()
	OSFUI.SetViewStrings(OSF_MOD, "templates", BuildTemplateRows())
EndFunction

Function PublishHotkeys()
	If !useNative
		Return
	EndIf
	OSFUI.SetViewStrings(OSF_MOD, "hotkeys", BuildHotkeyRows())
EndFunction

Function PublishFavorites()
	If !useNative
		Return
	EndIf
	OSFUI.SetViewStrings(OSF_MOD, "favorites", BuildFavoriteRows())
EndFunction

Function PublishShareFolders()
	If !useNative
		Return
	EndIf
	OSFUI.SetViewString(OSF_MOD, "personalFolder", arc_conduitbridge.GetTemplateFolder(0))
	OSFUI.SetViewString(OSF_MOD, "exportFolder", arc_conduitbridge.GetTemplateFolder(1))
	OSFUI.SetViewString(OSF_MOD, "importFolder", arc_conduitbridge.GetTemplateFolder(2))
	OSFUI.SetViewString(OSF_MOD, "sharePath", arc_conduitbridge.GetLastSharePath())
EndFunction

Function PublishBanks()
	If !useNative
		Return
	EndIf
	OSFUI.SetViewStrings(OSF_MOD, "banks", BuildBankRows())
	OSFUI.SetViewInt(OSF_MOD, "activeBank", arc_conduitbridge.GetActiveLoadout())
	OSFUI.SetViewInt(OSF_MOD, "storedBank", arc_conduitbridge.GetStoredLoadout())
EndFunction

Function RefreshCraftProgress(Bool publish = True)
    Actor caster = Game.GetPlayer()
    ActorValue unity = Game.GetFormFromFile(0x00219529, "Starfield.esm") as ActorValue
    Int cycles = 0
    If caster
        If unity
            cycles = caster.GetValue(unity) as Int
        EndIf
        String limits = arc_conduitbridge.CraftProgress(caster.GetLevel(), cycles)
        If publish
            OSFUI.SetViewString(OSF_MOD, "craftProgress", limits)
        EndIf
    EndIf
EndFunction

Function PublishSpellCatalog()
    Int n
    Int i
    String[] rows
    RefreshCraftProgress()
    n = arc_conduitbridge.CraftRefresh()
    If n <= 0 || n > 128
        OSFUI.SetViewString(OSF_MOD, "craftStatus", "Spell database unavailable or too large for this view.")
        Return
    EndIf
    rows = new String[n]
    i = 0
    While i < n
        rows[i] = arc_conduitbridge.CraftChunk(i)
        i += 1
    EndWhile
    OSFUI.SetViewStrings(OSF_MOD, "craftRows", rows)
    OSFUI.SetViewString(OSF_MOD, "craftCurrent", arc_conduitbridge.CraftCurrent())
EndFunction

Function PublishGrid()
	Int w
	Int h
	Int n
	Int i
	Int x
	Int y
	String[] cells
	If !useNative
		Return
	EndIf
	w = arc_conduitbridge.GetGridWidth()
	h = arc_conduitbridge.GetGridHeight()
	n = w * h
	If n <= 0
		Return
	EndIf
	cells = new String[n]
	i = 0
	While i < n
		x = i % w
		y = i / w
		cells[i] = (arc_conduitbridge.GetCellType(x, y) as String) + "," + (arc_conduitbridge.GetCellRune(x, y) as String)
		i += 1
	EndWhile
	OSFUI.SetViewInt(OSF_MOD, "gridWidth", w)
	OSFUI.SetViewString(OSF_MOD, "craftCurrent", arc_conduitbridge.CraftCurrent())
    OSFUI.SetViewStrings(OSF_MOD, "gridCells", cells)
	OSFUI.SetViewString(OSF_MOD, "gridRelays", arc_conduitbridge.GetRelays())
	OSFUI.SetViewString(OSF_MOD, "hiddenSpells", hiddenSpells)
	OSFUI.SetViewInt(OSF_MOD, "linkMode", arc_conduitbridge.GetLinkMode())
	OSFUI.SetViewInt(OSF_MOD, "linkSeed", arc_conduitbridge.GetLinkSeed())
	OSFUI.SetViewString(OSF_MOD, "loadout", arc_conduitbridge.GetLoadoutDescription())
EndFunction

Function PublishLiveState()
	If !useNative
		Return
	EndIf
	OSFUI.SetViewFloat(OSF_MOD, "essence", arc_conduitbridge.GetEssence())
	OSFUI.SetViewFloat(OSF_MOD, "maxEssence", arc_conduitbridge.GetMaxEssence())
	OSFUI.SetViewFloat(OSF_MOD, "regen", arc_conduitbridge.GetEssenceRechargeRate())
	OSFUI.SetViewInt(OSF_MOD, "bloomCount", arc_conduitbridge.GetBloomCount())
	OSFUI.SetViewInt(OSF_MOD, "constructCount", arc_conduitbridge.GetFieldCount() + arc_conduitbridge.GetHorrorCount() + arc_conduitbridge.GetPortalCount())
	OSFUI.SetViewFloat(OSF_MOD, "overheat", arc_conduitbridge.GetHeatPercent())
EndFunction

String[] Function BuildTemplateRows()
	String[] rows
	Int n
	Int i
	String caps
	String fusion
	String fusionLine
	String autoLoadLine
	If !useNative
		rows = new String[0]
		Return rows
	EndIf
	n = arc_conduitbridge.GetTemplateCount(0)
	If n <= 0
		rows = new String[0]
		Return rows
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		caps = arc_conduitbridge.GetTemplateCaps(i, 0)
		fusion = "0"
		If arc_conduitbridge.GetTemplateFusion(i, 0)
			fusion = "1"
		EndIf
		fusionLine = arc_conduitbridge.GetTemplateFusionLine(i, 0)
		autoLoadLine = arc_conduitbridge.GetTemplateAutoLoadLine(i, 0)
		rows[i] = arc_conduitbridge.GetTemplateId(i, 0) + ";;" + arc_conduitbridge.GetTemplateSource(i, 0) + ";;" + arc_conduitbridge.GetTemplateName(i, 0) + ";;" + arc_conduitbridge.GetTemplateAuthor(i, 0) + ";;" + arc_conduitbridge.GetTemplateDescription(i, 0) + ";;" + caps + ";;" + fusion + ";;" + fusionLine + ";;" + autoLoadLine
		i += 1
	EndWhile
	Return rows
EndFunction

String[] Function BuildHotkeyRows()
	String[] rows
	Int n
	Int i
	String source
	If !useNative
		rows = new String[0]
		Return rows
	EndIf
	n = arc_conduitbridge.GetTemplateHotkeyCount()
	If n <= 0
		rows = new String[0]
		Return rows
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		source = "mod"
		If arc_conduitbridge.GetTemplateHotkeyPersonal(i)
			source = "personal"
		EndIf
		rows[i] = arc_conduitbridge.GetTemplateHotkeyLabel(i) + ";;" + arc_conduitbridge.GetTemplateHotkeyId(i) + ";;" + source + ";;" + arc_conduitbridge.GetTemplateHotkeyName(i)
		i += 1
	EndWhile
	Return rows
EndFunction

String[] Function BuildFavoriteRows()
	String[] rows
	Int n
	Int i
	Int live
	Int stored
	String liveName
	String storedName
	If !useNative
		rows = new String[0]
		Return rows
	EndIf
	n = arc_conduitbridge.GetFavoriteCount()
	If n <= 0
		rows = new String[0]
		Return rows
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		live = arc_conduitbridge.GetFavoriteLive(i)
		stored = arc_conduitbridge.GetFavoriteStored(i)
		liveName = ""
		If live >= 0
			liveName = arc_conduitbridge.DescribeLoadout(live)
		EndIf
		storedName = "last live"
		If stored >= 0
			storedName = arc_conduitbridge.DescribeLoadout(stored)
		EndIf
		rows[i] = (live as String) + ";;" + (stored as String) + ";;" + liveName + ";;" + storedName
		i += 1
	EndWhile
	Return rows
EndFunction

String[] Function BuildBankRows()
	String[] rows
	Int n
	Int i
	If !useNative
		rows = new String[0]
		Return rows
	EndIf
	n = arc_conduitbridge.GetLoadoutCount()
	If n <= 0
		rows = new String[0]
		Return rows
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		rows[i] = arc_conduitbridge.DescribeLoadout(i)
		i += 1
	EndWhile
	Return rows
EndFunction

; Brewing mode data for the Spell Grid view: brewAvailable, brewReagents
; (one row per carried reagent), brewPicks, brewPreview, brewStatus.
Function PublishBrewing()
	Int n
	Int i
	String[] rows
	If !useNative || OSFUI.GetVersion() == 0
		Return
	EndIf
	If !arc_conduitbridge.IsBrewingAvailable()
		OSFUI.SetViewString(OSF_MOD, "brewAvailable", "0")
		Return
	EndIf
	OSFUI.SetViewString(OSF_MOD, "brewAvailable", "1")
	n = arc_conduitbridge.GetBrewReagentCount()
	rows = new String[n]
	i = 0
	While i < n
		rows[i] = arc_conduitbridge.GetBrewReagentRow(i)
		i += 1
	EndWhile
	OSFUI.SetViewStrings(OSF_MOD, "brewReagents", rows)
	OSFUI.SetViewString(OSF_MOD, "brewPicks", arc_conduitbridge.GetBrewPicks())
	OSFUI.SetViewString(OSF_MOD, "brewPreview", arc_conduitbridge.GetBrewPreview())
	OSFUI.SetViewString(OSF_MOD, "brewStatus", arc_conduitbridge.GetBrewStatus())
EndFunction

; Enchanting tab data: maState = the screen state of SFCF::ModAssembly (JSON) in
; pieces of "NNN:<text>"; the view joins them. No pieces = MadScience has no
; Mod Assembly. A Papyrus array holds 128 entries, so a longer state is cut and
; the view reports it.
Function PublishEnchanting()
	Int n
	Int i
	String[] rows
	If OSFUI.GetVersion() == 0
		Return
	EndIf
	n = sfcf_modassembly.UiRefresh()
	If n > 128
		n = 128
	EndIf
	If n <= 0
		OSFUI.SetViewString(OSF_MOD, "maAvailable", "0")
		Return
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		rows[i] = sfcf_modassembly.UiChunk(i)
		i += 1
	EndWhile
	OSFUI.SetViewString(OSF_MOD, "maAvailable", "1")
	OSFUI.SetViewStrings(OSF_MOD, "maState", rows)
EndFunction

; Off-hand weapon state for the Dual Wield tab (MadScience.dll DualWield, sfcf_dualwield).
Function PublishDualWield()
	Int n
	Int i
	String[] rows
	If OSFUI.GetVersion() == 0
		Return
	EndIf
	n = sfcf_dualwield.UiRefresh()
	If n > 128
		n = 128
	EndIf
	If n <= 0
		OSFUI.SetViewString(OSF_MOD, "dwAvailable", "0")
		Return
	EndIf
	rows = new String[n]
	i = 0
	While i < n
		rows[i] = sfcf_dualwield.UiChunk(i)
		i += 1
	EndWhile
	OSFUI.SetViewString(OSF_MOD, "dwAvailable", "1")
	OSFUI.SetViewStrings(OSF_MOD, "dwState", rows)
EndFunction

String Function ArgAt(String[] args, Int aiIndex)
	If args == None || aiIndex < 0 || aiIndex >= args.Length
		Return ""
	EndIf
	Return args[aiIndex]
EndFunction
