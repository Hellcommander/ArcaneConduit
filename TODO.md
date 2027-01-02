# Arcane Conduit — todos

Last updated 2026-12-27.

## Cross-game ports

- [ ] Keep Skyrim SE, Skyrim VR, and Cyberpunk 2077 synced with Starfield's full spell database, original assets, and reusable scripts. Track gameplay bindings for every spell.
- [ ] Port Arcane Conduit's original creatures and items across Skyrim SE, Skyrim VR, and Cyberpunk 2077. Reuse authored assets and portable behavior, with local creature and item records, acquisition paths, and save support.
- [ ] Port Biometal creature mounts as independent rideable creatures. Reuse original species assets, rigs, and portable mount behavior. Adapt boarding, movement, controls, and persistence to each game's local world.
- [ ] Reuse authored dungeon rooms, encounter logic, dialogue, and scripted sequences where feasible. Remap planet-dependent destinations and unlocks to local equivalents when they have a meaningful counterpart. Keep planet travel and orbit-dependent mechanics Starfield-only.
- [ ] Follow the [cross-game port work queue](docs/ArcaneConduit-CrossGame-PortToolchain-v0.2/ports/TODO.md) for mount, dungeon, and conversion acceptance checks.

## Weave projectiles and Astral Fire

[Implementation and test record](docs/AstralFire-Status.md) · [Detailed WF backlog and acceptance tests](docs/ArcaneConduit-AstralFire-AstraCodex-ImplementationPlan.md)

### Verified through 2026-12-27

- [x] Rebuild shared MadScience and install gameplay DLL `03CE7A072703` directly in Data. Verify all 23 merged files and removal of test overrides. Previous gameplay build in `Backup/install-20261227-055809/Data`.
- [x] Resolve Havok system slots to validated world body IDs. The carton matched body BD after the fix. Verify confirmed Furnace placement, advancing flame, 10 burning sites and four ignitions across different triangles. Two additional ignitions stayed on the same face.
- [x] Verify animated actor heat deposition in both contact runs (64.53 J and 31.57 J). Nine water-dosed Astral casts produced 27 fragments and a peak radius of 4.87 cm. Confirm light and shadow dispatches.
- [x] Record contact matrix (147/150) and ownership retest (159/160). All three fire failures cleared. Separate misfires, extraction, deposition and cross-face spread in the test reports.

### Next in-game checks

- [x] WF-B / D — Confirm thermal direction on a moving skinned actor. Three paired offsets delivered 105.98 J on standard casts and extracted 145.04 J on inverted casts with diagnostic water and phase control.
- [ ] Repeat with player-selected inversion, an intervening blocker and no diagnostic water dose.
- [ ] WF-B / C — Compare native post-skinning vertices with rendered actor and shield poses during movement. Test sidesteps, grazing hits and world occlusion. Verify rotating shards against terrain and walls.
- [ ] WF-D / H — Demonstrate spread across connected material sections with inert and disconnected controls. Verify persistent charring, rendered mesh wear and Havok degradation.
- [ ] WF-E — Test moving lights and geometry shadows in a dark interior with a moving blocker. Check pulse timing, fallback and cleanup. Repeat crystal growth and fragmentation with gameplay water and a dry control.
- [ ] WF-H — Verify remaining lightning routes and diagnose two short Electric Charge strokes. The phase probe confirmed one growing stroke (1.366 to 2.431 m) with mesh contact in three attempts. No misfires.
- [ ] WF-G — Run the installed gameplay build without diagnostics. Profile representative combat and long-session cleanup against 120 FPS. The 27.84 ms diagnostic Astral update peak still needs investigation.

### Build history and broader acceptance gates

- [x] Stage the first shared sweep and dedicated arc/flame changes. Retained DLL DA581865B4A8. Offline tests passed. No live install in this pass.
- [x] Stage 25AB8CBA2F88 with Astral Fire runtime, standalone Grid recipe, template, procedural flame hulls and shared arc checks. Offline build, six C++ tests and Grid tests passed. No deployment.
- [x] Stage D6EDEEF00F55 including SpellDB preset weave:astral_fire and same-delivery directional fusion. Pack parity and component tests passed offline.
- [x] Rebuild the shared MadScience target with Arc7 and Astral Fire and install the matching Grid, template and database. All eight package files and six backup originals verified. Gameplay checks remain open.
- [ ] WF-A01–A06 — Finish the native and dynamic recipe audit, migration count, baseline profiles and verified muzzle observations.
- [ ] WF-B01–B08 — Verify actor tracks, actual mesh poses, world and shield obstruction, curved paths, continuation after contact and single damage authority. Check legacy units across generic Flight callers.
- [ ] WF-C01–C05 — Resolve the missing Flame Lance charge-mode log assertion (29/30 passed) and rerun with controlled sidestep and occlusion checks. Extend evidence beyond point proxies to independent scene replay.
- [ ] WF-D01–D05 — Bind the tested offline ledger to persistent local patches and measured environment inputs. Verify phase mass, stress, and actor effects.
- [x] Stage the shared surface build EDAE25B38956 with three NIFs, render-buffer collision, water-fed ice, fragments, light records and Papyrus bindings. Eight C++ programs and Grid checks passed offline. No deployment.
- [ ] WF-E01–E07 — Verify mesh alignment, sampled obstructions, the gap, crystal fracture, lighting, fallback and cleanup in game. Measure query cost and pulse timing.
- [ ] WF-F01–F07 — Verify the standalone scratch route and Grid pricing in game. Check the packed preset and fused resource transaction in game. Complete mixed fusion, persistence checks and weapon profiles.
- [ ] WF-H01–H07 — Extend verified shapes to growing arc branches, crystal fractures and cross-spell interactions. Test procedural and native deliveries separately.
- [ ] WF-G01–G05 — Complete engine regression, 120 FPS profiling, cleanup, rollback and release evidence before rollout.

## Spellcrafting verification and next steps

- [x] Add any distinct projectile behaviors to a custom aimed missile with independent tuning and costs. The Grid offers all 133 behaviors, with existing preset pairs and contact shortcuts retained. Mixed Splitter keeps its parent alive for other effects. Offline checks passed for 18,147 recipes including 2,021 projectile cases, plus 14,068 import-inclusive cases.
- [ ] Recheck projectile_free_mix after correcting native speed, range, homing target height and zero initial branch velocity. QASmoke run 20261228-081327 logged three parent missiles, three pierces and two Splitter children. The 14 m/s recipe reached 980 m/s. Homing, bounce, orbit and release checks failed before the fix. The corrected decoder passed 18,147 offline checks.
- [x] Preserve both projectile behaviors across 68 preset profiles. The Grid supports 51 compatible pairs in either selection order with one independently priced companion. Ward, Field, Imbue, Chain, Cloak and Storm retain actor effects without piercing. Splitter shares one Prism placement across its child missiles. Verified 18,013 recipe round trips including 1,887 projectile cases against the installed database, plus 13,934 import-inclusive cases. Gameplay verification remains open.

- [ ] Verify Bladehail and Spectrum Lance deploy once after a charged missile hits. Check Flurryglyph children do not spawn extra mines, Beadstorm fragments do not repeat the grenade, and Static Sphere, Voltaic Maw and Restore Cant use the companion radius and lifetime. Check Shard Mantle returns effects with piercing off.

- [x] Added independent paired tuning for Forking + Shadowphase, Bloom + Cluster and Field + Ward on aimed missiles. Seven presets now unpack both components. Installed MadScience 3b2e4c367ec8 and Grid 0fb145ffc5e2. Verified 16,106 recipes including 1,791 projectile cases. Separate VenomThornBloom import discrepancy remains.

- [ ] Test Quantum Wave phase and nonrecursive forks, Impact Shatter and Ricochet Burst fragments, plus Borderseal, Bulkhead Seal, Wide Ward and Claimed Deck for field placement and caster protection in Starfield.

- [x] Added two independently priced first-impact slots with 14 compatible effects. Preserved additional components across 65 mixed presets including five triples. Installed MadScience 28eea6bdab37 and Grid 137125e3dbff. Verified 16,100 recipes including 1,785 projectile cases. Separate VenomThornBloom import discrepancy remains.

- [ ] In Starfield check Clockgrind, Shackle, Chaos Bolt, Magnetic Pin and Singularity Pulse. Verify extra impacts fire once across Splitter children and repeated bounces. Other combinations needing two primary flight or spell handlers remain separate choices.

- [x] Preserve Spiral as Spirally missile steering for Razor Disk and Quantum Spindle. Stillair and Wellflip unpack with first-impact cell reductions. Custom aimed spells can switch both reductions together between cast and impact. Installed MadScience 91a1061428d8 and Grid 9e9d78c4036d. Verified 16,086 editor recipes including 1,771 projectile cases. Separate VenomThornBloom import mismatch reproduced on the previous Grid.

- [ ] Check helix flight, misses, indoor gravity, air restoration and first contact across Splitter children and ricochets in Starfield.

- [x] Convert Splitter, Chaos Balls, Needle Shower, Twining, Rat Swarm, Embed, Cluster and Portal across 35 profiles. Retained all five named portal variants. Installed MadScience d49dfcafa580, Grid f84d380f2e00 and Circle of Steel 01cedd01be89. Verified 16,082 recipes excluding the import suite, including 1,767 projectile cases and 1,988 trigger cases. Preserved 148 dynamic presets.

- [ ] Test Splitter distance and one shared follow-up, Twining phase, Chaos Balls ricochets, delayed needles, Rat Swarm bites, embedded damage on moving targets, Cluster fragments and all portal variants with real projectiles.

- [x] Convert Dragon Breath, Flame Lance, Vine Orb, Cold Spiral, Groundburst, Mortar, Meteorite and Lobbing Grenade across 27 profiles. Verified 16,058 recipes excluding the import suite, 1,743 projectile cases, 1,988 trigger combinations and all 128 combinations of the eight behaviors with four flight options. Installed Grid 9b09f64a822d. Verified all eight names and costs in live DLL 6b0c8e15227d. Preserved 148 dynamic presets.
- [ ] Test the eight components in Starfield. Check terrain after a pierce, grenade fuse versus collision, release from orbit, constriction, flame trail, crater and nonrecursive shard launches. Check a separate follow-up fires once.

- [x] Add Electric Orb, Electric Charge, Reflect Energy, Chain, Stun and Irradiate to the Grid for 20 profiles. Installed MadScience e0f3f5d67dc8 and Grid bcec7390cd24. Verified 16,034 editor recipes excluding the import suite, including 1,719 projectile cases and 1,988 trigger combinations. Preserved 148 live dynamic presets.
- [ ] Test orb pulses and EMP, conductive jumps, parry timing, reelable links, EM and radiation on real hits with pierce and bounce. Verify a follow-up fires only once.
- [ ] Reconcile the existing Venom Thorn Bloom import and projectile template (Contact vs Decay) and recheck the DruidPoisonDisaster index order and vc projectile templates before rerunning the complete import suite.
  - Audit 2026-12-23: `test_d2_recipes.py` now scopes the nine-disaster name check to `disasters()` IDs and asserts the tag order; it has not been run. `d2_elements.json` and `arendeth_vc_thorn_bloom.json` both show Decay (8, 0, 2); the projectile counterpart and remaining vc templates still need reconciliation.

- [ ] Test the eight missile behaviors in game. Check child launch positions and direction after impact, confirm Forking fires once, and check the tether and swept hits with homing, orbit, pierce and bounce enabled.

- [x] Verify the catalog and installed inputs. All 936 spells passed SpellCoverage.py --installed. SpellDB contains 540 reusable payloads and 246 patterns. Both staged and installed databases passed spell_db.py check and all four files matched byte for byte.
- [x] Check Grid editing offline. Of 936 entries, 308 support profile switches, 521 support tuning only and 107 use direct or switch recipes. All entries are accounted for. The 521 still need review for independent component selection.
- [x] Install 133 reusable projectile behaviors in Starfield and the Grid. Across 68 preset profiles, Bloom decays in flight, Saw cuts along the path, Flail tethers the missile, Lightning Orb arcs, and Magma Orb cracks and leaves a hot pool. Cluster Bomb and Hydra release aimed children on contact. Forking branches in flight or at the first hit. Charged Runes and Shadowphase track missiles in flight. Gravity Matrix, Devouring Chaos, Energy Leach, Shrinkwarp and Wildmagic use the first valid collision. Storm, Steel Rain, Hailstorm, Mini Twister, Magnetic Twister and Shadow Vortex deploy at the first missile hit and leave the follow-up slot available. Field and Repair stay at the hit point. Cloak and Ward activate on the caster after a hit. Host, Well, Liquid and Slow Time use the collision point. Dash moves toward it and Imbue charges the next eligible weapon strike. Spirally steers the live missile. The seven choices are available from 64 preset profiles. Seraphim, Cherubim and Ophanim deploy on impact. Host of Chains, Catch Projectile, Burgeoning Growth, Extract, Regrow and Amalgam use the first missile collision. Calm and Frenzy affect living actors around the first collision. Cograil and Star Spike act along the missile path. Turret, Mine and Drone use the first collision. The other 63 choices include hydromancy, portals, rifts, telekinesis, Abyssal effects, waves and devices.
- [x] Previous eight-component batch verified 18,352 recipes against the then-live database, including 1,701 projectile cases and 1,848 trigger and delivery combinations. Grid now retains 256 saved deliveries. Installed merged DLL b257d4ef85b3 and Grid 74e9b92eb5d4 with the Razor Wake projectile template. That build used 138 dynamic presets.
- [x] Add 18 Cindertusk imports and their aimed versions. Check 532 Grid imports and 133 projectile templates.
- [ ] Verify the seven modifier components in game. Compare Matrix and Chaos field size and expiry, Leach energy and slow, Shrinkwarp clearance, and Wildmagic mutation frequency. Check rune charge in orbit, remote discharge, and expiry. Check that phased contacts spend no pierces or bounces and the first solid hit fires the follow-up once.
- [ ] Cast all six storm and vortex choices in game. Check first-hit placement with a miss, piercing and bouncing. Verify a separate follow-up fires once, fields expire without a second impact, and changing aim leaves rain centered on the hit.
- [ ] Test Field and Repair placement on moving targets and scenery. Check Cloak follows the caster, Ward redirects hostile effects, and a miss grants neither. Verify one activation through pierces and bounces, timed effects on reentry and healing radius. Check Cindertusk follow-ups at the missile collision.
- [ ] Test the seven new choices on aimed missiles in game. Check Host pursuit, Well pull, Liquid splash and stationary Slow Time after moving away. Check Dash clearance near walls and one Imbue charge on an eligible weapon hit. Compare Spirally alone, after orbit, while homing, and across pierces and bounces. Check for duplicate impact effects.
- [x] Install 36 more weather and hydromancy projectiles. Split the first effect between hit and field, preserve timed effects and retain the remaining field effects.
- [x] Install the 22 additional Baromancy projectile templates and verify all 29 wind fields.
- [ ] Cast each Celestial component from a fresh aimed spell. Move away after the hit. Check that Seraphim acquires nearby hostiles, Cherubim binds and heals around the hit, and Ophanim orbits and pushes from that point. Check expiry, missed shots, and no duplicate constructs on bounce or pierce.
- [ ] Check the six field components in game. Verify a single chain web, catch field or growth patch with piercing and bounce. Compare extraction and regrowth on plants near the hit and far from the caster. Confirm that Amalgam selects one nearby corpse, preserves loot and leaves an existing organism alone on a missed shot.
- [ ] Test Frenzy followed by Calm on a crowd. Check aggression and assistance recovery, caster exclusion, and a single application on a bouncing or piercing hit. Compare a fresh spell with Crossfire and Misgive unpacked into projectiles.
- [ ] Test Fog Bank and Rainfront at impact. Check the duration and magnitude on direct and nearby targets and verify that misses create no field.
- [ ] In game, build a fresh aimed spell for Cograil, Star Spike, Turret, Mine and Drone individually. Compare straight, homing, orbiting, piercing and bouncing paths. Check path damage across long frames, one deployment per missile, no fragment duplicates, turret and drone expiry, and mine detonation at the hit point.
- [ ] Check saved Grid recipes after reload. Verify that switching the flight or first impact choice preserves motion, summon slot and follow-up effects. Check that a miss never deploys a device.
- [ ] Review the 521 tuning-only profiles by delivery family. Test swapping one component at a time on a fresh spell without inheriting the donor's identity. The six Riftcaller conversions are installed for gameplay checks below.
- [ ] Verify portal delivery on a scratch spell and a modified preset. Compare destination, lifetime and cleanup before and after save/reload.
- [x] Verify the installed projectile build against the staged files. SHA-256 prefixes are `bfa496e489f75026` for MadScience.dll and `fc97eb821d402317` for Grid main.js. Confirm the loaded revision during the next MO2 playtest.
- [ ] In a modded test profile, craft, equip, cast and reload a scratch spell and an edited preset. Check dynamic IDs, effect values and isolation across saves. Review Agent Hub #11 and #12 with the results.
- [ ] Check the shield at the left grip and forearm through guard, parry, bash and recoil with both melee and firearm loadouts. Track living ship room specialization under Agent Hub #4 and shark collision and facing under #3.

## Open - Flux summons

- [ ] Follow the [summon improvements and unique skeleton checklist](docs/TODO_Summons.md). Verify Spectre animation routing and the active species rigs before porting more hand changes.

## D2R conversions

- [x] [HD references and skeletons](docs/TODO_D2R_Conversions.md#hd-source-assets) cover 119 characters and 595 skinned GLBs. Use the source skeletons, weights and animations for actor conversions.
- [x] Rebuilt 22 HD effects and verified all 599 staged models, their materials and their SpellDB component entries.
- [ ] Check effects, native skeletons, animation graphs and hit events in Starfield.

- [x] Install nine [Natural Disasters](docs/TODO_D2R_Conversions.md#natural-disasters) component presets in SpellDB. Offline recipe and pack checks passed.
- [ ] Test packed preset loading, portable fallbacks, save migration and dynamic FormID reuse in Starfield. Check the nine spells against the source behavior table.
- [x] Install nine [Knife Arts](docs/TODO_D2R_Conversions.md#knife-arts-test-plan) SpellDB component presets and 20 hollow voxel patterns. Verified the 18 packed D2R recipes against their installed portable templates.
- [ ] Test knife selection, first-impact spills, missing weapon fallback, save/reload and transient cleanup in Starfield.
- [x] Stage nine [earth, weather, wind and alchemy recipes](docs/TODO_D2R_Conversions.md#earth-weather-wind-and-alchemy). The pack now has 27 D2R component presets. Native decoding and a cross-school remix passed offline.
- [x] Converted the [six Riftcaller templates](docs/TODO_D2R_Conversions.md#riftcaller-components). All 33 D2R templates now use SpellDB dynamic presets and editable Grid components.
- [x] Fresh QASmoke run d2_riftcaller_20261219-071036 passed all 21 steps. All six templates applied and compiled. The test did not cast spells or load saves.
- [ ] Verify previously saved grids, field timing, paired travel, collapse ownership and reload in Starfield.
- [x] Map [Venom Calling](docs/TODO_D2R_Conversions.md#venom-calling) sentries, pets and passives. Native sentry rules passed standalone tests.
- [ ] Connect the three sentries to Grid casting, plant references and Arcane Decay. Verify in game before adding mobile pets and passives. Preserve original-only restrictions for Giant Raven, druidic boar, Thornbear and Spikecoat.
- [x] Installed [Acid Magic](docs/TODO_D2R_Conversions.md#acid-magic) with 15 components, 22 amplifiers and all 11 Soulash 2 passives. Custom spell and projectile recipes passed offline checks. The shared catalog now uses 199 of 512 modifier slots.
- [ ] Finish Acid Gag alert suppression and verify speech, casting, custom spell interactions and save recovery in game. Preserve independent detection by other enemies.
- [ ] Track all [34 gameplay sources and seven references](docs/TODO_D2R_Conversions.md#conversion-queue). Keep resistance-cap and save-format research separate.

## Open - Thornblight native creatures

- [ ] Follow the [Thornblight implementation checklist](docs/TODO_Thornblight.md). Start with native animation bindings and a standalone actor test, then connect the player transformation, Spikecoat pack and spell grid.

## Open - Conduit release and desktop ModBot access

- [ ] At the PC, reconnect the updated Starfield ModBot plugin to the desktop client. Verify remote one-time approval prompts reach the phone. The GPU queue and runs folder passed, but the host denied writes to C:\Users\Arend\Documents\My Games\Starfield\SFSE\ModBot before MO2 started. Grant scoped access through the host and rerun modbot_check_permissions. A prompt alone cannot grant folder access.
- [x] Install the seven spell-art records and arc_spellart.pex for the runtime already in MadScience.dll. The seven models and both installed files passed static verification. In-game playback remains open.
- [x] Build and install the weapon model and muzzle changes. The normal MadScience build recompiled ConduitVisuals.cpp (including WeaponForms.inl) and Muzzle.cpp, and the live DLL matched that build at installation. See the newer comparison above.
- [ ] Verify first- and third-person weapon models, late attachment and workbench refits, including hand poses and drum position.
- [ ] Once access and build are ready, run conduit_visible through MO2's SFSE shortcut in fresh QASmoke without loading a player save. Review archived results and screenshots. Separately verify dropped weapon settling and pickup, then check projectile origins during recoil on the original, launcher, forearm, SMG and bow in both views.

Plugin lives in `MadScience/plugins/ArcaneConduit/` in this repository and ships inside `MadScience.dll`.
Spell source of truth: `spells/catalog.json`. Personal templates: `%LOCALAPPDATA%/ArcaneConduit/Templates/`.

---

## Done

- [x] Biblical-accurate angel constructs (Seraph / Cherub / Ophanim) — copy, sounds, NIF + `.mesh`, ESM wiring
- [x] Ball Lightning (`BallLightning`) — one drifting plasma orb; charge/arcs/collapse; extra emitters fatten, they do not spray
- [x] Mini Meteorite (`MiniMeteorite`) — its own molten-volley base spell; kinetic + thermal; shatter/crater; extra emitters multiply count
  - Hailstorm / Iron Shot / Molten Rain / Seeker Cores / Cluster Seed are grid rescales (modifiers + Cluster Seed impact trigger), not extra SPELs
  - Unique mesh `fx_meteorite.nif` + HAZD `Arc_Hazd_Meteorite`; sounds meteor_spawn/hit/break/shatter/crater
- [x] Spell-grid layout snapshot (`ExportLayout` / `ImportLayout`, dirty flag, 8 banks)
- [x] Template v1 — JSON schema `arcane-conduit-template`, `Templates.{h,cpp}`
  - Personal save/load/delete/rename
  - Mod-file templates from `Data/SFSE/Plugins/ArcaneConduit/Templates/*.json`
  - Auto-save current layout every 30s; restore on data load
  - Validator: missing runes are warnings, not hard failures; schema version check
  - Papyrus natives on `arc_conduitbridge` (list / apply / save / delete / rename / reload / last error / fusion line / autoload line)
  - Optional v1 fields (older JSON unchanged): `fusion` + `storedBank`; `autoload` `{ zones, suits, schools }`
  - Starter / theme kits: `chaos_spray`, `razorstorm`, `seraphim`, `ember_amplify`, `abyssal`, `angelic_pair`, `telekinetic`, `vine_maw`, `challenge`, `npc`, `ember_chain`, `ball_lightning`
  - xmake copies Templates folder on install; `MadScience.dll` builds
- [x] `Field::AtPoint` for placing a zone on an existing body (saw entropy bloom, etc.)
- [x] Saw config getters + INI read in `Config.cpp` (`fPullRange`, `fOverspin*`, …)
- [x] Template UI / OSF — `arendeth.arcane-conduit/templates` lists mod vs personal, 8-bank preview, apply / save / rename / delete, missing-rune warnings, fuse-pair line, autoload line; F8 opens templates, F7 opens the hex grid
- [x] Compile template Papyrus natives into the deployed PEX
- [x] Saved-layout combat hotkeys intentionally disabled in Config.h and Config.cpp. Old Favorites and TemplateHotkeys INI switches are ignored. Apply layouts through the OSF list or a file.
- [x] Favorites mapping — keys 1–8 load Grid A + Grid B (element + delivery; triggers ride the banks); bind from the template UI; persists in `%LOCALAPPDATA%/ArcaneConduit/favorites.json`
- [x] Export / import — Export copies a personal JSON to `%LOCALAPPDATA%/ArcaneConduit/Export/`; Import adopts files dropped in `Import/` (unique id on collision) and rescans `Templates/`
- [x] **Per-save persistence** — sidecar JSON under `%LOCALAPPDATA%/ArcaneConduit/Saves/{playerID hex}/` (SFSE has no cosave API). Live `current_layout.json` + `{saveName}.json` on save; restore on load. One-time migrate from the old global `current_layout.json`. Personal templates / hotkeys / favorites stay machine-wide.
- [x] **Safety caps in the snapshot** — compiled capacity / essence / instability / trigger cap / durability / arcane written as `caps`; import strips resource-grant fields; energy (potential) is always 0 in a file
- [x] **Auto-generated suggestions** — F8 Suggested tab: school affinity, favorite-trigger chain, budget fit / leftover capacity, stable vs overclock; Keep saves to personal. Distinct from `autoload` (suggestions generate a layout; autoload applies an existing tagged file).
- [x] **Shipped theme builds** — abyssal, angelic pair (Seraph+Cherub fuse), telekinetic hold, vine-maw, challenge echoing maw, NPC caster, chains-that-burn fuse, ball lightning
- [x] **Saw chaos variants** — `[Saw]` INI keys; pull / overspin / phase-slash / rend / entropy bloom / echo in `Saw.cpp`; catalog `ChaosScatter` / `Phaseslice` / `Vortexsaw`
- [x] **`verify.py` FormID / CK-RECORDS drift** — `sync_docs.py` rewrites CK-RECORDS.md and README.md from the built ESM; verify checks both plus range rows. 258 records, 2285 checks.
- [x] **True hold-to-channel** — player Wave beams/pull/push are a held current; let go and it dies. `Sustained Arc` tagged `beam`.
- [x] **Native cloak** — TES CloakEffect leftover rewritten for guns. `Stormshroud` / `Cindershroud`. Iron sights hold it open.
- [x] **Native slow time** — TES SlowTimeEffect leftover rewritten without touching world timescale. `Clockveil`. Plugin dt + hostile walk; iron sights hold it open.
- [x] **Dual-bank fusion templates** — optional v1 `fusion: true` + `storedBank`; Apply aims Grid A + Grid B (does not auto-hold the fuse modifier); OSF Save as fuse pair; shipped `angelic_pair` and `ember_chain`
- [x] **Zone / suit / school-affinity auto-load** — optional v1 `autoload`; applies an existing tagged file on suit then zone change. First sample after load is a baseline. School-on-draw off by default so save restore is not overwritten. INI `[AutoLoad]`. Distinct from F8 suggestions.
- [x] **Non-Lethal Framework** — soft support. `Arc_Behavior_Stun` redirects kinetics to ElectromagneticHealth and SetUnconscious at zero so NLF can restrain. Spells: NeuralStun, Sleepwave, EMPBloom, Shackle. Modifier `NonLethal`. No NLF master.

- [x] **Repair Sphere** — high-cost Vitalics delivery (`Arc_Behavior_Repair`). Sustain drains essence into a reserve; pulses heal allies and mend nearby DEST. Overflow → CorruptionPool at 2×, DOT after `fActivationThreshold`. Safe ally clamp; hostiles can be weaponized. Variants: Repair Sphere (field), Mender Bolt (beam), Repair Drone (homing). INI `[Repair]`.

- [x] **Crystalline Shardball** — Flight shatter (`bounce`+`cluster` → `Shape::kShatter`). Ice FLP + Core/Shard_00..11 MULTI_MESH; SA3 `shardball_*.wav`; HAZD `Arc_Hazd_Shardball`.

- [x] **Caustic Vine Orb** — `VineOrb` module (`Arc_Behavior_VineOrb`). Hold draws plant-muscle vines onto a hostile (elastic potential), release flings a pressurized acid vessel. Segmented MULTI_MESH: `Shell_00..05` peel as HP drains over time (each plate vents liquid+gas from hollow Brew); `Vine_*` detach after half shell; final pop OilFire dump. Mats 49/50/51; FLP; SA3; INI `[VineOrb]`; `export-vineorb` installed.

The v1 template spec is complete. New optional fields stay on schema v1 (same pattern as `fusion`).

---

## Open — spell system gaps (audit 2026-12-15)

Found while checking the Copilot dual-cast / grid / trigger / delivery drafts against the code. Most of those drafts are built; these are the parts that are missing or that keep the built parts from showing in play. Full notes: the spell-db design doc §36–37 and `copilot-draft-vs-code-audit.md` in the session notes.

### Progression and rules
- [ ] **Give the Conduit rank a source.** Check how hardware progression updates `Arc_AV_ConduitRank`. The current weapon cast path checks weapon capacity against `CapacityForRank(MinFusionRank())`. Test actor rank and equipped weapon capacity independently. Options: Mk I–V OMODs or recipes that set the rank, tie it to the craftable Conduit (weapon-type work), or an INI override for testing. Console stopgap: `player.setav Arc_AV_ConduitRank 3`.
  - Implemented a test override in [Conduit]: uPlayerRankOverride=0 uses the actor value. A positive rank applies to the player without changing the save and clamps to the last configured capacity tier. Hardware progression remains open.
  - Custom Conduits now craft a new DynamicForms gun from the Spell Grid panel with adjustable damage, fire rate, reload time, and capacity. Recipes live in the per-save sidecar. The DynamicForms census can reclaim these guns when unreferenced. In-game crafting, reload, and cleanup still need verification.
- [x] **Elements cost no capacity.** SpellGrid skips element capacity and retains each element's essence multiplier.
- [x] **Fusion adds no capacity gate.** Mutation and player casting accept the combined load of both grids. Capacity still scales fusion costs.
- [x] **Show why fusion was refused.** The cast path shows the required Conduit rank on the HUD, throttled to once every two seconds.
- [ ] **Test the capacity and rank changes in game.** SFCoreFixes issue #8 compiled all three changed translation units. Verify cast costs, over-budget fusion, and the low-rank notification after building and installing MadScience.

### Making spells look and feel different
- [ ] **FusionLook in game** (built 12-15, untested): a fused bolt wears the element spell's mesh, and each body hit gets the element's shader. Check a real fused cast; `[FusionLook] expl.<material>` rows are optional.
- [ ] **Draw the chain.** Anchorchain / Tether only shade the hooked bodies; there are no visible links between caster and targets (link mesh, ribbon, or segmented bodies).
- [ ] **ConduitVisuals is off** (`[ConduitVisuals] bEnabled=0`): find out why before turning the weapon tint back on.
- [ ] **Effect variety.** The catalog has 934 spells but only 15 magic effects, so most spells differ in numbers and keywords, not effect. Use runtime MGEF/EXPL/HAZD variants per school or spell (SpellForms already makes them).
- [ ] **Staged models.** Only a handful of spells drive their staged break-apart models (see the stage-wiring audit); the rest have a single `*` sidecar row.
- [ ] **GPU particles are not drawn.** They simulate, but the splat pass picks the wrong colour target (DepthHook).

### Triggers
- [ ] **TriggerPower in game** (built 12-15, untested): a trigger's energy share now scales the payload it casts, and an energy-spending trigger with nothing after it echoes its parent spell.
- [x] **School effects for triggers**. Both INIs include a default EXPL for each of the 20 catalog schools. A trigger-specific row takes priority.
- [ ] **Verify trigger visuals in game**. Run the ModBot scenario `trigger_school_fx` in a loaded world. Then cast an energy-consuming trigger and check the target effect against the school ID in the TriggerPower log.
- [ ] **Categories by trait distance** (user, 12-15): crafted spells are not limited to catalog rows, so a spell's school is its nearest cluster in trait space (delivery, element, damage type, behaviours, strength bands), or a blend. Code that keys on a fixed school name should read the blend instead.

### Crafted spells and powers
- [ ] **Crafted tag recipes** (design §33.4): spells built from tags, plus a RowFor(spell) lookup so life, hazard, bolt look and cast cue follow the recipe instead of a catalog row.
- [ ] **Starborn powers as pool entries** that draw on the StarPower pool (SFCF::StarPower), rebalanced for the Conduit.
- [ ] **Verify staff power behavior.** ConduitClone.cpp registers `SpellForms::SetPowerRule` for the Forearm form. Check power consumption and balance when equipped and confirm switching away restores normal casting.
- [ ] **Cluster delivery check:** verify the explosion's spawn count (EXPL +0x1C4) with `sTestDelivery=aimed:Arc_Proj_Fireburst:Arc_Expl_Fireburst:Arc_Proj_Fireburst:3`.

### Delivery methods
- [ ] **Environmental interaction — built 12-15, untested in game.** Telekinesis picks up loose world objects (MISC, WEAP, AMMO, ARMO, movable statics with a physics body) near the aim point when it has no bodies to fill its hands. Lift/Gyre/Plate carry them, Throw/Slam/Scatter launch them, and a thrown object deals ½mv² (`[Telekinesis] fPropHitPerJoule`) plus the field's spells. Mass comes from the object type, because Havok body mass is not mapped. INI: `bProps`, `uMaxProps`, `fPropGrabRadius`, `fPropGain`, `fPropMaxSpeed`, `fPropThrowSpeed`, `fPropMinHitSpeed`, `fPropHitRadius`. To check: cast a Throw spell with no hostiles near, aiming at a crate or tools.
- [ ] **HUD readouts (local 12-17):** Modifier presses cycle DEST bodies, Flight rounds (kinetic separate from PE), Bloom bolts (remaining energy), and TK fields (held count and lifetime). A parallel trigger readout cycles event conditions, reset crossings, timers, distance and repeats. Swap warnings cover DEST blast thresholds, Bloom detonation and possible energy release. MadScience linked and staged in Build/Data. MadScience/plugins/ArcaneConduit/tests/SwapPreview.py passed with simulated queues. Verify HUD length and timing in game on quick swaps, held fusion, menus and mixed deliveries. Template list refresh snapshots the swap warning into each capacity line. The menu also uses published Bloom and field/horror/portal counts. Verify in-game OSFUI refresh and remaining delivery types. Favorite and template key polling is disabled by design.

### Overheal corruption (Repair)
Built: overflow fills a CorruptionPool at 2× (`[Repair] fConversion`). Past `fActivationThreshold` it spends as a linear, pulsed or ramp DOT (`uDotMode`). Also built: decay, a pool cap, diminishing returns on repeats, and an essence and heat cost per overflow point. Allies get a safe heal by default; risky ally mode, weaponising hostiles and essential immunity are INI toggles.

Built 12-15, untested in game (`Repair.cpp`):
- [ ] **Stages** (severity = undelivered DOT + the pool still building):
  - Corrupted: the DOT runs, and heals received drop by `fCorruptHealPenalty` (30 %).
  - Mutated (≥ `fMutateThreshold` 120): the DOT is ×`fMutateDotMul` (1.5).
  - Rupturing (≥ `fRuptureThreshold` 250): every `fRuptureInterval` s it hurts bodies near for `fRupturePulse` of its severity and places the corruption hazard. On death it releases what is left as a blast (`fRuptureBlast`).
  - Overhealing a target that is already burning now feeds its running DOT instead of being ignored.
- [ ] **Contagion:** at Mutated and ≥ `fContagionThreshold` (150), each `fContagionInterval` s seeds `fContagionShare` of the severity into bodies within `fContagionRadius` × the repair radius. By default it spares the player's side (`bContagionSparesPlayerSide`), essential NPCs and the player.
- [ ] **Cure by safe heal:** healing a corrupted ally spends the charge it cannot put into HP on purging corruption (`fPurgePerCharge`).
- API: `Repair::Purge`, `Repair::Stabilize` (no new corruption, faster decay) and `Repair::CorruptionOf` (severity and stage, for a HUD).
- Left out on purpose: lower max HP, slow and armour loss. Actor-value modifiers are saved with the game and could stick after a reload without the corruption record. Add them only with a persistent record.

Still missing:
- [x] **Stabiliser brew (12-17, source compiled and ESM staged):** `StabilizeCorruption` calls `Repair::Stabilize` and `Repair::Purge` for the drinker's remaining buff duration and purge charge. Base 100 corruption over 20 s; brew from Cryo Core Stabilizer, Focus Crystal and Resonance Tuner. The builder now uses an explicit append-only MGEF registry: new 0x80A, all prior ESM record IDs unchanged.
- [ ] **Verify stabiliser brew in game:** after a linked MadScience build and the staged Brewing ESM/JSON are installed together, mix two carriers, drink while corrupted, compare severity before/after, confirm new corruption is blocked only while active; test repeat dosing, overdose and saving/loading with time remaining.
- [ ] **Feedback:** a corruption meter on the target (`CorruptionOf`), a heal preview showing the overflow, and a warning before an ally crosses the threshold.

### New payload tags (from the 12-15 drafts)
- [ ] **Explode on death — built 12-15, untested in game.** A built-in Rare modifier rune, "Volatile Corpse" (`VolatileCorpse.cpp`). Config appends it after the INI modifiers when the INI has no row of that name, so saved layout indices never shift. Hostiles hit by its branch are primed for `fPrimeSeconds` (8); a primed body that dies detonates after `fFuse` (0.6 s) for (`fBaseDamage` 25 + 50 % of the spell's magnitude) × a size band from `Kinetics::MassOf` (0.4 / 1 / 2 / 3), over `fBaseRadius` × √size metres. It places `sExplosion` (Arc_Expl_Fireburst, or `expl.<material>`) for the look, spares the caster's side, and chains up to `uMaxChain` (2) generations. Still to do: add the row to the source INI's [Modifiers] once claude-flux-intake releases it.

### Tamed and summoned casters (built 12-15, untested in game)
- Familiar Relay falls back to the nearest tamed caster on the player's side within 40 m when no Robo-Kitten is in range (`Spells.cpp TamedRelay`).
- Magical Flux species cast their own kit (Templates/flux_<species>.json, rooted in one of their Flux spells): Fire, Lightning (record Arc_NPC_FluxStormWisp), Shadow, Prismatic, Scout and Elite Scout wisps, the Lightning-Charged Dragonfly (the old storm wisp; summon only, as it has no Xeno Master species), Spirit Guide, Echo Spirit, Familiar, Fire Elemental, Ember Drake, Shadow Wraith, Dream Guardian and Lesser Demon.
  - They are keyed by NPC EditorID (summons) and by the Xeno Master species keyword (catches), from the Flux bind file.
  - Golems, beasts and undead warriors stay ordinary companions.
  - The bind file can override a kit per species with `"casterTemplate"`.
- [ ] Check in game that a Xeno Master slot actor gets the species keyword, and that a caught wisp casts.
- [ ] Familiar Pounce still needs the kitten (it uses the kitten's sprint AI).

### Creature flight height (user design 12-15; step 1 built, untested)
- Step 1 built: `tools/fly_offset.py` inserts the node (FogWisp staged), and `CreatureFlight.cpp` scans every 0.5 s within 150 m and writes each flyer's FlyOffset height once per model and on change. FogWisp is lifted 3 m by default; `[CreatureFlight] <race EditorID>=<m>` adds races. The install and repack are queued; check by hand: `player.placeatme` a FogWisp Sporeling and look whether the body floats while it walks.
- User additions: the height reference is the last known non-object ground (held while the creature stands on objects); navmeshless ground uses Robo-Kitten-style steering; keep it cheap, it only simulates flight.
- Flying creatures path on the ground below (normal navmesh AI and character controller, unchanged). Only the visible body is lifted, through a non-animated `FlyOffset` node in the creature NIF between the root and the skeleton. That costs one transform write per loaded flyer per frame, and needs no flight pathing.
- Height = base height (per creature) × lift factor, eased, with bob. The planet factor is cached per cell change from `PlanetContext` (gravity, pressure, atmosphere):
  - winged (dragonfly, drakes, SporeFlier): scales with air density; lands in vacuum or very thin air;
  - levitating (wisps, spirits, wraiths, Fire Elemental): ignores air, scales with gravity only;
  - buoyant (spore and gas creatures): rises in dense air, sinks in thin air;
  - lower gravity means higher flight; clamp per creature.
- Trade-off: the hit capsule stays on the ground. Fine for 1–3 m hovers; tall flight would need the controller height raised.
- Steps:
  1. A tool inserts `FlyOffset` into one wisp NIF (nif_collision.NifFile), repacked into the Main BA2 (loose NIFs don't load); prove the node lift renders.
  2. A `CreatureFlight` module with the creature table and planet scaling.
  3. Roll it out to the other flyers.
- Coordinate with the creature-mesh owners before repacking.

### Arcane Anchor Swing (built 12-15, untested in game)
- Built as `AnchorSwing.cpp`, a built-in form rune "Arcane Anchor Swing" (Config appends it; carrier Arc_Spell_ImpactRam).
  - The first trigger pull manifests the anchor at the hand; later pulls swing a 200° arc, or slam when aiming down past 25°.
  - The charge-weapon hold makes swings heavier. Hits deal ½mv² plus the carrier and fused payloads, once per body per swing, with knockback; the slam adds a radial shock.
  - Dual or extra emitters give two mirrored anchors. Swings add overheat, and the anchor fades after 20 s idle or on a swap. `[AnchorSwing]` keys are in AnchorSwing.h.
  - Meshless for now; see docs/MISSING_ASSETS.md.
- Original draft notes:
- A spectral anchor on a short arcane chain, held and swung like a melee weapon with attack input (arcs, overhead slam, whip around the body). It returns to the caster after each swing. Distinct from Flail (a graviton ball wound by iron sights) and Anchorchain (tether round).
- Mass, size, swing radius, damage and chain length scale with magnitude; hold to charge a heavier swing. Hits deal blunt + school damage, knockback and stagger, and fire OnHit / impact triggers.
- Dual-cast splits it into two smaller anchors. Instability scales with mass and swing speed; a heavy anchor can drag the caster.
- Optional creature anchor: a living construct that bites and latches, with some damage passed back to the caster.
- Likely route: the melee swing events DualWield already reads, plus Imbue's hit hook for the payload.

### Material catalog load warnings (fixed 12-15, untested in game)
- [x] Composite parser kept a string_view of a temporary (MaterialCatalog.cpp ParseCompositeList): parents printed blank, and composites 52 (iron/ember) and 53 (lava/iron/ember) were rejected.
- [x] Records::NamedByPrefix used GetFormEditorID(), which is "" for HAZD and others on 1.16.244, so every [HazardTuning] Arc_Hazd_* row was refused; now falls back to the EditorID index.
- [x] Follow-up (same day): with those rows now applying, Records wrote radius / lifetime / imageSpaceRadius as integers. The HAZD record stores them as floats (DNAM: Waterfall 10.0 m / 10.0 s, BioSpore 5.0 / 8.0; CommonLibSF declares uint32), so radius 280 became a near-zero float. Records now writes floats, converts legacy-unit distances above 40 to metres (280 → 4.0 m), and skips any field whose current value is not a plausible float. The DLL installed at 10:57 has the bad write; the fix is queued. Not verified in game: check that the nine hydro hazards look right.
- [ ] Name clashes for the liquids owner to decide: `polymer` (ids 12 and 446) and `solvent` (ids 41 and 449). The metal symbols (al, ti, w, pb…) are first-wins overlaps between built-in metals 258–264 and the later table 292–361; harmless.

### Heat, fragmentation and wind (12-15 drafts; not built)
Already there: material density, conductivity and ignite/melt/vaporize/freeze points, plus split and merge (FLP catalog); per-node staged breakdown in the segment sidecars (`Segments/<nif>.flp.json`: hp, crack, break=detach, impulse, leak, drip, swell, reveal); flight wear on bolt stages (`[BoltStages] fFlightWear`).
- [x] **Friction heat from speed (runtime wear):** measured velocity cubed, approximate density from PlanetContext pressure/temperature, per-bolt heat capacity and exponential cooling. Vacuum produces no new drag heat or wear; split-payload flight protection remains. Optional FLP segment speed (m/s) and heatC (Celsius) thresholds gate flight wear at the 4 Hz wear pass; direct damage and end-of-reach burst unchanged. Electric Orb core/shell and alias plus example sidecar authored and staged. [BoltStages] bFrictionHeat=0 restores legacy wear. Core regression assertions and all four C++ units compiled; DLL not yet linked/installed.
- [ ] **Friction heat visual/phase follow-up and verification:** add material-specific visible glow and actual melt/phase changes (current heat only gates authored crack/reveal/detach); test vacuum vs cabin, slow vs fast, and Electric Orb thresholded stages in game after full rebuild/install.
- [x] **Hardness (12-17, source compiled):** optional per-segment `hardness` (0..1) in the FLP sidecar or runtime overlay. Neutral 0.5 exactly preserves legacy HP loss/debris; softer 0 takes 1.5x stage HP loss and requests 1.5x solid debris, harder 1 takes 0.5x of each. Explicit null resets to neutral. Existing liquid/leak/hazard emission is unchanged. Authored Shardball shards at 0.65 (low HP still makes them fragile); grenade core at 0.8, links 0.35, shell 0.4. Example sidecar and diagnostic segment dump updated. Pre-authored mesh parts still detach as before; no runtime fracture or particle-mass conservation added. Core assertions and both changed C++ translation units passed.
- [ ] **Verify hardness in game:** use an identical-damage pulse on equal-HP soft/hard test segments; compare crack/break thresholds and solid debris counts, unchanged leak/hazard output, and runtime overlay/reset. Verify the authored Shardball and grenade stages. Full MadScience rebuild and sidecar install required.
- [x] **Mass/volume/heat/momentum conservation, material bodies:** Amalgam fractures and splits retain parent velocity/temperature and divide mass across actual available slots; swarm startup partitions donors rather than duplicating material, full swarms absorb overflow into the leader. Coalescence combines volume, mass-weighted velocity, position and sensible temperature; Liquid globs grow by cubic volume and only merge compatible payloads. Radius uses relative catalog mass/density and a unit-mass reference size; phase sibling density selected when an initial hot material reaches melt temperature. Worker node storage reserved before splits. Both C++ units compiled and standalone conservation tests passed.
- [x] **Plugin-flight consuming projectile splits:** Cluster/Shatter Fracture, ClusterBomb, Forking and Splitter now divide physical mass over actual births and use cubic volume radii. Correct the fan mean velocity to parent momentum; configured velocity retention now controls relative fan scatter rather than net motion. Magical charge budget and rune inheritance remain separate; Fracture respects capacity and transfers the sole glyph if only one slot. Temperature carried across in-flight splits and catch/relaunch; Twining radius follows its mass share. Relative area/mass scales existing atmospheric drag (bounded; orbit exempt). Core tests and affected Flight/caller units compiled.
- [x] **Native split thermal handoff and plugin-flight phase simulation:** native Forking/Splitter/ClusterBomb consume measured last-positive velocity (70 legacy units/m calibration), relative mass/radius estimated from scale and configured launch values, and tracked temperature when the native form is discoverable. Bounded thermal registry resets on load/identity replacement; split-protected plain bolts accumulate heat independent of FLP wear. Flight integrates drag heating and ambient exchange, tracks sensible/latent heat and liquid fraction for reversible Catalog phase pairs (ice/water), scales volume with mixed phase density and updates material ID on complete melt/freeze. Phase state inherited by splits and catch/relaunch. Effective heat coefficients are approximate (relative mass, common heat capacity/latent heat); no native Havok mass measurement. Six affected C++ units compiled; thermal regression asserts passed.
- [x] **Native consuming split exclusivity:** shared bounded per-projectile reservation ledger across Forking/Splitter timers and ClusterBomb/Forking/Splitter impacts. Success commits once, failure releases; duplicate and concurrent callbacks cannot spend the same native body. Identity/initialization and load reset protect reused FormIDs. Consumed native bodies retire without ricochet/piercing continuation. Regression tests (concurrency, failure fallback, recycled identity, capacity, stale token and load reset) passed; four changed units compiled.
- [x] **Hydra Flight material sourcing:** each conjured head m = parent reference mass * HeadStrength, compact radius from mass and catalog density; Fat mutation retains a porous magical collision envelope. Growth cost = existing arcane bill plus configurable [Hydra] fMassEssencePerBaseBody (default 2 Essence per configured Flight mass of new material, generation multiplier applies). Payment at accepted Flight birth instead of at queue time; no charge for capacity-rejected or unspawned cascades. Native references use estimated scale mass and observed speed; new material starts at authored initial temperature. Non-Flight Hydra growth paths retain their existing payment scheme. Parent momentum is not consumed; magical conjuration supplies mass and launch impulse. Standalone growth test and Flight/Hydra units compiled.
- [x] **Flight thermal coefficients and ice/water phase fix (12-17).** Water ID 0 is valid and granular ice is a solid for thermal purposes. Separate liquid and solid capacities, ice fusion energy, and material-specific heat for water, ice, snow, ethanol, iron, copper, gold, aluminum, lead and silicon. Relative mass is treated as gram equivalents for heat calculations. Native launches share ice initialization and retain INI capacity. Thermal, native split and Hydra tests passed 10 runs each. Linked and installed MadScience with all three changes. Backup in Build/ThermalFlight17/Backup.
- [ ] **Remaining thermal/fragmentation work.** In-game verification of splits, Hydra payment and melt/refreeze. Extend heat coefficients beyond the covered materials, implement one-way solidification/vaporization, calibrate native mass and add phase-specific native mesh/FLP glow.
- [ ] **Thermal wind:** hot bodies make updrafts and cold bodies downdrafts (∝ ΔT × V^⅔); fragmentation gives a radial burst, coalescence an inward pull. Feeds Air / Storm / debris.

### New content ideas (12-15 drafts; not built)
- [ ] **Stellar Hermit set:** Stellar Shards (magnetic shards that drift up and coalesce into an Iron Conflux meteor that discharges arcs), Magnetic Ascension (lift field), Celestial Lattice (tether grid with damage marks), Pulsar Snare, Comet's Maw (molten dash), Gravity Bloom, Nebula Wisp, Starforge Pulse (charge node), Void Lantern (transformation), Celestial Communion (meteor ring). These overlap Meteorite, Magnetic Twister, Gravity Matrix and Electric Charge; build them as new forms or grid recipes.
- [ ] **Dragon Breath environments:** a vacuum plasma mode, an underwater pressure-pulse mode, and ignition that spreads to nearby flammables.
- [ ] **Explosion-on-shield-break / rift-pass / Aether-surge triggers:** ship-scale events, so they belong in ShipWeaponPowers, not the grid.
- [ ] **Dungeon content:** vortex storms and gas storms on Bloom Floors, capacitor nodes, the Vortex Leviathan and its loot (Shadow Seed, Vortex Core, Capacitor Core…).
- [ ] **Kernel grafting:** a trained creature's spell kernel unlocks a weapon or passive in a biometal ship's Synaptic Mantle (no graft code in ShipWeaponPowers yet).
- [ ] **Ice wall as real collision:** Frostwall soft-blocks, because Havok's kinematic box is unmapped. Place a static with box collision (`nif_collision.py` can generate it) at runtime instead.
- [ ] **Per-body-part chill / freeze / fracture** for Needle Shower (today the whole target), and ship subsystems through ShipWeaponPowers.
- [ ] **Magnetic Twister:** rip armour plates off actors and spin turrets; a trigger that fires on magnetized targets.

### More 12-15 drafts (not built)
- [ ] **Dual-cast priming residue — built 12-15, untested in game** (`PrimingResidue.cpp`). When the stored (secondary) loadout is fused in, the fused shot leaves a weaker copy of that secondary form's own hazard ([Spells] hazard column) where it ends: at the first body the shot's spells land on (×0.45×0.75), or where it was aimed once the delivery's life runs out without a hit (×0.45). Not when the secondary is itself the fused delivery. Cap 3 per caster per 8 s. The weaker hazard is a cached runtime HAZD copy with radius and lifetime × scale (`SpellForms::HazardVariant`, 5 % steps). `[PrimingResidue]` keys: bEnabled, fScale, fHitFactor, fWindow, uMaxPerCaster, fResidueLife. Secondary forms without a hazard leave nothing.
- [ ] **Dark Anchor Orb** (Tree of Savior inspired): flies and drifts upward while its dark aura grows, anchors after a set distance or time, then shrinks as it spends its energy in pulses until it fizzles or bursts. Its aura feeds Corruption marks. Its primed (secondary) form is a short weak aura at the end point.
- [ ] **Spiraling Void Vortex** (Tree of Savior inspired): a spinning column that pierces (stacking "rotational wound"), slows over time, then seeks the nearest surface and becomes a dark hazard pool, or a fading nebulous field when no ground is near.
- [ ] **Mesh deformation with collision:** MorphDrive swell and morphs plus segment detach exist; collision never follows the shape. Options: swap prebuilt convex proxies per stage (cheap), or move compound primitives per socket. A runtime convex rebuild is not mapped in the engine.

### Engine stability at 120+ FPS (in progress in its own session)
- [ ] The game itself becomes unstable with the frame cap raised past 60 (physics/Havok step, ragdolls, character controller, UI and Papyrus timing). Being investigated and patched from SFSE in the "Engine stability at 120+ FPS" session (local_1bde43a4). `FrameBudget` only covers the mod's own tick.

### Friendly safety
- [ ] **One shared friendly-fire rule.** Every Copilot draft asks for the same scale: hostile 1.0, ally 0.2–0.3, caster 0.05, with impulse scaled the same way, and high-energy triggers firing only on hostile or world hits. Today each module handles allies its own way (`TkHurtsCaster`, Repair's safe heal, arcs that prefer hostiles, Seeking and Hydra never locking allies). A shared `Targeting::FriendlyScale(caster, victim)` used by `Kinetics::ApplyDamage` and the blast helpers would cover most modules at once.

### Repair-gap audit (12-15, 43 spell modules, read-only)
The reconstruction mostly held: no stub bodies; every Update/Fire/Collapse is wired; every trigger kind has a source; Blast Nova is wired. The Device ship family (ally, brood, sphere, turret, recall) looked unreachable but is called from ShipWeaponPowers `PowersBridge.cpp`. Real gaps:
- [x] (fixed 12-15) `MiniTwister::TrailAlong` written: a Spirally Flight round carrying a Mini Twister drops a small column every `fTrailSpacing` m along the helix (radius × `fTrailRadiusMul`, life × `fTrailLifeMul`, cap `uTrailMax`, oldest trail evicted first; trails do not count against `uMaxLive` and cannot drop further trails). Called from Flight.cpp's Spirally branch. Untested in game.
- [x] (fixed 12-15) `MagmaOrb::ConsumeTravel` was not in the travel sum (Spells.cpp ~1934), so kOnDistance on a magma orb uses virtual speed.
- [x] (fixed 12-15: Saw and MagmaOrb added; the others report no travel and must stay out, or distance triggers stall) The airborne check left out Saw, MagmaOrb, VineOrb, DragonBreath, Portal, Amalgam, Repair and Imbue (their `Count()` is unused).
- [x] (fixed 12-15) Portal had no `TotalPotential`/`DrainPotential`, so Construct's potential sums skip it, although the header promises the arcane/potential/durability seam.
- [x] (fixed 12-15) `Repair::Collapse` was missing from Construct's world collapse (Construct.cpp ~1066–1117); only DualCast and SpellPages call it.
- [x] (fixed 12-15: sampled when the chain goes taut) Flail never called `Triggers::SampleTension`, although Config.h says a flail yank raises kOnTension.
- [x] (fixed 12-15) Wildmagic: each second of a live wild cast rolls `fElementalDriftRate` to slide the cast material to another base spell's (Construct::RememberMaterial), and leaks `fPulseDamageScale × fChaosBurstScale × 0.25` per second to everyone within `fEnergyLeakRadius` (legacy 500 u → 7.1 m; friendlies × `fFriendlyDamage` unless `bRiskMode`). The INI comment still says "stubbed" (the INI is claimed by claude-flux-intake). Untested in game.
- [x] (fixed 12-15) Orphaned INI keys: ChaosBalls `fLifetime` is now the life for forms without their own [Spells] life; VineOrb `fConstrictDuration` holds the constricted body in place with crush ticks (half the yank's damage spread over the duration); ShipWeaponPowers PowersBridge did pass its own literals for ship companions and brood, so it now reads `[Device] fAlly*` / `fBrood*` (defaults equal the old literals; radius keeps the weapon-stat formula with the INI value as the floor). Imbue `fMinDrop` is documented in the INI as intentionally unused (kept for old inis). Untested in game.
- [x] (fixed 12-15) ChargedRunes `sDischargeType`: Shunt = the whole glyph ×1.6 into the nearest hostile within 2× radius, then hops; Anchor = the glyph stays planted and pulses ¼ of its charge 4 times, 0.75 s apart; Imprint = every body in the radius carries ×1.4 of the share and is struck from above 1.5 s later wherever it ran. Remote detonate: `[ChargedRunes] uDetonateKey` (0 = off, no default key) bursts every live, unplanted rune. Also fixed the bolt chest height (80 → 1.1 m, a legacy-unit leftover). Untested in game.
- [x] (12-17, compile verified) ChargedRunes micro-runes: Flight cluster/shatter fracture now retires the parent glyph and attaches unique child IDs, each with 1/N charge, recharge, upkeep and capacity; partial allocation respects uMaxLive without evicting other casts. Micro-runes have smaller discharge radii and do not duplicate full-size hazards. Retired Flight rounds discard unplanted glyphs, planted anchors no longer move, recharge or reset on repeated hits.
- [ ] **Verify micro-runes in game**: enable verbose logging, cast a Charged Runes + Shardball or cluster Flight spell, check the split log for distinct bounded children and their impact effects. Test piercing Anchor discharge stays at its first position until all pulses finish. The consuming Forking/Splitter/ClusterBomb paths now transfer runes (12-17, compiled), including Flight midair/impact/shatter and engine-projectile split hooks that emit Flight children. A refused split preserves the original glyph and normal impact discharge. No duplicate rune on scheduled ClusterBomb chain waves or non-consuming Hydra growth.
- [x] **Flight split iteration safety**: queue new rounds separately during Update (including launch/relaunch); count queued births against capacity and admit them after the live iteration. Consume a parent only once; stop processing an impact after a successful consuming split instead of decrementing a zero contact count. All five affected C++ translation units compiled.
- [ ] **Verify all split paths** with verbose logs: Forking timer/proximity/impact, Splitter distance/release/impact, ClusterBomb impact and Shardball break. Compare children and their charge shares, saturate flight/rune caps, verify failed split fallback, one consuming split on overlapping tags, and no crash while iterating full capacity. Repeat using actual engine projectile hooks (not just simulated Flight). Special bolt missile path bypasses the ordinary ClaimImpacts hook and still needs a separate audit.
- [ ] The units problem (70 units per metre) also covers `[Orbit] fRadius` 260, `[Telekinesis]` and `[Repair]`. It is not in ConvertLegacyUnits; the arcane-conduit-fix-70-un session owns it.

### Assets
- [ ] See `docs/MISSING_ASSETS.md`: 207 sound keys without installed audio, meshless base spells, missing hazards, undrawn chains, stage sidecars.
- [x] **Author the missing spell mesh sources.** Issues #5-7 delivered 19 original GLBs and two standalone effects with textures and conversion notes.
- [ ] **Integrate the original spell meshes.** Convert and bind NIFs, preserve child nodes, and verify tethers, Surface Ride, Volatile Corpse, and Repair stage transitions in game.

### Discoverability
- [x] **First-equip controls hint** (`DualCast.cpp`): one HUD notification per game process, delayed past blocking menus, with F7/F8 defaults, the configured swap/fusion modifier and minimum fusion rank. No save changes. Compiled the changed translation unit.
- [ ] **Verify discoverability in game**: from a fresh launch run ModBot `conduit_controls_hint`; check the screenshot for readable HUD text and confirm no duplicate on re-equip. Requires a linked and installed MadScience build.

---

- [ ] **Surface Ride — built 12-15, untested in game** (`SurfaceRide.cpp`, built-in modifier rune "Surface Ride", cost ×1.2, capacity 70, rare). The cast grounds where it is aimed and travels along floors, ramps and walls: steps along the heading projected on the surface, re-finds the surface with short rays (forward = climb a wall up to fClimbDeg 95°, down = stay on, wrap = roll over a convex edge such as a wall top or ledge), leaps a gap it cannot wrap (fLeapCost 4 m of budget). Budget = fRange 25 m × cast charge ÷ √projectiles; climbing costs ×1.5 per metre, each hit 2 m. Steers toward a hostile within 6 m. Each hostile it reaches gets the base spell plus the branch payloads (once per 1 s per rider). Non-hostiles in the path get a weaker runtime copy (×0.25, `fFriendlyScale`), or nothing if no copy can be made. Placed hazards (this trail, priming residue, wells) still deal full engine damage to friendlies: needs one shared rule. Extra projectiles fan out as separate riders. No surface near the aim point → normal cast. Visible trail: every 2 m a weak copy (×0.3 radius/life) of the base spell's own hazard, max 10 per rider (`fTrailEvery`, `fTrailScale`, `uTrailMax`, `sTrailHazard` for the ~1/3 of forms without a hazard, default none); plus the material particles. No rider mesh (see MISSING_ASSETS). Untested: whether WorldRay hit normals are right (the collector reading was never verified), wall climb, ledge roll.
- [ ] **Spike Wave — built 12-15, untested in game** (`SurfaceRide.cpp`, built-in rune "Spike Wave", cost ×1.3, capacity 85, rare). A Surface Ride rider with no contact hits: a hostile within 3.5 m ahead (35° cone, or standing on the wave) gets a spike under its feet — `Arc_Hazd_FluxDruidStoneSpikes` at ×0.6 (`sSpikeHazard`, `fSpikeScale`), the base spell + payloads, and a 4 m/s upward shove. One spike per rider per 0.6 s, same body again after 1.2 s; friendlies never spiked. Untested: what the StoneSpikes HAZD looks like at that scale.
- [ ] **Living Vines — built 12-15, untested in game** (`SurfaceRide.cpp`, built-in rune "Living Vines", cost ×1.25, capacity 80, rare). 3 vines (or one per projectile) sprout at the aim point and grow along the ground at 3 m/s for 12 m × charge, seeking hostiles within 12 m, leaving `Arc_Hazd_FluxDruidGraspingVines` ×0.35 every 1 m. Touching a hostile latches: base spell once, `EntanglingVines` ×0.5 at its feet, held 2.5 s × charge (pulled back to the anchor up to 6 m/s) with a 0.3× spell copy every 1 s. Two vines of one cast holding two bodies drag them together (3 m/s). Hold over / vine spent / edge → briar `ThornWall` ×0.6. Not built from the draft: growth speed by surface (soil/rock/water; WorldRay does not return the surface material), fire/acid destroying vines, the healing-grove variant.
- [ ] **Ember Torrent — built 12-15, untested in game** (`SurfaceRide.cpp`, built-in rune "Ember Torrent", cost ×1.4, capacity 100, rare). The base spell flies as itself (own projectile and look); where it lands on a body (VmBridge::CastSpell hook), or where it was aimed after distance ÷ 30 m/s, it splits into 4 Surface Ride fire walls fanned over 120° that share one pool (40 m × cast charge) for travel, climbs, hits and leaps. A wall leaps to reach a hostile 1.5 m+ above it. Pool spent → every wall bursts (base spell on hostiles within 2.5 m). Keys `uTorrentWalls`, `fTorrentPool`, `fTorrentSpread`, `fTorrentFlight`, `fTorrentBurst`, `fTorrentJump`. Not built from the draft: the chaotic flight and the split-on-slowdown (the shot is an engine projectile, so its speed is not ours). Untested: whether the CastSpell hook sees the projectile's hit (PrimingResidue relies on the same), the flight-time estimate.
- [ ] **Per-mesh liquid properties** (user draft 12-15): a `liquid` block in `Segments/<nif>.flp.json` (repellent, hydrophobicity, resistance, absorption, slip, buoyancy, corrosion, drip sockets, wet-look weights) with per-instance overrides; wetness per liquid instead of one material per actor (Wetness.cpp); wetness on props and projectiles; liquid–liquid reaction table (oil + acid → smoke, corrosivity). Skip collider swaps by wetness (runtime shape rebuilds).
- [x] **Electric: sap + bioelectric destabilize (12-17, source compiled):** Arcing Bolt now drains real character Essence from nearby hostiles on direct/arc hits and once per overload, converts 25% of the measured debit into charge, and shares per-target cooldowns across bolts. Default radius 3 m, 6 Essence per target, 12 per discharge (also capped at twice discharged Q), 2 s cooldown. Independent biological destabilization roll P = 0.05 + 0.45*clamp(Q/Qcap,0,1) uses pre-discharge charge, adds a half-strength EM wound through NonLethal, and rolls at most once per target per 3 s; robots/turrets/NonBio/insulated targets and player immune. New [ArcingBolt] bSapEssence and bNerveEffects switches, tunable caps; base arc damage remains 6. Offline Core assertions passed.
- [ ] **Verify Arcing Bolt sap/nerve effects in game:** enable verbose logging, compare actual target Essence before and after, check nearby hostiles vs allies, multiple bolts/cooldowns, and one sap pulse per overload. Confirm insulated and biological immunity keywords, EM wound and nerve-effects toggle. Requires linked/installed MadScience.
- [ ] **Sparkstorm cluster** (user draft 12-15): many small sparks that each harvest charge from conductors and ambient fields, chain at Q ≥ 12, overload at Qcap 40. Not built (ArcingBolt is one bolt; ElectricOrb is one capacitor).

## Blocked

- [ ] Version-migrate old templates when schema goes past v1

Do not bump the template schema to v2 just to add a field. Optional v1 objects (`fusion`, `autoload`) are the pattern until something actually cannot parse as v1.

---

## Ideas

- [ ] **Biometal living ships** - Follow the [living ship checklist](docs/living_ships/TODO.md) for implementation and in-game checks.
  - The living ship is a creature with innate gravity control and its own Designer. The bonded ship supplies vanilla fleet, home ship, cargo and crew references. Verify these references across swaps and Unity hatching.
  - [x] Implement lower-deck passenger movement, shared group planning through SFCoreFixes Jobs, passenger events, cached geometry and background Biological Check.
  - [ ] Verify [passenger movement](docs/living_ships/DESIGNER.md#live-passenger-movement) and Designer responsiveness in Starfield. Test both worker and synchronous paths.
  - [ ] Finish species rigs and segment animation for breathing, fin and wing movement, head tracking and hit reactions. Verify piloting from inside each creature.
  - Our own UI on top (user, 2026-12-08): while a pilot sits in the seat, show extra creature panels alongside the
    game's ship UI (e.g. the animal's mood/hunger/stamina, segment damage, bone/limb state), through the mod's own
    UI (OSF UI web views, like the F7/F8 Arcane Conduit menus). Shown only while seated; the game's ship UI stays.
  - The Robo-Kitten can mount it too (a seat or perch inside, like its creature riding).
  - [ ] Verify graft alignment on animated body segments, walkable interior clearance and collision during movement.
  - Builds on: [Biometal ships are organic modules], Astra's creature skeleton work (own bones, mount points,
    armor slots), creature_scaffold.py, CreatureMount seats.
- **Robo-Kitten modular armor and equipment** (ChatGPT chat advice, 2026-12-10; user: add to plans; not built): pieces by body area, proposed attachment nodes, five armor families, utility modules, seven material tiers, build order. Full text and the points to check against the installed rig and the Mk marks: docs/ROBO_KITTEN.md, "Modular armor and equipment".

- [x] **Installed 12-17 02:01 local:** complete MadScience build linked and staged; normal installer replaced MadScience.dll, ArcaneConduit_Brewing.esm and Brewing.json, six authored segment sidecars; appended only missing ArcingBolt/BoltStages INI settings (existing values preserved). All 10 deployed files verified against staged SHA256/bytes; Brewing plugin already enabled. Backups: Backup/install-20261217-020131 and Backup/install-20261217-020153. No game launch; all in-game checks below still pending.
