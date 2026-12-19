# Arcane Conduit — Spell component and linked-node research

Status: preliminary research and manual conversion specification. Existing records, scripts, NIFs and MadScience source must be verified before implementation.

## Architecture and invariants
- Construct spells from fundamental magic effects, projectiles, explosions and special behavioral traits, not stacks of complete spells.
- Preserve Spell Grid's existing triggers, rule-based modifiers, point budgets and balancing rules. Do not introduce a parallel trigger or modifier manager.
- Existing spells become editable presets reproducing original behavior. New spells can be created from scratch using MadScience dynamic FormIDs, without preallocated blank records.
- Hitscan retains the highest delivery cost. Valleyfire multiplies smaller projectiles while reducing individual magnitude, damage and area; preserve total payload unless additional quantity is purchased.
- Preserve original mesh nodes, transforms, controllers, skeletons, animations and script bindings.

## Evidence and source inventory
Available Library studies: ArcaneConduit-Art-Review.png, ArcaneConduit-Source-Studies.png, ArcaneConduit-Spell-Meshes.png, Manifest.html, TODO_Skyrim_SE_Backport.md. Art studies establish asset names, not runtime behavior. Manifest.html contains an Animated Construct / Reactive shield emitter example: duration 0.17, loop false, limit 6, life 0.36, rate 31.470588, scale 0.079903, stretch true, gravity -5.316667, initial RGBA approximately (0.473,0.780,1,0.61). These are study values, not verified installed asset values.

Required source: winning SPEL/MGEF/PROJ/EXPL records and descriptions, VMAD properties, PSC/PEX, MadScience C++ and native registration, NIF geometry and node trees, materials, Spell Grid definitions and database, MO2 resolved asset paths. Record source path, revision/hash, plugin and local FormID, EditorID, field path, script/function/line, node path and evidence status. Trace indirect references, runtime-created forms and reverse dependencies. Distinguish verified facts, inferred behavior, proposals and unresolved questions.

## Individual investigation queue
All behaviors below are candidates to verify, not established implementations.

| Asset | Script/native and node research |
|---|---|
| Arcane Anchor Swing | Anchor placement, endpoints, tether physics, momentum, release and cleanup |
| Arcing Bolt | Curved motion, target acquisition, arc generation |
| Catch Projectile | Detection, capture, retention, ownership, release, original velocity and payload |
| Chain Link / Tether Link | Endpoints, segmentation, interpolation, length and material transfer |
| Electric Charge | Charge accumulation, discharge, transfer and emitters |
| End Hook | Penetration, attachment, endpoint tracking |
| Flail Core | Pivot, rotation, chain endpoints, collision |
| Groundburst | Surface detection, normal alignment, upward emission, area and spill |
| Magnetic Twister | Field movement, attraction, rotation, retention and release |
| Mini Twister | Differences from full twister, scale, movement, rotation |
| Reflect Energy | Filtering, reflection direction, ownership and payload preservation |
| Shadow Vortex | Field origin, movement, force and distortion |
| Shrinkwarp | Scaling, collision, skeleton, restoration |
| Spectral Needle | Forward axis, collision, trail, payload space |
| Spectral Ice | Crystal geometry, fragmentation and cold effects |
| Storm | Distribution volume, emission rate, targeting, duration and precipitation |
| Surface Ride Board | Mounting, terrain alignment, steering and dismount |
| Surface Ride Scorch | Contact effects and trail generation |
| Volatile Corpse Swell | Corpse eligibility, deformation, delay, explosion and cleanup |
| Graviton Core | Field center, attraction and repulsion |
| Shard Storm | Valleyfire distribution, per-projectile size, magnitude, area and quantity |

## Script and linked-node audit
Trace record links, Papyrus properties, world linked references, mesh parent/child hierarchy, native node bindings, runtime references, event registrations and Spell Grid links separately. For each mesh node record exact name, parent, local transform, controllers, collision, materials, script/native consumers and gameplay significance. Investigate node lookup, world transforms, endpoint interpolation, scaling, rotation, attachment/detachment, material spawning, deformation, surface normals, collision resizing, animation events, reference ownership, cleanup and dynamic form creation. Follow native registration to implementation and identify hardcoded values, state and lifetime. Preserve tightly coupled behavior first, parameterize second, decompose third.

## Universal physical material payloads
Every spell projectile mesh should be material-ready: reserve empty internal space and add nodes at which physical substances (especially liquids) can spawn. Existing empty space may suffice; avoid unnecessary redesign. This is not merely a shader material or attached inventory object. Substances can spill on targets and apply damage and magic effects independently of ordinary projectile impact. Full fluid simulation is not required; use existing MadScience capabilities first, numerical quantity and visual representation where appropriate.

Proposed node roles (names provisional): AC_MaterialRoot, AC_MaterialSpawn_*, AC_MaterialBounds, AC_MaterialRelease_*, AC_MaterialDirection. Use shape-specific placement: distributed nodes in spheres, axial nodes in needles/shards, curved paths in rings/tethers, thin volumes in barriers. Preserve all existing nodes. For open geometry define a logical containment volume. Validate local-to-world transforms and animated/deforming geometry.

Material database: stable substance ID, physical state, visual asset, quantity units, density, capacity, contact damage/effect references, residual effects, resistance, surface compatibility, persistence, interactions and cost. Optional viscosity, temperature, leakage, circulation and discharge properties only where supported. Examples: water/wetness, acid/corrosion, oil/slipperiness, molten material/heat, cryogenic liquid/cold, poison/toxicity, healing liquid/restoration, conductive liquid/electrical interaction. These are proposed gameplay definitions.

Lifecycle: create projectile; spawn payload at linked nodes; follow transform; release on impact, expiration or existing Spell Grid trigger; spawn spill representation; apply initial and periodic contact effects; stop exposure when target leaves; clean up on expiry. Resolve destruction, capture, reflection, cell unload and save/load. Prevent duplicate contact application and orphaned references. Track owner, faction filters and remaining quantity. Empty material-ready meshes incur no extra gameplay cost; active payload capacity, damage, radius and persistence enter existing balance rules. For splitting, sum child quantities <= parent remaining quantity unless an explicitly balanced generation rule applies.

## Manual conversion and validation
For each spell produce a worksheet containing original description, records, linked assets, script entry points, native calls, node bindings, parameter defaults, extracted traits, existing triggers/modifiers, balancing dependencies, reconstructed preset and unresolved items. Task categories: REC, PAP, NAT, NIF, MAT, TRG (existing Spell Grid integration), BAL, DYN, UI, QA. Test original versus reconstructed preset, custom recipes, point enforcement, modifier stacking, trigger recursion, projectile multiplication, payload conservation, ownership, collision, save/reload and cleanup. Verify no missing node references, lost materials, persistent transformations or unbounded runtime forms.

## Blockers and next action
No live Windows workspace or actual plugin/script/NIF/native source was available in this research session. No source edits or runtime tests performed. Resolve the active Arcane Conduit and MadScience paths through MO2 in the Starfield workspace, export records and node hierarchies, then replace hypotheses with exact evidence. Keep this research under Arcane Conduit/Research and update as individual spells are verified.

## Research continuation — node contracts and payload lifecycle

### Exact node dependency worksheet
For each NIF, enumerate nodes by full hierarchy path (not just name), block index, type, local translation/rotation/scale, inherited transform, animation/controller references, collision references, and geometry/material bindings. Record each consumer as source file + function + line or record field. Identify whether lookup is case-sensitive, whether duplicate names exist, and whether the native code caches node pointers across reloads. Do not assume that a visible mesh is the same asset as the collision or first-person mesh. Audit alternate models, LODs and runtime mesh substitutions. Mark nodes as required, optional, visual-only, or unknown; unknown nodes must be preserved.

### Proposed payload socket contract (not existing API)
Each mesh variant should declare a stable mesh ID, original asset path/hash, payload root, spawn node paths, release node paths, usable internal volume, local forward axis, capacity at reference scale, and whether animated transforms are supported. Record a fallback placement for missing optional nodes; reject an enabled payload when required bindings cannot be resolved. Empty payload space must not change original projectile collision or visuals. Material spawn nodes are transforms, not necessarily physical containers. Use existing MadScience spawning functions where verified; do not invent native exports.

### Runtime payload state and ownership
Keep payload state per projectile instance, not on the shared projectile base form. Store substance ID, quantity remaining, source cast ID, owner, release sequence, and active spill IDs. A release operation should reserve quantity before creating spill references, commit on success and roll back on failure. Repeated impact callbacks must not release the same quantity twice. On split, transfer quantity from parent to children; on reflection/capture transfer or preserve ownership according to the existing behavior, without creating additional material. On unload or deletion, resolve the payload once according to the configured policy. Save/load should restore logical IDs and quantities rather than raw native pointers.

### Contact effect accounting
A spill should have an independent lifetime and contact ledger keyed by spill instance and target. Distinguish initial contact, periodic exposure and exit. Multiple visual droplets representing one spill must not each apply the full effect. Determine from existing scripts whether overlapping spills stack, refresh or share an exposure cap. Keep original projectile damage separate from payload contact damage. Existing Spell Grid triggers and rule-based modifiers remain authoritative; payload release is a behavior that can be invoked by them, not a replacement trigger engine.

### Research and regression cases
| Case | Required evidence / expected invariant |
|---|---|
| Empty projectile | Original behavior, geometry and costs unchanged |
| Filled Spectral Needle | Spawn transform follows projectile; payload releases once on configured event |
| Rotating Twister | Spawn nodes follow animated transforms; no detached material |
| Valleyfire / Shard Storm | Child quantities sum to at most available parent quantity; existing size, magnitude and area rules preserved |
| Reflect Energy | No duplication; ownership and target filtering follow verified reflection rules |
| Catch Projectile | Retained payload survives capture and release without premature spill |
| Groundburst | Spill location uses verified surface hit/normal rather than arbitrary origin |
| Storm | Emission rate and total material budget bounded over full lifetime |
| Shrinkwarp | Capacity and existing payload reconcile on scale change without silent creation |
| Save/reload | No lost or duplicated payload, spill or dynamic form references |
| Missing node | Diagnostic identifies mesh and binding; no crash or invalid reference |
| Modifier interaction | Existing rule engine and point budget evaluate effective payload behavior |

### Source extraction order for next live pass
1. Resolve winning plugin records and mesh paths in the active MO2 profile, including overrides and archives.
2. Export spell descriptions and record dependencies with local FormIDs and EditorIDs; recursively follow VMAD form properties and linked records.
3. Locate script sources or inspect compiled metadata where sources are absent; trace native declarations to MadScience registration and implementation.
4. Export actual NIF node trees and correlate literal/dynamic node lookups with each mesh variant.
5. Locate the existing physical material spawn, spill and contact code; record its actual API and supported substances before designing extensions.
6. Trace existing Spell Grid triggers, modifiers and point calculations; identify integration points without replacing them.
7. Reconstruct one original preset without changes, then test a material-ready variant and compare behavior before expanding to the remaining meshes.

Status: additional research specification only. No new live source evidence was available for this continuation; all contracts and tests above are proposed, not verified implementation details.

## Research continuation — indirect dependencies and conversion evidence

### Record closure and provenance
For each spell, resolve the winning SPEL record in the active MO2 profile. Preserve effect ordering, magnitude, area, duration, conditions and casting/delivery settings. Follow each MGEF's actual references to projectile, explosion, art, sound, impact data and associated forms where present. Follow script properties into quests, aliases, placed references, keywords, globals, lists and other records. Record indirect dependencies even when not visible in the spell description. Use plugin name plus local FormID as source identity; a load-order-dependent runtime FormID is not a stable database key. Keep unresolved references explicit rather than guessing their meaning.

### Additional per-asset investigation targets
| Asset | Trace to establish | Candidate reusable capability (unverified) |
|---|---|---|
| Arcing Bolt | Whether trajectory is native, scripted, or purely visual; target reacquisition and impact ownership | Curved delivery or chained targeting |
| End Hook | Whether attachment uses collision, linked reference, node transform or native constraint | Endpoint anchoring |
| Chain Link / Tether Link | Segment generation, endpoint updates, distance limits and cleanup | Dynamic segmented geometry |
| Electric Charge | Charge state location, transfer conditions, discharge effects | Charge accumulation and discharge |
| Flail Core | Rotation pivot, collision sweep, owner exclusion and momentum | Orbiting impact body |
| Groundburst | Surface query, orientation, placement offset, emitter origin | Terrain-relative emission |
| Mini Twister | Shared functions versus distinct behavior from Magnetic Twister | Scalable rotating field |
| Storm | Emission scheduler, distribution volume, total emission limits | Persistent spatial emitter |
| Spectral Ice | Mesh variants, fragmentation, cold effect references | Fragmentation or phase-themed visuals |
| Graviton Core | Force application, target filters, falloff and update interval | Radial force field |
| Surface Ride Scorch | Whether contact effects originate from board, rider or trail references | Moving surface-contact emitter |

Asset names are supported by ArcaneConduit-Art-Review.png and ArcaneConduit-Source-Studies.png; their behavior and relationships are hypotheses pending source inspection. Do not infer that each asset is a separate SPEL record.

### Script state and linked-node timing
For each confirmed script or native callback, record the entry event, required state, input properties, output references, update frequency, termination conditions and error path. Trace both creation and destruction. Determine whether the visual node exists when the event runs, whether its transform is current, and whether it is replaced during animation or model reload. Record whether a function acts on a base form, a placed reference, a projectile instance or a render object. Avoid moving gameplay state onto shared meshes or base records. Capture actual ordering before proposing any changes; do not introduce a second trigger dispatcher alongside Spell Grid.

### Payload release edge cases
| Scenario | Proposed invariant |
|---|---|
| Piercing projectile | Release policy explicitly selects first hit, partial release per hit or terminal hit; quantity cannot become negative |
| Ricochet | Bounce does not implicitly refill or duplicate payload |
| Homing or curved projectile | Spawn and release transforms follow current orientation, not original cast direction |
| Hitscan | No traveling mesh assumed; payload delivery requires a supported impact representation and retains premium delivery cost |
| Multi-emitter storm | Reserve total material budget across all emissions, not a fresh full budget each tick |
| Beam or tether | Use a defined release location and rate; avoid applying full payload on every visual update |
| Interrupted cast | Release reserved resources or resolve committed payload once according to existing rules |
| Overlapping spills | Apply documented stacking policy; visual particle count must not multiply damage |
| Moving target or platform | Verify whether spill attaches to target, follows platform or remains world-relative |
| Zero gravity / vacuum | Use explicit supported behavior; do not assume terrestrial puddle physics |
| Missing substance definition | Disable invalid payload with diagnostic; preserve original empty spell behavior |

### Evidence worksheet schema
Maintain one row per finding: spell identity, source asset, source version/hash, record field or source line, exact node path if applicable, observed value, behavior interpretation, confidence, dependent component, conversion task, validation result. Use evidence states: verified-source, verified-runtime, inferred, proposed, blocked. A description or asset label alone cannot establish a native implementation. Keep source and runtime verification distinct. Track whether an original preset reproduces behavior before marking a component extracted.

### First vertical slice acceptance gate
Choose one existing projectile with verified source, a usable internal cavity and an existing material spawn/contact implementation. Establish the unmodified baseline, add only the required payload sockets, verify an empty cast is unchanged, then test one supported liquid. Confirm material follows the projectile, releases at the intended event, applies contact effects once per defined exposure rule, and cleans up. Validate existing Spell Grid triggers and modifiers and point costs, including save/load. Only then generalize the mesh conversion to the rest of the library. No specific projectile is selected until source evidence is available.

Status: appended research and acceptance criteria; no new live records, scripts, native functions or NIF hierarchies were available. All new behavioral contracts remain proposals pending verification. No game files modified.

## Research continuation — component binding and material-ready mesh acceptance

### Node binding contract and asset variants
For every projectile mesh, inventory the winning NIF and all variants selected by scripts or records. Record full parent paths, duplicate names, local transforms, animated parents, geometry bounds and collision bounds. A socket must be resolved against the actual loaded projectile instance, not a cached render pointer from another cast. Resolve again after model replacement or reload. Missing optional payload sockets must not break an original empty spell. For a payload-enabled recipe, reject unsupported geometry or use an explicitly validated fallback; never silently spawn at world origin.

Reserve empty space inside the existing visual shape wherever possible. Add only the material spawn and release nodes required by the existing MadScience API after it is verified. A single socket may suffice for a small projectile; elongated or segmented meshes may require multiple sockets with normalized allocation weights. Do not assume the visible shell is a watertight physical container. Avoid unnecessary full fluid simulation, new collision bodies, or changes to original functional nodes. Record capacity in a consistent unit and derive scale-dependent capacity from verified geometry or an authored capacity curve; do not assume every mesh scales uniformly.

### Node evidence and regression worksheet
| Field | Required evidence |
|---|---|
| Mesh identity | Winning virtual path, provider mod, archive or loose file, hash |
| Node identity | Exact name and full hierarchy path, duplicate-name handling |
| Consumer | Script property, source line or native lookup referencing the node |
| Transform | Local/world space, orientation, scale, animated parent |
| Lifecycle | Creation, replacement, detach and cleanup events |
| Payload capability | Reserved volume, spawn sockets, release sockets, supported states |
| Regression | Empty cast appearance, original collision, animation and scripted behavior |

### Material payload ownership and transaction boundaries
Maintain separate recipe, cast, projectile and spill identities. A recipe describes the chosen substance and capacity; a cast reserves the allowed total quantity; each projectile receives an allocation; a spill receives a transfer from that allocation. Define the invariant reserved quantity = unallocated + in-flight + spilled + consumed + returned + explicitly discarded, with all categories mutually exclusive. If a native spawn fails, roll back or record the loss according to the existing resource rules. Duplicate impact or cleanup callbacks must not repeat the transfer. A visual particle is not a separate damage-bearing quantity unless explicitly represented by the gameplay system.

### Spell Grid modifier research questions
Inspect the actual rule evaluator to determine whether it operates at recipe construction, cast time, impact, or multiple stages. Record rule priority, conditions, value transformations, stacking, rounding, cost recalculation and incompatibilities. Test payload capacity, discharge quantity, contact magnitude and persistence under the existing modifier system. Do not assign a second modifier engine to MadScience. Existing Spell Grid triggers remain responsible for configured activation conditions; native callbacks report physical events and perform the requested operation. Distinguish ordinary impact lifecycle from configurable trigger rules.

### Component dependency and parameter binding
Each extracted trait needs an explicit parameter map from recipe values to record fields, Papyrus properties, native arguments and node roles. Identify read-only values, mutable instance state and derived values. Record required capabilities (e.g. moving projectile, valid endpoint, supported collision callback), optional capabilities, incompatible combinations and fallback policy. Preserve original defaults, units and ordering in the preset. A spell description is evidence of intended behavior, not proof that a particular script or node implements it. Where two spells use the same native function with different arguments, investigate a shared component rather than duplicating the whole spell.

### Additional source-driven test matrix
| Test | Expected acceptance condition |
|---|---|
| Empty payload on modified mesh | Original appearance and gameplay preserved |
| Two simultaneous casts using same mesh | Independent material quantities and ownership |
| Rotating or animated parent | Payload follows actual socket transform |
| Nonuniform scale | Capacity and socket positions follow validated policy |
| Missing or duplicated socket | Deterministic diagnostic and safe handling |
| Failed spawn | No duplicate material or dangling reference |
| Repeated impact notification | One transfer per intended release event |
| Capture then reflection | Remaining quantity preserved; ownership follows verified rules |
| Valleyfire with modifier | Total quantity and effective damage remain within evaluated budget |
| Save/load with active spill | Restore or clean up according to documented persistence policy |
| Cell unload or projectile deletion | No orphaned references, callbacks or damage zones |
| Original preset round trip | Equivalent records, script behavior and node bindings |

### Required live evidence package
Export winning spell records with descriptions and reference closure; Papyrus sources and VMAD bindings; MadScience native registration and implementation; actual NIF hierarchy dumps and mesh provider paths; existing physical substance definitions and contact handlers; Spell Grid trigger/modifier rules and balancing data. Include version or hash information and record unresolved dependencies. The first source-backed report should identify exact FormIDs, source locations and node paths rather than inventing names. Prioritize the existing material-holding spell as a reference implementation, then one ordinary projectile as the first generalized conversion.

Status: appended proposed binding, transaction and acceptance requirements. No new live source evidence was available; no actual node names, native APIs, or spell record values were verified in this pass. No game files modified.

## Repository-backed audit — 2026-12-17

Baseline: public Hellcommander/ArcaneConduit main branch, not pinned to a commit and not assumed identical to the local workspace. The following supersedes earlier speculative or historical descriptions where inconsistent.

### Sources inspected
- https://github.com/Hellcommander/ArcaneConduit/blob/main/tools/spell_design.py (lines 39–109, 118–209, 214–356, 427–443; zero-based web line numbering)
- https://github.com/Hellcommander/ArcaneConduit/blob/main/tools/build.py (lines 0–130)
- https://github.com/Hellcommander/ArcaneConduit/blob/main/spells/catalog.json (lines 0–246)
- https://github.com/Hellcommander/ArcaneConduit/blob/main/CK-RECORDS.md (lines 0–155)

### Record and compiler findings
The catalog is the input to the offline generator. `emit_records` creates shared archetype MGEFs, behavior keywords and a SPEL per catalog entry. The SPEL carries one selected archetype effect with magnitude, area and duration. `Arc_Rune` and the behavior keywords identify it. The existing generator's `next_id` is not evidence of runtime dynamic FormID allocation. Preserve this offline path for compatibility while separately tracing MadScience's runtime factories.

The generated INI entry has six fields: spell EditorID, cost, hazard, material, school and body lifetime. Material may be overridden per spell; otherwise school defaults apply, with gel as fallback. The catalog already contains liquid-related delivery and material metadata: extend that system rather than introducing a duplicate registry without first checking native code. Body lifetime and effect duration are distinct; validation enforces a minimum body lifetime of 0.25 seconds. Existing trigger configuration outside the catalog-owned INI section must survive migration.

### Record mapping and damage authority
| Record | Verified documented properties |
|---|---|
| Arc_Proj_Fireburst | PROD +8 speed 2600; +12 range 4000; +32 explosion reference |
| Arc_Expl_Fireburst | ENAM +100 force 120; +104 damage 45; +108 inner radius 90; +112 outer radius 240; +116 image-space radius 240 |
| Arc_Expl_Bloom_Sm/Md/Lg | Separate visual templates; engine force and damage zero; native blast owns damage |
| Arc_EFSH_Hooked / Arc_EFSH_Reel | Anchorchain visual shader records; INI sHookedShader / sReelShader |

Do not use these offsets blindly on other record versions. Separate engine, native, kinetic and material damage contributions; visual-only effects must not reapply gameplay damage. Preserve original preset behavior before exposing new controls.

### Archetype extraction priorities
| Catalog archetype | Reusable capability / dependency |
|---|---|
| contact / decay | Immediate damage versus lingering damage |
| mend / fortify | Restoration versus temporary health increase |
| arc / slow / dazzle | Electrical damage, slowing and accuracy reduction |
| em / rad | Engine EM and environmental radiation channels; preserve resistance and event semantics |
| phase | Invisibility behavior |
| float / wielder | Engine antigravity versus gravity-wielder; latter references Arc_GWED_Masshold |
| boost | Engine boostpack effect |
| resetflora / dropresources | Separate plant regeneration and resource-yield operations |

### Behavior-specific scaling
Catalog notes distinguish chain attachment and pulling, bloom energy decay, field periodic effects, well attraction with kinetic damage, and flail mass/tether physics. Existing field and well width scales with square root of projectile count; well pull scales linearly; flail count increases mass rather than creating more cores. Preserve these historical rule semantics in preset tests; Valleyfire remains a separately configurable behavior with reduced individual projectile size, magnitude and area. Do not assume every modifier means literal projectile multiplication.

### Existing validation and migration gaps
- `implemented_behaviors()` reads keyword constants from external `SFCoreFixes/plugins/ArcaneConduit/src/Targeting.h`; absent header silently disables this check. Require an explicit unverified status in research exports and a strict native-handler check for release.
- Catalog validation checks unique IDs, known archetypes/behaviors, nonnegative numerical values and ship compatibility. Add finite-number checks, explicit units, cross-component dependencies and runtime handler availability in the new system.
- `build.py` uses named record factories plus donor binary data for MGEF/HAZD/EXPL/PROJ; some weapon/shader records remain clones. Preserve donor dependencies and opaque fields until decoded.
- Documentation conflict: CK-RECORDS describes small-master FE IDs and an Inflictor donor; build.py specifies medium-master FD allocation and BigBang. Treat current code as evidence of generator intent, not proof of the installed plugin. Verify the actual ESM header and records. Never hardcode historical local FormIDs.
- Build output is staged, not written directly over the CK-maintained Data plugin. Keep this safeguard.
- Catalog metadata documents hundreds of imported entries; the earlier 136-spell count is historical, not a current inventory. Obtain exact counts from the full JSON before reporting them.

### Next manual source audit
1. Extract every catalog entry with its archetype, behaviors, hazard, material, lifetime, cost and description; retain unknown fields losslessly.
2. Trace `sfform` factories and native keyword handlers to actual records and execution paths.
3. Locate existing liquid behavior, GPU material IDs, spawn/containment/release nodes and contact handling; generalize the existing implementation across projectile meshes without removing nodes.
4. Trace Papyrus VMAD bindings and NIF node paths; document exact source locations and transforms.
5. Map current Spell Grid triggers and rule-based modifiers without replacing them; retain point balance and premium hitscan cost.
6. Compare the local branch against this public baseline before modifying source. No live code or assets changed in this pass.

## Repository audit continuation — archetypes, behavior composition and validation

Evidence baseline: public main branch, retrieved 2026-12-17; local parity and native execution not verified.
Sources:
- https://github.com/Hellcommander/ArcaneConduit/blob/main/spells/catalog.json (lines 11–105, 107–221, 223–266 in retrieved snapshot)
- https://github.com/Hellcommander/ArcaneConduit/blob/main/tools/spell_design.py (lines 38–109, 118–251, 264–277)

### Engine archetype inventory additions

| Catalog key | MGEF EditorID | Donor EditorID | Conversion investigation |
|---|---|---|---|
| rad | Arc_MGEF_Rad | ENV_DMG_Radiation_AppliedSpell_Generic_Effect | Environmental resistance and meter integration; explicit cast/delivery 1 and resist 2395439 |
| float | Arc_MGEF_Float | ArtifactPowerAntiGravityField_HazardEffect | Engine antigravity, distinct from native attraction |
| wielder | Arc_MGEF_Wielder | ModLegendaryEffect_Gravitational_TelekenesisEffect | Associated GWED Arc_GWED_Masshold; preserve associated form and flags 2051 |
| boost | Arc_MGEF_Boost | abBoostpack | Suit thrust, self delivery, flags 4098 |
| resetflora | Arc_MGEF_ResetFlora | ArtifactPowerEternalHarvest_Effect | Regeneration of harvested flora |
| dropresources | Arc_MGEF_DropResources | ArtifactPowerElementalBlast_Effect | Flora resource extraction |

Preserve these as independent effect components; do not conflate engine archetypes with native physics traits. Validate donor fields and associated forms against current records before runtime generation.

### Movement composition and material handling

Catalog keys spiral, homing and orbit describe compatible force contributions; pierce and bounce describe collision continuation. Preserve composition rather than forcing exclusive movement modes. Catalog bounce documents actor-based ricochet, not wall raycasts. Its documented restitution example is 0.82 speed, or 0.6724 kinetic energy at unchanged mass. Native implementation must be checked before exposing restitution as an adjustable property.

Proposed material integration: keep quantity on the moving instance; piercing can discharge a fraction, bounce retains the remainder, and orbit/homing/spiral update the material attachment transform. A change in kinetic energy is not automatically a change in material quantity. Fragmentation divides remaining material unless additional material has been explicitly budgeted. These are design requirements, not verified runtime features.

### Compiler and runtime contract

`implemented_behaviors()` reads `SFCoreFixes/plugins/ArcaneConduit/src/Targeting.h` and extracts behavior keyword constants. Missing source disables that check. A successful standalone catalog validation therefore does not establish native handler support. For dynamic crafting, require an explicit supported capability registry from the installed native implementation, and report missing handlers rather than silently substituting plain projectiles.

The generated INI spell entry has six positional fields: EditorID, cost, hazard, material ID, school tag, body lifetime. Preserve empty hazard positions. Material selection uses per-spell override, school default, then gel. Keep the school tag separate from the selected material: it also participates in school-dependent liquid overlays. The compiler preserves text outside its marked catalog section; retain this boundary to avoid replacing existing triggers and other hand-tuned configuration.

### Additional manual verification tasks

- [ ] Trace all six additional archetypes through builder, generated records and runtime creation, including associated forms and inherited donor fields.
- [ ] Trace each movement keyword from Targeting.h through dispatch, state updates, collision and cleanup.
- [ ] Confirm whether wall collision is available in the newer local implementation; do not advertise it solely from catalog text.
- [ ] Trace GPU material ID lookup, school overlays, payload quantity, spawn and release operations before adding new nodes.
- [ ] Test invalid native capability rejection even when offline catalog validation succeeds.
- [ ] Verify INI round-trip preserves existing Spell Grid triggers, modifiers and configuration.
- [ ] Record exact NIF node paths only after inspecting the actual meshes.

No live source or mesh changes were made. This appendix distinguishes repository declarations from proposed integration and requires local verification.

## Repository audit continuation — compound behaviors and lifecycle boundaries

Source: https://github.com/Hellcommander/ArcaneConduit/blob/main/spells/catalog.json (retrieved 2026-12-17, lines 272–451). Evidence is catalog declarations, not inspected C++ execution or mesh nodes. The following decomposition is a proposed conversion worksheet, not a claim that these are existing independent handlers.

| Catalog behavior | Component extraction target | Verification requirement |
|---|---|---|
| beam / pull / push | Continuous delivery, directional impulse, integrated damage | Verify tick units and release handling; distinguish force-only from damaging beams |
| pulse | Expanding shell, per-target contact history | Confirm radius progression and one-hit tracking |
| ward | Interception, energy budget, reflected delivery | Verify ownership transfer and payload retention |
| cloak / slowtime | Caster-relative volume, periodic update, upkeep | Verify replacement, clock scope and cleanup |
| cellg / air | Cell/world environmental state | Verify saved state restoration, overlap and unsupported environments |
| repair | Repair reserve, overflow effect, target filtering | Verify thresholds and healing limits |
| tendril / weave / flesh | Constrained segments, attachment, tension | Trace endpoint nodes, segment transforms and release |
| seed / rift | Lifecycle transitions and spawned children | Trace parent ownership and child cleanup |
| lightning_orb | Stored charge, conductor selection, collapse | Verify emitter scaling and remaining energy conversion |
| meteorite | Multiple moving bodies, thermal and kinetic effects | Trace fragmentation, crater and existing grid modifiers |
| cold_spiral | Rotating segments, icicle emission, vortex | Trace segment and emission transforms independently |
| portal / dim_rift | Aperture, force field, optional transfer | Distinguish rupture from actual paired-mouth transport |
| lift / crush / throw / slam / gyre / plate / scatter / restrain | Body selection, constraint, release policy | Verify collision authority and release on interruption |

### Lifecycle and node research requirements

For each behavior above, locate the actual native dispatch and record the create, update, contact, release and destruction operations. These are audit stages, not new Spell Grid triggers. Existing triggers and rule-based modifiers remain authoritative. Record whether each operation uses a mesh node, reference transform, world coordinate, actor attachment, or computed endpoint. Do not infer node names from behavior keywords.

Proposed material integration: distinguish attached payload, emitted payload and persistent spill. A continuous emitter consumes its reservoir over time; a shell tracks contact separately from deposited material; a reflected projectile retains its remaining substance. Environmental changes should affect dispersal only where supported by the existing material implementation. For paired apertures, explicitly test whether material is transported, released or retained, rather than duplicating it at both endpoints.

### Manual conversion checks

- [ ] Trace beam update interval and energy integration at different frame rates.
- [ ] Confirm pulse hit history is per instance and separate from material exposure.
- [ ] Inspect ward reflection and native ownership before enabling material transfer.
- [ ] Verify cell/world environmental state restoration on expiry, interruption and save/load; resolve overlapping casts.
- [ ] Trace seed and rift child lifetimes; ensure remaining material is conserved across transitions.
- [ ] Distinguish portal and dim_rift handlers, and verify paired endpoint transforms before exposing transport as a trait.
- [ ] Preserve behavior-specific emitter scaling rather than interpreting all extra emitters as projectile multiplication.
- [ ] Trace actual mesh attachments for tendrils, flails, cold spiral segments and apertures; document exact paths and controller dependencies.
- [ ] Verify existing grid triggers and modifiers for meteorite and cold spiral against the current local implementation.

Public catalog reviewed; native source, linked nodes and local branch parity remain unverified. No game or repository files changed.

## Appendix — compiler boundary and preset migration audit (2026-12-17)

Source: https://github.com/Hellcommander/ArcaneConduit/blob/main/tools/spell_design.py (public main snapshot, not local branch; inspected 2026-12-17). Line numbers below are one-based.

### Verified compiler behavior

| Location | Finding | Conversion consequence |
|---|---|---|
| `emit_records`, lines 295–356 | One shared MGEF per archetype; each catalog SPEL receives one effect and behavior keywords. | Extract shared archetypes and per-spell parameters separately; do not assume every spell has a unique projectile record. |
| `emit_records`, lines 329–345 | Duration is converted to integer; magnitude and area to floats. | Preserve effective serialized values in legacy presets; verify fractional-duration support separately. |
| `validate`, lines 118–211 | Numeric nonnegative checks, identifier uniqueness, archetype and behavior membership, ship restrictions. | Carry these constraints into runtime creation, without treating validation as proof of native execution. |
| `splice_ini_block`, lines 264–277 | Marker-based replacement preserves surrounding configuration; absent markers cause replacement of the Spells section. | Preserve user edits and existing trigger/modifier definitions during migration; explicitly test markerless legacy installations. |
| `cmd_compile`, lines 427–443 | Missing lifetime defaults are filled in memory before validation and build staging. | Presets must capture resolved values, not only raw catalog fields. |

### Newly identified validation gaps (static review; not reproduced in game)

- Numeric checks do not explicitly reject non-finite values. Add finite checks at the runtime component boundary, including after modifier evaluation. Test NaN, infinity and extreme magnitudes.
- The duration conversion truncates fractional input. Decide whether fractional duration is supported by the target record or native timer; preserve legacy effective values during import.
- The keyword header scan establishes declared names, not actual handler coverage. Require native capability discovery and test dispatch for every exposed trait.
- Ship compatibility has explicit policy values `ok`, `forbid`, and `scale-interior`. Retain the policy per component and resolve conflicting selections before cast. Do not silently bypass restrictions when composing a new spell.
- INI generation uses delimiter-separated values. Validate or escape delimiters and newlines in user-created display names and metadata if this format remains in use.

### Proposed preset migration contract

For each catalog entry capture the stable catalog ID, generated EditorID, resolved archetype and effect values, inherited donor fields, behavior keywords, resolved material and body lifetime, ship policy, and optional hazard. Resolve references against the installed plugin rather than assuming the public build's numeric FormIDs. Store the original description as evidence of intended behavior, not as executable configuration. Retain existing Spell Grid triggers and rule-based modifiers independently of fundamental traits. Record unknown native parameters as unresolved, never as invented defaults.

### Manual verification tasks

- [ ] Compare a generated legacy SPEL and its shared MGEF with a dynamically generated preset at equal effective settings.
- [ ] Verify changing one crafted spell cannot mutate another spell sharing an archetype or donor record.
- [ ] Verify dynamic FormID allocation and reload without preallocated blank records.
- [ ] Test finite numeric inputs, fractional duration, missing lifetime, conflicting ship policies and unsupported behavior handlers.
- [ ] Verify markerless and marker-based configuration migration preserves unrelated user settings.
- [ ] Confirm existing material IDs resolve through the actual native registry; keep material payload quantity per projectile instance.
- [ ] Trace projectile and explosion references through donor MGEF and native handlers; record actual linked NIF node paths only after inspection.

No compiler executed, no live game test performed, and no repository changes made. Native source and NIF hierarchy evidence remain outstanding.

## 91. Hazard mesh registry and factory dependency audit (public source)

Source: https://raw.githubusercontent.com/Hellcommander/ArcaneConduit/main/tools/build.py, inspected 2026-12-17, lines 0–359. Public snapshot only.

The builder contains an explicit `HAZD_MESH` registry (line 169 onward). This is a concrete record-to-asset mapping, not a NIF node inspection. Hazard visuals are assigned conditionally when the corresponding loose NIF exists; therefore a registry entry does not prove the installed plugin uses that mesh. Resolve the actual winning HAZD MODL in MO2 before editing assets.

| Hazard EditorID | Mesh filename | Manual investigation |
|---|---|---|
| Arc_Hazd_Well | fx_well.nif | Force center versus visible field origin |
| Arc_Hazd_Flail | fx_bind.nif | Moving attachment and mass center |
| Arc_Hazd_PortalRift | fx_portal_rift.nif | Aperture orientation and release points |
| Arc_Hazd_PortalTemporal | fx_portal_temporal.nif | Visual timing versus native lifetime |
| Arc_Hazd_LightningOrb | fx_lightning_orb.nif | Charge origin and discharge endpoints |
| Arc_Hazd_Meteorite | fx_meteorite.nif | Collision origin and fragmentation |
| Arc_Hazd_ColdSpiral | fx_cold_spiral.nif | Rotating parents and emission sockets |
| Arc_Hazd_DimRift | fx_dim_rift.nif | Aperture pairing and transform mapping |
| Arc_Hazd_LivingBolt | proj_living_bolt.nif | Hazard-backed projectile representation |
| Arc_Hazd_ElinDruidCreateWater | fx_elin_druid_create_water.nif | Existing material generation reference candidate |
| Arc_Hazd_ElinDruidCallRain | fx_elin_druid_call_rain.nif | Distributed emission reference candidate |
| Arc_Hazd_ElinBloodBolt | fx_elin_blood_bolt.nif | Payload and contact reference candidate |

The manual investigation column is proposed, not confirmed behavior. A filename beginning with proj_ does not establish a PROJ record: LivingBolt appears in the HAZD registry. The component database must distinguish visual body, record type and native movement authority. Do not restrict material-ready assets to PROJ records alone when a moving spell body is represented by a hazard.

### Factory and migration boundaries

The builder distinguishes named-field identity records, donor-backed factories for MGEF/HAZD/EXPL/PROJ, and clone-dependent equipment and shader records. Preserve opaque donor fields until their meaning is verified; do not blindly zero them when creating runtime forms. The builder stages output rather than replacing the Creation Kit-maintained Data plugin. Maintain this separation for any extraction tools: read-only audit of installed records, separate generated research output, no plugin overwrite.

### Required per-asset evidence

For each registry entry capture winning record identity, actual MODL, winning asset provider, mesh hash, full node paths, parent transforms, controllers, collision representation, native lookup sites and material-ready socket candidates. Record missing assets separately from missing record wiring. For hazard-backed moving bodies, test payload release on native destruction as well as ordinary collision. Preserve existing Spell Grid triggers and modifiers and use the same point budget regardless of the underlying record representation.

### Verification queue

- [ ] Compare registry entries with winning HAZD records and installed NIFs.
- [ ] Identify whether LivingBolt uses native motion, engine projectile motion or both.
- [ ] Trace CreateWater, CallRain and BloodBolt through catalog and native material handlers before choosing a reference implementation.
- [ ] Verify donor-backed runtime factories preserve all necessary inherited fields and remap references correctly.
- [ ] Extract actual node paths; no socket names or native functions were verified in this pass.

No build executed, no GitHub commit or Windows workspace edit. This appendix adds source-backed mappings and proposed verification tasks only.

## 96. Elin specialized asset families and component boundaries

Source: https://raw.githubusercontent.com/Hellcommander/ArcaneConduit/main/tools/build.py (public snapshot, inspected 2026-12-17, lines 350–601). The registry establishes the following record-to-mesh links; proposed extraction targets are not verified native behavior.

| Hazard EditorID | Mesh | Proposed component investigation |
|---|---|---|
| Arc_Hazd_ElinRiverBuildWeir | fx_elin_river_build_weir.nif | Flow obstruction, persistent placement |
| Arc_Hazd_ElinRiverCarveChannel | fx_elin_river_carve_channel.nif | Surface modification, flow path |
| Arc_Hazd_ElinRiverConstructLock | fx_elin_river_construct_lock.nif | Controlled flow, state transitions |
| Arc_Hazd_ElinRiverDivertSpring | fx_elin_river_divert_spring.nif | Source relocation |
| Arc_Hazd_ElinRiverSiltDeposit | fx_elin_river_silt_deposit.nif | Material deposition |
| Arc_Hazd_ElinRiverWhirlpoolCall | fx_elin_river_whirlpool_call.nif | Rotating flow field |
| Arc_Hazd_ElinRuneInscribe | fx_elin_rune_inscribe.nif | Persistent surface anchor |
| Arc_Hazd_ElinRuneActivate | fx_elin_rune_activate.nif | Activation routing |
| Arc_Hazd_ElinRuneTrapExplosive | fx_elin_rune_trap_explosive.nif | Existing Spell Grid trigger compatibility |
| Arc_Hazd_ElinGolemancySummonClay | fx_elin_golemancy_summon_clay.nif | Summon identity and material association |
| Arc_Hazd_ElinGolemancySummonIron | fx_elin_golemancy_summon_iron.nif | Summon identity and material association |
| Arc_Hazd_ElinGolemancySummonStone | fx_elin_golemancy_summon_stone.nif | Summon identity and material association |
| Arc_Hazd_ElinGolemancyTransfer | fx_elin_golemancy_transfer.nif | Ownership/state transfer |
| Arc_Hazd_ElinTerrainFill | fx_elin_terrain_fill.nif | Material placement |
| Arc_Hazd_ElinTerrainChannel | fx_elin_terrain_channel.nif | Spatial path definition |
| Arc_Hazd_ElinWeatherFlood | fx_elin_weather_flood.nif | Distributed material source |
| Arc_Hazd_ElinElementMagmaFlow | fx_elin_element_magma_flow.nif | Moving heated substance |
| Arc_Hazd_ElinElementSteamBurst | fx_elin_element_steam_burst.nif | Gas release and contact |

### Manual extraction boundaries

A river, terrain, rune or summon visual is not evidence that the corresponding gameplay mechanic is implemented. For each entry resolve the catalog description, effective SPEL/MGEF/HAZD records, attached scripts, native dispatch and actual NIF hierarchy. Record whether the mechanic is implemented, partially implemented, visual-only or unresolved. Do not infer functional liquid simulation from the mesh filename.

For material-producing and terrain spells distinguish source generation, transport, containment, deposition and contact effects. A material-ready projectile can reuse confirmed transport and deposition components without inheriting the entire river or terrain spell. Rune activation must route through existing Spell Grid triggers rather than introduce a parallel trigger framework. Summon identity, skeleton and animation dependencies must remain separate from cast visuals; material composition must not silently substitute a different creature or skeleton.

### Proposed verification cases

- Compare MagmaFlow and SteamBurst native material IDs, state, emission and contact authority.
- Trace RiverDivertSpring and RiverSiltDeposit for actual material source/sink operations; distinguish created quantity from transported quantity.
- Compare RuneInscribe, RuneActivate and RuneTrapExplosive for persistent reference identity, ownership, trigger registration and cleanup.
- Compare clay, iron and stone summon dependencies, including actor records, skeletons and animation graphs; do not assume a hazard NIF is the actor model.
- Test whether TerrainFill and TerrainChannel modify actual geometry, collision, material fields or only visuals before exposing any terrain trait.
- Preserve original behavior as presets, existing rule-based modifiers, point costs and dynamic FormID generation requirements.

No native source, NIF nodes or game execution verified in this pass. No GitHub or Windows workspace changes made.

## 99. Hazard lifetime overrides and conditional asset wiring — repository audit

Source: https://github.com/Hellcommander/ArcaneConduit/blob/main/tools/build.py (public main snapshot, inspected 2026-12-17, lines 1767–1780).

Verified: the builder creates hazard records from donors and sets MODL to the custom mesh only when the loose NIF exists. Consequently the registry is an intended association, not proof that the installed record uses that mesh. Audit the effective MODL, resolved MO2 asset and NIF hash before documenting linked nodes.

| Hazard | DNAM +56 override | DNAM +40 override |
|---|---:|---:|
| Arc_Hazd_Sphere | 3600.0 | 0 |
| Arc_Hazd_Ally | 3600.0 | 0 |
| Arc_Hazd_Brood | 3600.0 | 0 |
| Arc_Hazd_LivingBolt | 4.0 | 0 |

These are verified writes; the semantic meaning of both offsets must be confirmed against the record schema and native handlers. Do not interpret a long engine hazard lifetime as a spell duration or a guarantee of persistence. Trace native destruction, expiry and save/load separately. For material-ready bodies, release or discard remaining payload exactly once at termination, according to the configured behavior.

## 100. Hydromancy donor families

Same source, lines 1735–1754. Verified donor groupings (suffixes below have Arc_Hazd_ prefix):

| Donor constant | Hazard suffixes |
|---|---|
| T_HAZD_MOTES | WaterSplash, WaterBolt, WaterJet, SplashStep, Mistform, BrineSkin, Riptide, SummonWaterElemental, FogBank |
| T_HAZD_WELL | GeyserBurst, TidalWave, Deluge, Waterfall |
| T_HAZD_SINK | Undertow |
| T_HAZD_SWIRL | WaterVortex, WhirlpoolBlast |
| T_HAZD_WARP | FlashFreeze, IceLance, SteamBurst, Icefall |

Donor sharing does not prove identical gameplay or material state. For each group extract inherited fields, effective mesh, native dispatch, movement, damage authority and actual material operations. Prioritize WaterBolt for contained liquid, WaterJet for continuous discharge, WaterVortex for circulating material, and WaterSplash for impact dispersal. These priorities are proposed, not verified behavior.

## 101. Controller quest and resource ownership

Same source, lines 1868–1889. The builder binds Arc_Quest_Controller to a script via VMAD. Object properties: EssenceAV, EssenceCharge, ConduitWeapon. Numeric defaults: MaxEssence 100, RegenPerTick 4, TickInterval 5, EssencePerCharge 10, CastStrain 6, RefillUpTo 0; VerboseLogging false. These are build defaults, not proof of current runtime behavior. Inspect the actual script and native resource accounting before changing custom spell costs. Preserve existing Spell Grid triggers and modifiers; avoid double charging native and Papyrus paths. Keep material quantity accounting separate from Essence expenditure and point budgets.

## 102. Manual verification gates

- Export effective HAZD records and compare donor and override bytes, including MODL and DNAM.
- Resolve assets through the active MO2 profile; record missing or overridden meshes and hashes.
- Trace hazard creation, update, removal and ownership through native handlers; verify the meaning of DNAM offsets.
- Compare WaterBolt, WaterJet, WaterVortex and WaterSplash material operations before designing shared payload nodes.
- Trace controller VMAD properties to script reads/writes and native resource debits; test failed casts and repeated triggers.
- Keep the CK-maintained Data plugin separate from staging output: build.py explicitly refuses to write factory output into Data (lines 19–21).

Scope: public builder source only. No native code, NIF internals, live plugin or game execution verified in this pass. No repository or Windows files changed.

## 103. Native-first and Papyrus fallback audit

User clarification: MadScience DLL supplies most spell mechanics; many spells have Papyrus implementations used when the DLL is absent. The public snapshot lacks the native source. Restore that source and build dependencies to the repository as a deferred project task. Do not treat missing native source as proof that a capability is absent.

Verified public builder source: https://raw.githubusercontent.com/Hellcommander/ArcaneConduit/main/tools/build.py (lines 2–15, 19–23, 128–168). Engine ammunition gating independently prevents casting when essence charges are exhausted, without a DLL hook. This is a verified engine-side fallback mechanism, not evidence of a particular Papyrus implementation. Preserve this resource gate and avoid double charging in either backend. Custom mesh wiring depends on installed files; record validity alone does not establish node availability.

### Per-component backend evidence worksheet

Record logical component ID, originating spell, script filename and function, native declaration and signature, availability check, fallback branch, parameters and units, event entry point, update cadence, damage authority, resource authority, node paths, cleanup and save/load behavior. Classify each backend independently as verified equivalent, verified reduced, unsupported, or unknown. Never infer equivalence from a shared name. Preserve existing Spell Grid triggers and rule-based modifiers; evaluate effective component costs without introducing a parallel trigger system.

### Regression matrix (proposed)

- DLL present: native handler owns execution; fallback must not duplicate damage or resource use.
- DLL absent: existing Papyrus fallback remains usable wherever supported; no unresolved native calls.
- DLL version mismatch: reject unsupported component combinations or use a verified fallback.
- Save/load with a different backend: restore only compatible state, clean up temporary references, preserve material quantities.
- Material payload: distinguish functional substance contact from visual particles; mark unsupported fallback capabilities explicitly.
- Dynamic FormIDs: do not assume Papyrus can reproduce native runtime record creation; preserve existing presets where supported.

### Evidence limitation

The GitHub Papyrus directory listing failed to load and direct GitHub API access from the file workspace failed DNS resolution. No individual Papyrus implementation was inspected in this pass. The builder evidence above is verified; all backend worksheet and regression requirements are proposed. No live project files were modified.

## 104. Source audit of the archived spellcrafting build

**Scope.** This pass uses saved project archives. Earlier statements that scripts, C++ and NIFs were unavailable describe the earlier passes. The archives establish specific implementation paths. They do not identify the active MO2 winners or the current D-drive build.

| Evidence | What was inspected |
|---|---|
| Spellcraft-Source.zip | Eight C++ translation units, three headers and two PSC scripts in the package. The (2) copy has the same SHA-256, `faf91dcdb82c65e8555ef02baf79a138e85b851a6666d215f9785a330cc87eea`. |
| ArcaneConduit-Spell-Meshes.zip | All 16 NIFs, their geometry and material paths, README and Build/build.py. SHA-256 `9485985f3737d3632d3a21b629b701a3edf49b84c2565d45a840558c6c54bfa3`. |
| ArcaneConduit-Original-Assets(1).zip | Node names in 16 authoring GLBs. These are separate assets, with no demonstrated parentage to the packaged NIFs. |
| Spellcraft-Dynamic(2).zip and MadScience-Release-Build(1).zip | Different MadScience.dll binaries. Only static string comparisons were made. No DLL was loaded. |

Source references below use one-based lines. Controller and bridge mean `ArcaneConduit/Papyrus/Source/arc_conduitcontroller.psc` and `arc_conduitbridge.psc`. C++ paths are relative to `SFCoreFixes/plugins/ArcaneConduit/src/`.

### Which operations survive without the DLL?

Controller 128–156 registers weapon, hit and kill events. It selects the native path via IsPluginActive at initialization and again on load (170–178). VmBridge.cpp 202–205 implements that query as configuration enabled AND successful Essence resolution. A false result can therefore occur even with a loaded DLL. An entirely missing native binding still needs an in-game test.

| Execution condition | Source trace | Consequence for conversion |
|---|---|---|
| Controller takes the script-only branch | Controller 191–216, 378–423, 433–459 | A matching weapon event subtracts CastStrain, clamped at zero. Regeneration adds RegenPerTick up to MaxEssence. Defaults are 6 per shot and 4 every 5 seconds up to 100. RefillUpTo defaults to zero, so charge creation normally exits immediately. These scripts show no spell-specific projectile simulation in that branch. |
| Native bridge available, spell update loop absent | Controller 200–212, 249–275, 300–329. VmBridge.cpp 1057–1081, 1125–1133, 1171–1213 | Papyrus calls CastSpell and schedules the work. C++ runs Spells::Cast, Spells::Update and the physics updates. Defaults are 0.5 seconds for pending branches and 0.2 for tether physics. A timer-driven native implementation still requires the DLL. |
| Native frame updates active | Same bridge functions | CastSpell reports CanCast. NativeUpdateSpells and NativeNotifyTrigger suppress duplicate work when Spells is self-ticking. NativeUpdateTether checks Tether separately. A positive controller log alone cannot prove a second cast occurred. |

The controller forwards damage, kill and reported impact to NotifyTrigger (227–243). Those calls lack a local useNative guard. Check the VM log with the DLL missing and watch for unbound calls. The UI action handler returns early without useNative (551–563). Other PSC files outside this archive may implement additional spell fallbacks. Preserve them when found. Do not infer parity from the bridge's Global Native declarations.

### Three issues to reproduce before changing code

1. **Bridge registration mismatch.** A case-preserving name comparison found 104 distinct controller bridge calls, 285 bridge declarations and 284 literal BindNativeMethod names for kScript. All calls have declarations. The only declared name missing from that registration set is `DescribeOverlayBiome`. Controller 363–375 calls it when the overlay generation hook is active. Bridge 71 declares it and VmBridge.cpp 738 defines NativeDescribeOverlayBiome. Neither archived DLL contained that exact ASCII name. Verify registration in the full build and exercise a hooked landing. If still absent, register the existing function once and test its optional Form argument. This finding concerns overlay sampling, not proof of a failed spell cast.
2. **Physics timer startup.** Controller 320–329 checks tether, bloom, field, flail and portal to start the timer. Line 258 also counts flying bodies, flight and wave to keep it running. With native frame updates unavailable, start a lone wave or flight from idle and compare against one started alongside a tether. Log the first update and termination. A different startup path could compensate.
3. **Overlapping timers.** VmBridge.cpp 1057–1065 and 1171–1213 can both reach Spells::Update. In Spells.cpp 2017–2079 the update drains travel and decrements pending timers. With both self-tick flags false, time a delayed Grid branch alone and alongside a persistent tether. Compare elapsed time, accumulated distance and activation count. Check for duplicate advancement before changing scheduling. Keep one Spell Grid rule evaluator.

## 105. Material selection, spell effects and physical substances

The archive exposes three different meanings of payload. Use distinct fields in the conversion worksheet.

| Meaning | Trace | What it establishes |
|---|---|---|
| Triggered magic effect | SpellCraft.cpp 90–124 and SpellGrid.cpp 1394–1409 | The payload tuple becomes a follow-up effect. The child clears nested triggers and resets shot modifiers. The Grid links it to its parent and copies school and material. This is a Grid rule, independent of liquid quantity. |
| Additional spell forms | Spells.cpp 597–606, 1237–1240 | The payload vector contains spell pointers after the primary. Hydro::Fire and Liquid::Fire are separate dispatch destinations. The vector length cannot establish fluid volume. |
| Material and reagent | SpellGrid.cpp 1254–1278 and Spells.cpp 423–489 | The branch starts with configured material and school. A scratch recipe can override them. Construct receives material, reagent, school and cast information separately. Surface Ride and Volatile Corpse also receive branch material. |

**Existing physical emission candidate.** In Spells.cpp 470–489, when execution reaches the reagent block with LastReagent set and the primary is neither Hydro nor Mortar, Hydro::MixInto receives an origin 90 game units above the player. Direction uses the combat target, falling back to player yaw and pitch. The count argument is the integer conversion of the larger of 12 and 0.45 × HydroJetCount × √max(1, projectile count). The function body is missing. Count units, actual quantity consumed, collision and damage remain unknown.

**Implication for liquid-filled projectiles.** This call uses a player-relative origin. It does not demonstrate storage inside the projectile. Trace the reagent debit and MixInto implementation before enabling impact release. For a contained cast, verify that immediate emission and later spill cannot both spend the full amount. Keep the substance balance separate from TriggerPower, Essence and the number of visual particles.

### Spell-specific dispatch and placement

| Spell | Spells.cpp | What to preserve or verify |
|---|---|---|
| Arcane Anchor Swing | 445–450 | Special dispatch returns directly through AnchorSwing::Fire. Check material handling inside that handler because it exits before the generic reagent block. |
| Mini Twister | 652–691 | A triggered branch with a valid configured trigger can pass the first available impact point to Fire. Test two simultaneous impacts to verify source association. This placement can be computed without a named socket. |
| Catch Projectile and Reflect Energy | 693, 732 | Separate primary checks. Trace retained quantity and owner through their individual handlers. |
| Shadow Vortex, Electric Charge, Needle Shower, Magnetic Twister, Shrinkwarp | 861, 906, 951, 996, 1041 | Distinct checks in the dispatch chain. Verify which handler creates the visible object. Needle Shower has no established identity with Shard Storm in this evidence. |
| Hydro and Liquid | 1237–1240 | Compare Fire implementations and contact effects before sharing any containment behavior. |

VmBridge.cpp 1089–1108 forwards BindElectricOrbMesh to ElectricOrb, BurgeoningGrowth, HostOfChains, LobbingGrenade and Device with the same reference. The callback name alone cannot identify the owner. Frostwall collider and terrain overlay bindings register created references before forwarding. These calls accept references. No literal payload socket lookup is demonstrated here.

## 106. Binary mesh inspection and socket placement

Every NIF in the spell mesh pack has a root NiNode named `ExportScene` with one child, BSGeometry `geometry_0`. The remaining three blocks are BSXFlags, BSLightingShaderProperty and NiIntegerExtraData. All 16 referenced geometry and material paths resolve inside that pack. None of the 16 contains a dedicated spawn or release node, embedded controller or collision block. External runtime transforms and collision remain possible. Build/build.py 19–45 combines triangles, updates the donor geometry and assigns its mesh and rendering material. A .mat path does not identify a physical substance.

The table records the packaged filenames and authoring directions from README.md. The last column is a proposed test, with no claim of an existing cavity or gameplay binding.

| NIF stem | Placement | First socket test |
|---|---|---|
| fx_anchor_swing | Eye toward hand on +Z | Keep the hand attachment clear of release. |
| fx_chain_link, fx_chain_span | Z along tether | Allocate once across the chain, including the eight-link span. |
| fx_flail_core | Center on mass | Keep contents independent of tether rotation. |
| proj_arcing_bolt, proj_spectral_needle | +Z forward | Test center storage and a forward exit at impact. |
| fx_electric_charge | Center on charge | Compare movement of the held volume and discharge effect. |
| fx_groundburst | Base on impact | Use the surface hit for release. Bounds center Z is 0.662 m. |
| fx_magnetic_twister, fx_mini_twister | Grounded, Z rotation | Bounds centers are 1.650 and 0.575 m above origin. Avoid a shared fixed vertical offset. |
| fx_reflect_energy | XZ face | Verify which normal faces incoming motion. |
| fx_shadow_vortex | XY spiral | Check radial release in local coordinates. |
| fx_shrinkwarp | Target centered | Validate scaling with a nonempty reservoir. |
| fx_storm | Overhead, downward −Z | Debit one shared reservoir across all emissions. |
| fx_catch_projectile | Opening +Z | Test capture, hold, then a single forward discharge. |
| fx_surface_ride | Under rider, +Y forward | Check rider clearance. Bounds center Z is 0.116 m. |

The separate GLB collection includes `Compress_Stasis`, `Expand_Net` and `Rift` in Catch Projectile, `Ice` and `Frost` in Spectral Needle, and `Core`, `Compress_Arcs` and `TetherEye` in Flail Core. These names are absent from the corresponding packaged NIFs. None of the 16 geometry paths matched the 986 paths in ArcaneConduit-Mesh-Refinement-3.zip after case normalization. Treat the versions independently.

**Recommended first test.** Use proj_spectral_needle only after confirming its runtime provider and a usable interior. Compare empty and filled versions on the same trajectory. Attach the fill to an authored interior transform and release from the actual contact point, with +Z as the forward reference. Repeat under Valleyfire with unequal child allocations. A missed shot, duplicate callback or reflected child must never create additional substance. This test requires no assumption that visual droplets cause damage.

## 107. What the archived custom recipe path already supports

SpellCraft.cpp 31–145 separates the three-field scratch format with empty layers from the older two-field layer format. Scratch requires the Arc_Spell_Emberlance layout entry. SpellForms.cpp 730–762 reuses dynamic keys or creates a form through DynamicForms::Create from a resolved SPEL template. A template dependency and a preallocated blank FormID pool are different constraints. The underlying allocator is absent from this archive.

| Setting | Archived scratch decoder |
|---|---|
| Effects | 1–6 known MGEFs, integer magnitude 1–200 and duration 0–60. Area is set to zero. |
| Delivery | self, touch or actor. Only touch permits nondefault projectile controls. No separate hitscan selector here. |
| Shot controls | Count 1–6, bounces 0–5, seeking 0–100, speed 25–250%, scale 25–300%. |
| Catalog transfer | VmBridge.cpp 879–893 returns 1,024-byte chunks. Controller 920–937 accepts 1–128 chunks. This is a 131,072-byte serialized catalog ceiling for this view, not a 128-spell limit. |

**Worked regression case.** One effect at magnitude 40 for 2 seconds costs (4 + 0.4 × 40) × (1 + 0.15 × 2) = 26 before shot scaling. Four shots at otherwise default settings add 2.25 load, producing 84.5 recipe cost and 1.675 heat multiplier before other Grid adjustments. The decoder does not automatically shrink the four shots or divide their magnitude. Preserve the existing modifier rules. Implement Valleyfire as a distinct distribution behavior with reduced child size, magnitude and area, and account for its combined output under the construction budget. The example measures decoder arithmetic only.

**Remaining source gaps.** Obtain the installed controller and other spell-specific PSC/PEX files, Hydro, Liquid, Construct and relevant body implementations, the dynamic allocator, and winning plugin and mesh paths. Compare these snapshots before patching. No live game, repository, source archive or mesh was modified.
