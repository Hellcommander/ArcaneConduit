Scriptname arc_conduitbridge Native Hidden
{Native bridge to ArcaneConduit.dll.

 The reservoir arithmetic lives in the plugin so that gameplay, a future HUD
 meter and any overcharge module all read the same numbers. Papyrus supplies
 only the tick timing.

 Every function degrades safely when the DLL is absent: IsPluginActive()
 returns False and callers fall back to the script-only path in
 arc_conduitcontroller.}

; True when ArcaneConduit.dll is loaded, enabled, and Arc_AV_Essence resolved.
Bool Function IsPluginActive() Global Native

; Current reservoir level.
Float Function GetEssence() Global Native

; Current reservoir ceiling (fMaxEssence plus any per-grid bonus).
Float Function GetMaxEssence() Global Native

; Current level as 0.0 - 1.0. Convenient for a meter widget.
Float Function GetEssencePercent() Global Native

; Adds regeneration for afSeconds of elapsed time, clamped to the ceiling.
; Returns the new level. No-ops when the plugin is ticking itself.
Float Function TickEssence(Float afSeconds) Global Native

; Effective recharge (units/sec) after oxygen, consumable gate, and exhaustion.
Float Function GetEssenceRechargeRate() Global Native

; Current f(O2) in 0.0 - 1.0, for a HUD oxygen ring overlay.
Float Function GetOxygenFactor() Global Native

; True during the post-empty exhaustion window, when recharge is halved.
Bool Function IsEssenceExhausted() Global Native

; Planet climate sample. afPlanetGravity is Planet.GetGravity(); pressure and
; temperature are the matching Planet natives; akAtmosphere is
; GetAtmosphereType (or None in space). Gravity for throws is still sampled
; natively from GetGravityScale every physics tick. Safe to call with None.
Function SetPlanetClimate(Float afPlanetGravity, Float afPressure, Float afTemperature, Form akAtmosphere) Global Native

; Flora abundance sample. afAbundance is keyword type 47 length plus half of
; type 42. akPlanet is GetCurrentPlanet(); the plugin reads PNDT
; resourceCreationSpeed when that form is actually PlanetData.
Function SetPlanetFlora(Float afAbundance, Form akPlanet) Global Native

; Local g the plugin is actually using (GetGravityScale, 1.0 = Jemison-class).
Float Function GetPlanetGravity() Global Native

; Effective pressure in atmospheres after cabin / vacuum handling.
Float Function GetPlanetPressure() Global Native

; Effective temperature in Celsius after cabin handling.
Float Function GetPlanetTemperature() Global Native

; One-line climate readout for a HUD or the Papyrus log.
String Function DescribePlanet() Global Native

; Overlay height intercept (Option A). write_vfunc on OverlayHeightModifier
; slots 3/4 only — Apply 54386 is shared with planet gen and is not patched.
; Slot 4 writes u16 heights at *(*(a2+8)), 128² tiles (128 >> lod).
; Materials are a second u16 plane (a2+0x10 / +0x18, or packed after height).
; SetOverlayFlatHeight queues a tile flatten in meters (ENAM −500/1000).
; SetOverlaySculpt is a disk in overlay Ext (0,0) world XY (1 unit = 1 sample).
; SetOverlayLayer 1-5 = Flow/FlatOut/FlatIn/Talus/Solid at weight 7; 0 = Base;
; negative = leave materials alone. ClearOverlaySculpt stops painting.
Bool Function IsOverlayGenHooked() Global Native
Int Function GetOverlayGenHits() Global Native
String Function DescribeOverlayGen() Global Native
String Function DescribeOverlayBiome(Form akWhere = None) Global Native
Bool Function SetOverlayFlatHeight(Float afZ) Global Native

; Genesis height stack (AlignmentModifier slot 4) — not overlay pad sculpt.
Bool Function IsPlanetHeightHooked() Global Native
Int Function GetPlanetHeightHits() Global Native
String Function DescribePlanetHeight() Global Native
; Scale relief around 0 m (ENAM mid). 1.0 = passthrough; clamp 0.05..8.
Bool Function SetPlanetHeightScale(Float afScale) Global Native
Float Function GetPlanetHeightScale() Global Native
Function ClearPlanetHeightScale() Global Native

; Continental HeightMapBezier float grid (slot3 ID 57946) — before Alignment u16.
Bool Function IsContinentalHeightHooked() Global Native
Int Function GetContinentalHeightHits() Global Native
String Function DescribeContinentalHeight() Global Native
Bool Function SetContinentalHeightScale(Float afScale) Global Native
Float Function GetContinentalHeightScale() Global Native
Function ClearContinentalHeightScale() Global Native

; OceanBiome HeightMapBezier (slot3 ID 57950) — mask/coast floats before Alignment.
Bool Function IsOceanHeightHooked() Global Native
Int Function GetOceanHeightHits() Global Native
String Function DescribeOceanHeight() Global Native
Bool Function SetOceanHeightScale(Float afScale) Global Native
Float Function GetOceanHeightScale() Global Native
Function ClearOceanHeightScale() Global Native
Bool Function SetOverlaySculpt(Float afX, Float afY, Float afRadius, Float afZ) Global Native
Bool Function SetOverlayLayer(Int aiHeader) Global Native
Function ClearOverlaySculpt() Global Native
; asKind: ripple / rails / heave / dunes. Empty or unknown clears.
Bool Function SetOverlayMotion(String asKind, Float afAmp, Float afFreq, Float afSpeed, Float afPadRadius) Global Native
Function ClearOverlayMotion() Global Native

; Planet / continental / ocean height hooks. Is*Hooked reports whether the
; detour bound; *Hits counts calls; Set*Scale multiplies that height layer.

; ENV rad meter (same AVs world radiation writes). EnvDmg is the wound;
; soak is the buffer in front of it; capacity is the HUD ceiling.
Float Function GetEnvDamage() Global Native
Float Function GetEnvSoak() Global Native
Float Function GetEnvCapacity() Global Native

; True when the last BGSRadiationDamageEvent was ingested (food/chem) rather
; than exposure. False for spell kinetics.
Bool Function LastRadiationIngested() Global Native

; One-line rad readout for a HUD or the Papyrus log.
String Function DescribeRadiation() Global Native

; Wetness coat (0-1), not ENV rad soak. None = player. RainWetness is the
; climate rain rate this frame (0 if indoors / dry world).
Float Function GetWetness(Actor akWho = None) Global Native
Int Function GetWetMaterial(Actor akWho = None) Global Native
Float Function GetRainWetness() Global Native
String Function DescribeWetness(Actor akWho = None) Global Native

; Deducts afAmount if available. Returns False and changes nothing when the
; reservoir is too low, so casting can be gated on the result.
Bool Function SpendEssence(Float afAmount) Global Native

; Deducts up to afAmount, flooring at zero. Always succeeds. Use for costs that
; should drain whatever is left rather than being refused outright.
Function DrainEssence(Float afAmount) Global Native

; Applies the configured per-cast strain, flooring at zero.
Function ApplyCastStrain() Global Native

; Refills to the ceiling. Debug / new-game seeding.
Function RefillEssence() Global Native

; =============================================================================
;  Spell grid
;
;  Runes are placed on a grid and the spell flows out from the root form rune
;  through orthogonally adjacent cells; trigger runes branch it into sub-spells.
;  These functions are the entire UI-facing API, so an MCM page now and an ImGui
;  overlay later drive exactly the same state.
;
;  Rune types are passed as Int because Papyrus has no enums:
;    0 = empty   1 = form   2 = element   3 = modifier   4 = trigger
; =============================================================================

; Grid dimensions. Cells are addressed 0-based, (0,0) top-left.
Int Function GetGridWidth() Global Native
Int Function GetGridHeight() Global Native

; Places a rune. Pass aiType = 0 to clear the cell. aiIndex selects which rune
; of that type, matching the order in ArcaneConduit.ini. Returns False when the
; coordinates are off-grid or aiIndex does not exist.
Int Function DruidForm() Global Native
Bool Function PossessPilot(Int hostID, Bool ready) Global Native
String Function PossessFavorites(Int revision, Int slot, Int choice) Global Native
Int Function PossessAction(Int hostID, Bool getTarget) Global Native
String Function CraftProgress(Int aiLevel, Int aiUnity) Global Native
Int Function CraftRefresh() Global Native
String Function CraftChunk(Int aiIndex) Global Native
String Function CraftCurrent() Global Native
String Function CraftApply(String asRune, String asRecipe) Global Native

Bool Function SetCell(Int aiX, Int aiY, Int aiType, Int aiIndex) Global Native

; Reads back a cell. GetCellRune returns -1 for an empty cell.
Int Function GetCellType(Int aiX, Int aiY) Global Native
Int Function GetCellRune(Int aiX, Int aiY) Global Native

; Relay nodes sit on the link between two neighbouring cells. aiType: 0 clears,
; 2 element, 3 modifier, 4 trigger, 5 seal (cuts the link; aiIndex ignored).
; Spells (1) cannot go on a relay. Returns False for cells that are not
; neighbours, a bad rune, or a node/copy limit.
Bool Function SetRelay(Int aiX1, Int aiY1, Int aiX2, Int aiY2, Int aiType, Int aiIndex) Global Native

; Occupied relays of the grid being edited: "x1,y1,x2,y2,type,index" rows
; joined by ';'. Empty when there are none.
String Function GetRelays() Global Native

; Empties every relay of the grid being edited.
Function ClearRelays() Global Native

; Empties every cell and drops any queued trigger branches.
Function ClearGrid() Global Native

; How many runes of a type are configured, and their display names -- enough to
; populate a picker without hardcoding the ini contents.
Int Function GetRuneCount(Int aiType) Global Native
String Function GetRuneName(Int aiType, Int aiIndex) Global Native

; Copy-limit rank of a modifier or trigger. Forms and elements are always 0.
;   0 = Common (unlimited copies)
;   1 = Rare (up to 3)
;   2 = Epic (up to 2)
;   3 = Unique (1)
;   4 = Mythic (1, and only one Mythic rune on the whole spell)
Int Function GetRuneRank(Int aiType, Int aiIndex) Global Native

; Max copies of this rune on one spell. 0 = unlimited.
Int Function GetRuneCopyLimit(Int aiType, Int aiIndex) Global Native

; Linkage is generated from a seed at compile time. Hex (0) is geometric
; neighbors. Guided / Stable / Chaos reroll the graph without storing edges.
;   0 = Hex    1 = Guided    2 = Stable    3 = Chaos
Function RerollLinks() Global Native
Function ShuffleWeights() Global Native
Function RebuildTopology() Global Native
Function ChaosReroll() Global Native
Function StableReroll() Global Native
Function ClearLinkage() Global Native
Bool Function SetLinkMode(Int aiMode) Global Native
Int Function GetLinkMode() Global Native
Int Function GetLinkSeed() Global Native

; True when the grid compiles to something castable.
Bool Function IsGridValid() Global Native

; Essence cost of the whole compiled spell, trigger branches included.
Float Function GetCastCost() Global Native

; One-line summary, e.g. "Flare Fire +Amplify -> [OnImpact] Frost (37 essence)".
; Returns the compile error instead when the grid is invalid.
String Function GetLoadoutDescription() Global Native

; True when the grid is valid and the reservoir covers the cost.
Bool Function CanCast() Global Native

; Spends essence and fires the root branch. Trigger branches are queued and fire
; later from UpdateSpells / NotifyImpact. Returns False without spending when the
; grid is invalid or essence is short.
Bool Function CastSpell() Global Native

; =============================================================================
;  NPC casters (companions + xenos)
;
;  The kit is a text string: a template id ("npc", "xeno_predatrix") or compact
;  JSON from EncodeCurrentKit. GiveCasterKit / GiveCurrentKit writes that string
;  onto the actor (sidecar casters.json). A given string beats the INI map.
;  Companions holding Arc_Weap_Conduit intercept their own ammo. This plugin's
;  xenos (Myconidra, Hydromeycel, IronShell, SporeFlier) interval-cast in combat.
; =============================================================================

String Function EncodeCurrentKit() Global Native
Bool Function GiveCasterKit(ObjectReference akNpc, String asKit) Global Native
Bool Function GiveCurrentKit(ObjectReference akNpc) Global Native
String Function GetCasterKit(ObjectReference akNpc) Global Native
Bool Function ClearCasterKit(ObjectReference akNpc) Global Native
Bool Function IsCaster(ObjectReference akNpc) Global Native
; Fires Spells::Cast for an NPC / companion caster. Named CastForNpc so it
; does not collide with ScriptObject.CastAs(string) (script-type cast).
Bool Function CastForNpc(ObjectReference akNpc) Global Native

; Advances queued delay-triggered branches. Call from the controller tick.
Function UpdateSpells(Float afSeconds) Global Native

; Reports a game event, firing every queued branch that waits on that kind.
;
; Only the event-driven kinds are valid here; the rest are detected by the
; plugin itself in UpdateSpells. Pass one of:
;   1 = impact    (the spell hit something)
;   2 = kill      (the caster killed something)
;   3 = damaged   (the caster took damage)
;
; Kinds 4-6 (delay, periodic, lowessence) are handled natively and ignored here.
; Kinds 7-8 (spawn, distance) are likewise native -- spawn fires with the parent,
; distance counts how far a bloom or flail actually flew.
Function NotifyTrigger(Int aiKind) Global Native

; Branches still waiting on a trigger. Lets the controller run its fast spell
; timer only while something is actually in flight.
Int Function GetPendingBranchCount() Global Native

; =============================================================================
;  Tether  (Anchorchain)
;
;  Firing a chain spell hooks its targets and LEAVES them hooked. Aiming down
;  sights winches every hooked body toward the player: it ragdolls, accelerates,
;  and does its damage by hitting things -- walls, the floor, and other enemies.
;
;  The plugin reads aiming from the player camera and runs the physics on its own
;  per-frame tick, so none of this needs script involvement. These functions
;  exist for the parts it cannot see: an alternate keybind, a UI readout, and a
;  fallback tick if SFSE gives the plugin no task interface.
; =============================================================================

; Bodies currently hooked, and how many chains hold each one (the projectile
; count of the cast that made the chain). Chain impulses superpose, so three
; chains pull three times as hard and land nine times the energy.
Int Function GetTetherCount() Global Native
Int Function GetTetherChains() Global Native

; True while the chain is winching.
Bool Function IsReeling() Global Native

; Reels from something other than the sights -- a hotkey, an MCM toggle, a
; controller mapping. ORed with the plugin's own aim detection, so both can be
; live at once. Pass False to stop.
Function SetReelHeld(Bool abHeld) Global Native

; Lets go of every hooked body.
Function ReleaseTether() Global Native

; Advances reeling and impact detection by afSeconds.
;
; Safe to call unconditionally: the plugin ignores it whenever it has its own
; per-frame tick, since ticking twice in a frame would double every speed the
; impact tracker measures. It only does anything when SFSE gave the plugin no
; task interface, and then the resolution is whatever the timer offers.
Function UpdateTether(Float afSeconds) Global Native

; Bodies being watched for the moment they hit something.
Int Function GetFlyingBodyCount() Global Native

; =============================================================================
;  Bloom  (Emberbloom)
;
;  Emberbloom throws a bolt of burning fuel that radiates its energy away as it
;  travels while expanding, so it detonates as wide as it has grown and as hard
;  as it has left. Nothing about it needs script involvement -- the bolt flies
;  and detonates on the plugin's own per-frame tick, and UpdateTether above
;  advances it when that tick is unavailable.
; =============================================================================

; Bolts currently in the air. Only useful for a readout, and for deciding
; whether the fallback timer still has work to do.
Int Function GetBloomCount() Global Native

; Fields and wells currently standing. Same purpose as GetBloomCount: a readout,
; and deciding whether the fallback timer still has work to do.
Int Function GetFieldCount() Global Native

; Graviton cores currently out on a tether.
Int Function GetFlailCount() Global Native

; Guided and reactive rounds in the air: spiral, homing, orbit, pierce, bounce
; and cluster all live in one module, so one count covers them.
Int Function GetFlightCount() Global Native

; Beams and pulse fronts currently live.
Int Function GetWaveCount() Global Native

; Abyssal horror constructs currently live: tentacles, maws, eyes, masses,
; weaves, wraiths, seeds, flesh-chains, rifts and parasite swarms.
Int Function GetHorrorCount() Global Native

; Chaotic portal ruptures currently standing. Same purpose as GetFieldCount:
; a readout, and deciding whether the fallback timer still has work to do.
Int Function GetPortalCount() Global Native

; Telekinetic fields currently holding bodies: lift, crush, throw, slam,
; gyre, plate, scatter and restrain all live in one module.
Int Function GetTelekinesisCount() Global Native

; Bodies the plugin is currently carrying itself instead of handing to Havok
; through ApplyHavokImpulse. Zero while pushes are clearly landing means
; [Motion] bNative is off and the script path is doing the work.
Int Function GetCarriedCount() Global Native

; ---------------------------------------------------------------------------
; Capacity, rank, loadouts and heat.
;
; Capacity is the Conduit's hardware budget: how much spell the emitter array
; can hold at once. It rises with the device's rank, not with anything the
; player has practised, so the rank actor value (Arc_AV_ConduitRank) is the only
; thing that changes it. Nothing here writes it -- upgrade paths are authored in
; the editor and just set the actor value.
; ---------------------------------------------------------------------------

; 1-based. Reads 1 when Arc_AV_ConduitRank is unset, so an untouched save has a
; working weapon rather than one with no capacity.
Int Function GetConduitRank() Global Native
; Custom gun recipes live in the current save's DynamicForms sidecar.
Int Function Arc7ProjectCount() Global Native
Form Function Arc7Project(Int aiIndex) Global Native
String Function Arc7Recipes(Int aiCompleted) Global Native
String Function BeginConduitBuild(String asRecipe, Int aiCompleted) Global Native

; Read research from this character on each refresh and again before payment.
Int Function Arc7Completed() Global
    Int n = Arc7ProjectCount()
    Int i = 0
    Int bitValue = 1
    Int completed = 0
    While i < n && i < 30
        ResearchProject project = Arc7Project(i) as ResearchProject
        If project && Game.IsResearchComplete(project)
            completed += bitValue
        EndIf
        bitValue *= 2
        i += 1
    EndWhile
    Return completed
EndFunction

String Function GetConduitGunRecipes() Global
    Return Arc7Recipes(Arc7Completed())
EndFunction

Form Function ConduitRefitPart(String asTicket, Int aiIndex) Global Native
Bool Function RecordRefitRejection(String asTicket, Int aiIndex) Global Native
String Function FinishConduitRefit(String asTicket, Bool abAccepted) Global Native

String Function BuildCustomConduit(String asRecipe) Global
    String ticket = BeginConduitBuild(asRecipe, Arc7Completed())
    Form destination = ConduitRefitPart(ticket, -1)
    If !destination
        Return ticket
    EndIf
    Actor player = Game.GetPlayer()
    Int i = 0
    ObjectMod part = ConduitRefitPart(ticket, i) as ObjectMod
    While part && i < 64
        If !player.AttachModToInventoryItem(destination, part)
            If !RecordRefitRejection(ticket, i)
                Return FinishConduitRefit(ticket, false)
            EndIf
        EndIf
        i += 1
        part = ConduitRefitPart(ticket, i) as ObjectMod
    EndWhile
    Return FinishConduitRefit(ticket, true)
EndFunction

; Capacity available to a single loadout, and to a fused pair. The fused figure
; is larger but well short of double: overclocking buys headroom, it does not
; double the hardware.
Float Function GetCapacity() Global Native
Float Function GetFusionCapacity() Global Native

; What the live loadout currently occupies. Compare against GetCapacity to draw
; a budget bar; over budget will not cast.
Float Function GetCapacityUsed() Global Native

; Whether this rank can resonate two spell patterns at all. Below the configured
; rank a fused trigger pull quietly falls back to the live loadout.
Bool Function IsFusionUnlocked() Global Native

; ---------------------------------------------------------------------------
; Two loadouts, switched with the chorded key or from script.
; ---------------------------------------------------------------------------

Int Function GetActiveLoadout() Global Native
Function SetActiveLoadout(Int aiBank) Global Native

; Fusion partner (Grid B / delivery). Does not change the live bank.
Int Function GetStoredLoadout() Global Native
Function SetStoredLoadout(Int aiBank) Global Native

; Favorite keys 1-8 (aiSlot 0-7) load a Grid A + Grid B pair. stored -1 means
; "whatever was live before this tap" — the original bank-switch behaviour.
Int Function GetFavoriteCount() Global Native
Int Function GetFavoriteLive(Int aiSlot) Global Native
Int Function GetFavoriteStored(Int aiSlot) Global Native
Bool Function SetFavoriteMap(Int aiSlot, Int aiLive, Int aiStored) Global Native
Bool Function ClearFavoriteMap(Int aiSlot) Global Native
String Function DescribeFavorite(Int aiSlot) Global Native
Bool Function ApplyFavorite(Int aiSlot) Global Native

; Switches to the other loadout and returns which is now live.
Int Function CycleLoadout() Global Native

Int Function GetLoadoutCount() Global Native

; One-line summaries, for a UI. DescribeFusion returns the mutation the current
; pair would produce, or the reason it cannot.
String Function DescribeLoadout(Int aiBank) Global Native
String Function DescribeFusion() Global Native

; The current key bindings in words, e.g. "hold Middle Mouse Button to fuse,
; +Z to switch loadout".
String Function DescribeBindings() Global Native

; Whether the modifier has been held long enough that the next shot will fuse.
Bool Function IsFusionHeld() Global Native

; Whether the plugin's input hook is actually receiving key events.
;
; Worth surfacing, because Starfield gives mods no key state of its own: the
; plugin hooks an engine input receiver to get any at all. False here means the
; bindings are dead and dual casting can only be driven from script -- and it is
; the first thing to check if holding the modifier appears to do nothing.
Bool Function IsInputLive() Global Native

; ---------------------------------------------------------------------------
; Overheat. Heat is charged against capacity used, so it tracks how much spell
; was forced through the array rather than being a flat per-cast tax.
; ---------------------------------------------------------------------------

Float Function GetHeat() Global Native

; 0.0 - 1.0, for a HUD bar.
Float Function GetHeatPercent() Global Native

; True while the Conduit has tripped and is refusing to cast. Clears itself once
; it has cooled to the restart line.
Bool Function IsOverheated() Global Native

; True when the casing is hot enough to be burning the player.
Bool Function IsSearing() Global Native

; Dumps all heat. For a repair bench, a coolant item, or the console.
Function VentHeat() Global Native

; ---------------------------------------------------------------------------
; Magi-Tech launcher (grenade / bouncing sphere)
;
; Sockets hold reagents (the mix); stones are spellstone cartridges. Sphere
; mode = bouncing sphere (V) vs grenade; fuse = impact / timer / proximity (B).
; Candidate lists are what the player can load into a socket / stone slot.
; ---------------------------------------------------------------------------

Int Function GetMagitechSocketCount() Global Native
String Function GetMagitechSocketReagent(Int aiSlot) Global Native
String Function DescribeMagitechSockets() Global Native
Bool Function MagitechLoadNextSocket() Global Native
Function MagitechClearSockets() Global Native
Bool Function MagitechCycleSocket(Int aiSlot) Global Native
Function MagitechClearSocket(Int aiSlot) Global Native
Bool Function MagitechSetSocketReagent(Int aiSlot, String asReagent) Global Native
Int Function GetMagitechCandidateCount() Global Native
String Function GetMagitechCandidateReagent(Int aiIndex) Global Native
String Function GetMagitechCandidateName(Int aiIndex) Global Native
String Function DescribeMagitechMix() Global Native

Bool Function MagitechSphereMode() Global Native
Bool Function MagitechToggleSphere() Global Native
Function MagitechSetSphere(Bool abOn) Global Native
String Function MagitechFuseMode() Global Native
String Function MagitechCycleFuse() Global Native
Function MagitechSetFuse(String asMode) Global Native
Bool Function MagitechHoldsCaster() Global Native
Bool Function MagitechHoldsLauncher() Global Native

Int Function GetMagitechStoneCount() Global Native
String Function GetMagitechStone(Int aiSlot) Global Native
String Function DescribeMagitechStones() Global Native
Bool Function MagitechLoadNextStone() Global Native
Function MagitechClearStones() Global Native
Bool Function MagitechCycleStone(Int aiSlot) Global Native
Function MagitechClearStone(Int aiSlot) Global Native
Bool Function MagitechSetStone(Int aiSlot, String asEditorID) Global Native
Int Function GetMagitechStoneCandidateCount() Global Native
String Function GetMagitechStoneCandidate(Int aiIndex) Global Native

; Alchemical launcher: 3 inventory reagent sockets (0-2).
; True when Arc_Weap_Conduit or a KW_MagitechCaster gun (wand / staff / orb / device) is equipped.

; =============================================================================
;  Spell templates (loadout snapshots)
;
;  Personal templates live in %LOCALAPPDATA%/ArcaneConduit/Templates/.
;  Mod templates ship in Data/SFSE/Plugins/ArcaneConduit/Templates/*.json.
;  The plugin auto-saves the current grids every 30 seconds when they change.
;  Live session files are per character/save under
;  %LOCALAPPDATA%/ArcaneConduit/Saves/{playerID}/, not one global file.
;
;  aiSourceFilter: 0 = all, 1 = mod only, 2 = personal only, 3 = suggested only
; =============================================================================

Int Function GetTemplateCount(Int aiSourceFilter = 0) Global Native
String Function GetTemplateId(Int aiIndex, Int aiSourceFilter = 0) Global Native
String Function GetTemplateName(Int aiIndex, Int aiSourceFilter = 0) Global Native
String Function GetTemplateDescription(Int aiIndex, Int aiSourceFilter = 0) Global Native
String Function GetTemplateAuthor(Int aiIndex, Int aiSourceFilter = 0) Global Native
String Function GetTemplateSource(Int aiIndex, Int aiSourceFilter = 0) Global Native
; Compiled resource envelope (capacity / essence / instability / trigger cap /
; durability / arcane). Empty on a blank grid. JSON cannot grant these values.
String Function GetTemplateCaps(Int aiIndex, Int aiSourceFilter = 0) Global Native
; True when the file is a dual-bank fuse pair (Grid A element + Grid B delivery).
Bool Function GetTemplateFusion(Int aiIndex, Int aiSourceFilter = 0) Global Native
; Preview of DualCast.Mutate for those two banks. Empty when not a fuse pair.
String Function GetTemplateFusionLine(Int aiIndex, Int aiSourceFilter = 0) Global Native
; Optional v1 autoload context (zones / suits / schools). Empty when none.
String Function GetTemplateAutoLoadLine(Int aiIndex, Int aiSourceFilter = 0) Global Native

; abPersonal: True to apply a player-saved template, False for a mod template.
Bool Function ApplyTemplate(String asId, Bool abPersonal) Global Native
; Generated from the live grid (school affinity, favorite triggers, budget, stability).
Bool Function ApplySuggested(String asId) Global Native
; Write a suggestion into personal Templates/ without applying it.
Bool Function KeepSuggested(String asId) Global Native

; Saves all eight loadout banks from the current grid state.
; abFusion writes fusion:true and storedBank so Apply aims Grid A + Grid B as a
; fuse pair. It does not hold the fuse modifier for you.
Bool Function SaveTemplate(String asName, String asDescription = "", Bool abFusion = False) Global Native
Bool Function DeleteTemplate(String asName) Global Native
; Rewrites a personal file under a new display name (and slug). Mod templates cannot be renamed.
Bool Function RenameTemplate(String asOldName, String asNewName) Global Native
Function ReloadTemplates() Global Native

; Copy a personal template into %LOCALAPPDATA%/ArcaneConduit/Export/ for sharing.
Bool Function ExportTemplate(String asId) Global Native
; Adopt JSON dropped in Import/ (unique id on collision) and rescan Templates/.
Bool Function ImportDroppedTemplates() Global Native
; aiKind: 0 = personal Templates/, 1 = Export/, 2 = Import/
String Function GetTemplateFolder(Int aiKind) Global Native
Bool Function OpenTemplateFolder(Int aiKind) Global Native
String Function GetLastSharePath() Global Native

; Reload this save's live 8-bank grid + fusion partner from the per-save sidecar.
; Called from OnPlayerLoadGame; native TESLoadGameEvent also restores.
Bool Function RestoreSession() Global Native

String Function GetLastTemplateError() Global Native
String Function GetLastTemplateWarnings() Global Native

; Combat apply slots. Keys are [TemplateHotkeys] in the INI (F2/F3/F4/F6 by
; default). Bind which template sits on each slot from the template UI.
; aiSlot is 0 .. GetTemplateHotkeyCount()-1.
Int Function GetTemplateHotkeyCount() Global Native
String Function GetTemplateHotkeyLabel(Int aiSlot) Global Native
String Function GetTemplateHotkeyId(Int aiSlot) Global Native
String Function GetTemplateHotkeyName(Int aiSlot) Global Native
Bool Function GetTemplateHotkeyPersonal(Int aiSlot) Global Native
Bool Function SetTemplateHotkey(Int aiSlot, String asId, Bool abPersonal) Global Native
Bool Function ClearTemplateHotkey(Int aiSlot) Global Native

; ---------------------------------------------------------------------------
; Spell constructs (DEST bodies)
;
; Persistent deliveries (chain, field, flail, ward) place a destructible
; activator. Guns and DamageObject share that health. OnDestroyed converts
; leftover essence; a loadout swap does the same without waiting for DEST.
; ---------------------------------------------------------------------------

Function BindConstruct(ObjectReference akRef) Global Native
; Electric Orb capacitor HAZD — PlaceTrackedHazard binds the live mesh REFR
; so FLP can DetachSegment Shell_* / ArcPoint_* and reveal Internal_Plasma.
Function BindElectricOrbMesh(ObjectReference akRef) Global Native
; Frostwall collision STAT — PlaceBarrier binds the live REFR so the plugin
; can PoseBarrier (SetPosition / SetAngle / SetScale) onto the wall OBB.
Function BindFrostwallCollider(ObjectReference akRef) Global Native
Function BindOverlayProp(ObjectReference akRef) Global Native
Function NotifyConstructBroken(ObjectReference akRef) Global Native

; ---------------------------------------------------------------------------
; Chaos Anchorage
;
; Rift Warp spends essence in the plugin, then the effect script MoveTo's the
; ship onto Arc_REFR_AnchorageWarp. Claim modes: 0 salvage, 1 seed, 2 gift,
; 3 auction. Mode 4 is Choir of Veins (holds Bloom; does not imprint a hull).
; Brood taming is Xeno Master. The source catalog is Conduit items/fauna that
; live in this system.
; ---------------------------------------------------------------------------

Bool Function TryAnchorageWarp() Global Native
ObjectReference Function GetAnchorageMarker() Global Native
Bool Function CanClaimAnchorage(Int aiMode) Global Native
Bool Function ClaimAnchorage(Int aiMode) Global Native
Int Function GetAnchoragePhase() Global Native
Bool Function PlayerInAnchorage() Global Native
Keyword Function GetBiometalKeyword() Global Native
Int Function GetAnchoragePhaseSeconds() Global Native
Int Function GetAnchorageSeedsLeft() Global Native
Float Function GetAnchorageSeedQuality() Global Native
Float Function GetAnchorageBonding() Global Native
Int Function GetAnchorageAuctionCost() Global Native
Int Function GetAnchorageCredits() Global Native
Bool Function CanChoirSing() Global Native
Bool Function TryChoirSing() Global Native
String Function GetAnchorageHudLine() Global Native
Form Function GetAnchorageSourceItem() Global Native

; ---------------------------------------------------------------------------
; Infinite Rift
;
; Drifting Rift Spine inside Chaos Anchorage. The plugin owns run state
; (seed, floor, corruption, encounter roll, scaling); arc_riftdungeon /
; arc_riftencounter / arc_riftfeature only MoveTo and Enable/Disable.
; Encounter: 1 Wisp, 2 Shardback, 3 Riftling, 4 Leviathan, 5 Bloom, 6 Boss.
; Feature: 1 low-grav mist, 2 crush rift, 3 song-quiet, 4 rift teeth.
; GetRiftRewardItem advances the seeded loot roll; call it RewardCount times.
; ---------------------------------------------------------------------------

Bool Function CanBoardRift() Global Native
Bool Function TryBoardRift() Global Native
Bool Function CanAdvanceRift() Global Native
Bool Function TryAdvanceRift() Global Native
Bool Function RegenerateRiftFloor() Global Native
Bool Function ReturnRiftToStart() Global Native
Bool Function ExitRiftToSpine() Global Native
Bool Function CanClaimRiftBloom() Global Native
Bool Function ClaimRiftBloom() Global Native
Bool Function RiftRunActive() Global Native
Bool Function PlayerInRift() Global Native
Bool Function IsRiftBloomFloor() Global Native
Bool Function IsRiftBossFloor() Global Native
Int Function GetRiftFloor() Global Native
Int Function GetRiftEncounter() Global Native
Int Function GetRiftFeature() Global Native
Int Function GetRiftSeed() Global Native
Int Function GetRiftRewardCount() Global Native
Float Function GetRiftFloorGravity() Global Native
Float Function GetRiftCorruption() Global Native
Float Function GetRiftMapStability() Global Native
Float Function GetRiftDifficulty() Global Native
String Function GetRiftTheme() Global Native
String Function GetRiftHudLine() Global Native
ObjectReference Function GetRiftSpine() Global Native
ObjectReference Function GetRiftAnchor() Global Native
ObjectReference Function GetRiftFloorSpawn() Global Native
Form Function GetRiftRewardItem() Global Native

; ---------------------------------------------------------------------------
; Infinite Rift (Chaos Anchorage space encounter)
;
; A drifting Rift Spine REFR orbits inside ArcCELLChaosAnchorage. Boarding
; opens Arc_CELL_InfiniteRift floors. Return-to-start = Anchor hub; Exit puts
; the player back on the moving spine exterior. Bloom every N floors.
; ---------------------------------------------------------------------------

; 0 none, 1 low-grav mist, 2 crush rift, 3 song-quiet, 4 rift teeth.

; Veil Nursery overlay pad COC (Arc_REFR_VeilNurseryCOC). Falls back to
; ShipMarker, then interior Arc_REFR_MireWarp. Descent Mode 0 and cave
; Return Mode 1 use this — landing pad, not the cave interior.
ObjectReference Function GetVeilMireMarker() Global Native
ObjectReference Function GetVeilMireCaveMarker() Global Native
Function RegisterHydromeycel(ObjectReference akRef) Global Native
Function NotifyHydromeycelDeath(ObjectReference akRef) Global Native
Int Function GetHydromeycelState(ObjectReference akRef) Global Native
; ArcCELLVeilMire warp (Arc_REFR_MireWarp / Myconidra INI). Pad Mode 2.
; 0 Rest, 1 Alert, 2 Mist, 3 Hunt. -1 if unknown / plugin off.
Function RegisterMyconidra(Actor akActor) Global Native
Function NotifyMyconidraDeath(Actor akActor) Global Native
Function NotifyMyconidraFeed(Actor akActor) Global Native
Int Function GetMyconidraHunger(Actor akActor) Global Native
Bool Function MyconidraEggReady(ObjectReference akEgg) Global Native
Function NotifyMyconidraEggHatch(ObjectReference akEgg) Global Native
Function NotifyMyconidraEggDestroyed(ObjectReference akEgg) Global Native
ActorBase Function GetMyconidraJuvenile() Global Native
Form Function GetSporeCluster() Global Native
Form Function GetThornSac() Global Native
Form Function GetRyujinContract() Global Native
Form Function GetRyujinPayout() Global Native
Int Function GetRyujinThornStage() Global Native
Function SetRyujinThornStage(Int aiStage) Global Native
Bool Function OfferRyujinThornContract() Global Native

; ---------------------------------------------------------------------------
; Arcane Brewing (Brewing.cpp, docs/BREWING.md). Rows are read one at a time.
; Reagent row: "index|name|count|rarity|trait1|trait2|trait3|trait4"
;   (trait = name, "???" undiscovered, "-" needs a plugin that is not loaded)
; Picks: "a,b,c" (-1 empty). Preview: "kind|title|effect;effect|cooldown|problem"
; Status: "saturationSeconds|buff;buff"
; ---------------------------------------------------------------------------
Bool Function IsBrewingAvailable() Global Native
Int Function GetBrewReagentCount() Global Native
String Function GetBrewReagentRow(Int aiIndex) Global Native
Function SetBrewPick(Int aiSlot, Int aiReagent) Global Native
Function ClearBrewPicks() Global Native
String Function GetBrewPicks() Global Native
String Function GetBrewPreview() Global Native
Int Function BrewNow(Int aiCount) Global Native
String Function GetBrewStatus() Global Native
Function SetBrewPurify(Bool abOn) Global Native

; Add to the brewing catalog from another mod (docs/BREWING.md "Adding reagents
; from another mod"). Calling once is enough: entries are kept on disk and read
; back at the next start; calling again with the same id replaces the entry.
; False = brewing is off, or the effect / item is not loaded right now.
;   asWithdrawal: regen | delay | max | overcast
;   asEffectEditorID: the magic effect the potion carries
;   asEditorID: a MISC item. asTraits: "TraitA,TraitB" (up to 4, strongest first)
;   asAddiction: "substance:potency,..." or ""
Bool Function RegisterBrewSubstance(String asId, String asName, String asWithdrawal, Float afSeverity) Global Native
Bool Function RegisterBrewTrait(String asId, String asName, Bool abPoison, String asEffectEditorID, Float afMagnitude, Float afDuration, Bool abOverTime) Global Native
Bool Function RegisterBrewReagent(String asEditorID, String asRarity, String asTraits, String asAddiction) Global Native
