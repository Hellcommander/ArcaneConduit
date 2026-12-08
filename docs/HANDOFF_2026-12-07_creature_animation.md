# Hand-off 2026-12-07: creature animation, kitten graph, pathing

State at about 21:00. Everything below is installed in `D:\games\Steam\steamapps\common\Starfield\Data`
unless it says "staged" or "not built". "Tested" means seen in a ModBot run; "untested" means built only.

## 0a. Update 2026-12-08 11:52 (Astra packages)

Installed (backups `Backup\install-20261208-115015` files, `-115049` / `-115055` archives, `-115204` DLL):
ArcaneConduit-Creature-Equipment.zip Data tree (all 17 creature skeletons with Armor_/Clothing_/Mount_ bones and
P- connect points, kitten 34 joints + 160-clip bank, 11 skinned bodies + geometries), the seven former donor races on
their own skeletons (race ANAM/NAM5 regenerated from our live plugin with Astra's `stage_race_paths.py`: byte-identical
to Astra's snapshot), both archives re-packed, and the climb ease patch in `RoboKitten.cpp` (DLL rebuilt).
`anim_textdata.py` now packs the own skeleton folder of races that use vanilla clips; its scaffold guard requires only
Havok bodies + CharacterController (vanilla HexapodA has no bumpers / CCStability points).
**Kitten rides creatures (11:55, DLL `Backup\install-20261208-115538`):** wheel STEALTH > "Ride that creature"
(code 29, Button::kRideCreature -> Command::kMount 18, Mode::kMounted 25). The kitten walks to the aimed creature
(up to 40 m), hops onto its `Mount_Saddle` (else `Mount_BackCargo`, else CreatureMount's seat search once) and rides
along, sitting on the node every frame (`MountTick`, direct NodeWorld lookup, no sidecar reads). Refuses the player,
kittens, dead and hostile creatures (foes stay cling's job). Hops down beside it on: the same button, any other order,
the creature dying / leaving the cell / turning hostile, or a fight near the player (unless "stay hidden").
Untested in game.
Not installed: Astra-Creature-Art.zip (source art: kitten Mk II-IV atlases need the matching UV layout, dock, icons,
rat model) and Astra's prebuilt DLL. Equipment records/items for the attachment bones do not exist yet. All untested
in game; the chase test (section 0) still has to run.

## 0. Update 23:25 (read first)

**Why our creatures never walked or fought** - five record/asset defects, all patched in place (installed, backups
under `Backup\install-20261207-*`). The last one is untested in game:

| Defect | Fix (ArcaneConduit/tools) | Builder fixed? |
|---|---|---|
| NPC_ had no PRPS (vanilla 858/858 have it): SpeedMult 0 -> speed x 0, StartCombat never takes. Bisect: a vanilla NPC body on our race entered combat | `patch_record.py creature_props` (both plugins, 35 NPCs + kitten) | no: sfform npc()/creature() should write PRPS |
| ACBS Simple Actor (bit 20) on all 35 creature NPCs; no vanilla creature has it | `patch_record.py creature_flags` | yes (sfform.creature) |
| Races: attacks without ATKW, no UNWP, no WKMV (16 races) | `patch_record.py race_combat` | no: sfform.race |
| Races: DAT2 zero past heights (no Walks flag, accel, size) | `patch_record.py race_movement` | yes (sfform.race movement=) |
| skeleton.nif without Havok scaffold (controller/bumpers/CCStability) | `creature_scaffold.py --batch` (+ robokitten_assets); anim_textdata refuses unscaffolded skeletons; NifSkope --SanitizeBeforeSave passes | yes |

Ruled out: XenoBrain / Xeno Master (`ArcaneConduit.ini [XenoBrain] bEnabled / bXenoMaster`, both on again), skeleton size.
`PathToReference` fails (result 1) for vanilla creatures too in the bot setup: test with
`modbot.py run chase_probe_lodge` (creatures made to attack the player via `arc_robokitten.AttackPlayerTest`, distances
at 0/4/8/14/20 s). The Thornquill Rat is ranged (XenoBrain band 4-28 m): it holds position inside that band by design.

**Lag in the bot tests (user, 23:15).** MadScience [TickProfile]: our tick work ~1.1 ms/frame, game at 14-35 fps during
every chase run (menus/loading in the same sessions 150-240 fps). The chase spot (player start -474.87, 2142.51 after
`fresh_game --set cell=NATheLodge`) is the open New Atlantis exterior, not the Lodge interior. One real spike of ours:
`TASK CreatureMount` peak 87.9 ms (one hitch) in run `chase_probe_lodge_20261207-231730`. The user is having ChatGPT
look at the lag before more test runs.

Temporary: `arc_robokitten.psc` test helpers (PacifyTest, AttackPlayerTest, traced GoTo / PathToPlayerTest) compiled
without -release so Debug.Trace stays; Papyrus logging on in the MO2 profile INI.

## 1. Discovered (facts, with evidence)

### Animation data formats (Meshes\AnimTextData)
- Data-set key = `(BSCRC32(lower SAPT folder) << 32) | BSCRC32(lower SGNM graph path)`.
- **AnimationOffsets** "V5": fully decoded; every one of 1900 vanilla files parses to its last byte. Format,
  flag table and event rules are in the docstring of `ArcaneConduit/tools/anim_offsets_gen.py`. The generator
  rebuilds 84 random vanilla sets plus QuadrupedC and NPC_Gun from vanilla clips with 0 differences.
- **ClipGeneratorData** "V4" and **AnimEventInfo** "V2": per graph, keyed `BSCRC32(lower
  "animtextdata\tables\graphs\<name>.agx")`. They describe the flattened graph tree: graphs pull in sub-graphs
  through NT_GRAPH_REF nodes (Creature_Dodges.agx, Creature_Melee.agx ...). Parsed, not generated.
- `persistantsubgraphinfoandoffsetdata.txt` only lists data keys kept resident; not needed for new sets.
- Starfield.exe loads only anim_actions / anim_events / anim_states / anim_syncs .xtbl at runtime, **not**
  anim_variables.xtbl. (An earlier theory that new graph variables must be declared there is unproven.)
- SAM (Starfield Animation Merger) merges animationfiles.txt fragments and anim_events / anim_syncs only.
  It is idle in this load order (no fragments). No other installed mod touches creature graphs: no conflicts.

### Kitten graph
- Our own `RoboKitten_NonStrafing.agx` (vanilla Creature_NonStrafing + sneak/swim/climb/leap prefix switches)
  **never loads**: the root graph answers `Speed` but not `iState` ("[root graph only]" in MadScience.log),
  with or without listing it in the root's NT_SWAP_GRAPH node and with AnimEventInfo/ClipGeneratorData added.
- Bisect: with race SGNM = vanilla `Creature_NonStrafing.agx` (same clips) the graph **loads** (`iState 0`).
  So something inside our copy breaks it. Vanilla's own non-listed variants are *wrapper* graphs
  (`Creature_Wrapping_SwimmerA` = NT_GRAPH_REF "Wrapped Graph" True around Creature_Flying).

### Pathing (the "kitten never walks" bug) - the main open problem
- The DLL moves the kitten through Papyrus `arc_robokitten.GoTo` (temp XMarker + `Actor.PathToReference`).
- Papyrus log (logging turned on this session) shows `PathToReference` returns **"Could not build path"**
  for the Robo-Kitten AND the Thornquill Rat, in ArcCELLTestRange, in vanilla QASmoke, and in the vanilla
  Lodge (NATheLodge, real navmesh), to points 3-12 m away and straight to the player. So it is not the
  test-range navmesh and not the kitten graph: it is something common to **our creature races**.
- Object arguments to Papyrus do work (GoTo runs to line 268). The old note "object args never reach Papyrus"
  was wrong. ModBot's own `av` op fails "Type mismatch for argument 2" (bot bug); its Papyrus `spawn` op
  stalls (use console placeatme + `tag nearest_actor`).
- Race / movement-type / package comparison with vanilla QuadrupedC and the rat: nothing different that
  explains it (own MOVT is a correct clone; packages Follow/Sandbox/Fallback).
- **Likely cause found 21:30 (not yet tested in game):** every race our builder (`sfform.race`) wrote has DAT2 all
  zero past the height block: race flags 0 (no "Walks" 0x100, which every vanilla race has, the tiny CritterRace
  too), accel / decel / turn rate 0, size 0, and the trailing block vanilla walking races fill. The kitten and
  rat inherited it by graft from Arc_Race_RatSwarm. Fixed by `patch_record.py race_movement` (see 2). Not size
  (CritterRace is size 0 and paths) and not the event bus (XenoBrain only touches Confidence while fleeing and
  fires attacks in combat; PathToReference fails in the same second it is called, before any brain tick).
- Older suspects, only if the DAT2 fix does not do it: (1) the creatures' generated character-controller collision in
  `CharacterAssets\skeleton.nif` (creature_collision.py: kitten capsule r 0.07 m) - pathing needs a valid
  controller/agent size; (2) race data grafted from the Rat Swarm race (bounds, "navmesh agent"/size fields);
  (3) NPC ACBS flags. A vanilla-creature baseline was running when this was written (see section 4).

### Crashes / launch failures
- 13:09 and 11:32 crashes (`Starfield.exe+30B350E`, "TtgetGround") happened in rat-vs-kitten fights while the
  kitten was on the swimmer graph; not seen since the land graph (4 fights).
- 19:43 crash in **our** code: `Triggers::PollKills -> TESObjectCELL::ForEachReferenceInRange` read a null
  ref (live array slot passed by reference). **Fixed** (see 2).
- "No game came up" launches: `OSFSettings.dll` throws during `SFSEPlugin_Preload` (OSF Animation_crash_*.dmp).
  They cluster right after a game crash while trainwreck's `post_mortem.exe` is still running; closing it let
  the next launch start (suspected cause, seen once). Also two silent exits during data load (20:27, 20:52),
  no crash log, cause unknown.

## 2. Implemented

| Thing | Where | Status |
|---|---|---|
| AnimationOffsets generator (all layouts, template mode) | `ArcaneConduit/tools/anim_offsets_gen.py` (`--check`) | verified vs vanilla; used by anim_textdata |
| anim_textdata writes offsets from the creature's own clips, plus AnimEventInfo/ClipGeneratorData for an own graph copy | `ArcaneConduit/tools/anim_textdata.py` | installed (both ArcaneConduit archives) |
| RatSwarm, Burrowback on QuadrupedC (Creature_NonStrafing); Mycohydra, BoneGarden on HexapodA (Creature_Strafing) | `ArcaneConduit/tools/creature_land_graph.py`, retarget `SFMAG/tools/blender/_thornquill_rat_retarget.py --profile hexapod` (`_retarget_profile_hexapod.py`) | installed, untested in game (they will hit the same pathing bug) |
| Kitten on vanilla Creature_NonStrafing (bisect) | race SGNM; own graph moved to `Backup\kitten-owngraph-20261207-190222` | installed; graph loads |
| Kitten stance vars moved to vanilla ints iRootSwitch / State02Index | `kitten_graph.py`, `RoboKitten.cpp` | installed (inactive while on vanilla graph) |
| Root swap-list row for own graph | `robokitten_assets.py` | installed, did not help |
| Null-ref race fix in cell iteration | `SFCoreFixes/lib/commonlibsf/src/RE/T/TESObjectCELL.cpp` (Visit) | installed, not re-triggered |
| Arrival dead-zone fix (no progress within stop+1 m = arrived) | `RoboKitten.cpp` progress check | installed |
| Graph probe label "[root graph only: subgraph not loaded]" | `RoboKitten.cpp` GraphProbe | installed, works |
| GoTo waits 0.2 s after moving its marker; `PathToPlayerTest` helper | `ArcaneConduit/Papyrus/Source/arc_robokitten.psc` | compiled + installed; did not fix pathing |
| Bot scenarios | `SFCoreFixes/tools/modbot/scenarios/pathing_probe.json`, `pathing_probe_lodge.json`, stance checks in `robokitten_features.json` | working |
| **Free spots** (assign the kitten to creature furniture nobody uses): wheel CARE > "Use a spot" (code 27: the sleep / ambush / ledge / graze marker you aim at, else the nearest free one within 25 m) and "Free spots" (28: counts per kind). Papyrus `arc_robokitten.FindSpot / CountSpots / UseSpot / LeaveSpot / SpotFree` do the keyword test (Starfield.esm AnimFurnSleep 245558, AnimFurnAmbush 21E738, AnimFurnAmbushJumpDown 0231F2, AnimFurnGraze 21ED60) and `IsFurnitureInUse`; natives `IsSpotTaken / ReportSpot / ReportSpotUse`; DLL `Command::kSpot`, `Mode::kSpot`, ladder rung after the dock: walk there, `SnapIntoInteraction`, get up for a fight near the player and go back, any other order clears it | `arc_robokitten.psc`, `arc_kittenremote_native.psc`, `RoboKitten.cpp/.h`, wheel `ArcaneConduit/UI/.../arendeth.robokitten/command/main.js` | built + installed 21:12, untested in game (needs vanilla creature furniture nearby: none in the test range; the walk there uses the DLL's steering because engine pathing fails) |
| **Race movement data** (DAT2 bytes 32+ from the vanilla race of the same graph: NonStrafing -> QuadrupedCRace, Strafing -> HexapodARace, SwimmerA wrapper -> SwimmerARace; own heights kept) for the kitten and 10 ArcaneConduit races. The 7 races with no graph (CeramicSentinel, Cryoleviathan, AmmoniaWraith, Silicaraptor, Cryofoam, SporeFlier, IronShell) are still all-zero | `ArcaneConduit/tools/patch_record.py race_movement [--plugin ArcaneConduit_RoboKitten.esm]` | installed 21:30 (`Backup\install-20261207-213023`, `-213030`), untested in game |
| Papyrus logging ON | `D:\ModOrganizer\Starfield\profiles\Default\StarfieldCustom.ini` [Papyrus]; backup `Backup\StarfieldCustom.ini.before-papyruslog-*` | **turn off when done** |

## 3. Left to do

1. **Pathing for our creatures (blocker).** First re-run `pathing_probe_lodge` after the race DAT2 fix: if
   "Could not build path" is gone, this is solved; then make `sfform.race` take its DAT2 from a vanilla donor
   so new races are not born broken, and give the 7 graph-less races donors. Otherwise: find why `PathToReference` cannot build a path for the kitten and
   the rat when it can for vanilla actors. Start from the vanilla baseline result. Then compare our
   `skeleton.nif` character controller / bumper (creature_collision.py output) and the race's size/bounds
   fields with QuadrupedC's; try the kitten with a vanilla QuadrupedC skeleton.nif collision copy.
2. **Kitten stances back** (sneak/swim/climb/leap): rebuild as a small *wrapper* graph around vanilla
   Creature_NonStrafing (prefix switches on iRootSwitch / State02Index, NT_GRAPH_REF Wrapped Graph True),
   like Creature_Wrapping_SwimmerA, instead of a full copy. Needs AnimEventInfo/ClipGeneratorData for it
   (anim_textdata already writes them for an own graph).
3. Legless creatures still on the swimmer graph: Hydromeycel, Myconidra, FogWisp, both MagitechMech races.
   Decide per creature (swimmer/flyer donor) once pathing works.
4. Burrowback's two Stomp attacks have no QuadrupedC clip (remap to Head attacks).
5. BoneGarden hexapod clips never got a visual check (renders were not written).
6. ModBot bugs: `spawn` op stalls; `av` op type mismatch on the ActorValue argument.
7. Generating ClipGeneratorData / AnimEventInfo from a graph tree (only needed for brand-new graphs).
8. Turn Papyrus logging off again; restore the INI from the backup if MO2 changed it.

9. **Skeleton scaffold (user, 2026-12-07 22:00).** Creature bones stay unique per creature (they live in
   `skeleton.rig`; vanilla `skeleton.nif` holds only Root, COM, CharacterController, CharacterBumper,
   AlwaysOnCharacterBumper and the rig-root node). Every creature `skeleton.nif` needs the vanilla scaffold:
   COM hit sphere and CharacterController capsule (added 22:05 by `creature_collision_batch.py`, all nine +
   kitten), plus still missing: collision on CharacterBumper, an AlwaysOnCharacterBumper node + collision, and
   BSConnectPoint::Parents `P-CCStabilityFront/Back/Left/Right` on the rig root placed from the creature's own
   foot / contact bones. Then a build check that refuses to pack a creature skeleton without it.
   Graphs are chosen by behaviour, not by donor bones: clips are authored for each creature's own rig.
10. **Robo-Kitten armor bones (user, approved 22:10).** Extra rig bones only for armor (`Armor_Spine`,
    `Armor_Head`, `Armor_Shoulder_L/R`, `Armor_TailBlade`, ...). Each armor piece is its own ARMO/ARMA skinned to
    them (crafted, swappable, can break off), and clips may animate them (plates flare on attack, fold when
    sneaking / riding). Needs: bones in the Blender rig -> skeleton.rig, clips re-exported with the new bones at
    rest, armor meshes weighted to them. After pathing + scaffold.
11. **Tail armor that is also a weapon (user, approved 22:10).** Tail-armor variants (blade sheath: bleed; shock
    prod: EM stagger vs robots/turrets; weighted mace tip: knock-down) skinned to the tail bones + Armor_TailBlade.
    A tail-strike race attack (ATKD + tail-swipe event, hit cone behind/side) that is weak bare; the worn piece
    decides damage/effect, via a keyword-gated perk or the kitten brain's hit hook publishing on the bus (so the
    brain can pick it tactically: shock robots, disarm with the blade, stagger before a Harass strike). Needs a
    tail-swipe clip on the kitten rig.

## 4. Last runs (21:01, NATheLodge)
- `pathing_probe_lodge_20261207-210128`: kitten and rat each got 4 GoTo calls to points 3 m from the player;
  all 8 answered "Could not build path" (Papyrus.0.log 21:01:35-21:01:57). The rat never moved; the kitten's
  small moves were its own perch hops (DLL SetPosition), not pathing.
- **The vanilla baseline is still missing.** `player.placeatme 00054327 1` (LvlCrimsonFleet_Assault) does spawn
  a pirate (the kitten went into combat with it), but `tag nearest_actor` with a base-EditorID filter never
  matched it, probably because the leveled NPC's base has no EditorID at runtime. Next step: tag it another
  way, e.g. a `nearby` step (radius 10) to read its form ID from the log and a `tag` with `ref` "0x<id>",
  or a non-leveled vanilla NPC_ base. Then send it the same GoTo: if it paths and ours do not, the fault is in
  our creature setup (section 1, suspects).

## 5. How to run things
- Bot (game closed, through MO2 only): `cd SFCoreFixes\tools\modbot; python -B modbot.py run fresh_game --launch --set cell=NATheLodge; python -B modbot.py run pathing_probe_lodge --quit`.
  Close any leftover `post_mortem.exe` first.
- Rebuild kitten data: `python -B ArcaneConduit/tools/robokitten_assets.py`, install the loose root graph, then
  `python -B ArcaneConduit/tools/anim_textdata.py --stage --source Data/ArcaneConduit_RoboKitten.esm --archive "ArcaneConduit_RoboKitten - Main.ba2" --no-models`, then `python -B tools/install_build.py --only "ArcaneConduit_RoboKitten - Main.ba2" --apply`.
- Main creatures: `python -B ArcaneConduit/tools/anim_textdata.py --stage`, install "ArcaneConduit - Main.ba2"
  and `ArcaneConduit.esm --allow-factory-esm`.
- DLL: `cd SFCoreFixes; xmake build -y MadScience` (PATH has D:\tools\xmake\xmake, XMAKE_ROOT=y), then
  `python -B tools/install_build.py --only SFSE/Plugins/MadScience.dll --apply`.
- Offsets check: `python -B ArcaneConduit/tools/anim_offsets_gen.py --check [keys]`.
