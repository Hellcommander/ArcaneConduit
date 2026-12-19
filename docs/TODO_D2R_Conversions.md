# D2R content references for Arcane Conduit

2026-12-18 | 41 reference mods | 34 gameplay sources | 7 shared or research references

Source root on this PC is `D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods`. The folder names below are the exact scope. All 41 were found and checked against mod.json. Keep `tools/d2_references.py` in sync. Do not expand by author name.

Use these mods to identify useful original skills, visuals, sounds and implementation ideas. A reference can contribute one component or a whole skill family. Check its box when the useful parts have been mapped, implemented and tested, or document why a feature was left out. The checkboxes track review and conversion, independent of file import.

## HD source assets

Use D2RMM HD assets as conversion references. The [HD inventory](../assets/ArendethD2/hd_references.json) records each model and the character rig dependencies. Use the [rig exporter](../tools/d2_native/creature_glb.md) for creatures, plants and articulated devices. Static projectile meshes are only for effects. Keep skill icons for UI use and exclude legacy sprites and preview sheets from modeling and animation references.

- [x] Indexed 599 approved HD models and resolved 1,623 distinct HD texture files. The gallery links directly to local HD files. Existing cached legacy files are excluded from the active index.
- [x] Staged and checked 119 character models with 55 distinct rigs, including 64 Runecaster variants sharing base skeletons. All five LODs retain skin weights and animation clips. Runestone LOD3 and LOD4 each required one normal reconstructed from adjacent faces.
- [x] Converted eight Venom Calling rigs with eight clips each. Source GLBs and state machine reports are in `Build/D2HD/Converted` under the Starfield root.
- [x] Rebuilt 22 materials and 88 DDS files from HD maps. Checked UV coordinates on 29,823 triangles, complete mip chains and alpha-derived energy masks. The highest mean absolute mask error after BC4 compression was 1.26 or less on a 0–255 scale.
- [x] Verified 599 staged models, 4,635 nodes, 2,245 DDS files and 7,986 file hashes. Reproduce with `python tools/d2_native/refresh_hd_vfx.py`, then `python tools/d2_native/verify.py` from ArcaneConduit.
- [ ] Check in-game brightness, transparency and texture alignment for Knife Arts, Baromancy, Wild Boar and Thornblight effects.
- [ ] For each actor, check size, orientation, bone roles, collision and movement. Convert the verified rigs into native Starfield assets, bind animation events and verify AI, attack timing and despawn in game. Coordinate Thornbear and Spikecoat with the Thornblight work.

## Conversion queue

Use the current SpellDB format and spell component system for every conversion. Author reusable payloads and delivery patterns, compile dynamicPresets, and generate portable craft:new templates from the same source. A copied asset, a grid template and a tested spell are separate milestones. Check off a source only once its remaining gaps are resolved or explicitly deferred.

| Priority | Work | Next verification |
| --- | --- | --- |
| 1 | [Natural Disasters](#natural-disasters) | Test the installed component presets and field and wave behaviors below. |
| 2 | [Knife Arts](#knife-arts-test-plan) | Test the nine installed component presets, 20 voxel patterns, Steel Rain and Razor Wake in game. |
| 3 | [Thornblight](TODO_Thornblight.md) and SkillModifiers | Verify the two original rigs, form locks, modifier exclusions and shared casts. |
| 4 | [Venom Calling](#venom-calling) | Implement finite sentries before mobile companions. Reuse the poison payload and test ownership. |
| 5 | [Earth, weather, wind and alchemy](#earth-weather-wind-and-alchemy) | Test the nine installed presets in game. |
| 6 | [Riftcaller](#riftcaller-components) | Correct delivery and verify all six original mechanics, concurrent casts and old saves. |

### Riftcaller components

Use `D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\WarlockRiftcaller` (mod.json 0.5.2). Follow the skill rows, constants and modifier definitions in `mod.js` where older design notes differ. Use `hd/global`, `hd/vfx` and `effect_recipes` for visuals. Source distances below are D2 subtiles. Timings use 25 frames per second.


- [x] On December 19, converted the six existing template IDs to editable component recipes in `spells/d2_riftcaller.json`. SpellDB, the portable templates and Grid imports agree for all 33 D2R recipes. The former named chains remain supported by the runtime for older saves.
- [x] Built MadScience.dll (SHA-256 prefix `31aa35a6f5bb9970`) and staged the matching files under `Build/D2Rifts/Data`. Installed December 19. All 46 files matched on recheck. Backup in `Backup/install-20261219-064808`. The shared DLL includes concurrent workspace edits.
- [x] Tested six renamed recipes and checked 6,672 Grid recipes through native decode and restoration with reversed form order. The separate native math tests covered ownership, crossing, accretion, pressure and age scaling. Run `python tools/test_d2_rifts.py ../Build/D2Rifts/Data` from ArcaneConduit to check staged parity.
- [x] Fresh QASmoke run d2_riftcaller_20261219-071036 passed all 21 steps. All six templates applied and compiled. The test did not cast spells or load saves.
- [x] Combat diagnostic d2_riftcaller_combat_20261219-072026 ran all six presets in fresh QASmoke at rank 5. 205 passed, 2 failed, 0 skipped. Both failed checks queried standard portals for dimensional rifts. The Collapse target had negative health before the recast. Neither linkage nor detonation was verified.
- [x] Added a native DirectX 12 pass in FluidProbe/src/ParticleSim.cpp and RiftLens.h. RiftVisuals.h hands the renderer world-space positions, directions, radii and ages. The shader samples a local copy of scene colour, checks depth and projects onto the opening's plane. Intake and outlet have opposite flows. Their colours and forms reference the HD singularity, white ring, horizon, gate and lens layers.
- [x] Built and installed MadScience.dll with SHA-256 prefix F28DD93EC911B424. The original DLL is in Backup/install-20261219-073924. Build B7662DD6BA5FB343 is in Backup/install-20261219-074801. That earlier renderer run (074324) showed a floor-clipped tear and overlapping gates. Event Horizon and Spatial Compression missed their GPU submission checks.
- [x] Fresh combat run d2_riftcaller_combat_20261219-080350 with MadScience 56D66C5D7E55E471 passed 231 checks with no skips or abort. Pair preceded Collapse and the owned pair was consumed. The captures show a vortex for both casts. Spatial Compression remains hard to see in the overexposed room. Visual review stays open.
- [x] RiftTransformTest.cpp passed 35 plane-crossing checks and 49 round trips for horizontal, vertical, inclined and degenerate axes. The harness checks the rotation before gameplay drag and time scaling.
- [ ] Require separate evidence for gameplay, renderer submissions and visible motion. Inspect screenshots before and during casts. Reject effects obscured by materials, the floor, exposure or the second gate. Test from above and below, at an incline and through foreground cover.
- [ ] Test same-cell player crossing in a dedicated world with bTransfersCaster enabled. The default remains off. Verify clearance, facing and momentum on exit. Investigate a second scene camera and cross-cell streaming before claiming see-through exits. The current lens samples the local scene only.
- [ ] Replace the five Flight/Pierce recipes and update tools/test_d2_rifts.py, which currently requires that delivery. Rerun paired combat after replacing the stored deliveries.
- [ ] Test in game with both new and previously saved grids. Verify cost, cooldown, sounds, actor ownership and cleanup. Compare the remaining source skills and modifiers independently of this six-template migration.

| Preset | Required delivery | Gameplay check |
| --- | --- | --- |
| Rift Bolt | Tear behind the target | Place the tear 3 subtiles beyond the target for 2 s. The bolt comes back toward the caster. Knock the enemy 2 subtiles toward the caster or the active intake. Check crossing damage separately. |
| Event Horizon | Passive on wells | Slow enemies within 6 subtiles of the intake, active mine or vortex by proximity, up to 15% + 2% per level capped at 60%. Within 4 subtiles of the outlet give the caster +20% run and +15% cast speed. Verify removal on exit. |
| Spatial Compression | Ground area independent of a pair | Shrink radius from 6 to 3 over 4 s. Pull inward and crush every 0.4 s. Check +10% per enemy, rising pressure and double damage to immovable targets. |
| Reality Fracture | Redirect existing hostile missiles | Aim through the ground point chosen at cast. Each missile turns once and keeps its course. Base window and cooldown are 1 s. Test Slow Fracture at 2 s. Only Fixed Fracture uses the 38-frame warning, 5 s displacement zone, missile return, final snap and 30 s cooldown. |
| Dimensional Collapse | Detonate existing owned constructs together | With no constructs, verify no new pair opens. Test pair damage from 50% to 100% with age, waiting mines at 60%, vortex and tears. Check cleanup and ownership. Require live targets before measuring damage. |
| Rift Pair | Two independently aimed placements | Place a dormant intake, then an outlet at the second aim point within 3 s. Check timeout, pull, ejection and missile transit. Measure DimRift::Count separately from Portal::Count. |

### Earth, weather, wind and alchemy

- [x] On December 19, staged nine conversions in `Build/D2Elements/Data`. All 27 dynamic D2R presets share a pack with the original 936 forms. Existing template IDs are unchanged. These nine were subsequently installed with Riftcaller.
- [x] Ran pack and JSON parity, portable template comparisons, invalid component checks and native recipe decoding. Verified a custom Cryonics pulse and Lightning Rod's storm follow-up offline.
- [ ] Verify in-game casting, essence costs, reload and effect ownership. Values are provisional Conduit tuning. Check progression, cross-skill bonuses and the source mechanics below.

| Skill | Staged delivery | Remaining source behavior |
| --- | --- | --- |
| Crystal Shards | Aimed crystal with four fragments | Eight radial piercing crystals, half-damage growths for 2 s |
| Earth Tremor | Pulse with 17% slow for 5 s | Check attack speed, movement, rank scaling, 50% cap and curse stacking |
| Jagged Earth | Spike impact with four fragments and slow | Eight arms at cursor, 4.2 s plus rank scaling, 0.6 s ticks |
| Black Ice | Sleet impact with four ice slabs | Eight moving slicks, 2 s duration and nearby Rime |
| Diamond Dust | Three slow homing frost shots | Up to seven clouds, 0.32 s needle interval for 3 s and double hits on Rimed enemies |
| Lightning Rod | Aimed rod triggers Storm | Nearest target every 0.48 s for 6 s, triple bolts against Soaked targets |
| Sheet Lightning | Wide electrical storm | Select visible Soaked targets, consume stacks and stagger one to five strikes |
| Gale Burst | Physical pulse | Compare radial hits and wind visuals against the HD source |
| Cluster Flask | Lobbed carboy with four bomblets | Full-circle spread, 38% damage per bomblet and ingredient rules |

Edit `spells/d2_elements.json`, regenerate with `python tools/d2_components.py`, rebuild SpellDB and run `python tools/test_d2_elements.py <SpellDB-folder>`. The optional second argument writes decoder inputs outside the deployment folder.

### Checklist for each batch

- [ ] Record source version, skill rules, unlock conditions, rank limits, synergies and passive effects. List any approximation next to the skill.
- [ ] Define reusable effects, delivery patterns and donor EditorIDs. Use stable preset keys and dynamic FormIDs. Keep fixed numeric form IDs out of recipes.
- [ ] Rebuild the ACDB pack, readable fallback and component files together. Check legacy indices, decode each template, serialize and decode again. Reject unknown donors.
- [ ] Load the packed preset and the portable template separately. Remix one component across schools, save, reload, then switch characters. Verify no stale references or overwritten edits.
- [ ] Record the installed build and results for cost, targeting, allies, visuals, sound, tick timing and cleanup before marking gameplay complete.

### Natural Disasters

Source DruidPoisonDisaster 1.3.0. Edit `spells/d2_disasters.json`, regenerate with `python tools/d2_disasters.py`, then run `python tools/spell_db.py build` and `python tools/spell_db.py check`. Each packed key is `d2:arendeth_<skill_name>`. The template ID omits `d2:`.

| Skill | Component preset | Remaining source behavior to implement or verify |
| --- | --- | --- |
| Tremor | Stone damage field | Ground-following shard, jagged ground and damage over several seconds |
| Landslide | Three piercing kinetic shots | 2–5 rolling boulders, terrain collision and knockback |
| Flash Flood | Tidal Wave with chill | 4–9 waves in a front, knockback and brief chill |
| Rockfall | Aimed boulder with gravel impact and slow | Drop from above, stun, knockback and 1 s cast delay |
| Thunderhead | Storm with arc damage | Target placement, repeated strikes for 5 s + 0.2 s per level and 2 s delay |
| Wildfire | Three piercing fire shots | 2–5 trails, burning ground, overlapping ticks and expiry |
| Hailstorm | Storm with contact damage and slow | Repeated cold hits, chill refresh, falling hail art and 2 s delay |
| Earthquake | Kinetic pulse with slow | Expanding ring, stun and 2 s delay |
| Deluge | Radial water wave with chill | One hit per actor, knockback and 2 s delay |
| Weathered | Passive pending | 3% fire, cold and lightning resistance per rank, capped at 45% |

- [x] On 2026-12-18, verified all nine recipes against the packed data and 18 original PNGs with `python tools/test_d2_disasters.py`. The offline SpellCraft decoder accepted each recipe before and after serialization. MSVC syntax checks passed for SpellDB.cpp and Templates.cpp.
- [x] Installed the DLL, nine packed Natural Disasters presets and matching portable templates on 2026-12-18. Verified all nine live recipes against SpellDB.
- [ ] Compare loading from the pack, JSON fallback and embedded recipes. Verify that changing an authored preset leaves a previously saved custom grid intact.
- [ ] Map the source synergy percentages independently of Conduit essence costs. Verify the minimum and maximum ranks.
- [ ] Match original wave, scorch, quake and hail meshes to the deliveries. Test with multiple casters on slopes and indoors.

### Venom Calling

- [ ] Thorn Bloom fires 8 + level shots. Witherbloom fires 4 + level/3 long-poison bolts. Gas Spore releases a limited number of proximity rings. Verify targeting, exhaustion and cleanup.
- [ ] Larva Brood summons 2–7 melee pets. Itch Swarm summons 1–4. Test follow distance, poison stacking and owner changes.
- [ ] Serpent Guard summons 1–3 ranged attackers with cloud trails. Bog Toads summons 1–4 with knockback. Verify spacing and friendly fire.
- [ ] Venom Hulk allows one companion with poisoned melee and a gas ring when surrounded. Test the crowd trigger separately from the attack.
- [ ] Toxic Blood caps resistance and duration reduction separately at 75%. Blight Mastery adds 8% per rank to pet and plant poison and reduces enemy resistance by up to 30%. Test removal and prevent double counting.

Historical inventory only. Model counts include excluded variants and are not approvals to use them. Counts come from the imported ArendethD2 manifest, ArendethD2Native model manifest and both event banks. Sounds count distinct event names per mod without aliases or channel variants. Zero means no matching entries in that inventory. Briefs are art descriptions, not a complete skill census. The snapshot contains 583 briefs and 601 native models and 469 sound pairs.

## Druid forms and companions

- [ ] **QuillRatDruid** (1.44.0) | Use only the original Thornbear (`qr_thornbear`) and Spikecoat (`qr_spikecoat`) for the form and pack. Keep the authored nest and spine wall. Exclude classic Quill Bear (`qr_quill_bear`), Giant Quill, converted Quill Rat and scaled Spike Fiends. Finish Thornbear and Spikecoat graph bindings, charge, form keys and independent shared casts. Follow [the detailed checklist](TODO_Thornblight.md). Compare with `d2rloader/formcasting`.  
  17 briefs | 9 native models | 22 sounds
- [ ] **DruidGiantRaven** (0.6.0) | Use the original 24-bone `rv_raven_ai` and its `rv_raven_glide` pose. Exclude `rv_giant_raven`, reshaped druidhawk and all resized game models. Map the raven rig, flight controls and aerial casts. Test landing and return to human form. Compare with `d2rloader/formcasting`.  
  15 briefs | 11 native models | 16 sounds
- [ ] **DruidWildBoar** (0.5.0) | Use only the druidic wild boar (`wb_wild_boar`, boar3, 34 joints). Reject town pig, reshaped pig and pig-based phantom variants. Identify boar-specific attacks and shared spells. Test rush collision and restoring the previous hotbar. Compare with `d2rloader/formcasting`.  
  10 briefs | 15 native models | 12 sounds
- [ ] **DruidWildSpirits** (0.9.1) | Separate seasonal passives from summon behavior. Test pack ownership, limits and despawn. Compare with `d2rloader/petai`.  
  30 briefs | 18 native models | 22 sounds
- [ ] **DruidSummoningRunecaster** (0.4.2) | Index rune stones by effect and stack order. Verify draw, consume, recast and persistence. Compare with `d2rloader/runecaster`.  
  10 briefs | 134 native models | 18 sounds

## Druid elemental schools

- [ ] **DruidEarthMagic** (0.4.1) | Extend the existing shard and tremor templates. Test impact fragments and ground alignment. Existing templates | Crystal Shards, Earth Tremor, Jagged Earth.  
  0 briefs | 10 native models | 19 sounds
- [ ] **DruidWeatherMagic** (0.5.0) | Map weather areas and overlapping pulses. Verify indoor behavior and expiration. Compare with `d2rloader/weather`. Existing templates | Black Ice, Diamond Dust, Lightning Rod, Sheet Lightning.  
  18 briefs | 9 native models | 17 sounds
- [ ] **DruidHydromancy** (0.4.1) | Map water projectiles and persistent fields. Verify hit timing, surface alignment and cleanup.  
  0 briefs | 14 native models | 13 sounds
- [ ] **DruidBaromancy** (0.5.2) | Extract pressure and displacement rules. Test force direction and capped impulses. Compare with `d2rloader/baromancy`.  
  0 briefs | 12 native models | 13 sounds
- [ ] **DruidCindertusk** (0.4.0) | Separate Cindertusk impacts from Wild Boar form abilities. Check fire effects and repeated hits.  
  0 briefs | 9 native models | 0 sounds

- [ ] **DruidPoisonDisaster** (1.3.0) | Active Arendeth source. Keep all three existing template IDs. Verify Flash Flood sends 4 to 9 chilling waves with knockback, Wildfire fans out 2 to 5 piercing fire trails with burning ground, and Hailstorm repeatedly hits and chills with a two-second cast delay. Map the remaining poison skills and disaster interactions.
  20 briefs | 27 native models | 0 sounds
  - [x] Checked all 27 installed NIF hashes against the native manifest. The pre-conversion comparison covered Hailstorm, Wildfire and Flash Flood. Recheck all nine after deployment.
  - [x] Staged nine dynamic presets and preserved the three previous IDs. All nine passed the offline SpellCraft decoder and serialization check on 2026-12-18. The staged ACDB passed the round trip and legacy order check. See [Natural Disasters](#natural-disasters) for gaps.

## Amazon

- [ ] **AmazonArcaneBallistics** (0.8.1) | Map ammunition, launchers and missile payloads to grid components. Check projectile and impact audio independently. Compare with `d2rloader/ballistics`.  
  0 briefs | 22 native models | 42 sounds
- [ ] **AmazonBloodMagic** (0.3.3) | Recover health costs and refund rules. Test insufficient health and interrupted casts. Compare with `d2rloader/bloodcost`.  
  10 briefs | 0 native models | 0 sounds
- [ ] **AmazonSpiritborn** (0.2.1) | Map four Guardian choices and shared skills. Test switching guardians without retaining old bonuses.  
  60 briefs | 15 native models | 13 sounds

## Assassin

- [x] Installed and hash-verified the standalone Brewing stack delivery and 164 indexed game and mod payloads (DLL 06BC1522BF39E04F, backup install-20261219-081701). Native decoder, rank and price checks passed. See docs/BREWING.md.
- [ ] Check direct, high arc and salvo in combat at ranks I, III and V. Check exact stock and essence deltas, understock, obstruction, target loss, crafted poison effects and scripted vortex effects. Verify ongoing flight and reload behavior.
- [ ] **AssassinAlchemyTools** (0.6.0) | Extend Cluster Flask with reusable flask payloads. Check detonation order and ingredient use. Compare with `d2rloader/alchemy`. Existing templates | Cluster Flask.  
  10 briefs | 10 native models | 10 sounds
- [ ] **AssassinAstralMagic** (0.5.1) | Map astral targeting and delayed hits. Test losing the target between cast and impact. Compare with `d2rloader/astral`.  
  0 briefs | 11 native models | 24 sounds
- [ ] **AssassinKnifeArts** (0.4.0) | See [Knife Arts test plan](#knife-arts-test-plan). Verify spread, piercing and per-target hits.  
  10 briefs | 19 native models | 11 sounds
- [ ] **AssassinRogue** (0.5.1) | Split mobility, ranged attacks and traps into independent effects. Test trap ownership after movement.  
  50 briefs | 21 native models | 13 sounds

## Barbarian

- [ ] **BarbarianBerserker** (0.4.2) | Map rage generation and spenders. Test thresholds, duration refresh and combat exit.  
  50 briefs | 23 native models | 17 sounds
- [ ] **BarbarianChainMagic** (0.2.1) | Extract chain selection, range and falloff. Verify bounce limits and repeated targets. Compare with `d2rloader/chainmagic`.  
  0 briefs | 13 native models | 9 sounds
- [ ] **BarbarianSpiritsShaman** (0.5.0) | Separate ancestor summons from aura effects. Test stacking, expiration and sound loops.  
  20 briefs | 9 native models | 23 sounds

## Necromancer

- [ ] **DarknessMagicNecro** (3.3.0) | Map darkness zones and debuffs. Verify overlapping zones and removal on exit.  
  10 briefs | 15 native models | 11 sounds
- [ ] **NecromancerAcidMagic** (0.4.1) | Separate acid projectiles, pools and corrosion. Check tick cadence and armor interactions.  
  0 briefs | 16 native models | 0 sounds
- [ ] **NecromancerRathma** (0.3.0) | Inventory summon and resource dependencies. Test minion commands, caps and death triggers. Compare with `d2rloader/rathma`.  
  33 briefs | 24 native models | 0 sounds
- [ ] **NecromancerSanguimancy** (0.2.1) | Trace internal blood effects and compare with Amazon blood costs. Test independent stacking. Compare with `d2rloader/sanguimancy`.  
  0 briefs | 8 native models | 8 sounds

## Paladin

- [ ] **PaladinOaths** (0.4.0) | Map four oath pages and seasonal bonuses. Verify swapping oaths clears prior effects. Compare with `d2rloader/paladinoaths`.  
  60 briefs | 24 native models | 19 sounds

## Sorceress

- [ ] **SorceressCosmicMagic** (0.3.1) | Map cosmic payloads and area timing. Check independent projectile, field and impact selections.  
  0 briefs | 18 native models | 0 sounds
- [ ] **SorceressElementalist** (0.1.8) | Separate active casts from enchantment triggers. Verify triggered spells cannot recurse indefinitely. Compare with `d2rloader/enchantments`.  
  38 briefs | 20 native models | 14 sounds
- [ ] **SorceressSecondPages** (2.13.0) | Complete wind, arcane and poison groups around Gale Burst. Test loader-bank audio and mixed recipes. Existing templates | Gale Burst.  
  30 briefs | 19 native models | 25 sounds
- [ ] **SorceressSpellwright** (0.13.0) | Trace keyed glyphs and effect order into grid recipes. Test replacement, expiration and reload. Compare with `d2rloader/spellwright`.  
  11 briefs | 0 native models | 0 sounds

## Warlock

- [ ] **WarlockArchetypes** (0.8.4) | Map the five archetype pages, shared triggers and pact conditions. Check loader-bank sounds. Compare with `d2rloader/warlockpact`.  
  51 briefs | 32 native models | 56 sounds
- [ ] **WarlockEldritchHorror** (0.5.1) | Inventory the twenty added skills. Separate authored effects from prerequisites in the original tree.  
  20 briefs | 0 native models | 0 sounds
- [ ] **WarlockRiftcaller** (0.5.2) | Reconcile twelve skills and 25 modifiers with existing templates. Test paired rifts, collapse and duplicate triggers. Compare with `d2rloader/riftcaller`. Existing templates | Dimensional Collapse, Event Horizon, Reality Fracture, Rift Bolt, Rift Pair, Spatial Compression.  
  0 briefs | 3 native models | 4 sounds
- [ ] **WarlockVoidMagic** (0.7.2) | Trace void damage and field rules separately from Riftcaller. Test simultaneous fields and cleanup.  
  0 briefs | 11 native models | 18 sounds

## Shared gameplay and UI references

- [ ] **SkillModifiers** (0.6.1) | Translate modifier prerequisites and exclusions into grid rules. Test invalid combinations and saved recipes. Compare with `d2rloader/skillmodifiers`.  
  0 briefs | 0 native models | 0 sounds
- [ ] **SkillPageIcons** (2.0.0) | Match authored PNG icon pairs to stable spell IDs. Verify active, disabled and missing-art states. Compare with `d2rloader/iconsheets`.  
  0 briefs | 0 native models | 0 sounds
- [ ] **SkillTabLayout** (0.3.0) | Use source grouping to organize grid categories. Verify scrolling, controller navigation and focus at 1080p. Compare with `d2rloader/skilltab4`.  
  0 briefs | 0 native models | 0 sounds
- [ ] **ClasslessPages** (0.1.2) | Consult only if cross-class access needs clarification. Preserve form-only restrictions.
- [ ] **PageBalance** (0.2.0) | Balance reference only. Compare relative costs and progression before tuning Conduit. Do not port global tuning.
- [ ] **ResistCurve** (0.1.0) | Reserve for a later, separate resistance-cap mod with a curve. No global resistance changes here.
- [ ] **SaveFormatExtended** (1.0.0) | Optional design ideas for save extension and version migration only. Leave game save formats unchanged.

## Knife Arts test plan

- [x] Stage nine editable `craft:new` templates and 18 SkillPageIcons PNGs from the authored emblem and scene pairs. Run `python tools/d2_knife_arts.py "<mods folder>"` to reproduce. IDs use `arendeth_` plus the lower-case skill name with spaces replaced by underscores.
- [x] Decode all nine with SpellCraft.cpp against the local SpellDB and component catalog, re-decode serialized recipes, and decode the Steel Rain field follow-up. Offline run on 2026-12-18. Damage uses a 24-point reference hit. Costs below are decoder values before equipment.
- [x] Installed nine packed Knife Arts component presets and nine matching craft:new templates on 2026-12-18. The live ACDB, readable database and all 18 D2R templates agree. MO2 exposes the source grid and all 36 PNGs.
- [x] Installed 20 [hollow knife patterns](Knife_Arts.md) with 140 geometry and segment pairs. Six built-ins and 14 local mod patterns passed dry and filled decoder tests. The two optional packs remain disabled. Thrown knife identification used synthetic WEAP records.
- [ ] Check a real thrown knife, dagger and knife in game. Verify inventory filtering, retained originals, full-path selection, skewer fallback when removed, reactivation and save/load. Test tip direction and alignment.
- [ ] Test empty, half and full blades with multiple materials. Check the swell ring, first-impact spill, shared volley mass, misses, rapid recasts and transient FormID cleanup. Fluid level rendering remains separate from simulated fill.
- [ ] Test through Spell Grid. Mix a second school, save, reload, cast, and verify caster ownership, hit limits, aim and cleanup. Confirm art, launch and impact audio. No in-game result yet.

| Skill | Installed behavior | Essence | Remaining D2R behavior to check or implement |
| --- | --- | ---: | --- |
| Skewer | Straight pierce, 150% speed | 28.32 | One hit per enemy along the line |
| Skittering Blades | Two curling shots, two ricochets | 42.59 | Ground travel, wandering and scaling to nine |
| Hunting Blade | Homing, 85 seeking | 38.80 | Target loss and turning limits |
| Splinter Blade | Cracked knife, slivers and four fragments | 51.84 | First enemy only and full radial distribution |
| Circle of Steel | Orbiting piercing needles | 30.00 | Short outward ring, knockback and 0.8 s delay |
| Steel Rain | Eight aimed knife landings in 2.56 s at the impact point | 62.47 | Verify orientation and ceiling clearance, add level scaling and a two-second cast delay |
| Razor Wake | Piercing saw, four single-use caltrops at 0.16 s intervals | 31.20 | Check floor placement, stairs, cell transitions, visual cues and hostile-only contact |
| Staggering Throw | Heavy blade, impact fragments and one-second slow | 66.46 | Replace slow with knockback and level-scaled stun capped at 60 frames |
| Peacock Fan | Five piercing shots | 60.80 | Verify fan angle, scaling to 13 and 0.6 s delay |

### Steel Rain follow-up

- [x] Expose SteelRain in the Spell Grid field selector. Reuse Storm dispatch with its own timing, ground targeting and contact effects. Each field requests one pooled dynamic STAT using d2_fx_akn_rain_knife. The blade locks a landing point before it falls. Check for hostiles within 0.9 m there, inside the field and in the caster’s cell. The preset splits 12 payload points across eight landings per actor. Timed effects apply once. Earlier saved Storm recipes retain their previous behavior.
- [x] Staged MadScience SHA-256 6d58ec22a622beef092d5d4bd5b3aa607aff2427b907b6b3ee37167bd94523d6. Verified installed dagger mesh, staged template, timing and payload limits at 1, 15, 30, 60 and 144 FPS. Decoded and restored 5,165 editor recipes with the catalog reversed.
- [ ] Test simultaneous impacts, moving targets, narrow rooms, low ceilings, audio and damage timing. Check the transient reference returns to the pool after save loading, leaving the cell and expiry. Verify the source skill’s two-second cast delay and progression once implemented. The current fixed cadence is an adaptation.

### Razor Wake and the reusable Saw option

- [x] Replace the shared distance trigger and four Storm follow-ups (144.96 essence) with the Saw option `Caltrops`. The lead blade alone makes four attempts at four D2R frames each. A missed ground ray spends its attempt. Each successful drop lasts 4.2 seconds, checks within 0.85 m and deals 9 damage to one hostile. The live limit is 48 traps. This uses the level-one duration and fixed damage pending progression tuning.
- [x] Built MadScience in staging (SHA-256 `CA21B812621479D37D648D779DBEBEC4E6EA30FC18A7837C915473C1BAA3054E`). Verified the staged recipes, MO2 artwork, decoder round trips and rejection of duplicate or non-Saw caltrop flags. `tests/CaltropsTest.cpp` covers drop timing at 1, 15, 30, 60 and 144 FPS, scan cooldown, single contact and expiration.
- [ ] Verify the effect in game alongside a second cast, including a burst, a copied blade, a dead caster and a room change. Check that ground rays work indoors and outdoors. Test the drop and impact cues. Verify the blade cluster rests on the ground and disappears on contact or timeout.
- [x] Built the Razor Wake marker using one DynamicForms STAT per save, keyed by d2_fx_akn_razors. Refs.Place reuses disabled markers. Each trap checks its placement serial and caster cell. Contact, timeout and clearing park the reference. A transient owner parks live and unfinished placements on load. A failed placement falls back to particles. No fixed FormID or new ESM record is needed.
- [x] Verified the installed NIF against its source manifest, checked the staged DLL against the compiler output and tested reused references, delayed callbacks, timing and single use offline. Marker build SHA-256 3d19fd1dcefabc8fe53885d294e3f09ace7cae2ed2cbe7d85e2c32281384c1a8.
- [ ] In game, save during placement and after arming. Reload both saves and another character. Confirm no stale damage or models, verify pooled IDs on repeated casts and check ground alignment on slopes. Confirm one shared base and no duplicate references on rapid recasts.
- [ ] Check the metre-scaled launch height, radius and speed on Saw casts with Caltrops. Other Saw deliveries retain their previous settings. Existing saved Storm recipes are unchanged.

### Shared Knife Arts progression

- [x] The optional weapon pattern is reusable. It supplies the shape and leaves the weapon and stats untouched.
- [ ] Decide how physical knife consumption, weapon damage and on-hit effects interact with essence for separate source mechanics. Knife Juggler remains a passive to implement. Attack speed is 8 + 3 per level percent and retention chance is 10 + 3 per level percent, each capped at 60%.

## Compatibility and cleanup

DualThrow is outside this list. BestOf, BestOfEarly, FastLeveling and SkillLimitTest are also outside scope.

- [x] Audited source and live SpellDB catalogs on 2026-12-18. Before the HD rebuild, both listed `d2_body_rv_giant_raven` and `d2_body_qr_quill_bear`. The historical inventory has 601 entries, including these two bodies and 27 active Poison Disaster assets. The new selection has 599 eligible models.
- [x] Removed only the two excluded bodies from the source registry and staged projectile and explosion lists. Verified the remaining entries were unchanged. The matching SpellDB build in Build/D2HD/SpellDB passed its pack round trip.
- [ ] Verify that older saved recipes using either excluded body remain recoverable and do not silently redirect to another model.
