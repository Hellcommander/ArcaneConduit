# Arcane Conduit — TODO reconciliation supplement
Date: 2026-12-17. Merge into existing TODO.md and TODO_MAGITECH.md after checking local changes. Do not replace their completed history or hard rules.

## First pass through the implementation

Start with **AC-01** to identify the installed build. AC-02 through AC-05 can be designed against the snapshot while the rest of the source is being located.

The 18 extracted files match `Spellcraft-Source.zip` byte for byte. Native paths below are relative to `SFCoreFixes/plugins/ArcaneConduit/src/`. The [public tree at c4c0c37](https://github.com/Hellcommander/ArcaneConduit/tree/c4c0c37b758667ee1cc3d4ddd61a6e6c916b5cbf) is a separate reference. Its README names ArcaneConduit.dll. Both available binary packages ship MadScience.dll and their contents differ. The installed version is unknown.

- [ ] **AC-01 · Identify the build.** Compare SHA-256 of the DLL winning in MO2 with the prefixes below. Record its source revision, loaded plugin log, PEX files, UI, database and ESM together. Match the actual build against Config, SpellDB and DynamicForms sources before diagnosing allocation. The archive's test database is a substitute.
- [ ] **AC-02 · Separate saving from casting.** Trace `VmBridge.cpp NativeCraftApply` → `Grid::SetRecipe` → `Spells.cpp` → `SpellForms.cpp Craft`. Show which bank was saved. Force acquisition failure after saving, then retry. Preserve the recipe, explain the refusal, and verify no unintended donor cast or duplicate spend.
- [ ] **AC-03 · Keep recipes independent.** Both `NativeCraftApply` and `SpellCraft.cpp BuildScratch` select Arc_Spell_Emberlance for new designs. Give each design its own logical identity. In two banks create distinct effects using the same layout, reverse dual-cast order and reload through `Templates.cpp`. Check both payloads and their targets. `DualCast.cpp` merges crafted entries and `Spells.cpp` skips a missing source match. Report any unmatched entry before executing a partial cast.
- [ ] **AC-04 · Expand component editing.** The scratch decoder accepts self, touch and actor delivery, one to six effects, integer magnitude 1–200 and duration 0–60. It writes zero area. Add versioned area, projectile and explosion fields across the UI, decoder and runtime. Load old recipes with their original behavior. Compare costs after editing one value at a time, including highest delivery cost for hitscan and smaller, weaker, narrower shots for Valleyfire. Verify a material held in a mesh is released or returned exactly once on impact, cancellation or reload.
- [ ] **AC-05 · Test three casting paths.** In `Papyrus/Source/arc_conduitcontroller.psc`, trace `Actor.OnPlayerFireWeapon` with native tick active, bridge active without tick, and DLL absent. The bridge path calls CastSpell and starts timers on success. The script-only branch here drains CastStrain. Locate separate effect scripts and record bindings before promising spell-specific fallback. Log casts, hits, charges and reservoir changes per shot. Check zero ammo and reload between modes.
- [ ] **AC-06 · Verify lifetime and recovery.** `SpellForms.cpp Craft` keys pooled forms by encoded recipe, power mode and quantized scale. Hold an active spell while changing scale, saturate the pool and reload. Verify active effects remain unchanged. Separately trace equipment creation and restoration in the full assembly source. Re-equip by owner and logical recipe after remapping, then repeat with a missing dependency and verify clean rollback.

| Package | MadScience.dll SHA-256 prefix |
|---|---|
| MadScience-Release-Build(1).zip | `a25673e4455f4dc5` |
| Spellcraft-Dynamic(2).zip | `31dea208a11ea361` |

**Coverage gap.** Neither the allocator implementation nor the equipment and vessel controllers were in this snapshot. Verify those against the project directory. Treat the vessel checklist below as design requirements until the source and a runtime trace establish current behavior.

## P0 — source and record safety
- [ ] Compare local working tree with https://github.com/Hellcommander/ArcaneConduit; capture uncommitted changes and native source revisions before edits.
- [ ] Reconcile README, CK-RECORDS, catalog, scripts and deployed ESM against actual records; report drift without regenerating the ESM.
- [ ] Inspect current plugin headers, compact IDs and references before any CK/header repair. Never blindly apply old Small-flag instructions.
- [ ] Preserve backups, stable existing IDs and rollback paths; validate record references and binary structure after edits.
- [ ] Fix remote ModBot permission workflow and MO2 launch integration when host access permits; use mod-loaded QA profiles, not direct game EXE launches. Mark runtime testing blocked until verified.

## P1 — dynamic spellcrafting and assembly
- [ ] Audit every spell record, description, script, native behavior, projectile, explosion, hazard and mesh dependency into a component manifest; record source evidence and unresolved mappings.
- [ ] Implement or verify fresh dynamic FormID allocation for both spell creation and equipment assemblies; no blank-slot dependency. Test ownership, collision handling, reconstruction, rollback and cleanup.
- [ ] Make legacy spell records editable presets with equivalent output. Retain SpellGrid for editing and trigger routing, not as a requirement to combine existing spells.
- [ ] Expose compatible component settings for magnitude, area, duration, delivery, targeting, projectile motion, explosion and native behavior. Traits describe fundamental behavior, not stacked spells.
- [ ] Implement deterministic component point costs, with hitscan carrying the highest delivery cost; validate interactions and prevent invalid or unbounded combinations.
- [ ] Validate volley behavior: smaller projectiles, increased count, reduced individual damage/magnitude and area; compare against shard-volley reference behavior.
- [ ] Verify mesh material containment, staged release and native node-driven behavior with the actual MadScience implementation.
- [ ] Add editor preview, clear incompatibility explanations, undo, preset migration and save-isolated persistence tests.

## P1 — independent living vessels
- [ ] Reconcile the repository's older hybrid ship design with the user's newer internal-mount direction. Determine which native ship UI and spaceflight integration remain necessary; do not silently remove them.
- [ ] Inventory Biometal vessel species, rigs, segment bones, collision, boarding nodes and existing CreatureMount code.
- [ ] Implement explicit boarding, internal control, travel, landing, disembarking and recovery states; preserve companion identities and inventory.
- [ ] Validate unique skeletons, segmented movement, animation transitions and persistent interiors; preserve required mesh nodes.
- [ ] Test interrupted travel, save/load, vessel death, blocked exits and passenger recovery without duplication or loss.

## P2 — Magi-Tech reconciliation
- [ ] Verify current CK-save/header status and pending in-game tests from TODO_MAGITECH.md; do not assume older waiting tasks are still open.
- [ ] Test sockets, sphere lifecycle, fuses, reagent interactions, healing, Flamelord, caster behavior and launcher resource/heat handling.
- [ ] Integrate compatible Magi-Tech modifiers with the component database without duplicating native behavior or converting physical weapons into spells.
- [ ] Preserve existing prohibited hooks, mesh collision constraints and in-place record editing rules from TODO_MAGITECH.md.
- [ ] Keep later caster assets, segmented mechs and physical melee tasks deferred unless already authorized; audit current completion first.

## P2 — assets and QA
- [ ] Audit summon visual quality, unique skeletons, textures, animations and magical effects against current assets; preserve nodes and behavior bindings.
- [ ] Record source mesh, export settings, required nodes, material references and runtime test evidence for each changed asset.
- [ ] Establish regression fixtures for legacy presets, dynamic records, equipment, summons, living vessels and Magi-Tech; distinguish implemented, built, deployed and runtime-verified states.
- [ ] Keep Skyrim SE backport deferred until Starfield completion; maintain TODO_Skyrim_SE_Backport.md as the separate roadmap.

## Status discipline
Every task needs a source path or record identifier, dependencies, acceptance evidence and blocker when applicable. Existing completed entries remain historical until independently revalidated. No tasks in this supplement are claimed complete. Public repository documentation is older than some project decisions; local source and explicit newer user decisions take precedence.
