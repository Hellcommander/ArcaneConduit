# Thornblight implementation checklist

Updated 2026-12-20. Paths below are relative to the Starfield root. Check off runtime tasks only after recording the test result and build used.

## Model restrictions

Use `qr_thornbear` for transformation and `qr_spikecoat` for pack members. The authored nest and spine wall are allowed. Never substitute classic `qr_quill_bear`, a converted Quill Rat, Giant Quill or a resized Spike Fiend. See the [exact source list](TODO_D2R_Conversions.md).

## Verified offline

- [x] Convert the authored Thornbear and Spikecoat bodies using `ArcaneConduit/tools/d2_native/creature_sf.py`. Each has a skeleton NIF, RIG, five skinned body NIFs, external geometry, collision, MAT and DDS maps.
- [x] Read back 26 Thornbear and 7 Spikecoat AF clips. Confirm 24 and 16 animated quill rotation tracks respectively in attack2. See each actor's `verified.json` under `Build/Thornblight/Native`.
- [x] Implement form input routing, shared skills and three grid modifiers. Player form selection now requests the native Thornbear race through the Papyrus controller. Quill Pack uses Arc_NPC_ACSpikecoat through the temporary summon registry.

### 2026-12-20 implementation

Installed 312 files with four identical files retained. All 316 hashes matched Build/HailPass/ThornInstall/Data. Backup/install-20261220-023114 contains the replaced files. Live SpellDB and remix validation passed. No game launch in this pass.

- The Spell Grid includes 22 base and 22 projectile templates. Aimed versions use the original bear spike, bramble, dart or shard. Their initial hit is independent. The impact component checks form and cooldown. Tested 9,549 recipes with the native decoder including reload in reverse catalog order.
- The 20 original abilities plus Split Quills and Stampede have editable field recipes in the QuillRatDruid import group. Form attacks, Barbed Hide, Split Quills and Stampede require Thornbear. Triggered deliveries check the form again at execution. Custom quills use the authored record with the edited effects. Placeable traps and pets retain the recipe from placement.
- Nests release three Spikecoats, capped at six or ten with Alpha. Base lifetime is 45 seconds. Lie in Wait springs within six metres. Flank the Prey and Hold Them Off steer the pack to different positions. Recast to recall. The three original passives and two attack modifiers are timed 30-second components. Quills replenish from a reserve of 24. Critical strikes use every fourth hit under Ambush Tactics.
- Driving Spine uses a static Havok core in the authored wall mesh and a 240 HP destructible activator. Enemy contact damages it every 1.4 s. Barbed Hide reduces contact wear. A nearby Sporeburst Pod or destruction triggers a single shatter using the original spell payload. Charge and volley request graph events and use gameplay timing. Verify actual animation transitions, impact timing, automatic LOD changes and whether collision redirects motion.
- tools/d2_native/thorn_masks.py maps the four D2R alpha masks to emission and samples the gradients for tint. The original opacity maps stay in place. All 22 FLP segment node names matched the four NIFs. tools/gen_thorn_audio.py synthesizes 14 mono cues.
- PluginForge preserved 3,086 records and added five. The subsequent Driving Spine pass resolved all seven Spikecoat advisories.

### Driving Spine and quill regrowth

- Installed Build/HailPass/SpineInstall/Data with all three hashes verified. Backup/install-20261220-024929 holds the earlier ESM and DLL. The new loose mesh is Meshes/ArcaneConduit/ArendethD2/ACDrivingSpine.nif.
- tools/d2_native/thorn_wall.py updates only the Spikecoat race, adds Arc_KW_SpikecoatSpecies and Arc_ACTI_DrivingSpine and preserves the other 3,090 records. PluginForge found zero issues for those three records. The plugin-wide counts remain 609 missing and five value advisories.
- Build/HailPass/SpineCheck.cmd exercised the growth and break logic with mock nodes and events. Verify the 24 Thornbear and 16 Spikecoat bones in motion, weapon damage, blocking in both directions, cleanup and recasting in game. A solid wall also obstructs friendly actors.
- The earlier 316-file comparison predates this patch. Its ESM and DLL are superseded.

## P0 — Make each actor playable in a test cell

- [x] Generate AFX events, tables, offsets, root graph and race subgraph headers. See `Build/Thornblight/GraphBuild/<actor>/bindings.json` for 102 non-additive slots, five excluded additive slots and 29 offset entries per actor. Spikecoat runs using a faster walk and uses attack2 for the charge slot.
- [x] Stage eight race, body, skin and actor records in `Build/Thornblight/GraphBuild/Release/Data`. The offline build preserved all 3,042 original records byte for byte and resolved the body, skeleton and graph paths. Recheck IDs FE000FD0 through FE000FD7 against the active plugin before deployment.
- [ ] Review remaining PluginForge missing-field advisories for Thornbear. KSIZ and KWDA were omitted because the donor keywords identify Burrowback and its habitat. Check appropriate creature keywords and whether NAM4, WED0, WED1, QNAM and ZNAM are needed. Verify the five additive exclusions and Spikecoat fallbacks in game.
- [ ] Spawn each standalone actor. Test idle, walking, attacks, hit reactions and death. Check heading, foot contact, collision, and quill release and regrowth. Verify the Thornbear charge travels once, with no duplicate movement from gameplay code.
- [ ] Implement distance-based selection of LOD0–4. Verify each level renders with its own geometry and the same pose and material. Cross every threshold in both directions during movement and attacks.

## P1 — Connect transformation and pack

- [x] Wire the temporary player race and skin for Thornbear (FE000FD0–FE000FD2) and Living Gale (FE000FD8–FE000FDA). The controller records the original race and asks Actor.SetRace to restore it. Shared form state prevents overlapping transformations. The live patch uses tools/d2_native/druid_forms.py on the existing CK plugin. Keep the earlier full staging plugin out of live Data.
- [ ] Check race change, body, inventory, camera, input, rig and restoration in game. The separate NPC and Spikecoat body records come from tools/d2_native/spikecoat.py. Check IDs FE000FD3 through FE000FD7.
- [ ] Bind charge, slash, volley, burst and storm to the appropriate clips. Synchronize hit frames, projectile release, quill regrowth and imported sounds. Confirm a single activation consumes resources and spawns effects once.
- [ ] Test Spikecoat nest release in game. Verify ownership, friendly targeting, summon limits, dismissal and cleanup without changing other RatSwarm spells.
- [ ] Test manual exit, timeout, death, fast travel, cell changes, 3D reload and save/load. Check for leftover bodies, shaders, summons, stuck keys and duplicate callbacks.

## P2 — Spell grid, controls and asset details

- [ ] Verify 1–5 while shifted in order — Harrying Volley, Bristling Charge, Goring Rush, Bristle Burst and Quill Storm. Test Driving Spine and Festering Barbs on their additional form keys. Restore favorites outside the form and suppress casts in menus.
- [ ] Exercise Snare, Cowing Roar, Pod, Bloom, Pack and Spring the Ambush in both forms. Confirm form-only skills cannot bypass restrictions through saved custom recipes.
- [ ] Test Split Quills, Barbed Hide and Stampede separately and together. Confirm missile changes propagate to custom components, form-only effects stop on exit and grid selections survive reload.
- [ ] Bind authored venom, splinter, tracer and spore PNG masks and gradients to their matching effects. Verify alpha, UV direction and emissive response in motion.
- [ ] Validate MadScience segment names and FLP sidecars for every new spell mesh. Exercise projectile, impact and fragment substitutions without missing nodes or materials.

## P3 — Install and verify

- [ ] Rebuild from source and compare both reports to the baseline. Check geometry references, bone coverage, clip durations, texture dependencies and record conflicts.
- [ ] Back up replaced files, preserve INI tuning, install the verified assets and runtime changes together, and compare installed hashes. Confirm the active mod profile resolves the intended files.
- [ ] Run a full shift, cast, summon and revert cycle in first and third person. Record logs, frame-time changes and any visual defects. Verify rollback restores the previous build.
