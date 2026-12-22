# Arcane Conduit — Mesh-Driven Projectiles & Astral Fire
## Astra Codex implementation handoff | Draft 2.0 | 2026-12-21

**Target:** Hellcommander/ArcaneConduit — https://github.com/Hellcommander/ArcaneConduit  
**Runtime:** Starfield / SFSE / MadScience  
**Primary game installation:** `D:\games\Steam\steamapps\common\Starfield` (verify locally).  
**Scope:** Full conversation design and implementation roadmap, including a merge-ready repository TODO backlog in Section 15. No DLL, ESM, assets, Git branch, or live game installation has been changed by preparing this document.

## Contents / implementation navigation

- Sections 0–2: Source audit, ownership and core requirements.
- Sections 3–4: Mesh-following collision and validation.
- Sections 5–6: Astral Fire and dynamic spellcrafting.
- Sections 7–10: Performance, phases, tests and release.
- Sections 11–13: Detailed full-conversation runtime, spell families and thermal/photonic design.
- Section 14: Expanded regression matrix and modbot runbook.
- Section 15: Merge-ready TODO backlog, stable task IDs and agent instructions.

## 0. Instructions to Astra Codex

Start implementing this plan in dependency order after inspecting the actual current checkout. Do not treat suggested class names or interface sketches as existing functions. Integrate with the current MadScience mesh scripting, projectile, SpellDB, Spellgrid, dynamic form, fusion and task/event systems; never replace them merely because their current design differs from this draft.

- Read local AGENTS.md files, Agent Hub ownership/claims, current TODOs, Git status, branch history and changes not yet committed. Preserve other agents' work; do not use destructive resets, blanket copy-over installs, or resurrect stale source from a public checkout.
- The user's local branch may be ahead of GitHub. Use local source as authority. Keep commits local; do not push. Stage builds first; obey current file claims and installation approval rules. Back up any live files before an authorized installation.
- Audit existing implementation before selecting file locations. Record actual symbols, paths, API signatures, supported game runtime, dependencies and ownership in an implementation log.
- Work in small, verifiable slices. For each phase, record code changes, build/test commands and outcomes, unresolved issues, and whether validation was unit, offline, or in-game. Do not silently replace a failed engine integration with instantaneous damage.
- No invented SFSE/CommonLibSF relocation addresses, Havok signatures, unsafe scene pointers, native record offsets or untested runtime calls. Unavailable capabilities must fail safely, be logged, and remain staged/disabled.
- Begin with the collision/movement proof of concept and engine API audit; then deliver Astral Fire as the first integrated thermal/photonic showcase.
- This document is a design specification, not a claim that the requested features already exist. All provisional numerical tuning is subject to game tests.

### Requirements that must survive implementation

1. Traveling spells are genuinely dodgeable by players and NPCs, including those represented by virtual projectiles.
2. Hitscan, if necessary, is a localized collision backend following a moving visual with exact evaluated hit-spot positions, dimensions and radii. Never use a full caster-to-target ray as a shortcut for traveling damage.
3. The visible damaging structure, collision/field proxies and simulation share the same time and state.
4. Astral Fire intrinsically transfers heat from one region to another, with additional conversion into light. It is not merely a blue fireball, cold-only spell, or fire+cold payload.
5. Frostburn is an emergent gameplay effect of actual heat/cold exposure, temperature gradients and cycling, not a universal overlap bonus.
6. Spellcrafting is component-based. Saved recipes rebuild the same definition with fresh valid dynamic Form IDs; projectile instances do not each consume a new spell Form ID.
7. All functions preserve existing recipe ownership, progress gating, trigger semantics, fusion cost correctness, weapon muzzle origins and lifecycle cleanup.
8. Target stable 120 FPS through profiling; do not sacrifice correctness by allowing invisible hits or stale colliders.

## 1. Repository orientation and audit

The public README was inspected for this draft, not the live local source. It documents the following starting points, which may now be renamed or superseded:

| Publicly documented anchor | Audit and action |
|---|---|
| `MadScience/plugins/ArcaneConduit/src`, `MadScience/src/main.cpp` | Locate current shared and mod-specific runtime code. Confirm MadScience resides in the intended Arcane Conduit repo, not the older fixes repo. |
| `Flight`, `Wave`, `Bloom`, `Kinetics` | Identify existing integration, damage, visual and contact code before extending it. |
| `SpellGrid`, `DualCast`, `VmBridge.cpp` | Find real component, trigger, cast and fusion dispatch paths including current SpellDB and scratch recipes. |
| `spells/catalog.json`, `tools/spell_design.py` | Find current recipe compiler/migration path. Do not reintroduce static spell records as required presets. |
| `tools/verify.py`, `tools/build.py`, `MadScience/build.ps1` | Reuse current build/verification pipelines; preserve Papyrus-native parity. |
| `Data/SFSE/Plugins/ArcaneConduit.ini`, `Build/Data/SFSE/Plugins` | Follow existing configuration, staging and compatibility practice. |
| Public README mentions limitations around simulated world contact and visual-only field records | Recheck the current local implementation. Explicitly test wall occlusion, engine-added damage and visual/gameplay lifetime alignment. |

Public source: [ArcaneConduit README](https://github.com/Hellcommander/ArcaneConduit). It documents the paths and older design, not verification of the current local checkout. The project's newer dynamic SpellDB direction and user requirements take precedence over older README descriptions.

**Audit deliverable:** Map each requested feature to an existing owner or a justified new module. Include current build/runtime versions, game-unit conversion, engine collision and visual creation capabilities, relevant tests, current spell migration count and confirmed blockers. Check whether existing Astral Fire/Astral Flame records, recipes, mesh assets and scripts exist; retain their identities/content where possible. Determine whether the names refer to the same spell before adding a recipe.

## 2. Ownership and architecture

| Shared MadScience runtime | Arcane Conduit content |
|---|---|
| Runtime-instance lifecycle; engine handles; per-cast identity | Astral Fire recipe, school/tag, display name and lore |
| Existing mesh scripting and per-instance evaluated transforms | Mesh nodes, materials, VFX, asset manifest |
| Spatial collision, sweep queries, validation/replay | Delivery, effects, triggers, balance and modifiers |
| General material/thermal state and energy accounting | Caelumite focus and Arcane Essence cost rules |
| Photonic conversion and pooled light management | Default hot/cold proportions and presentation |
| Safe engine adapters and event/task dispatch | Weapon-specific delivery profiles and test recipes |

Flow: Spellgrid -> canonical recipe/SpellDB -> cast transaction -> weapon muzzle -> existing flight/mesh runtime -> evaluated components -> continuous spatial queries -> validated interaction evidence -> thermal/energy/impact resolution -> synchronized visuals -> cleanup.

Prefer native projectiles where they accurately implement the intended behavior. A virtual projectile owns its movement in the DLL; a hybrid retains native representation but assigns component-authorized effects to the DLL. Select a single gameplay-damage authority per instance. No double native + plugin damage.

## 3. Mesh-following projectile subsystem (P0)

### 3.1 State contract

Extend existing types; the following are suggested logical fields, not required names or ABI:

```cpp
struct EvaluatedHitSpot {
    ComponentID component;
    MeshNodeID node;
    ShapeSnapshot previous, current; // position/orientation/size/active interval
    InteractionKind kind;            // contact, cold field, hot field, visual-only...
    uint64_t geometryRevision;
};
struct WeaveInstance {
    RuntimeID instance;
    CastID cast;
    RecipeID recipe;
    ActorHandle caster;
    WeaponHandle weapon;
    MeshInstanceID mesh;
    PhysicsState previous, current;
    EnergyLedger energy;
    // per-component hit history, seed, lifetime and generation
};
```

- Per-instance mutable transforms and evaluated shapes; immutable base assets may be shared. Deformation of shared geometry must not alter other projectiles.
- Birth at verified actual weapon muzzle transform, with correct left/right hand, weapon form and first/third person behavior. Never substitute the player origin when a weapon muzzle is missing: use an explicitly verified compatible transform or fail the cast safely.
- Finite flight, configured acceleration, local gravity influence (at least partial where applicable), bounded steering, no mandatory homing. Do not retarget to make a visually missed projectile hit.
- Use consistent engine distance/time units with explicit conversion where SI is used. Measure/verify conversion; do not assume engine units equal meters.
- Initial fixed-step target 120 Hz; use existing scheduler, bounded catch-up and elapsed-time accounting. Never skip a displacement without sweeping its path. Do not run native physics or scene operations on workers unless proven thread-safe.

### 3.2 Generate hit spots from evaluated geometry

Use evaluated mesh/world transforms from the actual runtime node/deformation state, including scaling, animated extensions and active intervals. Author collision metadata against visible solid/contact portions; do not use transparent trails, bloom or transfer filaments as damaging geometry unless explicitly designed and represented as fields.

| Structure | Preferred collision representation |
|---|---|
| Sphere | Exact world-radius swept sphere (or ellipsoid/fitted shape for nonuniform scale) |
| Filament / arrow shaft | Oriented capsule segments from actual endpoints and thickness |
| Ice spike / blade | Fitted convex/precise collision geometry |
| Branching shape | Independent node-bound segments |
| Flame | Explicit bounded hot/cold field shapes; separate crystal contact |
| Expanding ring | Annular segments, preserving its empty center |
| Irregular mesh | Fitted proxy candidates followed by appropriate narrow-phase checks |

A proxy broad-phase may conservatively overbound a mesh, but never authorize damage by itself. If exact representation is unavailable, use a documented approximation with narrow-phase verification or disable that interaction rather than authorize phantom damage. Include offsets, unit conversion, mesh scale, material/visibility metadata and deformation revision in the binding.

### 3.3 Swept movement and contact

Each tick, evaluate previous and next mesh/component transforms, sweep only the interval physically traveled, find earliest time of impact, evaluate the geometry there, and resolve in temporal order. Include relative actor motion, rotation, scale changes, growth/retraction, component birth/death, and local deformation. Broad-phase uses conservative swept bounds; narrow-phase accounts for the actual shape, occlusion and collision filtering.

If only raycast is available, ray samples may propose candidates, but a centerline ray cannot substitute for an exact-radius sphere/capsule. Combine localized swept rays with verified target shape/narrow-phase calculations; if the available APIs cannot establish a valid contact, report an unsupported/indeterminate case rather than extending the ray, inflating the hit zone or hitting the selected combat target.

**Independent test oracle:** For a spherical hit spot and spherical target changing linearly over one step, let d(t)=d0+v*t be relative center position and R(t)=R0+dr*t the sum of radii, t in [0,1]. Find the earliest valid t with dot(d(t),d(t)) <= R(t)^2. Handle initial overlap, near-linear/degenerate quadratics, tangency, zero displacement, variable radius and roots outside the interval. Use this in unit tests; it does not establish support for arbitrary rotating/deforming shapes. Use verified continuous shape queries or conservative advancement/subdivision with independently validated error bounds for those shapes.

- Stop/reflect/pierce at the first actual obstruction according to recipe policy; recompute the remainder of the step after impact.
- Hit spots must use exact positions/radii and update when shrinking or disappearing. Legitimate swept growth can hit; old geometry must not persist afterward.
- An expanding field, persistent trail, detonation or discharge has separate explicit spatial boundaries, lifetime and effect policy, not a hidden radius enlargement.
- Rendering and collision consume the same timestamped snapshots. Interpolation must not make visible contact lag behind applied damage; synchronize impact VFX and gameplay to contact time, test low FPS/hitches and log presentation lag.
- Deduplicate overlap of hit spots by interaction, target, component/payload and policy; continuous fields integrate union exposure duration, not damage per proxy.
- Native and virtual paths share impact evidence, filtering, source attribution, energy budget, triggers and teardown. Zero/suppress damage from purely representational native objects and verify no hidden HAZD/EXPL payload remains.

### 3.4 Runtime update order

1. Resolve live caster/weapon/projectile/target handles and snapshot relevant engine data on a safe thread.
2. Evaluate motion and existing weave scripts for proposed next state.
3. Compute timestamped geometry and energy field snapshots.
4. Query swept bounds and precise contact/field exposure, including environment/obstructions.
5. Order contacts by time; verify evidence; commit movement only through valid impacts.
6. Resolve effects and resource transfers once, preserving cast identity.
7. Apply actual mesh transforms, dynamic lighting and impact visuals at synchronized state.
8. Process bounded child triggers, fragments and lifetime cleanup.

## 4. Reusable collision validation (P0)

Build or extend `WeaveSpatialCollision` and `WeaveCollisionValidator` concepts. Classify valid contact/miss, phantom hit, missed collision, valid/invalid explicit field interaction, stale collider, duplicate impact, filtered contact, visual mismatch and indeterminate data. Do not treat missing data as valid.

Record evaluated visible geometry/approved field geometry AND proxies at matching simulation times; independently check candidate target contacts even when no engine hit event arrives. Compare spatial separation, time of impact, relevant target shapes/animation, scene obstruction, effect kind and geometry revision. Legitimate field effects require matching region, time, exposure and occlusion policy, not merely an isField flag.

Damage/energy events carry cast ID, recipe ID, runtime/generation ID, component/node ID, target handle, simulation tick, contact time, impact position, effect kind, evidence, energy transferred and deduplication key. Debug overlays distinguish solid geometry, proxies, field limits, invalid hits and missed hits. Enable diagnostic-only suggestions for proxy refinement; no live automatic collider changes.

Replay artifacts: canonical recipe/schema, asset hashes, seed, runtime/DLL versions, coordinate conversion, mesh and target snapshots, environmental samples, event ledger, collision result and validation report. Store bounded samples; replay offline without relying on the engine, and separately validate in-game.

## 5. Astral Fire: base recipe (P1)

### 5.1 Core design

Astral Fire (also discussed as Astral Flame) is an Arcane Essence-powered, Caelumite-focused exotic photothermal converter. Caelumite's conversion function is fictional mod lore.

A **Cryonic Flame** extracts available heat; an independently positioned **Astral Ember** deposits a portion of that heat elsewhere; a **Photonic Emitter** converts part of the harvested energy into glow or intermittent flashes of light. Both hot and cold regions are mandatory intrinsic behavior. Spellgrid may alter their geometry/relative allocation, not silently replace them with a static generic frost payload.

Default visual proposal: two twisting, linked flame lobes with cyan/white cooling, gold/orange heating, transitional crystal growth and white/violet light emission. Hot/cold regions may orbit one another, allowing local temperature cycling on a target. The virtual projectile or native/hybrid equivalent travels at finite velocity; target can evade either/both lobes and may move through a genuinely safe gap. Transfer filaments are visual-only by default.

### 5.2 Conserved energy ledger

All energy units in the solver must be internally consistent; game units are acceptable if conversion is documented. Separate Arcane Essence cost from transport work and from already harvested heat. The general balance per transaction:

```text
E_initial + Q_extracted + W_arcane =
E_final + Q_hot_deposited + E_photons_emitted + E_exported + E_waste
```

E_initial/final include all internal reservoirs. Waste has a defined destination (e.g. heat deposited to a tracked environmental sink); never simply disappear or be credited again. If stored energy is consumed, reduce its ledger. If the hot side or photon buffer saturates or cannot discharge, reduce extraction or route to an explicit bounded sink rather than create/destroy energy. Any recirculation has explicit loss/work costs and cannot mint unlimited Essence.

- Extraction clamp = minimum of configured per-step limit, available environmental/material heat above gameplay floor, available work * bounded cooling coefficient of performance, and downstream transfer/storage capacity.
- Reduce feasible transfer efficiency with increased thermal separation/gradient, material resistance, instability and limited capacity. The exotic rules are game abstractions, not measured physical constants.
- Resolve transfers as atomic debits/credits across shared reservoirs. Multiple targets compete for the same remaining budget. Deterministic order or proportional allocation must not depend on proxy count.
- Proposed starting allocation for harvested heat (tune in-game): 40% hot-side, 35% photon buffer, 15% heat storage, 10% explicit conversion losses. Arcane work must also be accounted for with its own configured sinks. Allocation values are illustrative; enforce nonnegative normalized shares, minimum hot-side behavior in the base recipe, bounded storage and no double spending.
- If no valid cold source, no harvested heat. If no contacted hot target, deposit only into verified local environmental sink or hold/limit within reservoir capacity. Do not damage an enemy merely because the ember has energy.
- At termination, dissipate/return remaining stored energy only through defined non-duplicating behavior. No unseen final burst unless recipe specifies and visualizes it.

### 5.3 Reusable thermal components

Implement or extend extraction, transport, deposition, reservoir, material heat state, bounded phase transitions, conduction, thermal stress and photonic conversion as generic component APIs. Existing code may already implement portions.

Track affected objects or bounded surface patches using stable handles/generation; separate local temperature/energy, effective heat capacity, insulation/conductivity, phase masses, thermal history and expiry. One scalar per actor is insufficient to model simultaneous hot/cold zones; use coarse patch/region states and explicit thermal coupling. Constrain all temperatures and mass/energy state to valid finite ranges; never simulate NaN, negative energy or negative water mass.

- Model sensible heating/cooling plus bounded latent energy for freezing/melting/vaporization. Do not create water/ice from nothing.
- Environmental moisture, temperature, pressure and material profiles come from verified engine data or explicit documented fallback profiles. Vacuum yields no atmospheric frost; contacted moisture can still freeze. Do not assume daily-weather data exists or that all planets share one climate.
- Heat naturally conducts/flows back according to material profiles. Account for this internally rather than adding invented damage energy.
- Expire/reconcile transient surface thermal states as they relax. Clean unload/removal/reload state; do not hold invalid actor references.

### 5.4 Frostburn

Cryonic and thermal effects are individually derived from validated exposure. Specialized Frostburn is a **gameplay** stress/temperature-history effect: sufficient local cooling/heating plus actual gradients/cycling generate bounded additional stress. Derive this from simulated history and material traits rather than an unconditional multiplier or real injury model.

Do not grant both full independent damage and full duplicate thermal-cycling damage for the same thermal transfer. Define a bounded conversion from thermal state/stress to existing damage system and respect target resistances. Simultaneous opposing effects on the same patch may partially cancel; distinct patches can maintain gradients. Repeated exposure can raise accumulated stress only as permitted by energy, duration and thermal model.

### 5.5 Photothermal conversion and dynamic light

The photon buffer receives only its allocated converted energy after debit from the shared reservoir. Support continuous emission, threshold pulse and optional impact discharge. Emitted energy is debited once; emission intensity integrates to the selected pulse energy and respects max simultaneous lights, pulse cooldown and renderer limits. Account for spill/overflow and expiry explicitly.

Light starts at the current emitter world transform, not caster or target. It illuminates surroundings using verified native dynamic lighting if available, or emissive visual fallback. Light normally has **no damage**. A future explicit photonic gameplay interaction needs its own visible range, direction, obstruction and budget validation.

Provide reduced-flashing mode (smoother steady glow/fade and reduced intensity, same underlying gameplay). Pool lights and avoid expensive per-projectile shadows; degrade visual detail without changing contact geometry or widening field boundaries.

### 5.6 Asset and recipe contract

Suggested logical nodes (adapt to existing NIF, asset pipeline and names):

```text
AstralFire_Root
  ExoticEnergyCore
  CryonicRegion
    ColdFlameBranches
    IceCrystalClusters
    ColdFieldVolumes
  ThermalRegion
    HotFlameBranches
    HeatDistortion
    HotFieldVolumes
  EnergyTransferFilaments
  PhotonicEmitter
    RadiantCore
    DynamicLightAnchor
  ResidualEffects
```

Use existing mesh manipulation system: per-instance transforms first, deformation only where functionality is verified. Expose evaluated node shapes to collision system. Bind hot/cold boundaries and hit spots separately; physical crystals have their own fitted solid contacts. Crystallization and melting are driven by thermal state. Avoid unapproved engine geometry mutation. Keep prior assets; create a new mesh only if needed. Native NIF/.mesh/material integration is required for an in-game pass, not merely GLB preview.

Initial tunables (proposal, not current values): speed 18 m/s after verified conversion, flight lifetime 4 s, thermal region radius around 0.65 m per region adjusted to evaluated asset, contact persistence up to 1.5 s as an explicit visible effect, gravity factor 0.35, no default homing. Adjust shape sizes to actual authored geometry and keep gap valid; do not hardcode 0.65 m as an unrelated collision radius.

## 6. SpellDB, Spellgrid and integration (P2)

Reuse actual recipe schema and IDs; add versioned component types only when needed. Represent Astral Fire using reusable effect, targeting, delivery, duration, scaling, resource cost, and modifier components. Components may include thermal extraction/transfer/deposition, reservoir, photon conversion, phase transition, thermal stress, mesh evolution, spatial hit spots, motion and environment sampling.

- Canonical recipe ID + schema version + deterministic recipe digest (not transient FormID) identifies persisted definitions. Existing presets migrate to recipes that rebuild equivalent results. Scratch recipes are created directly with dynamic Form IDs, including equipment assemblies; do not require blank static IDs/ModAssembly filler records.
- Projectiles/child effects use runtime IDs under the originating cast, not new spell Form IDs per projectile. Hold parent references only as required and release after every live owner and instance is gone. Restore recipe definitions after load and remap transient IDs; never trust a stale runtime ID.
- Preserve save-local recipe persistence, player-progress buildability gates, material requirements for installed mods, refunds for unsupported mods without duplication, and disposal/inactivity cleanup of dynamic weapons.
- Fusion is a single canonical composed cast transaction, not two charged casts with one silently dropped. Reserve cost once; commit once after successful launch according to the existing ammo/Essence policy; safe rollback on failure. Trigger/fragment/fusion budgets must explicitly divide or fund their children. Preserve directional fusion and existing recipe/trigger semantics.
- Suggested Spellgrid controls: separation, compression, inversion, oscillation, anchor/tether, crystal stabilization, reservoir capacity, photonic share, pulse threshold, continuous emission and spectrum (visual initially). Validate ranges and budget constraints using the existing auto-balancing and capacity machinery. Do not introduce a second spell UI or independent save database.
- Migrate remaining preset spells incrementally; confirm actual outstanding count locally. Add compatible components without breaking existing static aliases/save upgrades. Make Astral Fire a reference recipe for integration tests, not a special-case engine.

### Weapon profiles

| Existing or intended weapon form | Expected delivery |
|---|---|
| Original Arcane Conduit | Traveling dual-region flame |
| Compressed SMG/pistol profile | Smaller finite-speed flame packets; budget per shot |
| Arm-mounted staff | Moving/sustained thermal weave with visible field and exposure tracking |
| Energy bow | Traveling arrow; explicitly visible bounded residual trail and impact effect |
| Grenade launcher | Physical delivered containment; visible expanding hot/cold field on configured trigger |

All profiles inherit actual muzzle origin, collision/occlusion, energy conservation and cleanup. Confirm existing weapon implementations and respect their supported form/functions. Don't implement unrelated weapon redesigns in the first slice.

## 7. Scheduling, safety and performance

- Use existing event bus/tasks for pure worker computations on immutable value snapshots. Scene graph mutation, actor effect/physics operations and engine handle resolution stay on proven safe game thread. Use generation-tagged command buffers and discard stale work after unload/expiry.
- Cache immutable geometry, pool instances/proxies/lights, use spatial indexing and conservative broad-phase. Bound queries, candidate/child counts, lifetime and effect work; no unbounded per-tick scans. If safety limits are reached, apply a defined conservative degradation/fizzle with valid visuals, never unverified damage.
- Physics/collision correctness cannot depend on distance-based visual LOD. Near/distant visual detail and expensive diagnostics may vary, but actual damaging geometry and timestamps remain authoritative.
- Measure baseline and changed builds under same save, location, frame settings, mods and representative concurrent projectiles. At 120 FPS, total frame budget is ~8.33 ms; measure p50/p95/p99 frame and simulation CPU time, collision query count, light count, allocations, memory growth, dropped/deferred commands. Report hardware and workload; set subsystem budgets from measured baseline instead of claiming 120 FPS without tests.
- Feature flags for staged backend, Astral Fire and diagnostic mode; ensure disabled mode keeps existing spells and presets working. On unknown Starfield/SFSE runtime, fail safely.

## 8. Implementation sequence and gates

| Phase | Work | Exit evidence |
|---|---|---|
| A / P0 | Audit local source + runtime, claims, asset capabilities, actual projectile damage and collision APIs | Symbol/path mapping, baseline build/test, documented adapter capabilities |
| B / P0 | Extend existing flight/mesh runtime with per-instance hit spots and localized swept contacts | Offline sphere oracle and moving-target tests; simple visible bolt test in game |
| C / P0 | Add validator/evidence, dedupe, world obstruction, transform synchronization and replay | Phantom/miss/stale/duplicate regression suite; native/virtual parity where supported |
| D / P1 | Generic thermal/material/phase/ledger and photon buffer solver, engine-free tests | Conservation, bounded capacity, zero invalid values, phase mass balance |
| E / P1 | Astral Fire mesh/field/lighting binding and reference spell | Both thermal zones and emission visually/shapewise synchronized; dodging and thermal tests |
| F / P2 | SpellDB/Spellgrid scratch recipe and preset migration, fusion, triggers and weapon delivery | Persistence, cost, cleanup and compatibility tests |
| G / release | Full modbot, visual validation, performance profiling, staged native files and documentation | All required gates pass or explicitly remain blocked; no live install without authorization |

## 9. Regression matrix (required)

| ID | Test | Expected |
|---|---|---|
| COL-01 | Fire bolt at distant stationary target | Zero impact before arrival; correct first contact |
| COL-02 | Player/NPC sidesteps projectile | No damage if swept relative geometry misses |
| COL-03 | Fast projectile crosses thin wall | Swept contact; no tunneling or damage behind wall |
| COL-04 | Sphere grazing actual radius/tangent | Accurate classified contact/miss with justified tolerance |
| COL-05 | Spike extends and retracts while target nearby | Growth contact when real; no stale proxy after retraction |
| COL-06 | Rotating blade/branch, moving animated actor | Verified swept motion and target geometry |
| COL-07 | Ring empty center or gap between Astral Fire lobes | No direct contact/field effect in safe gap |
| COL-08 | Different hit spots overlap same actor | Single policy-authorized effect per interval |
| COL-09 | Native visual-only effect + DLL impact | Exactly one damage authorization |
| COL-10 | Shield interception / world occlusion | Earliest appropriate contact with precise geometry |
| COL-11 | Low FPS, step catch-up, interpolation | No early damage, tunneling or visible phantom hits |
| COL-12 | Independent validator on deliberately wrong proxies | Flags both phantom hits and missed collisions |
| TH-01 | Cold and hot targets simultaneously exposed | Heat extracted/deposited in correct patches; ledger conserved |
| TH-02 | Cold-only / hot-only / neither / both | Only validated region interactions; stress follows history |
| TH-03 | No heat source, exhausted Essence, full buffers | Bound or stop conversion, no free energy |
| TH-04 | Humid environment, dry, vacuum, frozen surface | Phase mass conserved; vacuum has no atmospheric ice |
| TH-05 | Adjacent conductive vs insulated patches | Consistent backflow and maintained gradients at cost |
| PH-01 | Allocate portion to light | Reduced available heat; photon debit only once |
| PH-02 | Moving emitter, pulse and impact flash | Actual world location, finite intensity, no implicit damage |
| PH-03 | Reduced flashing, large emitter count | Accessible visual and bounded lighting cost |
| DB-01 | Scratch recipe, save/reload, preset-equivalent migration | Canonical identity and rebuilt valid forms; matching output |
| DB-02 | Fuse two custom spells and trigger fragments | Correct single cast charge; conserved budget, no double impact |
| DB-03 | Drop/expire weapon or projectile; cell transitions | No dangling handles, leaked instances, orphaned lights/forms |
| WPN-01 | Original and available custom gun forms; dual wield | Each projectile starts at actual correct muzzle |
| PERF-01 | Repeated casts, fused swarms and prolonged encounters | Stable resources; measured representative frame times vs baseline |

Run offline unit/property tests including randomized trajectories, energy allocations and geometry edge cases. Include expected failures for unsupported engine capabilities. Use existing modbot harness for in-game tests via normal MO2/SFSE launch (not game EXE directly); connect after the harness is ready or to an existing properly modded game. Do not change player saves without appropriate backups/test save. Confirm actual test commands and results.

## 10. Release, rollback and reporting

- Build using actual local verified pipeline. Public documentation proposes PowerShell `MadScience/build.ps1` and catalog/semantic verification with Python; confirm current commands and their output paths before executing. Compile Papyrus only when necessary; verify native parity if bridge changes.
- Verify plugin integrity, dynamic Form ID lifecycle, payload-zeroing for visuals, configured feature flags, exported functions and compatible runtime. Keep prior build and hashes; do not overwrite live shared DLL held by another agent.
- Stage minimal deltas and manifest (source changes, DLL/ESM/INI/assets, dependencies, version hashes, backups and rollback plan). Generate ESM only if needed and preserve headless reproducibility; no unrelated changes.
- Update actual project TODOs/Agent Hub and make small local commits after passing their gates. No GitHub push. Do not call a feature complete on the strength of a compiled build or screenshot alone.
- Final implementation report: verified modules/interfaces; tests with pass/fail/blocked evidence; remaining migration counts; performance results; installed vs staged status; unverified native limitations and next steps.

**Completion gate:** zero unexplained phantom hits, missed required geometric contacts, invalid field interactions or duplicate effects in the deterministic required suite; reproducible energy balance and correct cost/persistence; successful visible in-game dodge tests; representative performance measured. Failures block release of the affected feature, not unrelated existing gameplay.

## First task for Astra Codex

1. Audit current checkout and active claims. Locate mesh mutation APIs, Flight/Wave/Bloom equivalent, damage and projectile logic, exact native collision/scene capabilities, dynamic recipe/fusion system and modbot.
2. Produce the source mapping and baseline test record. Pick an existing simple moving projectile as the reference; add per-instance evaluated sphere hit spot and continuous collision proof using existing runtime.
3. Validate that a sidestepping target is missed and a wall correctly intercepts the projectile; no instantaneous native hit or invisible damage. Add offline oracle and diagnostic records before integrating Astral Fire.
4. After the gate passes, add reusable thermal transfer, ledger and photon-buffer tests, then integrate the dual-region Astral Fire recipe in the same runtime.

**Do not manufacture engine integration success.** If the current environment has no Windows/Starfield/native source access, implement only what can be verified and record the exact blocked tests for the agent with access.

## 11. Full design scope — general-purpose Weave Projectile Runtime (P0–P3)

This section consolidates the broader design discussions, not only Astral Fire. Use **one reusable, mesh-driven implementation** for spells from all schools. Astral Fire is the first integration showcase; electrical filaments and growing crystals are the next reference cases. The module inventory below names logical responsibilities; first map these to existing implementations, including Flight, Wave, Bloom, Kinetics, native projectile hooks and existing mesh-altering DLL scripts. Do not add a competing implementation for an already-supported capability.

| Layer / logical responsibility | Contract |
|---|---|
| Recipe compiler / SpellDB | Resolve stable recipe/component IDs; validate dependencies and progression; produce immutable executable definition. |
| Cast transaction | Capture delivery and effect configuration, actor, weapon/hand, cost and seed; reserve/commit once. |
| Motion and force integration | Finite movement; gravity, drag, propulsion, steering, orbital constraints, impulses and environmental modifiers. |
| Runtime mesh scripting | Evaluate per-instance node state, emit structural changes and explicit interaction extents. |
| Hit-spot binding / spatial collision | Evaluate world positions and exact shape dimensions; perform swept contact/field checks against moving geometry; no arbitrary damage reach. |
| Energy and matter simulation | Maintain shared energy ledger, component reservoirs, heat/charge transfer, containment, matter source/sink accounting. |
| Interactions | Resolve contact, explicit field exposure, projectile-to-projectile, surface, shield, trigger and environment behavior in chronological order. |
| Visual/engine integration | Update native or virtual representation, materials, particles, lights, impact and residual assets; visuals track simulation. |
| Validation | Independent collision oracle, damage evidence, replay and performance metrics. |
| Lifecycle | Resource ownership, generation-safe handles, cell/save transitions, dynamic definition references, deterministic teardown. |

### 11.1 Non-negotiable distinctions

- **A hitscan is a query, not a delivery model.** For a traveling spell, a hitscan may sample only the actual distance swept by a bound moving hit spot. A ray from the caster all the way to an intended target is forbidden as a traveling-projectile damage shortcut.
- **The projectile is the moving simulated structure.** Its native/virtual/hybrid object-management strategy must not change gameplay, travel time, dodging, targeting rules or damage.
- **Field interaction is not physical contact.** Heat, pressure, gravity or electrical exposure may have a clearly represented larger boundary. Decorative glow, bloom, transfer filaments, particles or camera-dependent alpha thresholds are not automatically damaging.
- **One source of truth.** Simulation and renderer consume matching evaluated component states. Native visual representations must not apply a second hidden payload. A fake visual with stationary or caster-origin hitscan does not satisfy this specification.
- **One runtime, many recipes.** A spell is not a new behavior engine. Existing spell effects, targeting, delivery, duration, scaling, resource cost and modifiers must combine through reusable data definitions, with a distinct runtime ID per construct, not a new form per moving instance.
- **Fictional game physics.** Thermal, charge, light, gravitational and spatial effects are approximations using consistent units, explicit limits and gameplay tuning. Do not claim an accurate model of real injury, material destruction, Starfield internals or exotic physics.

### 11.2 Proposed shared executable recipe model

Use actual existing schema/compiler; this is an illustrative contract, not an instruction to create a competing SpellDB or rename working keys.

```text
ResolvedWeaveDefinition (immutable)
  StableRecipeID, SchemaVersion, RecipeDigest
  Delivery
    ShapeAssetKey, MotionComponents[], WeaponProfile
    InitialSpeed, GravityResponse, Lifetime, MaxRange
  Structure
    Nodes[] / procedural components / enabled intervals
    ContactBindings[] and FieldBindings[]
    MeshEvolutionComponents[]
  Effects[]
    InteractionKind, component references, material rules,
    energy allocation, damage/status mapping, per-target policy
  Resources
    ArcaneEssenceCost, Capacity, WorkBudget, ChildBudget
    EnergyReservoirs[], MatterReservoirs[]
  Targeting / Filtering
    Faction/caster policies, validated LOS and acquisition rules
  TriggerGraph
    OnSpawn, OnImpact, AfterRange, AfterTime, OnExpire,
    proximity/exposure/depletion/environment (as supported)
  Modifiers
    resolved values and constraints; canonical order and RNG seed policy
```

Meta-data and recipe labels belong to Arcane Conduit; generic execution belongs to MadScience. Resolve references during recipe compile; detect missing node/component IDs, unknown parameters, cycles without termination, unsupported adapters, negative/NaN ranges and incompatible modifiers before casting. Trigger graph branches and child budgets are bounded by the existing compiler/runtime limits or explicit measured limits. Recipe digest excludes runtime form IDs, engine pointers and random instance IDs. Version migrations preserve the old recipe's meaning; report unavailable components rather than misleadingly mapping them to unrelated static effects.

### 11.3 Runtime instance and ownership model

A projectile can have multiple shapes with independent transformations and energy/phase state:

```cpp
// Proposed data-only contract; use existing maths and handle types.
struct WeaveMotionState {
    Vec3 position, previousPosition;
    Vec3 velocity, acceleration;
    float mass, age, maxLifetime;
    float gravityFactor, dragFactor;
};

struct WeaveComponentState {
    ComponentID component;
    MeshNodeID node;
    TransformSnapshot previous, current;
    ShapeSnapshot previousShape, currentShape;
    float activationStart, activationEnd; // inside current step
    ReservoirID energySource;
    InteractionKind kind;
    uint64_t geometryRevision;
};

struct WeaveIdentity {
    WorldGeneration world;
    RuntimeID instance;
    CastID cast;
    RecipeID canonicalRecipe;
    ActorHandle caster;
    WeaponHandle weapon;
    Hand hand;
    MeshInstanceID mesh;
    OptionalEngineReferenceHandle nativeRepresentation;
};
```

A mesh component may have an independently moving tip, elongating filament, rotating body, retracting tendril, expanding envelope or broken-off fragment. Use actual local-to-world transforms of that component and interpolate/bound its motion, not just its parent's translation. Do not preserve a raw NiNode/BSGeometry/Havok pointer after the owning object unloads. Retain only engine-proven handles while live and validate generation at commit. Shared immutable geometry and material data may be pooled; all mutable transform/visibility/vertex data and energy are per-instance.

A successful launch assigns identity and snapshots once, spawns/attaches a representation, installs hit-spot bindings and enters the update pipeline. On failure, roll back reserved cost and dispose partially created objects. On impact/expiry, retire component effects, detach/release visual/physics/light handles and release recipe references exactly once. At cell transition, pause/save only explicitly supported effects; generally destroy transient projectiles and prevent stale delayed events from damaging anything in the new world.

### 11.4 Engine adapter capability matrix

Insist on explicit capability discovery for the installed Starfield/SFSE/CommonLibSF build. The following are candidate operations, not confirmed APIs:

| Capability | Preferred integration | Safe fallback if unverified |
|---|---|---|
| Native missile spawning/launch | Existing verified launch/hook and native lifetime | DLL-owned virtual construct using approved visual-reference creation |
| Muzzle → world transform | Live per-hand, per-form weapon node | Verified equivalent engine transform; otherwise cancel with diagnostic |
| Native impact observation | Verified native callback/contact info | Simulated contact through proven world/actor query interface |
| Swept sphere/capsule/convex | Verified continuous shape query | Localized rays as broad-phase + independently validated exact shape narrow-phase |
| Actor/target geometry | Verified current collision/animation snapshots | Documented supported proxies validated against actual engine shape; unsupported interactions disabled |
| World/terrain/shield obstruction | Verified static/dynamic collision queries + filters | Do not permit unverified through-wall damage; disable affected behavior |
| Scene node update | Existing MadScience transform and asset hooks | Independent authored nodes/visual bindings; no invented deformation hook |
| Runtime geometry deformation | Verified instance-local render buffer update | Bounded transform-controlled components; no shared vertex writes |
| Dynamic lighting | Existing verified native light creation/update/lifetime | Emissive representation at correct emitter position; no invisible gameplay effect |
| Environmental properties | Verified planet/cell/zone data and explicit metadata | Configured, tagged fallback; unknown distinct from dry/vacuum |
| Apply effect/force/damage | Existing validated actor/effect/kinetic API | Log unsupported effect; no raw form mutation or hidden native payload |

CommonLibSF's publicly documented types are investigatory starting points, not guaranteed stable APIs: https://github.com/libxse/commonlibsf. Inspect local dependency checkout, headers, runtime version, verified hook/relocation history and existing call sites. A type named Projectile or PlasmaProjectile is not proof that a dynamically mutable projectile, query or launch API is usable.

### 11.5 Motion components, steering and forces

Retain existing working integration; use fixed-step semi-implicit Euler for the baseline if no superior existing solver is available:

```text
v_next = v_old + (g_local * gravityFactor + propulsion + drag + steering + externalForces/mass) * dt
x_candidate = x_old + v_next * dt
```

A movement candidate is not a committed endpoint; resolve swept contacts first. Use a bounded, measured maximum timestep/catch-up strategy that cannot lead to an unswept jump. Define behavior for pause, local time effects and time dilation according to the existing scheduler. Use game simulation time instead of wall-clock for gameplay; timestamps in logs may include both.

| Motion/delivery component | Expected behavior |
|---|---|
| Linear / propelled | Finite straight flight with optional propulsion and gravity compensation cost. |
| Ballistic | Gravity and drag influence trajectory; local planetary gravity, not a hardcoded Earth constant. |
| Oscillating / spiral | Bounded phase, frequency and amplitude; sweep actual curved motion including geometry rotation. |
| Limited homing | Acquire only an allowed target; cap turn rate/acceleration; overshoot when appropriate; no teleport/hit guarantee. Loss of target follows configured ballistic/reacquire policy. |
| Orbit | Independent moving construct with angular limits and explicit center/anchor; empty center remains safe. |
| Surface following | Requires verified terrain/contact queries; remain physically within supported contact distance. |
| Pierce | Resolve each actual crossed object once per policy; deduct required energy/momentum budget before continuing. |
| Bounce / ricochet | At true time of impact, use verified surface normal and configured loss; never silently hop to a new enemy. |
| Cluster / fragmentation | Spawn children at actual fracture positions with divided energy/state and independently tracked mesh shapes. |
| Tether / chain | Finite extension and retraction, constrained length; charge effects only where live filaments reach. |
| Sustained beam / wave | Explicit truly sustained beam or advancing wave, with visible geometry, bounded reach and occlusion. Traveling projectile recipes must not inherit instantaneous beam semantics. |

Gameplay speed targets for initial dodge tests, **not Starfield engine defaults**:

| Reference construct | Proposed initial speed (m/s; convert validated units) | Design |
|---|---:|---|
| Fire orb | 10–20 | Slow thermal projectile |
| Astral Fire | 18 (tune) | Linked, moving hot/cold lobes |
| Ice shard | 20–35 | Ballistic or straight; narrow precise shape |
| Electrical bolt | 25–45 | Finite-speed charged construct; branches evolve independently |
| Plasma bolt | 30–55 | Contained, fast; limited guidance |
| Seeking spark | 8–18 | Dodgeable, bounded homing |

For test calibration, 30 m/s across 15 m takes 0.5 s without acceleration. At 35 m/s and 120 Hz, a step covers ~0.292 m: a projectile of radius 0.15 m needs swept coverage even at that tick rate. These are simulations in chosen game units, not assumptions about actual engine units. Default gravity response should be nonzero for applicable constructs (e.g. proposed 0.35 for Astral Fire); any active gravity compensation should be explicit in recipe and budget.

### 11.6 Spatial collision algorithm — detailed contract for hitscan fallback

**Author geometry, then query it:** Each damaging region has a declared shape source. For spheres, the current radius is the true evaluated world radius when scale is uniform; under nonuniform scale it is not a single exact sphere. Bind ellipsoid/convex shape or precise equivalent rather than enlarging all directions to the maximum axis. For a capsule, derive centerline endpoints and thickness from authored/evaluated local geometry. For procedural branches, use each segment's current endpoints, radius and lifetime. For flames, explicitly author/calculate the spatial energy boundary and represent that boundary visually; do not derive damage from bloom or a bounding AABB.

For a spherical localized hitscan example, let the spot center travel from A to B with previous and current radii r0/r1 during a tick. Broad-phase candidates come from a swept expanded bound including relative actor motion. Narrow-phase checks the actual time-varying sphere against the target's time-varying shape using verified queries or an analytic solver. The valid overlap is within an actual evaluated radius at a simultaneous time; not an arbitrary radial damage sphere about a ray endpoint. A set of positive sample rays is not a proof that irregular geometry was intersected. When a candidate is behind an obstruction, evaluate the intervening geometry before effect delivery.

```text
for each active projectile:
  propose next authoritative state and evaluate node/shape snapshots
  candidates = broadphase(swept_component_bounds, target_motion_bounds)
  for each relevant component and candidate:
    if filtered: record exclusion
    else:
      contact_intervals = narrowphase(previous, current, target_previous, target_current)
      if indeterminate: record and do not authorize damage
      if valid: add time-sorted interaction evidence
  resolve earliest stopping contact and recalc remainder (bounce/pierce/etc)
  integrate union duration for continuous field exposures before that stop
  debit shared energy and commit effects through a single authority
  update representation at accepted state/contact time
  retire expired components and process authorized children
```

Avoid endpoint-only overlap, oversized radius union over a whole trajectory, straight-line shortcut across an orbit, wrong local-to-world scale, ignoring branch retraction, last-frame stale collider, target snapshot from the wrong tick, and damage before a visual reaches the target. Rotation/deformation may require conservative advancement or subdivision; bound approximation error by motion/mesh state and verify narrow-phase contacts. If engine-only raycasts are used, they must be limited to motion range with a geometry-aware second check; they are never a full-range targeting lookup used for contact damage.

**Contact vs field:** A sphere/capsule approximating visible crystal solid geometry authorizes only crystal contact. Cold or hot energy boundaries authorize only their own thermal transfer effects. A field that is designed to pass through certain material must explicitly encode and visually communicate its occlusion/material policy. A legitimate electrical arc must have its own resolved path, length and energy/exposure, not rely on attachment to a target to prove a hit.

**Timing and rendering:** Record physics timestep, geometry revision, previous/current visual transform and presentation timestamps. Interpolation must use accepted states, not a predicted position beyond a wall. Apply impact visuals at time/location of contact; test frame hitches and different display refresh rates. If engine renders behind physics, synchronize the effect presentation or choose an explicitly verified prediction strategy without early damage; never mask the issue by widening hit radius.

## 12. Additional reusable spell families (after Astral Fire reference slice)

These are the broader project design directions, not scope for the first code change. Deliver as existing recipe migration and reusable component extensions, not individual special-purpose projectile engines.

| Family/component | Physical gameplay mechanism | Visible structure and contact |
|---|---|---|
| Electrical | Stored charge/energy, conductivity, localized discharge and bounded absorption | Finite-speed energy core plus growing/dynamic filaments |
| Ice/crystalline | Ballistic mass, crystal growth, freezing, fracture, limited abrasion | Spikes with accurately fitted solid shapes; independent fragments |
| Fire/thermal | Bounded deposition, ignition/status, heat spread where supported | Moving fire envelope or explicit persistent field |
| Plasma | Contained energy, thermal transfer, instability and defined dissipative breakup | Core + containment envelope; avoid arbitrary invisible splash |
| Kinetic | Momentum and energy transfer, ricochet and penetration | Real contact shape; impact only at swept intersection |
| Gravity | Bounded attraction/repulsion and trajectory perturbation | Explicit represented field, not invisible global influence |
| Water | Cohesive moving mass, splashing, material/moisture supply | Fluid-shaped proxy/segments and explicit affected surfaces |
| Wind/pressure | Local pressure field and momentum exchange, dispersal | Advancing pressure envelope/ribbon with clear boundary |
| Poison/aerosol | Bounded contamination and dispersed exposure | Liquid/visible cloud; material and occlusion rules |
| Spatial | Localized redirection or displacement per supported mechanic | Explicit spatial distortion boundary; no damage on invisible shortcuts |
| Temporal | Local gameplay time modifier, bounded rate | Visible region with clear entry/exit and lifecycle, not wall-clock corruption |

### 12.1 Electrical weave — moving bolt, then electrical interaction

Treat lightning as a moving, electrically active **fictional contained construct**, not an instant full-range arc with late visual decoration. The visible core has a finite trajectory and the emitted branches evolve from its actual location. Lightning's local contact/discharge mechanisms may be quicker than the traveling core, but must be spatially valid, visibly communicated and independently dodgeable where designed.

Illustrative logical asset:

```text
ElectricalProjectile_Root
  Core
  ForwardFilament
  ArcBranch_01 ... ArcBranch_N
  EnergyEnvelope
  DischargeRegion
  DischargeEmitter
```

Generic state: stored electrical energy/charge, effective capacitance, leakage, containment, maximum local arc range, arc growth/retraction speeds, conductivity profiles, discharge limits and allowed harvest sources. In an abstract capacitive model, V=Q/C and E=Q^2/(2C); keep valid positive C and consistent state, use actual energy transfer rather than voltage alone for gameplay. Use one authoritative reservoir; a branch only spends its allocated energy. These are conceptual formulas, not verified Starfield mechanics or a real-world injury model.

- Use verified local scene/material snapshots and allowed conductor candidates. No acquisition of hidden targets through barriers unless actual recipe and valid path explicitly allow that behavior.
- Advance a branch tip toward a compatible target at bounded extension/steering rate; stop/retract/switch following the configured rules. Example tuning: core 30 m/s; filament extension 12 m/s. Sweep the live filament segments as the core travels and branches grow.
- Contact only when actual filament/contact region reaches valid geometry. A separately modeled short discharge may occur across a locally valid visible path inside its configured region; debit energy at the actual time and render that path. Target leaving the reached region before contact can avoid the hit. Never use a remote actor ID as proof of current contact.
- Energy absorption/charge harvesting must come from a verified compatible source state, subtract source energy, apply efficiency/limits, and respect containment capacity. Leakage/flash/discharge cannot double-credit the same charge.
- Validate branch spawn/retract, moving core + moving branch, conductive vs insulated target, occlusion, swept target dodge, limited repeated discharge and finite lifetime. Make the same binding system reusable for tethers, chain lightning, arc shields and other filament shapes.

### 12.2 Crystal and energy-shape references

- **Ice Spike Wave:** primarily kinetic/crystalline contact with secondary cold effect; actual elongating spike geometry governs hits. Grow crystal components by allocating available mass/energy, fracture on a configured true impact, generate child fragments with separate IDs, divided budgets and finite gravity-influenced motion. No phantom damage from entire empty wave envelope.
- **Conventional ice:** manipulates/freezes available matter or creates fictional material via an explicitly funded recipe. Keep it distinct from Astral Fire's heat-pump/photonic identity.
- **Orb/cluster:** radius or multiple independently moving lobes derive from actual evaluated state. Preserve holes and gaps. Splitting changes size/energy distribution rather than creating independent full-strength copies.
- **Ring/ribbon:** use segmented oriented contact shapes following the curved/expanding shape. Ring center and areas between relevant segments remain non-damaging unless an explicit field exists.
- **Containment/plasma:** balance energy capacity, geometry scale, destabilization and release. Detonations are explicit expanding visual fields with actual triggering contact and finite lifetime.
- **Gravitational constructs:** apply bounded force to valid objects/projectiles inside an explicit represented field; all required operations are verified native physics or the existing simulation, not arbitrarily drawn damage numbers.

### 12.3 Inter-weave interactions and fusion outcomes

Add a generic interaction resolver only after basic motion, collision, energy and lifecycle gates. Detect interactions between evaluated projectile/field components using spatial broad-phase and relative swept geometry. Stable pair key and chronological order prevent A→B and B→A resolving the same transfer twice. Interactions may change state and trajectory for remaining time in the tick; recompute affected bounds. If native projectile state cannot be safely changed, do not fake a physics result by applying remote damage.

| Pair | Candidate emergent result (gameplay abstraction) | Budget/validation |
|---|---|---|
| Fire + ice | Melting, steam, reduced heat/ice mass | Conserved heat and matter; valid proximity/contact |
| Electrical + water | Local conductive transfer / branching | Valid conductive path; finite charge |
| Gravity + projectile | Deflection, attraction or repulsion | Explicit range and bounded force |
| Wind + flame | Deflection, dispersal, containment stress | Energy/mass partition for children |
| Ice + kinetic | Fracture and fragment momentum | Actual collision and finite energy |
| Spatial + projectile | Redirection/displacement | Verify entry boundary and permitted exit; no unintended teleport-to-target damage |
| Electrical + electrical | Energy exchange, repulsion or discharge | Single pair transaction; loss/containment rules |
| Shield + projectile | Reflect, absorb, dissipate or stop | Actual shield contact; energy/ownership and ability-specific rules |
| Temporal + projectile | Change local integration rate/trajectory | Bounded simulation-time mapping; no duplicate triggers |
| Astral Fire + water | More moisture for freezing/melting | Explicit supplied mass |
| Astral Fire + gravity | Move matter/construct into a thermal region | Genuine bounded physical interaction |
| Astral Fire + electrical | Conductive interactions depend on wet/frozen material | Separate independently authorized electrical and thermal budgets |
| Astral Fire + fire | Competing temperature fields / possible steam | Resolve resulting temperature, not independent duplicated HP damage |
| Astral Fire + kinetic | Physical crystal fragmentation | Ice contact and conservation |
| Astral Fire + wind | Dispersed/moving smaller thermal constructs | Share energy and matter |
| Astral Fire + containment/absorption | Longer stability or compatible recovery | Capacity, efficiency, work, legitimate source debits |

These pair behaviors can arise both from separate projectiles interacting and from Spellgrid fusion, but the two are not identical: fusion creates one composed definition with one cast transaction; in-flight interactions occur only when actually interacting structures reach each other.

### 12.4 Reusable visual archetypes and mesh scripts

Prefer modular original assets and existing mesh scripting technology. Establish an asset manifest keyed by logical shape/component role rather than requiring a model per spell.

| Archetype | Reusable nodes / parameters |
|---|---|
| Orb | Core, containment, envelope, emitters; radius, rotation, intensity |
| Filament | Node-to-node path, branch root/tip, thickness; curvature and growth |
| Crystal | Core, individually controlled spikes/clusters; length, orientation, mass, fracture |
| Ribbon | Segment chain; curvature, width, twist, active interval |
| Ring | Independent arc segments, central hole; expansion, thickness, spin |
| Cluster | Independent lobes/children; distribution, fragmentation state |
| Flame | Evolving lobes, branch curves, thermal boundary, emitters; shape and stability |

Audit whether existing DLL mesh scripts alter scene nodes, actual vertex buffers or both. Choose the low-cost verified path: independently transform/rotate/scale authored nodes first; use true per-instance vertex deformation only if proven safe and required for quality/contact. Starfield NIF and external .mesh assets must be authored and verified in the actual game pipeline. Suggested source reference for asset investigation (not engine API proof): https://baddogskyrim.github.io/BethesdaLibrary/game-specific/starfield/meshes/.

Preserve source meshes, naming compatibility and working visuals. Use the user's toolkit at `D:\games\Ai assisted toolkit` (verify local path and AGENTS instructions), GPU queue where applicable, and original concept → Trellis base (if suitable) → manual cleanup → proper game-format integration. A Trellis/GLB generation alone is not an implemented Starfield effect. Procedural structures may be better authored as original controlled meshes than reconstructed from a picture. Validate topology/winding, bounds, pivots, node names/IDs, independent transform behavior, materials/transparency, emissive response, all animation extrema, collision/field fit, export compatibility and runtime cleanup. No unnecessary replacement of existing good assets.

Keep a versioned manifest containing asset paths/hashes; named control nodes and roles; local-space transforms and dimensions, shape source/metadata, interaction kind and visual-only flag; allowed deformation ranges; materials/lights; required adapter capabilities; fallback and tests. Treat missing required binding as failure, not permission to enlarge a generic hitbox.

## 13. Astral Fire — expanded thermal/photonic design and implementation contracts

This extends Section 5. **Final user-approved direction:** Astral Fire creates a hot region by leaching thermal energy from a different region, with Frostburn resulting from the net thermal stress; it can additionally convert that harvested heat into flashes of light. The original cold-only idea is superseded, not a separate requirement to implement as default Astral Fire. The name Astral Flame was also used during design; resolve the existing recipe/display identity before migration, and retain compatibility aliases if needed.

### 13.1 Spell lifecycle and visuals

1. On casting, a verified weapon muzzle emits a compact luminous weave through a Caelumite-based focus. Arcane Essence supplies bounded transport/containment work. Cold and hot regions begin independently bound, connected by a nondamaging energy-transfer network.
2. During flight, the construct twists and stretches; cold portions remove heat from actual materials/environment. Ambient moisture can crystallize around the cold flame. Hot portions receive allocated harvested heat and cause melting, vaporization or heating where actual transfer is validated.
3. Cold-flame branches and separately controlled ice clusters evolve with thermal state; hot flame and heat-distortion visuals reflect deposition. Some crystals detach, enter warmer zones or return to ambient temperature after the field moves away. No water creation in vacuum, and no freezing simply because the material is colored blue.
4. Photon emitter glows while active and releases occasional white/violet or prismatic flashes from **the current moving emitter location** as the buffered energy permits. Light scatters visually through ice, where supported, and lights nearby surfaces; it doesn't automatically inflict damage.
5. On contact, whichever local region or crystal actually reaches a target applies its authorized interaction. A near miss remains a miss; the hot or cold lobe can pass separately. Different patches of an object can heat and cool concurrently, and sequential exposure can generate gameplay thermal cycling.
6. On expiry, release explicitly authorized residual heat/light and remove active damaging hit spots and fields. Residual frost/heated surfaces/crystals must be represented and have their own state/lifetime/ambient relaxation. Meltwater or vapor is an optional visual/gameplay representation only where supported; do not claim persistent native environmental changes are implemented if only VFX exists.

Suggested controls: `AstralCore`, `CryonicRegion/ColdFlameBranches` (3–5 independently adjustable branches), `CrystalCluster_01..05`, `ThermalRegion/HotFlameBranches`, `HeatDistortion`, `EnergyTransferFilament_01..03`, `PhaseTransitionRegion`, `ResidualFrostEmitter`, `FragmentEmitter`, `PhotonicEmitter/RadiantCore/FlashEnvelope/CrystalRefraction/DynamicLightAnchor`. Use existing asset node names/structure where present. The shape system can express independent separation, rotation, hot core/cold envelope or inverted arrangement without new base records. Default suggested visual is a twisting dual-region construct, not a mandatory exact topology.

### 13.2 Thermal solver reference interfaces and order

Suggested engine-free model, to integrate into the verified existing runtime rather than create a parallel spell database:

```cpp
struct ThermalPatchState {
    MaterialProfileID material;
    double temperatureK;
    double storedThermalEnergy;
    double effectiveHeatCapacity;
    double liquidMass, frozenMass, vaporMass;
    double accumulatedGameStress;
    // last sampled state, valid region, generation, exposure history, lifetime
};
struct ThermalWeaveState {
    ReservoirID arcaneWork, thermalBuffer, photonBuffer;
    RegionBindingID cryonicRegion, hotRegion;
    double extractionLimitPerSecond, workLimitPerSecond;
    double maxTransfer, bufferCapacity, containment;
    // allocation profile, material/environment context, pulse state, revision
};
```

A thermal region's spatial shape/pose comes from shared mesh evaluation, not its temperature field alone. A patch or coarse surface volume owns state and material profile. Rather than inventing a universal material-temperature API, use verified native data if accessible and explicit configurable proxies with known limitations otherwise.

Per solver substep:

1. Consume independently validated cold and hot exposure intervals and relevant environmental/material snapshots. Limit each energy request by actual exposure time, contact area/material response, available thermal excess, capacity, configured extraction/deposition rates and work.
2. Reserve transport work; obtain feasible heat extraction from bounded local sources and credit a *single* ledger transaction. No valid source = no harvested heat; no free energy from static atmospheric profile per tick without an explicit bounded inflow/source.
3. Allocate accepted energy to hot receiving patches, thermal storage, photon conversion and defined losses. Keep minimum hot-side and nonzero light-conversion capability in base recipe (actual emissions occur only when energy permits); other profiles may adjust within recipe limits.
4. Resolve valid hot region deposition and any backflow/conduction, adjusting opposing transfers via the same accounting. Material/environment receiving capacity and propagation are finite.
5. Apply phase transitions and material relaxation; convert thermal history to bounded existing gameplay damage/status/effects. A patch receiving both opposing regions has a net temperature trajectory, while distinct patches can preserve gradients.
6. Update containment/instability, visual crystal masses and branch intensity. Advance photonic pulse accumulator; debit committed emission energy exactly once and issue timestamped/bounded VFX/light commands.
7. Commit the per-step ledger; assert conservation and valid state. On violations, quarantine/fizzle affected interaction with diagnostic evidence rather than continue a runaway loop; no incomplete debit/credit mutation.

Energy accounting example: if 500 fictional units are extracted and 100 units of work are converted into the weave, the total account is 600 units. A proposed allocation of the **harvested 500** is 200 hot, 175 photons, 75 storage, 50 defined waste; allocate the 100 work through separately explicit output/maintenance/loss rules. If there are no other energy sinks and all work is deposited on the hot side, the hot contribution is 300 rather than the original cold+work model's 600. This demonstrates that photons and storage trade off against heating; do not credit 600 heat and 175 light from the same inputs.

Temperature response uses an explicit enthalpy/heat-capacity curve (fictional game model). Heat capacity is finite and positive. During freezing/melting use a bounded phase-energy transition rather than incorrectly changing temperature and mass for the same transfer twice. Material heat flux/thermal conduction between patches should debit one and credit the other, with bounded time-step stability. Ambient exchanges and stored/extracted environmental heat are named ledger sources/sinks. For high gradients, reduce heat-pump transport efficiency rather than extracting unlimited energy for fixed work. Record ledger residual with configured numerical tolerance using relative/absolute tolerances suitable for the chosen game units.

### 13.3 Environment and material profiles

| Environment | Intended behavior | Required evidence |
|---|---|---|
| Humid warm atmosphere | Transient crystal growth and melting, condensation or steam in warmed area | Actual/profile moisture reservoir and available heat |
| Dry atmosphere | Cold field still operates, fewer/no airborne crystals | Dry profile; no fabricated water |
| Vacuum / airless moon | Exotic weave and emitted light persist; no atmospheric frost or ordinary airborne steam | Explicit vacuum pressure; contacted matter only |
| Frozen planet | Lower available thermal excess for comparable configured floor; localized hot-side melting | Environment thermal limits and patch state |
| Hot industrial room / metal surface | Greater potential heat source but limited work, heat capacity and sinks | Verified surface/profile and bounded extraction |
| Insulated armor/equipment | Reduced effective heat transfer per material rule | Explicit material resistance profile |
| Conductive metal wall | Coupled hot/cold patches oppose temperature separation through backflow | Conserved patch conduction |
| Organic actor material | Gameplay thermal exposure and stress/status only | Existing damage/status pipeline and actor resistances |

Temperature, relative humidity, pressure, atmospheric composition, effective matter supply, gravity and material type are distinct data fields with source/provenance. Use explicit unknown/approximate values when game data is limited; do not let a missing humidity property become arbitrary snow everywhere. Test field motion over surfaces, not only stationary actors.

### 13.4 Frostburn gameplay semantics

- Cryonic Flame extracts heat while Astral Ember deposits it elsewhere; neither is simply an unconditional HP payload.
- Map bounded actual thermal transfer and modeled temperature history into existing Cryonic, Thermal and Frostburn effects. Preserve the original intended increased Frostburn when the same affected structure experiences sufficiently distinct adjacent hot/cold patches or sequential thermal changes.
- Thermal cycling/gradients must arise from tracked state: actual contacted patch, previous and current temperature, durations, changes, material-specific relaxation and previous phase transitions. Do not grant a universal bonus merely because both region IDs touched an actor, and don't deny stress if two adjacent patches have real gradients while their average is unchanged.
- Treat this as fictional gameplay damage/status, not a real physiological predictor. Balance stress separately from transfer and limit it by recipe/energy/exposure policy. Respect resistance and existing actor status application rules. No double-spending heat and no universal leftover impact multiplier.
- Use clear VFX/status feedback: cold frost on cooled surfaces, warm glow or heat distortion where deposited, actual freezing/melting transitions when simulated. Any lingering slow or thermal field is an explicit recipe effect with lifetime and valid cause.

### 13.5 Photonic emitter behavior and safeguards

Proposed buffer fields: stored photonic energy, normalized conversion share, bounded capacity, flash threshold, pulse duration, emitted-energy remaining, minimum pulse spacing and visual mode. Example illustrative threshold 100 fictional energy units and pulse duration 0.06 s; final values need engine/render and accessibility tuning. An emission event is linked to a timestamp, emitter transform, buffer ID, exact energy and cast/instance ID. Pulse emission subtracts its selected energy once; subsequent frames distribute that already-reserved pulse budget. Prevent multiple threshold crossings in one tick from spawning unbounded lights; cap and retain backlog subject to capacity or use an explicit overflow sink.

| Emission mode | Behavior |
|---|---|
| Passive luminescence | Sustainable glow driven by allocated emission rate |
| Radiant pulse | Release accumulated photon-buffer energy at threshold/valid trigger |
| Impact flash | Optional bounded discharge on validated impact |
| Crystalline emission | Refraction/scattering appearance from existing crystal state (no second energy payload) |
| Continuous luminescence | Smooth emitted light in place of flash bursts |
| Directional/spectral | Optional future custom spell component; default visual-only |
| Residual afterglow | Release remaining energy gradually according to explicit expiry policy |

Light propagation is not the same collision model as a traveling crystal/thermal region; illumination may extend beyond the projectile, but is not direct-contact damage. An optional future photonic gameplay effect would need its own explicit emission geometry, attenuation/occlusion and effect contract. For the base spell, keep the emitted light a visual consequence, not automatic flashbang/damage. Reduced-flashing mode should prevent rapid/high-contrast repetitive flashes and preserve gameplay geometry and underlying energy accounting. Use limited pooled local lighting/emissive fallback; do not assume native support for arbitrary light mutation.

### 13.6 Spellgrid modifier contracts for Astral Fire

All parameters must be validated, participate in cost/capacity/auto-balancing and preserve total energy/matter budgets. The following are candidate reusable modifiers, not established IDs or requirements to implement every item immediately.

| Modifier | Changes |
|---|---|
| Increased extraction / energy density | Raises bounded transfer rate or concentrates existing work; no free heat |
| Expanded envelope / compression | Changes actual visual and evaluated region geometry; energy density and cost reflect change |
| Thermal Separation | Independent regions farther apart subject to transport/range/containment limits |
| Thermal Inversion | Exchange hot/cold geometry assignments; preserve current ledger and actual thermal history |
| Thermal Oscillation | Periodic switching of active hot/cold assignment through validated state transitions |
| Thermal Vortex | Rotate region poses and sweep actual curved movement |
| Cryonic / Thermal Dominance | Alter allowed output allocation and concentration, no duplicate budget |
| Thermal Anchor / Tether | Attach one/both regions to valid surfaced/reference positions; detach on handle loss/range |
| Thermal Shock | Tune bounded thermal-stress behavior to actual temperature changes, not a universal damage bonus |
| Thermal Insulation | Reduce modeled unwanted backflow at cost |
| Crystal Stabilization | Spend energy to alter crystal persistence |
| Flame Fragmentation / Multi-Zone | Create distributed linked zones or children sharing budget rather than full clones |
| Thermal Reservoir / Delayed Discharge | Temporarily store extracted heat and use actual configured trigger |
| Thermal Recirculation | Explicit work/efficiency accounting; no infinite Essence via re-harvesting |
| Selective Transfer / absorption | Apply material/source eligibility; actual source debit and finite capacity |
| Increased velocity / persistent weave | Alter motion or explicit visible remaining lifetime; reflected balance and resource cost |
| Photonic Concentration / Radiant Pulse | Adjust energy threshold, duration, allocation; finite light budget |
| Continuous Luminescence | Shift pulse allocation to sustained emission |
| Spectrum Control | Adjust visual emission spectrum; gameplay effects require separate verified component |

Balancing UI should show buildability, cost/capacity, estimated speed/range, relative hot/cold arrangement, chosen output shares, storage/flash behavior, compatible trigger roles, and constraints. Saved recipes should reproduce the same configured behavior with deterministic seeds where required. Do not present prototype tunables as final player-facing damage stats.

## 14. Validation, test harness and diagnosis — expanded plan

### 14.1 Independent spatial validation

A validator must observe **all** authorized effects and independent geometric candidates, not just engine callbacks reporting successful hits. Add classification for collisions without damage (e.g. world collision or filtered contact), non-damaging visual intersections, valid explicit field exposure, invalid field exposure, correct clean miss, phantom hit, intentionally filtered interaction, missed contact, stale shape revision, duplicate effect, timestamp mismatch, visual mismatch and insufficient data.

Record a signed surface separation where supported; positive separation means apart, zero contact, negative penetration. A numerical tolerance (illustrative 0.01 units only after choosing a verified game unit basis) handles precision but does not enlarge gameplay geometry. Tangency contact policy, one-sided surfaces, filtering and non-solid components must be explicit. Compare the entire swept interval at matched times, not original asset bounds or a screenshot. Include geometry/pose snapshots and error bounds, evaluate relevant actor/target shapes and perform independent narrow-phase checks; do not use the production proxy itself as the sole oracle.

Suggested diagnostic overlay colors:
- Blue: evaluated visible/physical geometry.
- Green: actual collision proxies and correct contacts.
- Red: phantom hits or invalid effects.
- Yellow: visually/geometrically missed collisions.
- Purple: explicit field boundaries and legitimate field interactions.
- Distinct label for indeterminate or stale data.

Enable release lightweight evidence checks, diagnostic sampled checks, full developer validation, automated exhaustive controlled scenarios, offline replay. Do not run expensive full-triangle tests on every projectile every gameplay frame. Diagnostic-only proxy correction suggestions must identify offending mesh/component and replay both misses and hits before a developer accepts a new definition.

### 14.2 Additional regression tests (supplement Section 9)

| ID | Case | Pass criterion |
|---|---|---|
| COL-13 | Same base mesh used by multiple concurrent instances | No shared transform/geometry mutation |
| COL-14 | Nonuniform scale, node offset, independent branch extension | Evaluated shape matches actual world pose and dimensions |
| COL-15 | Projectile rotates/curves mid-step near target | Actual swept curve; no enclosing-volume phantom hit |
| COL-16 | Initial overlap, zero speed, grazing contact, changing radius | Correct oracle outcomes; finite numerical values |
| COL-17 | Target crosses projectile path between samples | Relative-time sweep records only simultaneous contact |
| COL-18 | Shrinking/disappearing spot, expired/removed target | No stale hit spot or use-after-free |
| COL-19 | Piercing hit followed by wall, ricochet and fragment | Chronological impacts; recompute remaining motion; shared energy |
| COL-20 | Transparent visual trail, energy ring and decorative filament | No contact damage from visual-only geometry |
| COL-21 | Valid explicit field vs field falsely tagged as valid | Region, exposure and obstruction independently checked |
| COL-22 | Crouched/sprinting/animated NPC or player | Correct relevant target collision, no hit outside shape |
| COL-23 | Native/virtual/hybrid replay with same recipe | Comparable timing and interaction semantics within documented tolerances and supported adapters |
| COL-24 | Bad/unknown engine capability, missing muzzle or geometry binding | Safe failure and diagnostics, no unintended effect/charge |
| COL-25 | Visual pipeline hiccup and different FPS | Impact visual/location aligned; no damage before valid travel |
| MOT-01 | Launch 15 m, 30 m/s calibration case | Expected time within timestep tolerance after unit conversion |
| MOT-02 | Multiple planetary gravity profiles | Correct local ballistic response, explicit compensation |
| MOT-03 | Homing target sidesteps beyond steering limit | Visible overshoot or miss; no instant turn/forced hit |
| MOT-04 | Local time change, pause, frame hitch | Consistent movement/exposure, bounded catch-up, no skipped sweep |
| ELE-01 | Growing electrical filament reaches actor | Contact only at actual reached segment and time |
| ELE-02 | Actor dodges core and retracting branch | No contact/invalid discharge; actual field only if authorized |
| ELE-03 | Conductive vs obstructed/insulated target | Path/material policy respected; energy debited |
| ELE-04 | Charge harvest, repeated arcs, capacity and expiry | Bounded state; no duplicate charge/energy |
| ICE-01 | Ice spike length/rotation changes | Precise contact without generic sphere inflation |
| ICE-02 | Fragmentation after true impact | Correct fragment IDs, mesh bounds and budget partition |
| INT-01 | Two interacting projectiles collide | Single stable pair transaction; force/energy conserved per game policy |
| INT-02 | Gravity redirects nearby live projectile | Only within visible validated field; next sweep follows new trajectory |
| INT-03 | Shield reflection/absorption | Correct real contact, budget, ownership/attribution policy |
| INT-04 | Fire/ice or electrical/water interaction | Conserved allocated heat/charge/matter; no unearned child damage |
| TH-06 | Adjacent hot/cold patches on same target | Real gradient/stress can arise even if mean temperature barely changes |
| TH-07 | Same patch has opposing simultaneous flux | Net temperature calculated; no unconditional double Frostburn |
| TH-08 | Alternating hot/cold exposure | Stress follows bounded thermal history/phase changes |
| TH-09 | Source depleted or no valid hot recipient | Hold/limit/route only to declared sink, no remote damage |
| TH-10 | Freezing, melting, vaporizing, ambient decay | Consistent mass and latent/sensible energy; finite state |
| TH-11 | Large heat gradient with limited Arcane work | Extraction reduced; no unlimited low-temperature harvesting |
| TH-12 | Shared reservoir across multiple regions/targets/children | Deterministic allocations, exact debits and transaction balance |
| TH-13 | Hot/cold separation/inversion modifier | Actual visual and field transforms update; correct region effects |
| TH-14 | Residual frost/heated surface after projectile gone | Independent visible lifetime; relaxation/cleanup, no orphaned field |
| PH-04 | Multiple pulse thresholds reached in a step | Finite event cap; accounted buffer/backlog, no energy duplication |
| PH-05 | No harvested energy, full photon buffer, expiry | No unearned flash; explicit buffer policy and cleanup |
| PH-06 | Photonic vs thermal dominance with same input | More photon allocation reduces other available outputs |
| PH-07 | Reduced-flashing mode and emissive fallback | Correct visual/cost behavior; no implicit new gameplay damage |
| DB-04 | Same recipe cast many times | Fresh instance IDs; no new persistent spell form for every projectile |
| DB-05 | Legacy preset vs migrated equivalent | Equivalent intent, costs and triggers; auditable differences |
| DB-06 | Modifiers with impossible shares/shape/trigger graph | Compiler rejects or safely normalizes documented choices |
| DB-07 | Failed cast after reservation / duplicate engine event | Rollback or correct one-time commit; no double charge/lost resource |
| DB-08 | Unsupported equipment mod, refund and recipe rebuild | Correct single material refund; no farming |
| DB-09 | Abandoned dynamic weapon / old ownership / save and reload | Correct dynamic form live set and cleanup/reversion policy |
| WPN-02 | Left/right dual-wield and different weapon forms | Independent transforms and effect attribution |
| WPN-03 | Arrow trail or grenade field vs direct contact | Own visible boundaries, appropriate triggers and finite budgets |
| PERF-02 | Long play/cell unload with many lights and instances | No memory/handle/form leak, bounded event queues |
| PERF-03 | Diagnostics off vs sampled/full validation | Measured performance, release accuracy retained |
| PERF-04 | Rendering detail reduction | Same gameplay shape and field collision, only VFX detail reduced |

For thermal and photonic models test conservation per transaction AND accumulated over thousands of randomized valid ticks, including zero denominators, finite ranges, saturation, precision, pause, rollback, split and recirculation. Test mass conservation separately. For spatial validation inject intentionally enlarged/shrunken/stale proxies and false field flags to prove the validator detects its target failures. A test that only logs expected results or asserts the same helper against itself is insufficient.

### 14.3 In-game modbot runbook

- Confirm test environment uses the player's actual intended mod configuration and SFSE/MO2 launch path. Do not launch vanilla executable instead. Use installed modbot after normal SFSE initialization (historically around two minutes, verify actual readiness). Connect to an existing proper test game when supported.
- Create disposable test save/arena scenarios through existing harness. Document test position and sector, geometry, actor motions, aim, recipe/weapon, planet/environment and seed. Use actual actor movement/crouch/dodge, not dice rolls or preselected misses.
- Establish stationary target contact, deliberate sidestep, grazing pass, intervening wall and shield, moving extended part, native vs virtual, then Astral Fire cold-only/hot-only/both/gap and flash/lighting. Capture synchronized geometry/target/damage event data and visual evidence, not only screenshots.
- Test original Conduit first; then any verified existing compressed SMG, arm-mounted staff, bow and grenade forms. Test dual wield independently, recipe fusion/cost, save/reload, cell transition, expiration and repeated cast load. Keep unsupported forms staged/blocked, not silently changed.
- Profile under representative combat with diagnostics disabled for release baseline, then diagnostic sampling and controlled exhaustive validation. Record build/runtime/adapter and assets hash, hardware, FPS settings, workload, durations, frame-time percentiles, CPU costs, allocations, query/light counts and leak checks. Do not promise an unmeasured 120 FPS.
- File regression artifacts by test ID and seed; include `recipe.json`, component configuration, evaluated mesh/field snapshots, collision proxies, target snapshots, environmental state, interaction JSONL and report. Use versioned replay data, bounded captures, world generation, asset hashes and time/unit metadata. An offline replay tests the mathematical and policy portions, not native hook/thread/visual correctness.

## 15. Merge-ready repository TODO backlog — Astra Codex

**Import instructions:** This file is intentionally self-contained because the chat workspace cannot write the user's local Git repository. Astra Codex should copy the complete document into the repo's existing documentation tree (suggested `docs/ASTRAL_FIRE_WEAVE_PLAN.md`, adapt to local naming), and add the following backlog to the existing `TODO.md` and/or `TODO_MAGITECH.md` according to ownership and established conventions. Link the repo-relative document from the tracker. Reconcile against the current source, recover actual progress and dependencies, and merge tasks by stable ID/intent instead of duplicating equivalent tasks. Do not replace/erase old TODOs or mark completion merely because the design is documented. GitHub's public state is not assumed to include recent local work.

**Status at draft:** All boxes below are intentionally unchecked, pending audit; they are not evidence of missing functionality. Use current local source and tests to mark verified existing implementations. Keep a local record of task ID, owner, dependencies, status (proposed / source-verified / implemented / offline-tested / game-tested / blocked), test IDs/evidence, commit and unresolved limitations.

### Phase A — audit and safe handoff (P0, no dependencies)

- [ ] WF-A01: Read applicable AGENTS.md, Agent Hub file claims, local TODOs, branch/dirty state and local-vs-public repository ownership; merge plan into docs/TODOs without losing new work.
- [ ] WF-A02: Map existing MadScience mesh scripts (node vs vertex), projectile/Flight/Wave/Bloom/Kinetics, collision, effect/actor hooks, scheduler/event bus, asset and visual APIs, runtime versions and supported units.
- [ ] WF-A03: Map SpellDB/dynamic Form ID, scratch spells/equipment assemblies, Spellgrid, fusion/trigger dispatch, costs, progress gating, recipe persistence and existing migrations; confirm outstanding count from actual source.
- [ ] WF-A04: Identify existing Astral Fire/Astral Flame, electrical bolt and Ice Spike Wave recipes, NIF/mesh/material assets and scripts; preserve identities and current implementations.
- [ ] WF-A05: Capture baseline build, tests, current native/virtual gameplay and performance; document supported engine capabilities and blocked functions; no guessed relocations.
- [ ] WF-A06: Select the existing simplest reference projectile and establish verified muzzle, actual live visual and damage authority.

### Phase B — authoritative movement and mesh-bound collision (P0; A)

- [ ] WF-B01: Extend existing instance/lifecycle model with stable cast, recipe, generation, owner/hand/weapon and mesh references; no per-projectile spell FormID.
- [ ] WF-B02: Implement/confirm finite-motion, fixed-step scheduler, local gravity/units, pause and bounded catch-up; no unswept teleportation (MOT-01/02/04).
- [ ] WF-B03: Bind shared immutable asset + independent per-instance transforms and dynamic clip/node/branch state; exact evaluated hit spot positions/dimensions (COL-13/14).
- [ ] WF-B04: Implement analytic sphere sweep reference and verified engine adapter narrow-phase; localized hitscan only when needed (COL-01..04/16/17).
- [ ] WF-B05: Add moving capsule/convex or verified shape equivalent, growth/retraction/rotation/curve sweeps and active intervals, actor motion and world obstruction (COL-05/06/15/18/22).
- [ ] WF-B06: Resolve true earliest contact, piercing/ricochet remainder, shield interception; confirm native visual-only payload suppression (COL-09/10/19).
- [ ] WF-B07: Synchronize rendering/impact timestamps and visually dodgeable movement; test actual actor sidestep, low FPS/hitch and gap (COL-02/07/11/25).
- [ ] WF-B08: Preserve native, virtual and hybrid shared effect authority and lifecycle; verify fallback indeterminate cases fail safely (COL-23/24).

### Phase C — evidence, validation and replay (P0; B)

- [ ] WF-C01: Add/reuse independent WeaveSpatialCollision/WeaveCollisionValidator responsibilities, including valid misses and missing engine events.
- [ ] WF-C02: Record interaction evidence with actual location/time/shape/effect kind, per-component contact policy, union exposure and duplicate prevention (COL-08/12/20/21).
- [ ] WF-C03: Add opt-in debug overlays, bounded logging, independent validation modes and deterministic replay captures.
- [ ] WF-C04: Add diagnostic-only proxy refinement report; verify changes against previously successful and failing cases before approval.
- [ ] WF-C05: Gate base projectile rollout on actual modbot contacts, world occlusion, dodging and no unexplained phantom/missed hits.

### Phase D — reusable thermal, material and photonic solver (P1; A, B contracts; validate before E)

- [ ] WF-D01: Add/reuse shared energy transaction ledger, resource/work/reservoir tracking, capacity/rate clamps and deterministic allocation, with property tests (TH-01/03/11/12).
- [ ] WF-D02: Implement local thermal material/patch state, environment provenance and safe fallbacks, heat conduction/backflow and bounded phase transitions (TH-04/05/06/10).
- [ ] WF-D03: Implement generic thermal extraction, transport, deposition and bounded Frostburn/thermal stress from actual state/history (TH-02/07/08/09).
- [ ] WF-D04: Implement energy-funded photonic buffer, glow, pulse and expiry behavior including saturation, explicit loss destinations and reduced-flashing option (PH-01..07).
- [ ] WF-D05: Validate conservation, no duplicate transfer/harvest, finite values, phase mass balance and lifecycle under property/regression tests; record gameplay abstractions.

### Phase E — Astral Fire reference recipe and assets (P1; C, D)

- [ ] WF-E01: Preserve existing Astral Fire/Astral Flame identity; implement final intrinsic hot/cold linked thermal transfer plus light conversion, not cold-only static damage.
- [ ] WF-E02: Audit/author native NIF/.mesh/material (and source) bindings for separate cold/hot lobes, crystal clusters, transfer filaments, actual field extents, photon and residual anchors; verify per-instance geometry.
- [ ] WF-E03: Bind evaluated cold/hot fields independently, physical crystals separately and decorative links visual-only. Actual safe gap, separate dodge and temperature history (COL-07, TH-01/02/06..09/13).
- [ ] WF-E04: Tie crystal growth/melting/fragmentation, containment and residual visuals to actual mass/energy/environment state (TH-04/10/14).
- [ ] WF-E05: Attach dynamic lighting or verified emissive fallback at current moving emitter, pooled lights and accessibility mode (PH series).
- [ ] WF-E06: Validate humid/dry/vacuum/hot/cold environments, metal/insulation profiles, true travel and in-game hot/cold/flash visuals. Profile first integration slice.
- [ ] WF-E07: Tune starting recipe and damage/status conversion within existing game balancing; record actual values/units, no fabricated current stats.

### Phase F — dynamic recipes, Spellgrid, fusion and weapons (P2; E, existing DB baseline)

- [ ] WF-F01: Integrate reusable motion/shape/thermal/photonic components into actual recipe compiler and SpellDB; versioned schema and canonical identity, no blank static IDs (DB-01/04/05/06).
- [ ] WF-F02: Expose compatible modifier controls, trigger dependencies and budget/capacity/auto-balance previews through existing Spellgrid, preserving scratch spells and presets.
- [ ] WF-F03: Fix/verify single canonical fusion transaction, correct Essence charge, duplicate event suppression, trigger and split allocations (DB-02/07).
- [ ] WF-F04: Verify save-local recipes and reconstruction, form reference lifetime, equipment assembly progress gates, unsupported mod refunds, material costs and abandoned weapon cleanup (DB-08/09).
- [ ] WF-F05: Adapt verified original, compressed SMG/pistol, arm-mounted staff, energy bow and grenade delivery profiles; actual per-weapon/hand muzzle, explicit trail/impact fields and distinct resource scaling (WPN-01..03).
- [ ] WF-F06: Continue migration of existing fixed spell presets into reusable components, using real outstanding count; preserve identities and equivalent intended behavior.
- [ ] WF-F07: Run compatibility (old and scratch recipe loadouts, native components, Papyrus/UI), report migration progress and blocked unsupported APIs.

### Phase H — expand shared projectile families and interactions (P3; C, D and stable E/F reference)

- [ ] WF-H01: Map/integrate all existing trajectory/contact behaviors; finite linear/ballistic, spiral/oscillation, bounded homing, orbit, surface following if supported, pierce/bounce/cluster and chains (MOT series, COL-19).
- [ ] WF-H02: Implement moving electrical energy construct and independently growing filaments using same mesh/energy/collision bindings; valid conductivity/path and bounded charge/discharge/absorption (ELE series).
- [ ] WF-H03: Implement/grow crystalline reference structures and fracture/child allocation; keep solid hit spots true to shapes (ICE series).
- [ ] WF-H04: Add or reuse archetypes for orb, ring, ribbon, cluster, flame and related school families; native assets/current scripts, no per-spell projectile engine.
- [ ] WF-H05: Extend generic projectile-projectile and projectile-field interactions with stable pair identity, physical contact/explicit field/occlusion and shared budgets (INT series).
- [ ] WF-H06: Expand reusable Spellgrid modifiers and fusion/environment combinations incrementally; no invisible global effects, no copied static spell engine.
- [ ] WF-H07: Verify additional forms against same validator, cost/lifecycle and migration tests before rollout. Block unsupported interactions rather than break existing gameplay.

### Phase G — release gates, merge, and evidence (after relevant A–F slices; repeat for H)

- [ ] WF-G01: Run existing native build, recipe/catalog semantic tests, Papyrus bridge parity, new offline/property/replay tests, native adapter verification and modbot matrix.
- [ ] WF-G02: Profile representative combat targeting stable 120 FPS; verify measured frame-time/query/allocation/light budgets and long-session cleanup (PERF series).
- [ ] WF-G03: Verify disable/rollback paths, compatible existing recipes and save state; manifest native asset integration and existing data integrity.
- [ ] WF-G04: Stage minimal verified deltas, preserve claims/other agent work, backups and install only under current authorization. Local commits only; no GitHub push.
- [ ] WF-G05: Record test evidence and current local implementation status in project TODOs and Agent Hub; flag blockers explicitly, leave unverified gates unchecked.

Phase naming preserves A–G from the original plan; H is follow-on expansion after the foundational slice. Run G for each feature release, not only after all future spell families are complete.

### 15.1 Suggested task record and review checklist

```text
Task: WF-B04
Owner: [confirm actual module/claim]
Depends on: WF-A02, WF-B01, WF-B02, WF-B03
State: proposed / source-verified / implemented / offline-tested / game-tested / blocked
Code: [actual paths and symbols]
Tests: COL-01, COL-02, COL-03, COL-04, COL-16, COL-17
Evidence: [log/replay/build/commit identifiers]
Limitations: [native capability / asset / runtime issues]
Next: [smallest unblocked task]
```

Never claim a successful new engine integration from a code-only test. Read the TODO before editing it; preserve completed and active work. If a source function already satisfies the task, verify it, link its paths/tests and mark appropriate evidence instead of duplicating it. If a claimed file blocks progress, implement a tested non-conflicting slice or request coordination per local instructions; do not force takeovers. Update status per phase and keep code and documentation coherent.

### 15.2 Copy-ready instruction to the implementation agent

Read this entire plan and the current local project instructions. Import the document into the existing docs tree; add Section 15's backlog to the relevant TODO tracker without overwriting or duplicating existing tasks. Reconcile verified current functionality and ownership first, then implement WF-A01–A06 and the smallest unblocked P0 slice. Do not recreate working MadScience subsystems. Treat native engine capabilities as unverified until inspected/tested; preserve original projectiles and recipes. Follow the strict visible-projectile hitscan requirement. Deliver the common collision backend and validator first, then the conserved Astral Fire hot/cold/photonic behavior, SpellDB/Spellgrid custom spell integration, weapon forms, and subsequently electrical/ice/other spell families. Continue through dependencies with evidence, maintain local-only commits and stage/install only under current applicable instructions and authorization.

## Revision history

- Draft 1.0: Initial mesh-driven projectile and Astral Fire implementation roadmap.
- Draft 2.0: Expanded the roadmap from the full design discussion: generalized runtime and motion contracts, physics-aligned localized hitscan, additional spell families and environmental/interaction behavior, mesh/export guidance, detailed dual-region thermal and photonic solver, expanded regression cases, and stable-ID merge-ready implementation backlog. All new interfaces/tuning remain proposals pending local source audit. This revision updates the saved handoff only; the actual local repository and its TODO files were not modified.
