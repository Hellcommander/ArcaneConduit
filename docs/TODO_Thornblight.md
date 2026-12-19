# Thornblight implementation checklist

Updated 2026-12-18. Paths below are relative to the Starfield root. Check off runtime tasks only after recording the test result and build used.

## Model restrictions

Use `qr_thornbear` for transformation and `qr_spikecoat` for pack members. The authored nest and spine wall are allowed. Never substitute classic `qr_quill_bear`, a converted Quill Rat, Giant Quill or a resized Spike Fiend. See the [exact source list](TODO_D2R_Conversions.md).

## Verified offline

- [x] Convert the authored Thornbear and Spikecoat bodies using `ArcaneConduit/tools/d2_native/creature_sf.py`. Each has a skeleton NIF, RIG, five skinned body NIFs, external geometry, collision, MAT and DDS maps.
- [x] Read back 26 Thornbear and 7 Spikecoat AF clips. Confirm 24 and 16 animated quill rotation tracks respectively in attack2. See each actor's `verified.json` under `Build/Thornblight/Native`.
- [x] Implement form input routing, shared skills and three grid modifiers. The current player visual uses temporary scaling and a shader. The pack still uses RatSwarm.

## P0 — Make each actor playable in a test cell

- [x] Generate AFX events, tables, offsets, root graph and race subgraph headers. See `Build/Thornblight/GraphBuild/<actor>/bindings.json` for 102 non-additive slots, five excluded additive slots and 29 offset entries per actor. Spikecoat runs using a faster walk and uses attack2 for the charge slot.
- [x] Stage eight race, body, skin and actor records in `Build/Thornblight/GraphBuild/Release/Data`. The offline build preserved all 3,042 original records byte for byte and resolved the body, skeleton and graph paths. Recheck IDs FE000FD0 through FE000FD7 against the active plugin before deployment.
- [ ] Review PluginForge missing-field advisories for both races. KSIZ and KWDA were omitted because the donor keywords identify Burrowback and its habitat. Check appropriate creature keywords and whether NAM4, WED0, WED1, QNAM and ZNAM are needed. Verify the five additive exclusions and Spikecoat fallbacks in game.
- [ ] Spawn each standalone actor. Test idle, walking, attacks, hit reactions and death. Check heading, foot contact, collision, and quill release and regrowth. Verify the Thornbear charge travels once, with no duplicate movement from gameplay code.
- [ ] Implement distance-based selection of LOD0–4. Verify each level renders with its own geometry and the same pose and material. Cross every threshold in both directions during movement and attacks.

## P1 — Connect transformation and pack

- [ ] In `ArcaneConduit/MadScience/plugins/ArcaneConduit/src/Thornblight.inl`, attach the animated Thornbear to the player while shifted. Preserve player input, camera and equipment. Restore the original body and scale if loading fails.
- [ ] Bind charge, slash, volley, burst and storm to the appropriate clips. Synchronize hit frames, projectile release, quill regrowth and imported sounds. Confirm a single activation consumes resources and spawns effects once.
- [ ] Replace the Thornblight pack's RatSwarm fallback with Spikecoat actors. Verify ownership, friendly targeting, summon limits, dismissal and cleanup without changing other RatSwarm spells.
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
