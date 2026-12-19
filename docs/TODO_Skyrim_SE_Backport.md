# TODO — Skyrim SE Backport

**Status:** Deferred
**Prerequisite:** Starfield mod feature-complete and stable.
**Objective:** Backport as much of the completed mod as technically feasible into Skyrim Special Edition, adapting systems and assets to its fantasy setting.

## Evidence to carry forward from Starfield

**Deferred until Starfield is stable.** Use the final build identified by AC-01 in TODO_ArcaneConduit_Integration.md. The current spellcraft source is partial. These comparisons define what to test when the port starts.

| Gate | Starfield reference | Skyrim SE acceptance test |
|---|---|---|
| B1 | AC-04, SpellCraft.cpp and the grid editor | Decode an old preset and a custom recipe. Compare effects, magnitude, area, duration, trigger timing and point breakdown before building game records. |
| B2 | AC-06, SpellForms.cpp and the eventual equipment implementation | Restore a custom spell and equipped item after changing load order. Both resolve to the intended owner. Removing one leaves the other intact. |
| B3 | AC-02 and AC-03, VmBridge.cpp, DualCast.cpp and Templates.cpp | Save two recipes sharing a layout, swap hands, reload and cast. Each retains its own target and payload. A failed cast leaves the editor data recoverable. |
| B3 | AC-05, arc_conduitcontroller.psc | Document which behaviors need SKSE and which have script equivalents. One input produces one intended cast and one resource debit. Unsupported components remain editable. |
| B4 | Final living vessel controller and passenger roster, currently unavailable | Board from outside, take control at the interior organ and travel within Skyrim. Passengers stay inside until released. Compare actor identities, inventory counts, follower state and camera control after interruption and recovery. |

- [ ] **B1** Capture example inputs and expected outcomes from the finished Starfield build. Keep engine-specific IDs, native pointers and SFSE timing out of portable recipe data.
- [ ] **B3** Use the same tests for equivalent effects across engines. Record intentional differences in resource units, input mapping and delivery behavior.
- [ ] **B4** Repeat with an empty vessel, two companions and a companion dismissed aboard. Block the destination exit, reload and retry at a safe site. Require exactly one instance of each passenger and stored item. World travel is the Skyrim target. Spaceflight is outside scope.

## Prepare during Starfield development
- [ ] Preserve original meshes, textures, skeletons, animations and asset-generation sources.
- [ ] Separate reusable system logic from Starfield-specific engine dependencies where practical.
- [ ] Maintain portable data definitions and persistent logical identifiers.
- [ ] Document MadScience native functionality for eventual SKSE redevelopment.
- [ ] Avoid compromising Starfield functionality solely for future Skyrim compatibility.

## Systems to backport
- [ ] MadScience framework and dynamic FormID generation.
- [ ] Arcane Conduit and SpellGrid.
- [ ] Database-driven spellcrafting from scratch, with existing spells as presets.
- [ ] Fundamental spell components, customizable magnitudes, projectiles, explosions, triggers and behaviors.
- [ ] Automatic spell balancing and component point costs.
- [ ] Dynamic mesh and material manipulation.
- [ ] Custom equipment crafting and assembly.
- [ ] Custom creatures, summons, unique skeletons and animations.
- [ ] Biological evolution and creature customization.
- [ ] Audit and port other completed systems and content wherever technically feasible.

## Living vessel backport
- [ ] Port living vessels as independent biological transportation systems.
- [ ] Support mounting and controlling creatures from inside their bodies.
- [ ] Implement persistent, inhabitable organic interiors.
- [ ] Allow companions to remain inside during world travel.
- [ ] Support terrestrial, aerial and aquatic locomotion according to creature anatomy.
- [ ] Preserve biological customization, evolution and storage systems.
- [ ] Implement boarding, disembarking, landing and companion management.
- [ ] Replace spaceflight with Skyrim-compatible world traversal.
- [ ] Evaluate linked interior cells and native movement controllers for engine limitations.

## Implementation phase — after Starfield completion
- [ ] Audit the completed Starfield mod for portable functionality and asset licensing.
- [ ] Develop equivalent SKSE native systems.
- [ ] Convert assets into Skyrim-compatible formats.
- [ ] Adapt UI, gameplay mechanics and visual effects.
- [ ] Test persistence, save stability, performance and mod compatibility.
- [ ] Expand functionality wherever Skyrim's engine permits.

## Design principles
The Skyrim SE version should be a comprehensive adaptation of the finished mod, not merely a simplified asset port. Spellcrafting must construct spells from fundamental behavioral components, not layer existing spells. Address engine limitations through custom native implementations wherever practical. Do not begin the backport before the Starfield mod is finished and stable.

## Detailed backport milestones (all deferred)

### 1. Compatibility audit and shared foundation
- [ ] Inventory every finished Starfield subsystem, dependency, asset and native hook; classify as reusable, convertible, rewrite-required or unsupported.
- [ ] Select supported Skyrim SE runtime versions and matching SKSE/Address Library dependencies.
- [ ] Establish a separate Skyrim repository and build pipeline; do not overwrite Starfield sources.
- [ ] Implement versioned serialization, stable logical IDs, reference remapping and save migrations.
- [ ] Prototype runtime-created forms and verify save/reload, deletion, reference lifetime and ID collision handling before depending on them. Do not require preallocated blank records as the intended architecture.

### 2. Spellcrafting and native behavior
- [ ] Port the component database and spell editor, retaining existing spells as editable presets.
- [ ] Expose delivery, targeting, magnitude, duration, area, projectile motion, impact, explosion, material and trigger settings where applicable.
- [ ] Implement component cost curves, including premium costs for hitscan delivery and tradeoffs for projectile count, size, damage and area.
- [ ] Reproduce supported native scripted behaviors through a validated SKSE component registry rather than stacking complete spells.
- [ ] Verify preview accuracy, resource costs, projectile cleanup, persistence and compatibility with ordinary Skyrim magic.

### 3. Asset and creature pipeline
- [ ] Convert source meshes to Skyrim-compatible NIFs, preserving required attachment nodes, skin weights and material intent.
- [ ] Rebuild game-specific shaders, collision, skeleton exports, animation behaviors and effects rather than copying incompatible Starfield binaries.
- [ ] Preserve unique creature anatomy and locomotion; validate animation transitions, hit reactions and summon cleanup.
- [ ] Produce appropriate fantasy variants of science-fiction assets without losing their defining mechanics.

### 4. Living vessel vertical slice
- [ ] Start with one vessel species, a persistent interior cell, boarding entrance, internal control organ and exterior actor.
- [ ] Implement explicit states for parked, boarding, piloting, traveling, landing and disembarking.
- [ ] Maintain a persistent passenger roster and safely suspend or redirect follower packages while aboard; restore original behavior on exit.
- [ ] Prototype exterior camera and movement control while the player is internally mounted; evaluate linked-cell simulation before attempting physically moving interiors.
- [ ] Handle worldspace boundaries, loading screens, blocked landing sites, vessel death, interrupted travel and emergency disembarkation.
- [ ] Verify companions and stored items are never duplicated, lost or stranded after save/reload.
- [ ] Expand to additional locomotion types and species only after the first vessel passes regression testing.

### 5. Release gates
- [ ] Test on clean and modded profiles, including follower frameworks, animation systems and magic overhauls.
- [ ] Measure frame time, script load, memory use and long-session stability against a documented baseline.
- [ ] Test repeated crafting, mounting, world travel, save/load and removal of temporary runtime objects.
- [ ] Package required native binaries, assets, dependencies, installation instructions and known limitations.
- [ ] Maintain a parity matrix documenting ported features, adapted equivalents and unresolved engine blockers.

**Execution rule:** These milestones are planning only. No Skyrim implementation begins until the Starfield completion prerequisite is satisfied. All feasibility assumptions require validation against the final Starfield code and the chosen Skyrim runtime.

## Repository-grounded migration checklist (2026-12-17)
Reference: https://github.com/Hellcommander/ArcaneConduit (main). Public documentation is a baseline, not proof of the current local implementation. Reconcile against the final local source before porting.

- [ ] Inventory `spells/catalog.json`, `CK-RECORDS.md`, `Papyrus/`, `UI/SFSE/Plugins/`, `assets/`, `art/`, `tools/` and `docs/`.
- [ ] Obtain the matching `SFCoreFixes/plugins/ArcaneConduit/` native source and MadScience dependencies; record commit hashes and build instructions.
- [ ] Resolve the older weapon-based casting and grid-template documentation against the newer dynamic spell database. Preserve SpellGrid as an editor; migrate legacy spells to equivalent editable presets, not mandatory ingredients.
- [ ] Map Starfield essence, ammunition gating and physical caster attachments to Skyrim-native magic resources and optional physical casting devices; preserve behavior rather than record layout.
- [ ] Port template import/export, eight-bank layouts, favorites, hotkeys and contextual loading where still applicable. Verify save isolation and backward compatibility.
- [ ] Build behavior parity fixtures for Ball Lightning, Mini Meteorite, Shardball, Vine Orb, Repair Sphere, sustained channels, cloaks, local slow time and nonlethal effects. Compare delivery, lifetime, targeting, visual stages and cleanup against final source.
- [ ] Audit Magi-Tech reagent mixing, fuse modes, spellstone sockets, caster variants and launcher heat/resource behavior. Keep physical melee weapons separate from magical delivery behaviors.
- [ ] Audit source licenses and permissions for imported Magi-Tech and other third-party content before redistribution.
- [ ] Reconcile older Biometal hybrid ship/creature design with the newer independent internal-mount system; preserve the final Starfield integration without requiring ship records in Skyrim.
- [ ] Port creature-specific skeletons, segmented movement, interior control, passenger ownership, storage and any finished biological needs or damage systems.
- [ ] Verify dynamic spell and equipment assembly creation independently, including fresh IDs, save reconstruction, invalid references and rollback after failed creation.

### Acceptance gates
| Gate | Evidence required |
|---|---|
| B0: Starfield complete | User approval and final source snapshot |
| B1: Inventory | Dependency and feature parity manifest with source references |
| B2: Native foundation | Runtime-created forms survive save/load and repeated creation without collisions or leaked references |
| B3: Spell parity | Legacy presets reproduce intended behavior; new spells compile from components with deterministic costs |
| B4: Vessel parity | Internal control and passenger round trips survive travel, interruption and save/load |
| B5: Release | Asset rights verified; supported runtime matrix, performance baseline and regression results recorded |

No gate is currently marked passed.
