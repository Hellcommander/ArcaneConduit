# Living ships — remaining work

**Next check** — Confirm players can discover Chaos Anchorage, reach its content and return without console commands or test pads.

The [designer](DESIGNER.md) currently uses [68 catalogue definitions](../../MadScience/LivingModules.json). Operating costs can apply across the vessel or to one weapon. Mechanical and hybrid entries link to installed equipment. The six hull sockets per species are skeleton nodes, while module inlets and outlets are logical attachment frames. Offline tests cover these systems. In-game checks remain open.

Priorities below are a suggested development order. Track gameplay evidence separately from builds and offline tests. The [original feature list](features%20needed.txt) includes older status estimates.

## P0 — Verify the installed baseline in Starfield

### Chaos Anchorage access

- [x] Add The Wandering Signal, a reusable Anchorage Receiver under Aid, a Veil Nursery map marker reveal, and galaxy map routing to the nursery or Mars. The receiver needs a home ship. It does not require a Starborn power.
- [x] Grant Rift Warp as a Starborn travel power on decoding. Conduit weapon spells keep their existing controls. Check the destination, home vessel and travel restrictions before charging for a confirmed rift.
- [x] Add a shortcut for living ships. Look down at least 65 degrees and use Living Ship Bond to follow the home signal. Looking up still opens the Unity egg menu. Resolve the destination by location on each request.
- [x] Open the living ship navigation menu from the Anchorage Receiver or by looking down and using Living Ship Bond. Gravitational rift spends 250 Arc_DAV_LivingShipEssence on the active vessel without a Starborn check. The ordinary home signal still plots a free route. Lockdown closes the innate rift.
- [ ] With a non-Starborn pilot and no personal essence, check the receiver and bond routes from an undocked living home ship. Verify 249 is refused, 250 succeeds, and the player and other ships keep their balances. Test cancellation, a missing marker, home ship changes, combat, Lockdown and failed movement during regeneration. Compare the debit before the next conversion pulse.
- [x] Bound the wandering star to 1.6-2.5 parsecs from Sol. Verify all four bearings against the installed vanilla stars with [check_anchorage_nav.py](../../tools/check_anchorage_nav.py). Rebuild the quest plugin with [build_anchorage_nav.py](../../tools/build_anchorage_nav.py).
- [x] Non-Starborn gravitational rift in game. ModBot `living_gravity_rift_20270101-132623` passed 31/31 on a fresh character with zero crossings and power ranks. The Dragon moved from scDebugStartLocation to Arc_Lctn_ChaosAnchorage with its pilot and both assigned crew still aboard after streaming. Ship essence fell from 1,000 to 750 and regenerated. Personal essence stayed at 100. [Test guide](../../MadScience/test/GravityRiftLive.py) automated the menu choices. Verify arrival by location since the parent cell can remain GalaxyCell.
- [ ] From an ordinary save with a home ship, wait for the signal, use the receiver and plot a route without console commands. Verify the map marker, actual jump from Sol and arrival objective. Compare recorded coordinates with the visible star after Lockdown and reload.
- [ ] In orbit test Rift Warp after acquiring a vanilla power rank and after Unity. Check refusal during combat, docking, Lockdown and insufficient essence, and cancel the confirmation. Verify a missing destination never charges. Verify an unsuccessful transfer remaining in the original cell recovers only the outstanding debit.
- [ ] Switch between conventional and living ships. Verify the bond shortcut, automatic signal after movement, receiver replacement, NG+ power recovery and the plotted Mars return during Lockdown.

### Other baseline checks

- [ ] Reach a living ship acquisition point, land on a system planet, take off and return to settled space. Confirm the actual orbit, home ship and crew after reload. The 2026-12-05 planet_visuals run used a test hall and its Anchorage cell check timed out.
- [ ] Test [planetary salvage](FEEDING.md) for human, animal and robot corpses. Verify retained loot, overflow and conversion rewards after reload.
- [ ] Check two identical guns on the same ship and another ship in game. Verify independent ammo, regeneration, depletion, surface group selection, removal, reload and real resource rollback.

- [ ] After GPU approval and session coordination, test the OSF UI designer and fallback menu. Open an old six-graft save, edit a tinted parent and child, cancel, apply, reload and reset. Record the save, DLL build and logs.
- [ ] Check each of the eleven species. Inspect all six anchors during idle, turning and movement. Confirm children follow rotated outlets and sleeves stay clear of muzzles.
- [ ] Refit a ship, switch home vessels and remove a linked part. Confirm no stale effects, duplicated sleeves, reassigned links or repeat installation charges after reload.
- [ ] Verify DynamicAV balances before and after firing, biting and boosting. With Synaptic gland and Neural sight, expect 5 extra BioEnergy per space shot, 1.25 per planet shot and 0.5 per bite. Empty one reserve and confirm the action fails without draining the others.
- [ ] Follow the [flight checks](ATMOSPHERE.md). Fly past 180 m and 1 km within a loaded region, land, drive both horned species and return to space. Check that full power returns and no duplicate projectile or charge occurs.

## P1 — Weapon bindings, ammunition and fire control

- [x] Add vessel-wide and weapon-specific scopes. Offline tests cover duplicate guns, barrel links, separate vessels and surface routing.
- [x] Bind natural emitters to animated growth nodes with rotation, scale and offset. Add obstruction and hostility checks.
- [x] Add independent plasma, venom and bone spike projectiles and hybrid bindings with catalogue stats and ammunition.
- [ ] Verify animated muzzle alignment, obstruction, friendly crossings and one projectile and charge per accepted trigger in game.
- [x] Add stored DynamicAV ammunition on each mount, regeneration and combined payment. Live verification is tracked in P0.
- [x] Apply 25% attack resource cost and 30% base damage with a 35-point ranged cap across the entire hit including delayed damage.
- [ ] Test airborne, grounded and autonomous attacks, then verify space behavior returns.
- [x] Expose surface firing groups, per-shot costs, ammunition snapshots and emitter cooldowns in the Designer.
- [ ] Verify group changes survive reload and stay local to the bonded vessel. Check charge and offline reasons for damaged, unpowered and unlinked mounts.

### Mouth casting

- [x] Support [channelled, charged and placement spells](DESIGNER.md#casting-from-the-mouth) using a 1,000-point ship essence reserve replenished from weapon power and stamina.
- [ ] Swap grids mid-cast, dismount during a charge and cancel placement. Verify refunds, channel upkeep and conversion floors. Check that personal essence and ammunition stay unchanged.

Start in [LivingCatalogue.h](../../MadScience/plugins/CreatureMount/src/LivingCatalogue.h), [LivingDesigner.cpp](../../MadScience/plugins/CreatureMount/src/LivingDesigner.cpp), [ResourceDrain.cpp](../../MadScience/plugins/ShipWeaponPowers/src/ResourceDrain.cpp) and [ShipTriggers.cpp](../../MadScience/plugins/ShipWeaponPowers/src/ShipTriggers.cpp).

## P2 — Functional organs and mechanical integration

- [x] Add 45 biological organs, typed outlets, DynamicAV payments, capped ship modifiers, timed recovery, six cabin stations and a storage shrink check.
- [ ] Verify the effects in DESIGNER.md on a bonded vessel, including removal, refit, link suspension, hatch and repeated reload. Check station clearance and native travel, cargo, scan, crew and shield calculations.
- [x] Implement [individual graft health](DESIGNER.md#graft-health-and-regrowth), armor spill, surface health sampling, branch outages, Dynamic AV repair, persistence and Biological check forecasts across all module origins.
- [x] Add rotated hitboxes for rendered grafts, directional damage, proportional output and structural support limits to Biological check.
- [ ] Shoot offset, overlapping and animated grafts from both directions on the surface and in space. Compare HP, combined armor spill, partial output, uninterrupted recovery and regrowth. Check fast shots, ordinary hitscan, missed shots into sky and player-fired weapons near their own grafts.
- [ ] Verify graft damage aboard and on a planet. Destroy a parent with a storage or weapon child, check the disabled effects and visual rebuild, then starve one reserve and confirm no partial debit. Refill and compare each paid pulse to the report. Check cargo, occupied stations, refit, vessel changes, reload and Unity hatching.
- [ ] Implement biological boarding and docking hardware, walkable passages and functional replacements for physical shipbuilder requirements.
- [ ] Support direct installation and removal of owned vanilla and mod-added equipment. Preserve ownership and ship records. Roll back a failed edit without losing or duplicating equipment.
- [x] Add typed branching outlets to all 68 catalogue entries and preserve older single-outlet layouts. Offline checks cover the native solver and designer view.
- [x] Expand to 64 grafts with legacy socket conversion, searchable categories, origin and availability filters, direct attachment and installed graft search.
- [ ] Check a fully populated 64-graft creature in game for placement, editor performance and save/load stability. Verify a pre-expansion design across the 12-to-13 transition.
- [ ] Author individual meshes and muzzle points. Verify branch alignment during animation, refit, save/load and Unity hatching.
- [x] Add Biological check with innate gravity, species hull and boarding clearance, ground driving and cabin rules, power and ammunition forecasts, rig and attachment checks, cargo projection and mapped station capacity.
- [ ] Verify the report and refresh action in game. Check animated muzzle and ramp clearance, actual docking approaches and navigable interior paths beyond the preview estimates.
- [x] Add [extended diagnostics](DESIGNER.md#extended-diagnostics) for seven core organs, recovery, heat, progression, simultaneous emitter drain, branch mass, docking and wing envelopes, cabin adjacency and ladders.
- [ ] Compare live readings before and after repair, low aether, thrust, rank advancement and refit. Check a disconnected deck and a matched ladder. Validate estimated firing duration against combat logs.
- [x] Calculate [skeletal load](DESIGNER.md#skeletal-load) for 68 grafts on 11 species with NIF sockets, core chains, damage, signed moments, gravity compensation and runtime efficiency limits.
- [ ] Verify a scaled storage branch in game. Compare the editor report and actual cargo delta across high gravity, orbit, damaged parent, regrowth, relocation and reload. Check the selected path overlay on the whale and shark.
- [x] Sample species-specific strides, folds, banks and wing membranes against load-adjusted graft bounds in Biological Check.
- [x] Route conventional surface gun hits through traveling emitter bolts with impact-only damage.
- [ ] Test Motion against actual joint travel in game. Check offset gun and stock mouth launches, misses, cover, single payment and single impact while driving and flying.
- [x] Add species socket and tendril approach sweeps, selectable docker mesh envelopes, motion and load checks, and first-contact playback in Biological Check.
- [ ] Verify predicted contacts against live ships and stations, including the Horn Scythe socket. Capture live target geometry and bonded ship hardware for target-specific comparisons.
- [x] Add [crew route predictions](DESIGNER.md#crew-routes) to Biological Check for creature decks, graft clearance, ordinary rooms, organ stations, doors, ladders and present crew.
- [ ] Compare predictions to actual NPC navmesh traversal, interaction markers and unmarked openings in game.
- [ ] Connect assimilation and species prerequisites once P3 provides those states.

### Passenger movement and threaded checks

- [x] Add [automatic boarding and disembarking](DESIGNER.md#live-passenger-movement) for eligible companions, summons and xenos on eight landed shells. Keep the three solo species and the Leviathan upper transfer pilot-only.
- [x] Publish `LivingShip.Passenger.Changed` for summon changes, follower warps and companion dismissals. Recheck eligibility and scan every five traffic pulses for unannounced arrivals.
- [x] Share one passenger, hatch, target and graft snapshot per group. Cache deck clearance per worker and rider size. Rebuild on geometry changes and check moving obstacles separately.
- [x] Plan up to six riders through SFCoreFixes Jobs with rotating priority and swept reservations. Recheck each step before Papyrus moves the actor. Discard stale results on load or location changes.
- [x] Run Biological Check in a Designer worker, coalesce edits and gate Apply on the latest revision. Fall back to synchronous checks on worker failure or timeout.
- [x] Request engine paths through accessible landed doors and to grown stations on the bonded ship. Shell movement uses scripted transfers and short steering steps.

**In-game verification**

- [ ] Board a companion, a summon and a deployed Xeno Master teammate. Dismiss one and let another expire during transfer. Confirm waiting followers and wild xenos stay outside, blocked exits preserve the shell and normal following resumes after exit.
- [ ] Route more than six riders through a narrow aisle. Move a graft, block the hatch and change cells or reload while jobs are pending. Check for collisions, starvation and stale movement. Compare Jobs and inline timings from the native log after 256 searches.
- [ ] Confirm OSF UI starts the worker. Rapidly edit a large design and verify only the final report enables Apply. Compare results with workers disabled and after the 15-second timeout.
- [ ] Check bonded ship escort and station path traces after docking and fast travel. Verify blocked doors do not cause cross-cell teleports.

### Progression, fleet and Unity

- [x] Track [ship levels](DESIGNER.md#ship-levels) and lifetime XP per vessel. Scale the cap and new XP gains through NG+10.
- [x] Refresh [sealed identities](DESIGNER.md#living-ship-egg) automatically with growth, bond, mutations, Designer changes, shipyard blueprints and eligible stored items.
- [ ] Compare two ships across rank thresholds, save/load and Unity. Confirm old XP stays unchanged and new XP uses the current universe bonus.
- [ ] Switch between two sealed ships and a conventional vessel. Verify the home reference, single non-hostile escort, evasion and hiding when its own ship becomes home.
- [ ] Run the [two-crossing hatch checks](DESIGNER.md#in-game-verification) without resealing. Compare duplicate guns, paint, groups, layout, cargo, identical lockers and modified items. Retry missing parts and blocked transfers without duplication.

## P3 — Assimilation, growth and evolution

- [ ] Implement gradual mechanical assimilation with visible tissue stages and persistent progress. Verify interrupted growth and equipment removal release the correct resources and effects.
- [ ] Define maturation times, nutrient and biomass use, damage, regrowth and salvage rules. Coordinate with [feeding](FEEDING.md) and [existing growth](GROWTH.md). Prevent duplicate rewards after reload.
- [ ] Add species-specific evolution trees, mutations, inherited traits and prerequisites. Preview changes before committing. Preserve previously learned traits across catalogue updates.
- [ ] Add whole-body pigment, patterns, texture and bioluminescence controls. Preview the actual module geometry and test the appearance after changing cells and reloading.

## P4 — Walkable interiors and creature anatomy

- [ ] Build functional living chambers, crew quarters, workshops, medical rooms, cargo rooms and passages. Keep decorative ribs distinct from usable interior spaces.
- [ ] Validate door alignment, deck clearance, crew navigation, cockpit access, boarding, docking and emergency exits. Test furnishing and occupant safety when a room changes.
- [ ] Support editable limbs, wings, tails, horns and carapace with species-specific animation and collision checks. Use the [rig and interior handoff](LIVING_SHIPS_HANDOFF.md) for socket and coordinate conventions.
- [ ] Test a complete design across feeding, combat, takeoff, landing, refit, vessel switching and a cold save reload. Record any species-specific exceptions.

## Regression checks for each release

- [ ] Run [LivingDesignerTest](../../MadScience/test/LivingDesignerTest.cpp), [AtmosphereTest](../../MadScience/test/AtmosphereTest.cpp) and [check_growth.py](../../tools/living_ships/check_growth.py). Add a failing case for each fixed defect.
- [ ] Run [GravityRiftTest](../../MadScience/test/GravityRiftTest.py) in an MSVC developer shell for payment isolation, refusal and concurrent debit tests. Run [UnityEggTest](../../MadScience/test/UnityEggTest.cpp), [MouthTest](../../MadScience/test/MouthTest.cpp), [LivingVitalsTest](../../MadScience/test/LivingVitalsTest.cpp) and [LivingBranches](../../MadScience/test/LivingBranches.cjs) for persistence, casting, resources and Designer worker parity.
- [ ] Verify missing module IDs, invalid nodes, missing actor values and old saves fail safely. Confirm the staged catalogue, DLL, scripts, assets and MO2 view match the release.
- [ ] Record in-game results and remaining failures with reproduction steps before marking gameplay tasks complete.
