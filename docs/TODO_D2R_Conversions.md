# D2R content references for Arcane Conduit

2026-12-21 | 41 reference mods | 34 gameplay sources | 7 shared or research references

Source root on this PC is `D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods`. The folder names below are the exact scope. All 41 were found and checked against mod.json. Keep `tools/d2_references.py` in sync. Do not expand by author name.

Use these mods to identify useful original skills, visuals, sounds and implementation ideas. A reference can contribute one component or a whole skill family. Check its box when the useful parts have been mapped, implemented and tested, or document why a feature was left out. The checkboxes track review and conversion, independent of file import.

## HD source assets

Use D2RMM HD assets as conversion references. The [HD inventory](../assets/ArendethD2/hd_references.json) records each model and the character rig dependencies. Use the [rig exporter](../tools/d2_native/creature_glb.md) for creatures, plants and articulated devices. Static projectile meshes are only for effects. Keep skill icons for UI use and exclude legacy sprites and preview sheets from modeling and animation references.

- [x] Indexed 599 approved HD models and resolved 1,623 distinct HD texture files. The gallery links directly to local HD files. Existing cached legacy files are excluded from the active index.
- [x] Staged and checked 119 character models with 55 distinct rigs, including 64 Runecaster variants sharing base skeletons. All five LODs retain skin weights and animation clips. Runestone LOD3 and LOD4 each required one normal reconstructed from adjacent faces.
- [x] Converted eight Venom Calling rigs with eight clips each. Source GLBs and state machine reports are in `Build/D2HD/Converted` under the Starfield root.
- [x] Rebuilt 22 materials and 88 DDS files from HD maps. Checked UV coordinates on 29,823 triangles, complete mip chains and alpha-derived energy masks. The highest mean absolute mask error after BC4 compression was 1.26 or less on a 0â€“255 scale.
- [x] Verified 599 staged models, 4,635 nodes, 2,245 DDS files and 7,986 file hashes. Reproduce with `python tools/d2_native/refresh_hd_vfx.py`, then `python tools/d2_native/verify.py` from ArcaneConduit.
- [ ] Check in-game brightness, transparency and texture alignment for Knife Arts, Baromancy, Wild Boar and Thornblight effects.
- [ ] For each actor, check size, orientation, bone roles, collision and movement. Convert the verified rigs into native Starfield assets, bind animation events and verify AI, attack timing and despawn in game. Coordinate Thornbear and Spikecoat with the Thornblight work.

## Tag-specific passive modifiers

2026-12-20

- [x] Add 36 optional modifiers alongside Toxic Blood and Blight Mastery. The Grid reads eligibility and prices from `PassiveMods.h`. Select a compatible delivery and switch modifiers on individually. A tuned follow-up field owns the selections when present. Copy trigger parts saves them with the delivery. Changing delivery drops incompatible selections. The decoder rejects duplicates, unknown IDs and incompatible tags.
- [x] Keep standalone casts. Three Weather Magic, nine Hydromancy, eight Baromancy, three Thornblight and seven Cindertusk modifiers activate their timed buffs on successful casts. An existing aura keeps its remaining time, effects and pulse clock. A caster buff can help other eligible casts during its lifetime. Try Great Deluge with Soaked Ground and Hydraulic Pressure plus a Slow effect, or Quill Pack with Alpha of the Pack.
- [x] Preserve saved base ranks. Each player level above 1 contributes one point and each Unity cycle contributes 25, up to level 10,000 and 400 cycles. A nonzero base gains one effective rank per five points. The effective cap rises by one per two points from 20, or 100 for the shared Venom rank. The player gets the bonus. NPCs use their own base values. The controller refreshes on initialization, load, Grid refresh and regeneration ticks.
- [x] Read `ArcPassiveRankLimit`, `ArcPassiveHydroSoakedGroundEffective` and other `ArcPassive<ID>Effective` values through DynamicAV. Set `ArcPassive<ID>` to zero to suppress activation. Venom Calling uses `ArcVenomRank` (minimum 1), `ArcVenomRankLimit` and `ArcVenomRankEffective`. The Grid shows the effective rank and limit. At level 101 and NG+4 a base of 1 yields 41/120. Attached Druid payloads gain 5% per extra rank with duration growth capped at triple.
- [x] Weathered adds 3 points per rank to the player's native fire, frost and electric resistance values for 30 seconds, capped at 45. Converted elemental field damage retains its percentage reduction. Exit and load cleanup track temporary changes.
- [x] Event Horizon refreshes one-second hostile slows in the intake, Rift Seed and Event Horizon field. Within four metres of an active linked outlet, the player gains 20 SpeedMult points and a 15% boost to Arcane Conduit cast frequency. A hostile transferred by Rift Mastery receives Rift-Touched for six seconds, adding 8% plus 1% per rank up to 30% to supported rift and Arcane field Contact and Arc damage. Resolve Lens and Mastery exit bonuses once per crossing.
- [x] Knife Juggler retains virtual blades by default. Set player DynamicAV `ArcKnifeSpendDuplicates` to 1 to allow spending one spare per successful tagged physical volley when retention fails. Only a single unequipped stack of at least two matching knives without extra data, instance data or lock flags qualifies. Imported projectiles and Steel Rain stay virtual.
- [x] Installed DLL `B82ABBE31A6CCA7D`, controller `EAD0C68E8BA5FDA9` and Grid `9CDC1C862FBA9E09`. Verified live files and originals in `Backup/install-20261220-073543`. Offline progression tests, Grid storage and 7,454 editor recipe round trips passed.
- [ ] In game check a level-up and Unity, cold-load temporary modifier cleanup, overlapping outlets, native resistance effectiveness, transit damage, Rift-Touched expiry and inventory protection on a disposable test save. Native effects outside supported Arcane damage paths still need separate testing.

## Conversion queue

Use the current SpellDB format and spell component system for every conversion. Author reusable payloads and delivery patterns, compile dynamicPresets, and generate portable craft:new templates from the same source. A copied asset, a grid template and a tested spell are separate milestones. Check off a source only once its remaining gaps are resolved or explicitly deferred.

| Priority | Work | Next verification |
| --- | --- | --- |
| 1 | [Natural Disasters](#natural-disasters) | Test the installed fields in game, including custom effects and cleanup. |
| 2 | [Knife Arts](#knife-arts-test-plan) | Test the nine installed component presets, 20 voxel patterns, Steel Rain and Razor Wake in game. |
| 3 | [Thornblight](TODO_Thornblight.md) and SkillModifiers | Verify the two original rigs, form locks, modifier exclusions and shared casts. |
| 4 | [Venom Calling](#venom-calling) | Ten fields and ten projectile templates implemented. Check summon ownership, steering, payloads and passive modifiers in game. |
| 5 | [Earth, weather, wind and alchemy](#earth-weather-wind-and-alchemy) | Check all 18 Weather spells alongside Earth, wind and alchemy. |
| 6 | [Riftcaller](#riftcaller-components) | Correct delivery and verify all six original mechanics, concurrent casts and old saves. |
| 7 | [Hydromancy](#hydromancy) | Test 22 installed components, pressure cuts, guardian targeting and Weather combinations. |

### Late-game spell magnitudes

- [x] Grid crafting starts at 100,000 magnitude and 10,000% layer Power. Each level after the first adds 1,000 magnitude and 10 percentage points. Each PlayerUnityTimesEntered adds 25,000 and 250 points. Recheck on catalog refresh and Apply. The decoder and storage accept up to 10,000,000 and 100,000% independently of the loading character. Existing spells do not gain damage automatically.
- [ ] Check high-level and NG+ characters in game for Essence affordability, damage scaling, control effects and reload. The new limits leave existing spell costs and progression formulas in place.

### D2RLoader port references

For every school, compare the original design with both the D2RMM page and its D2RLoader implementation. Plugin sources live under the Diablo II Resurrected game folder in `mods/<plugin>`. The packaged manifests are under `D2RMM Custom 2.0.2/d2rloader/<package>`. Look for the rules emitted by mod.js and the plugin that reads them. Several pages share a plugin. A SealedAudio package identifies a sound bank only.

| Page | Loader code to compare | Behavior to verify |
| --- | --- | --- |
| Hydromancy and Weather Magic | Weather, OnHit | Mark radius, refresh, harvest, threshold bursts and moving strikes |
| Earth Magic and Natural Disasters | PetAI, AssetMerge, SkillTab4 | Living Stone and summon behavior, model selection and page layout |
| Baromancy and Cindertusk | Baromancy, StrikeEvents for wind and OnHit for Cindertusk | Momentum, collisions and impact triggers |
| Thornblight and Runecaster | FormCasting, Runecaster | Form restrictions and stone order |
| Arcane Ballistics, Astral Magic, Chain Magic | Ballistics, Astral, ChainMagic | Projectile paths, delayed hits and repeat targets |
| Sanguimancy and Spellwright | Sanguimancy, Spellwright | Blood spending, glyph order and expiration |

- [ ] For each remaining port, record the active plugin version, rule rows and observed behavior before marking parity. Check the Soulash 2 abilities and extender triggers for the original intent wherever the page derives from that mod.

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
- [x] December 28. Replaced five Flight/Pierce follow-ups with direct components. Grid imports default to the spacetime spell. Projectile variants remain a separate opt-in action. Rift Pair and Event Horizon include the Horizon passive.
- [x] Direct casts use 3D aim or confirmed placement. Collapse requires an owned pair. Tear lasts two seconds at default tuning. Compression and the well use metre-scale radii. Compression catches up missed pulses and doubles the pressure-scaled damage on a rejected push.
- [x] Installed 17 files in two batches and checked their hashes. DLL 4A726C469E18A48E. Backups are in Backup/install-20261228-173757 and Backup/install-20261228-174030. The shared native build includes concurrent changes.
- [x] Validated 238 dynamic presets and 4,377 editor round trips including explicit variants. The six renamed recipes restored with no trigger branches. Compression delivered ten pulses in the math harness at six frame intervals.
- [ ] Rerun d2_riftcaller_combat for the December 28 build. Test wall and overhead targeting, the no-pair refusal, proximity slow refresh and the shrinking pressure lens. Existing customized grids with older recipes need separate coverage. The December 19 run predates direct casting.
- [ ] Complete Rift Bolt return and knockback, missile redirection for Reality Fracture, independent aim for both mouths and multi-construct Collapse. The standalone horizon currently creates its own well. Verify the attached passive independently.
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
- [x] Ran pack and JSON parity, portable template comparisons, invalid component checks and native recipe decoding. Verified a custom Cryonics pulse and Lightning Rod's earlier storm follow-up offline.
- [ ] Verify in-game casting, essence costs, reload and effect ownership. Values are provisional Conduit tuning. Check progression, cross-skill bonuses and the source mechanics below.

| Skill | Staged delivery | Remaining source behavior |
| --- | --- | --- |
| Crystal Shards | Eight radial piercing shards with 2 s growths on contact and at endpoints | Test terrain and growth hits. Instant damage shares one budget across contacts. Half-strength growths, Cracked and Resonance remain open |
| Earth Tremor | Pulse with 17% slow for 5 s | Check attack speed, movement, rank scaling, 50% cap and curse stacking |
| Jagged Earth | Eight aimed spike arms, 4.2 s per patch, 0.6 s ticks and slow | Test slopes, pin, bleed and Cracked. Rank scaling pending |
| Black Ice | Sleet impact sends eight sliding ice trails with 2 s patches | Verify chill on crossing. Direct contact marks Rime for five seconds. Check nearby spread |
| Diamond Dust | Three to seven drifting ice clouds, 0.32 s interval over 3 s, double needles against Rimed targets | Check spread and balance |
| Lightning Rod | Aimed rod strikes nearest exposed target every 0.48 s for 6 s, triple bolts against Soaked | Verify alignment and cover |
| Sheet Lightning | Spend Soaked on exposed enemies for one to five staggered strikes | Verify indoor arcs and large groups |
| Rainfront | Aimed downpour with Soaked stacks and wetness | Check cover, splashes and rain height |
| Freezing Fog | Cold mist with Rimed stacks and slow | Verify terrain and overlap with Black Ice |
| High Sun | Overhead sun with Parched stacks and damage | Verify ceiling clearance and rays |
| Solar Flare | Spend Parched for up to five bursts with Dazzle | Accuracy loss substitutes for stun |
| Flash Freeze | Spend Rimed for up to five frost bursts with 100% Slow | Check immobilization and boss resistance |
| Storm Cell | Rolling orb arcs to two exposed targets every 0.24 s for 3 s, double hits against Soaked | Check movement at walls |
| Sun Dog | Aimed false sun targets one enemy every 0.32 s for 4 s, double hits against Parched | Check ceiling alignment |
| Heatstroke | Caster aura for 8 s, drains 4 HP/s down to 1, parches nearby enemies | New weather attacks gain 23% instant power and periodic weather pulses run 22% faster. General cast and movement bonuses pending |
| Whiteout | 12 m blizzard with Rime, slow and shifting gusts | D2R stun and cast delay pending |
| Breaking Weather | 30 s caster aura spends ten stacks per type for Thunderclap, Sunstroke or Hard Freeze | Timed replacement for passive. Dazzle and Slow approximate stun and freeze. Resistance piercing pending |
| Weatherwise | 30 s aura, +20% instant magnitude on new weather casts, pulses against marked enemies every 2 s | D2R mastery and synergy combined at rank one |
| Eye of the Tempest | 16 s moving storm cycling rain, sun and fog every 0.4 s | Verify visibility and heavy crowd performance |
| Rain Shadow | 10 s shelter, 3 HP/s and 23% of net health loss restored up to 25 extra HP | General recovery approximates elemental resistance. Does not prevent lethal hits |
| Heart of the Tempest | 30 s aura, observed nearby hostile deaths restore 4 HP and 2 essence, burst around the fallen | Polls every 0.2 s. Deaths between observations can be missed |
| Gale Burst | Physical pulse | Compare radial hits and wind visuals against the HD source |
| Cluster Flask | Lobbed carboy with four bomblets | Full-circle spread, 38% damage per bomblet and ingredient rules |

Crystal Shards, Jagged Earth and Black Ice use the Druid field simulator. Each spoke follows ground samples and stops at gaps or obstructions. The moving tips use the original converted shard, spike and slab meshes. Procedural particles mark residual patches. Grid radius and lifetime scale independently. Timed payloads apply once per target. Check overlapping arms, low ceilings, moving targets and cleanup on cell change in game.

Weather fields support direct casts and impact triggers. Diamond Dust uses radius for cloud count and assigns one cloud per exposed enemy each pulse. Black Ice supplies Rime. Flash Flood gives two Soaked stacks and Deluge gives four, capped at ten for five seconds. Ambient wetness at 20% or higher can supply charge. Sheet Lightning spends the greater charge and blocks ambient recharge for five seconds without drying the actor. Marks are transient. Instant bonuses repeat while timed effects apply once. Rank scaling and D2R skill synergies remain open.

The installed weather fields use the converted icicle, lightning rod and fulgurite models. Regenerate their synthesized cues with `python tools/gen_druid_weather_audio.py <staging-audio-folder>`. Check positional playback in game.

Rainfront, Freezing Fog and High Sun default to 8 m and 4.2 seconds. Scatter runs every 0.16 seconds and exposed hostiles gain one stack every 0.32 seconds. Each of the three types caps at ten and lasts five seconds after the most recent application. Solar Flare and Flash Freeze consume only the matching stacks. The field key WeatherFlashFreeze keeps the existing Hydro FlashFreeze delivery separate. The five templates share original D2R emblem and scene artwork. The rain droplets come from Hydromancy and the solar burst uses Darkness Magic's eclipse model. The other three models come from Weather Magic. All audio cues are synthesized.

Offline tests passed for independent stack expiration, harvesting, mixed payloads and Grid reload. The five fields bring the total to 38 D2R presets. Check visuals, sound, targeting and save transitions in game.

Storm Cell through Breaking Weather bring the installed total to 43 D2R templates. Storm Cell, Heatstroke and Breaking Weather use Sorceress Elementalist storm orb, firefly and storm node meshes. Sun Dog and Whiteout use the Weather Magic sun and hail bed. Recasting either aura replaces its previous instance. Impact triggers still anchor auras to the caster. Breaking Weather applies the editable payload to the marked target, with separate built-in shock splash (4 m), Dazzle (1 s) or Slow (2 s). Test stack consumption, simultaneous casters, health drain and frame rate in game.

All 18 DruidWeatherMagic spells now have portable recipes. The four final auras join Heatstroke and Breaking Weather in a separate caster-bound group. Each refreshes its own instance, leaving all field slots available for placed and moving spells. While a Druid field or aura is active, the storm limit rises to at least six. Incoming Druid fields and Hailstorm can open that window even when the ordinary limit is full. Higher INI limits remain in effect. When the last qualifying spell ends, the configured limit applies to new casts and existing fields finish normally. Weatherwise and Heart replace passive skills with activatable components. Added effects target marked enemies for Weatherwise, exposed nearby hostiles for Eye and Rain Shadow, and surviving hostiles inside a 5 m burst for Heart. The four meshes use the Elementalist storm shard, Baromancy vortex, Hydromancy crown and Rathma heart. Gameplay verification, ranks, cooldowns and elemental resistance parity remain open.

Edit `spells/d2_elements.json`, regenerate with `python tools/d2_components.py`, rebuild SpellDB and run `python tools/test_d2_elements.py <SpellDB-folder>`. The optional second argument writes decoder inputs outside the deployment folder.

### Checklist for each batch

- [ ] Record source version, skill rules, unlock conditions, rank limits, synergies and passive effects. List any approximation next to the skill.
- [ ] Define reusable effects, delivery patterns and donor EditorIDs. Use stable preset keys and dynamic FormIDs. Keep fixed numeric form IDs out of recipes.
- [ ] Rebuild the ACDB pack, readable fallback and component files together. Check legacy indices, decode each template, serialize and decode again. Reject unknown donors.
- [ ] Load the packed preset and the portable template separately. Remix one component across schools, save, reload, then switch characters. Verify no stale references or overwritten edits.
- [ ] Record the installed build and results for cost, targeting, allies, visuals, sound, tick timing and cleanup before marking gameplay complete.

### Baromancy

- [x] Compare Soulash 2 arendeth_baromancy (including Skybreaker) with DruidBaromancy 0.5.2 and the Weather, StrikeEvents and Baromancy plugin behavior. Reuse all twelve original HD wind effects, the Air and Storm Elemental models and 29 original icon tiles. Use synthesized wind cues.
- [x] Air Slice and Wind Lance open physical cuts at one per five health lost. Waterfall Blast can spend them. Air Slice adds Shear and Momentum. Wind Lance spends Momentum on the pierced targets. Sky Collapse spends Shear at the aim point and weakens armor. Shear caps at five for four seconds. Momentum caps at six for eight seconds.
- [x] Gust Push uses a traveling front, Cyclone Grip pulls inward, Mini Tornado scatters eight drifting vortices and Tempest pulls before pushing outward. Each supports main and follow-up custom payloads.
- [ ] Test in game against doorways, slopes and moving groups. Slams predict a wall or nearby body in the push path, with a one-second cooldown. Verify actual collisions and stun timing. Check the 6% slow per Shear, 3% wind pressure bonus per Momentum, stack expiry, pressure wounds, layered effects and despawn.
- [x] Convert the remaining 22 D2R entries as custom fields, with projectile art options. Both elemental guardians move with the caster. Storm replaces Air and discharges lightning at up to five enemies every fourth pulse. Their bodies use original DruidBaromancy/bodies meshes, albedo, normals and roughness. They are temporary constructs with targeting, without independent actor AI.
- [x] Living Gale switches the player to Arc_Race_ACLivingGale for 25 seconds by default. Its skin uses the original air elemental surface fitted to the Fog Wisp movement rig. The nine number keys follow Soulash 2 entities/Living_Gale.json. Use 1 Gale Claw, 2 Jetstream, 3 Draft Step (Zephyr Step), 4 Inhale, 5 Shear Nova, 6 Needling Winds, 7 Uplift (Updraft), 8 Slipstream, 9 Heart of the Gale, 0 revert. Separate custom components work outside the form. The form strengthens them. Thornbear and Gale exclude one another.
- [x] Adapt the eight passives into refreshable 30-second components. Aerodynamic Flow reads weapon damage events while Veil, Slipstream or Gale is active. Unleash Momentum and Collapse Shear spend full stacks. Pressure Mastery enhances impacts. Gale Instinct and Slipstream shorten wind attack travel. Defensive reactions refund portions of weapon damage after the hit.
- [ ] Test switching race, equipment and camera restoration, input masking and the alternate kit in game. Check death, mounted state, doors, fast travel, menus, new games and a cold load while shifted. The static guardian and skinned player bodies use separate exports. Verify deformation, attack graph behavior, actual hit events, defensive balance, and expiry. Test Jetstream recoil, the Heart slow and overlapping stack bursts. Soulash missile deflection and forced movement use Starfield approximations.

### Hydromancy

- [x] Installed 13 active spells and nine refreshable aura adaptations in Starfield. All 22 have editable main and follow-up recipes. The converted assets include 14 original HD models and the original icon sheet. Procedural spray, jets, wakes and rings accompany 22 synthesized cues.
- [x] Checked the Soulash 2 source in `data/mods/arendeth_hydromancy` and the D2R port in DruidHydromancy 0.4.1. Compare Water_Jet, Geyser_Burst, Waterfall_Blast and ability_stackers with the Weather plugin's Mark and Harvest rules. Water pressure cuts flesh. All innate damage is physical, including bleeding and ruptures. Slow and dazzle are control effects. Players can add elemental payloads separately.
- [x] Water Jet and Geyser Burst build cuts from actual health lost at 30% and 20%, rounded down. Cuts bleed for eight seconds. The column of Waterfall Blast hits armor normally. Water forced into already open wounds spends them for one rupture per two cuts, minimum one and maximum six on wounded targets. Only the rupture bypasses armor. No cuts means no rupture. The D2R rule that 30 cuts burst automatically is separate.
- [x] Water feeds the ten-stack Weather Soaked counter. Hydromancy also tracks twelve-stack saturation for six seconds. Spending Weather marks leaves saturation and wounds intact. Check the installed templates against the grid and SpellDB after regeneration.
- [ ] Test Waterfall Blast on untouched, soaked-only, freshly cut and healed targets. Repeat immediately to check that spent wounds cannot detonate twice. Compare armor, cracked armor, immunity and nonlethal protection. Tune the damage curve and rank scaling.
- [ ] Test Water Jet into Lightning Rod, Storm Cell and Breaking Weather. Add an unrelated effect to each delivery and follow-up. Check repeated hits, concurrent fields, aura refresh, cell changes and reload.
- [ ] Check Splash Step against walls and slopes, the Undertow pull, Brine Skin refunds, fog visibility, mesh alignment, audio and cleanup. Both elementals currently follow and attack as 24-second constructs. Independent actor AI, health, aggro and progression remain open.

### Natural Disasters

Source DruidPoisonDisaster 1.4.0. The D2R backport adds paired casts and impact effects to the 1.3.0 skills. Edit `spells/d2_disasters.json`, regenerate with `python tools/d2_disasters.py`, then run `python tools/spell_db.py build` and `python tools/spell_db.py check`. Each packed key is `d2:arendeth_<skill_name>`. The template ID omits `d2:`.

| Skill | Component preset | Remaining source behavior to implement or verify |
| --- | --- | --- |
| Tremor | A line of stone spikes leaves damaging ground for 2 s per patch | Check clipping on stairs and repeated contacts |
| Landslide | 2â€“5 rotating boulders with terrain checks and push | Check slopes and collision against narrow cover |
| Flash Flood | 4â€“9 parallel water fronts with mist, push and chill | Check doorways, lateral gaps and terrain |
| Rockfall | Aimed falling boulder, radial debris, push and slow | Check roof clearance. Stun and 1 s cast delay remain open |
| Thunderhead | Skybolt and procedural arcs every 0.32 s over 5.2 s | Check cover, rank scaling and 2 s cast delay |
| Wildfire | 2â€“5 flame trails leave burning ground for 2.52 s per patch | Check overlap, edge hits and cleanup |
| Hailstorm | Aimed ice shard, impact burst and reusable Hailstorm field (installed, awaiting gameplay test) | Check floor and roof rays, cover, concurrent casts and visual timing. Chill applies once per actor. Refresh, rank scaling, synergies and 2 s cast delay remain open. |
| Earthquake | Expanding ring of stone ridges, grit and slow | Check ring coverage. Stun and 2 s cast delay remain open |
| Deluge | Expanding ring of wave crests with one push and chill per hostile | Check slopes and 2 s cast delay |
| Weathered | Optional disaster and weather modifier for converted elemental fields | 3% fire, cold and lightning resistance per rank, capped at 45% |

- [x] On 2026-12-18, verified all nine recipes against the packed data and 18 original PNGs with `python tools/test_d2_disasters.py`. The offline SpellCraft decoder accepted each recipe before and after serialization. MSVC syntax checks passed for SpellDB.cpp and Templates.cpp.
- [x] Installed the DLL, nine packed Natural Disasters presets and matching portable templates on 2026-12-18. Verified all nine live recipes against SpellDB.
- [ ] Compare loading from the pack, JSON fallback and embedded recipes. Verify that changing an authored preset leaves a previously saved custom grid intact.
- [ ] Map the source synergy percentages independently of Conduit essence costs. Verify the minimum and maximum ranks.
- [ ] Match original wave, scorch, quake and hail meshes to the deliveries. Test with multiple casters on slopes and indoors.

#### D2R backport and live checks

- [x] Installed the 1.4.0 backport in the D2RMM mod source and merged output. Both rulesets have 72 directed echo choices, 17 echo missiles and 18 default strike rules. Rockfall uses an elemental infusion at expiry. Run `node dev/check_disasters.cjs` from DruidPoisonDisaster with paired casts enabled.
- [x] Rechecked all nine live Starfield recipe keys in the pack, fallback, templates and both Grid catalogs after installation. The offline decoder and Grid tests cover custom effects.
- [ ] In D2R check the right-click picker, three-cast threshold, eight-second timeout, effect refresh, collision, client visuals and saved selections. In Starfield verify actual casts and reload independently.

#### Reusing disaster fields

The eight other active disasters now use named fields in [Disaster.h](../MadScience/plugins/ArcaneConduit/src/Disaster.h) and [Disaster.inl](../MadScience/plugins/ArcaneConduit/src/Disaster.inl). The original keys still resolve. The DLL, Grid, SpellDB and nine templates were installed on 2026-12-19. Existing saved recipes keep their old delivery.

- In the DruidPoisonDisaster import group, use the placed field action to keep the current main effects. A projectile without a trigger offers **Add â€¦ on impact**. For a spell with an existing trigger, **Borrow â€¦ field** keeps its condition and follow-up effects. Use the effect picker to add or replace individual effects. Limits are six main effects and three follow-up effects.
- Rockfall and Thunderhead use the aimed point. The rings start at the caster and the fans travel forward. On impact they start at the impact point. Radius and lifetime range from 50% to 150%. Extent controls the number of parallel fronts or projectiles in a fan. This is Conduit tuning, independent of D2R ranks.
- A moving wave or rock delivers the payload once per hostile. Persistent patches share one cooldown and effect budget per hostile per cast. Instant effects split across the available hits. Timed effects apply once. Thunderhead alternates targets rather than applying the whole field budget to each target every strike.
- The models are drd_floodwave, drd_wavecrest, drd_quakeridge, drd_slideboulder, drd_scorch, drd_stonespike, drd_boulder_fx and Baromancy's brm_skybolt. FLP supplies spray, mist, dust, embers and the arc renderer. Movement follows sampled paths with raycast collision checks.
- Offline checks covered placed and triggered variants, additional effects, copying between spells, reopening Grid storage, native decoding and serialization, timing, budget limits and the installed model geometry. In-game checks remain open for visuals, target selection, movement, ownership, save changes and removal after expiry.

#### Hailstorm custom casting

The portable preset uses hail A for the projectile, B for the impact and C for the falling stone. At 100% lifetime the field drops ten stones in 3.08 seconds (77 frames at 25 Hz in DruidPoisonDisaster 1.3.0). Ten landings and the 1.35 m splash radius are Conduit tuning. A stone locks its landing point before falling. Procedural ice trails and slope-directed fragments are cosmetic.

Choose Hailstorm under Placed field to use the main effects at the aimed point. For a projectile, use an impact trigger with Hailstorm as the follow-up. Add effects to the follow-up slots to put them on the falling stones. The opening hit is separate. The instant effect budget is divided across landings for each hostile. Timed effects apply on first contact. The preset leaves a third follow-up slot free.

Offline checks cover the preset, a boulder carrying contact, slow and Arc, and the same mixed effects on a placed field. Verify in game that a dodged stone misses, a wall blocks splash and a second caster has an independent budget. The installed pack, JSON fallback, portable template and both Grid catalogs agree on the Hailstorm delivery.

### Venom Calling

Rechecked against DruidPoisonDisaster 1.4.0 `mod.js` (summon constants, SPIT, skill rows and MONSTERS). L is the positive skill level, divisions round down and unlearned skills grant nothing. Rig suffixes follow `d2_body_drd_`. Durations below are source frames. Use the editable `decay` payload (`Arc_MGEF_Decay`, DamageHealthPoison) from [catalog.json](../spells/catalog.json) for timed poison.

| Skill | Rig | Capacity or attacks | Delivery |
| --- | --- | --- | --- |
| Thorn Bloom | thornbloom | 8 + L shots | Single thorn, 50 frames |
| Gas Spore | gasspore | 3 + L/4 rings | One nearby hostile triggers a ring of min(10, 3 + L/4) clouds, 100 frames |
| Witherbloom | witherbloom | 4 + L/3 bolts | Heavy poison bolt, 125 frames |
| Larva Brood | larva | min(7, 2 + L/4) | Melee, 50 frames |
| Itch Swarm | swarm | min(4, 1 + L/6) | Melee, 75 frames |
| Serpent Guard | serpent | min(3, 1 + L/8) | Javelin with cloud trail, 75 frames |
| Bog Toads | toad | min(4, 1 + L/6) | Knockback spit, 75 frames |
| Venom Hulk | hulk | 1 | Melee and separate gas ring, 100 frames. PetAI rule uses enemy 2, maxdist 6, chance 20 and cooldown 150. Verify units before tuning. |

Toxic Blood grants min(75, 10 + 3L)% poison resistance and min(75, 4L)% shorter poison duration. Blight Mastery gives summons +8L% poison. Keep personal poison damage (20% at rank one, +6 points per further rank) and min(30, 2L)% pierce separate from summon scaling.

- [x] [Sentry rules](../MadScience/plugins/ArcaneConduit/src/VenomCalling.h) passed [VenomCallingTest.cpp](../MadScience/plugins/ArcaneConduit/tests/VenomCallingTest.cpp) under MSVC C++20 with /W4 /WX. All plants share min(5, 1 + L/5) slots per owner. Current port choices use incoming skill level, reject excess placements and select the nearest visible living hostile with actor ID breaking ties. Failed launches preserve charges. A successful ring spends one charge regardless of crowd size. Tests cover owner removal, reset and replacement during dispatch.
- [x] Implement all ten DruidPoisonDisaster 1.4.0 abilities as editable fields and aimed projectile templates. VenomFields.inl uses the original eight body NIFs and four missile NIFs, procedural flight, acid trails, gas, leaps and pursuit. Summons are temporary constructs without independent health or skeletal AI. Each mobile species replaces its own group. Plants share the owner roster and retain the last shot through impact or a miss.
- [x] Use DynamicAV ArcVenomRank (default 5, 1â€“100), ArcVenomPower (1, 0â€“20), ArcVenomResistance and ArcVenomDurationReduction (0â€“100 percent). Poison uses Decay only. Corrosion is melting acid. Plain venom neither adds Corrosion nor uses its stacks to pierce poison resistance.
- [x] Installed 22 Soulash 2 Acid Magic amplifiers on Venom Calling deliveries, Water Jet and Water Bolt. Acid uses ArcAcidResistance, ArcAcidCorrosion (10 stacks, base eight seconds) and ArcAcidCatalysis (five stacks). Each stack melts over time and reduces armor for pressure hits by two. The spell editor preserves acid and both venom options together. Fume supports add separate poison. Alkali Crash spends only that tracked poison.
- [ ] Check acid against poison immunity, pressure armor, independent custom effects, puddles, Fume Kiss and Alkali Crash in combat.
- [x] Installed nine Cindertusk and ten Cinderstorm amplifiers using DruidCindertusk and DruidWeatherMagic. Cinder burns are tracked separately from acid. Overrun has priority over Cinder Tusks. Alloc Boar recruits on first impact up to four active Spirit Boars.
- [ ] Test boar recruitment, slam prediction, Cinder consumption, weather timing and visual placement in game. Offline suites covered 77 mixed templates, 3310 imports, 8226 donor recipes and storage reloads. Build/CinderAmps matched all 18 installed files. Backup install-20261221-162411.
- [x] Expose Toxic Blood (+14 base Essence) on the eight Venom summon fields. Expose Blight Mastery (+25) when those summons also carry Decay. Persist choices on direct and follow-up recipes. Use the stronger rank when overlapping a standalone buff. Standalone Toxic Blood retaliates and Blight Mastery applies a weapon rider. Attached modifiers grant their passive bonuses while the summon is active.
- [x] Verify the sentry roster, rank formulas, native mixed-effect decoding, Grid prices, modifier eligibility and saved delivery restoration offline. Added 48 modifier combinations across direct and follow-up casts.
- [ ] Verify in game with multiple owners, occluded targets, misses, last shots, poison timing and stacking, gas and javelin effects, mobile pursuit, death, cell changes and save reload. Confirm visual orientation, balance, and the separate melee and gas timers on Venom Hulk. Assess native animated actors and independent health.

Historical inventory only. Model counts include excluded variants and are not approvals to use them. Counts come from the imported ArendethD2 manifest, ArendethD2Native model manifest and both event banks. Sounds count distinct event names per mod without aliases or channel variants. Zero means no matching entries in that inventory. Briefs are art descriptions, not a complete skill census. The snapshot contains 583 briefs and 601 native models and 469 sound pairs.

## Druid forms and companions

- [ ] **QuillRatDruid** (1.44.1) | Use only the original Thornbear (`qr_thornbear`) and Spikecoat (`qr_spikecoat`) for the form and pack. Keep the authored nest and spine wall. Exclude classic Quill Bear (`qr_quill_bear`), Giant Quill, converted Quill Rat and scaled Spike Fiends. The 20 tree abilities and two additional modifiers have editable components. Quill Pack uses the Spikecoat NPC. Its seven race advisories are resolved. Driving Spine has a destructible Havok body and both quilled rigs have timed regrowth. Verify graph events, charge motion, form keys, shared casts and pack steering in game. Follow [the detailed checklist](TODO_Thornblight.md). Compare with `d2rloader/formcasting`.<br>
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

- [ ] **DruidEarthMagic** (0.4.3) | Extend the existing shard and tremor templates. Test impact fragments and ground alignment. Existing templates | Crystal Shards, Earth Tremor, Jagged Earth.<br>
  0 briefs | 10 native models | 19 sounds
- [ ] **DruidWeatherMagic** (0.5.0) | All 18 components installed. Check indoor behavior, overlapping fields, Hydromancy marks and expiration against `d2rloader/weather`.<br>
  18 briefs | 9 native models | 17 sounds
- [ ] **DruidHydromancy** (0.4.1) | [All 22 components installed](#hydromancy). Verify cuts, Weather interactions and guardians in game.<br>
  - Installed 22 Soulash 2 amplifiers with DynamicAV ranks. Waterfall harvests only pre-existing cuts. Check Rainfront into Saturation Burst, Riptide spending wet stacks before Sheet Lightning, and Flow Swap plus Eddy carrying custom effects through visible hostiles. Riptide uses graded one-second Dazzle. Mistguard refunds lost health on ward pulses and Brine Thorns uses the ward retaliation area.
  0 briefs | 14 native models | 13 sounds
- [ ] **DruidBaromancy** (0.5.2) | [29 components and Living Gale](#baromancy). Verify transformation, original bodies, combat and restoration in game.<br>
  - Installed 16 Soulash 2 amplifiers with DynamicAV ranks. Check three Shear stacks into Storm Cell, wet targets with Freezing Fog or High Sun, Jetstream penetration and predicted body or wall collisions. Test high-rank balance and the in-game grid layout.
  - Both schools use the shared modifier mask, expanded to 512 slots in the Acid Magic pass. Confirmed all 102 live templates with mixed payloads offline, 3310 editor imports and 8187 donor recipes. Matched 24 D2R effect recipes and both icon sheets to source, verified 28 NIFs present and installed 19 original D2R effect images. All 21 staged files matched live Data. Backup install-20261221-161047.
  0 briefs | 12 native models | 13 sounds
- [ ] **DruidCindertusk** (0.4.0) | 18 editable components installed on 2026-12-20. Verify combat and movement in game before closing. See [Cindertusk](#cindertusk).
  0 briefs | 9 native models | 0 sounds

- [ ] **DruidPoisonDisaster** (1.4.0) | Active Arendeth source. Preserve all nine disaster template IDs. Verify Flash Flood sends 4 to 9 chilling waves with knockback, Wildfire fans out 2 to 5 piercing fire trails with burning ground, and Hailstorm repeatedly hits and chills with a two-second cast delay. Map the remaining poison skills and disaster interactions.
  20 briefs | 27 native models | 0 sounds
  - [x] Checked all 27 installed NIF hashes against the native manifest. The pre-conversion comparison covered Hailstorm, Wildfire and Flash Flood. Recheck all nine after deployment.
  - [x] Staged nine dynamic presets and preserved the three previous IDs. All nine passed the offline SpellCraft decoder and serialization check on 2026-12-18. The staged ACDB passed the round trip and legacy order check. See [Natural Disasters](#natural-disasters) for gaps.

## Amazon

- [ ] **AmazonArcaneBallistics** (0.8.1) | 36 reusable deliveries including eight bow abilities, 18 passive and 34 augment choices. See ABFinish below. Uses Soulash 2 charge releases, Shock and turret power with D2R devices and procedural arcs. Test aim, walls, mixed effects, simultaneous casts and cleanup in combat. Still open are destructible device bodies, separate projectile and impact audio and exact weapon scaling. Current adaptation uses fitted Conduit throughput, timed devices, and short dazzle for stun. Hardened Chassis extends device life, Corrosive Rounds increases instant power, and Grounded Rig heals on overload.
  - Installed the 34 Soulash 2 amplifiers as optional DynamicAV modifiers on compatible shots, traps and turrets. The five buffs remain charge sources. Existing custom payloads survive elemental additions. Arc Relay and Conductive Core each add one secondary hit without recursive chaining. Extra mines use the original mine mesh and trigger independently.
  - Starfield adaptations include oxygen costs, travel or deployment timing, additive elemental reactions, and a lower Shock threshold for Grounding Brand. Charge Conversion samples immediate health loss. Check these in game along with insulation expiry, mixed turret networks, Scatter Mines on Singularity, and save/load.
  - Offline checks passed 28 direct and 28 impact templates, 13 direct and 13 impact Astral regressions, 3310 import and 8136 donor recipes. Verified 13 referenced Ballistics NIFs and live DLL against Build/BallisticAmps. Backup install-20261221-131029.
  - Grid and runtime support 12 main and 12 follow-up effects with a 4096-byte recipe limit. Test save and reload at both limits.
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
- [ ] **AssassinAstralMagic** (0.5.1) | 13 active deliveries and 13 aimed variants, seven tag-specific DynamicAV passives. Direct and impact recipes tested with 12 effects per stage. Spend ordinary wisps through Swap or Frost Charge, then use Residue for Crystal Cage, Recrystallization or Omega. Check cell cleanup, party exclusions, charge steering, swap clearance, and projectile targeting in game.
  - All 18 Soulash 2 amplifiers are selectable under Amp / offensive or Amp / utility on compatible fields and projectile follow-ups. Modifier storage supports 512 entries. Echo repeats after 0.4 seconds. Overdrawn guarantees the repeat and the next direct field cancels the remaining overdrawn cast. Tier selection replaces conflicting movement, challenge and repeat choices.
  - Soul Rend holds nonessential hostiles for six seconds using Sway. Bound targets channel spell hits at other foes. Verify hostility restoration, target loss, save and reload, wisp echo timing, and the 19 original Soulash sound cues in combat. Rebuild audio with tools/convert_astral_audio.py using the Soulash assets/sfx directory.
  - Remaining work includes independent wisp actors, native thrall weapon AI, exact cooldown resets, second-weapon calculations, Soulash stat parity and healing from delayed damage. Clarity recovers a capped portion of immediate health damage. Tempo changes attack intervals and duration.
  0 briefs | 11 native models | 24 sounds
- [ ] **AssassinKnifeArts** (0.4.0) | See [Knife Arts test plan](#knife-arts-test-plan). Verify spread, piercing and per-target hits.  
  10 briefs | 19 native models | 11 sounds
- [ ] **AssassinRogue** (0.5.1) | Split mobility, ranged attacks and traps into independent effects. Test trap ownership after movement.  
  50 briefs | 21 native models | 13 sounds

## Barbarian

- [ ] **BarbarianBerserker** (0.4.2) | Map rage generation and spenders. Test thresholds, duration refresh and combat exit.  
  50 briefs | 23 native models | 17 sounds
- [ ] **BarbarianChainMagic** (0.2.1) | Nine active missile recipes and impact mechanics. See [Chain Magic](#chain-magic). Check runtime collision and passive interactions.
  0 briefs | 13 native models | 9 sounds
- [ ] **BarbarianSpiritsShaman** (0.5.0) | Separate ancestor summons from aura effects. Test stacking, expiration and sound loops.  
  20 briefs | 9 native models | 23 sounds

## Necromancer

- [ ] **DarknessMagicNecro** (3.3.0) | Map darkness zones and debuffs. Verify overlapping zones and removal on exit.  
  10 briefs | 15 native models | 11 sounds
- [ ] <a id="acid-magic"></a>**NecromancerAcidMagic** (0.4.1) | D2R adaptation of Soulash 2 Acid Magic. Alert suppression and combat checks remain open.
  - [x] Installed 15 components with direct and projectile recipes, including Catalysis and Cryothermic Catalyst. Reuse the D2R meshes with procedural spray, orbital salts, six puddles and melting ticks. ArcAcidRank starts at 5 with level and NG+ progression. All 22 acid amps are available on the 11 offensive fields. Neutralize and the three caster utilities accept custom effects separately.
  - [x] Melting uses acid resistance. Thermotoxic Spray applies wounds, heat, Rime and a separate poison tick. Neutralize clears tracked fume and spray poison. Hemolysis spends open cuts. Projectile flasks add one contact damage and retain the complete field payload. Caster utilities include an editable one-point Mend.
  - [x] Installed all 11 Soulash 2 passives as selectable Acid tags on eligible custom fields and projectile follow-ups. The catalog has 199 modifiers and a 512-bit mask. Stable IDs map to ArcPassive<ID> and ArcPassive<ID>Effective with level and NG+ scaling.
  - [x] Acid Magic Mastery boosts spell parameters locally. Chain Reaction passes remaining fume or spray poison once to a visible enemy. Catalytic Burst adds a non-recursive dart hit. Lingering Corrosion extends melting, silence, pools, aura and ward, and gives Neutralize a short fume barrier. Corrosive Exposure and Acidara Reagent pierce resistance. Tissue Degradation counts cuts before Hemolysis. Corrosive Primer and Catalytic Wake add stacks. Lab Safety protects the caster while deployed. Chemical Recycling gives oxygen per spent layer and refunds 10% of base field essence in place of ritual reagents.
  - [x] Offline checks covered 99 mixed templates plus utility recipes, 3415 imports and 8481 donor recipes. Verified DLL, catalog and editor against live files. Backup install-20261221-164827.
  - [x] Acid Gag sets speech, voice pause and casting flags for two seconds and blocks ArcaneConduit NPC casting. Offline tests restored all eight combinations of prior flags after repeated applications.
  - [ ] Implement per-actor suppression of outgoing combat and crime alerts while silenced. Preserve other enemies’ independent sight and hearing. Leave existing combat and bounties intact.
  - [ ] Test a silenced guard with an ally out of sight and earshot of the attack. Check interrupted dialogue, new callouts, NPC casting and ally response against an unsilenced control. Repeat with the ally able to see the attack.
  - [ ] Verify normal expiry, Lingering Corrosion, repeat hits, death, cell changes and save/reload restore the original speech and casting state.
  - [ ] Save and reload direct and projectile custom spells with added effects. Check DynamicAV rank changes at level and NG+ boundaries, Tissue Degradation before Hemolysis, and Chemical Recycling on stack consumption.
  - [ ] Verify Chain Reaction transfers only remaining fume or spray poison once. Test pure Corrosion separately. Neutralize currently clears only tracked poison. Assess support for external poison effects.
  - [ ] Check Vitriol Step collision, ward resistance, Lab Safety healing, Fuming Aura retaliation, Hemolysis healing, custom self payloads and pool cadence.
  0 briefs | 16 native models | 0 sounds
- [ ] **NecromancerRathma** (0.3.0) | Inventory summon and resource dependencies. Test minion commands, caps and death triggers. Compare with `d2rloader/rathma`.  
  33 briefs | 24 native models | 0 sounds
- [ ] **NecromancerSanguimancy** (0.2.1) | Trace internal blood effects and compare with Amazon blood costs. Test independent stacking. Compare with `d2rloader/sanguimancy`.   All twelve imports and 28 modifiers in [Blood Grid](#blood-grid).
  0 briefs | 8 native models | 8 sounds

## Paladin

- [ ] **PaladinOaths** (0.4.0) | Map four oath pages and seasonal bonuses. Verify swapping oaths clears prior effects. Compare with `d2rloader/paladinoaths`.  
  60 briefs | 24 native models | 19 sounds

## Sorceress

### ARC-7 standalone bomb sling

- [x] Installed the separate ARC7.esm and model archive, designer and MadScience support. Select Build a weapon → ARC-7 bomb sling. Pack carried bombs one for one, then choose the chamber when building or refitting an unequipped sling. New pistols use two Caelumite plus the design cost. The shared bomb index excludes all six mines. The 158 native ammunition and projectile pairs bind to available bomb explosions at runtime. Preserve the slot order in tools/arc7_slots.json.
- [x] The base ESM lists Starfield.esm alone. The designer, hand grids and bomb binding use the installed MadScience and Brewing systems. Each hand can have its own ammunition and grid. Legacy sling refits are accepted. The shared pistol association exposes original Modular Arsenal magazines when available.
- [x] Installed the dynamic ARC-7 parts designer on 2026-12-27. Default keeps ARC7.esm and the four original providers active. Disabled ARC7_FireMode, ARC7_ProjectilesUnbound and ARC7_Blacksite in Default. Leave those static adapters off. Run tools/arc7_expand.py from the game root after updating any source plugin and install the regenerated SFSE/Plugins/MadScience/Arc7Parts.bin with the DLL and grid/main.js.
- [x] The designer lists unlocked parts without a donor weapon. The Papyrus bridge checks Game.IsResearchComplete for the current character at refresh and build. Native code checks perk ranks and live blueprint or provider globals before creating new parts, including purchases from saved designs. The index covers 18 research projects and 44 perks. Install arc_conduitbridge.pex alongside the DLL, index and UI. Existing attachments transfer without repurchase. Only selected attachments allocate persistent DynamicForms OMODs. The index contains 21 FireMode, 75 Projectiles Unbound, 283 Modular Arsenal and 101,902 Blacksite source IDs, including equivalent variants. Projectile-only swaps, incompatible slots and missing recipes are excluded.
- [x] Charge the source recipe's actual inventory materials. Use the standard resource first, then equivalent single-component variants from carried inventory. The index maps 48 components to 113 inventory forms. Direct MISC costs remain exact. Record actual debits for cancelled refit recovery. Offline recipe and refit tests passed.
- [ ] Verify in game with each provider alone and all together. Check research, perk ranks, blueprint locks, builds without donor weapons, original materials and alternative organics, cancellation, saved designs, reload and provider removal. Verify first- and third-person drawing, single and dual bomb consumption, gravity, impact payloads, independent hand grids and projectile compatibility. The previous fuse-cell ARC-7 test predates the new ammunition system.

### Cosmic Magic and starter missiles

- [ ] **SorceressCosmicMagic** (0.3.1) | Complete the outstanding collision and passive checks below.

- [x] Installed 2026-12-21. Grid imports under `D2R / SorceressCosmicMagic` include Star Shard (Falling Star), Starfire Lance, Umbra Well, Gravity Pin and Cosmic Blast. Meteorite Slam, Asteroid Drop, Meteorite Swarm and Planet Cracker each offer stone, Molten Descent, Voidfall and Thunderstrike. These 21 portable templates use aimed PROJ records, with matching crater and fragment records on meteors. Gravity Pin borrows Pull and Stun. Umbra Well uses the impact Well field.
- [x] Added seven editable recipes in `Conduit / Starter missiles` for Ball Lightning, Electric Orb, Emberlance, Shearwind, Magma Orb, Razorstorm and Chaos Spray. Original starter layouts remain available. Restored the Grid catalog with 626 imports across 44 groups. Keep the decoder's exported row array separate from the UI catalog object.
- [x] Offline checks covered added effects on all 28 missiles, 3,731 editor recipes, 8,481 donor recipes and installed asset paths. Backup `Backup/install-20261221-170528`.
- [x] Cosmic Magic now has 24 imports. Added Stellar Ward and Astral Step as self components and Gravity Drag as a missile. Cosmic missile bodies expose 19 Soulash amplifiers and eight passives. Self spells expose both techniques. DynamicAV rank keys use `ArcPassive<ID>` and the existing level and Unity curve. `ArcCosmicCharge` and `ArcCosmicGravity` stack to eight and expire after nine and four seconds. `ArcCosmicExposure` lasts six seconds.
- [x] Overhead launches are queued on the engine missile path. The burst uses nine shots staggered by 0.44 seconds over a spiral. Molten, frost and storm overrides change matching D2R body, rim and fragment art while leaving unrelated custom donors intact. Impact craters pulse for two, four or six seconds. Aim and ceiling probes never deal damage. A hostile actor is still needed to dispatch the native cast.
- [x] Build/CosmicAmps offline checks passed for 4,337 editor cases, 8,481 donor cases, 228 packed presets and 204 portable templates. A mock checked the four fall schedules under two ceiling heights. Backups are Backup/install-20261221-232132 and Backup/install-20261221-232336.
- [x] Corrected the 1.16.244 projectile hook slots after the firing crash in `cosmic_meteors_20261221-232657`. The next two sessions finished without a crash. MadScience includes our FriendlyFire implementation. The last startup log showed both gates, 2/2 reactions, 3/3 aim sites and 10/10 projectile classes installed. Keep the standalone Enemy Friendly Fire plugin disabled in the play profile.
- [x] Fixed initial downward speed and launch ticket cancellation. Run `cosmic_meteors_20261221-235147` recorded 11 native missile launches at 38, 42 and 32 m/s downward, including a two-effect custom spell with Gravity Tick. 98/101 checks passed. All three impact checks failed. The user fired manually, so the health change cannot establish meteor damage. Level aim missed and placed the drops 52.25 m ahead. The revised scenario sets pitch on every look_at for the seven-metre target.
- [x] 2026-12-22 synchronized the live main BA2 with the modular Conduit. Eight of eleven weapon NIFs changed and 176 geometry files were added. Verified the other 3,426 entries unchanged and found all 17 materials and 28 referenced textures on disk. Backup `Backup/install-20261222-085557`.
- [ ] Verify the drawn weapon in both views after the archive change. Check overhead placement, missed shots, actual collisions, roofs, cluster fragments, gravity well, custom triggers and cell/load cleanup. Continue remaining starter layouts.
- [ ] Adaptation differences remain. Astral Step uses a short impulse. Mastery boosts spell damage. Fire, holy and frost use burn, exposure and slowing instead of full damage-type conversion. Cheap Orbit refunds oxygen and essence. Physical defence and Space-Adapted use temporary resistances. Passive healing on fire damage taken, fall immunity, full character attribute changes and exact turn-based cooldowns remain open.

  0 briefs | 18 native models | 0 sounds
- [ ] **SorceressElementalist** (0.1.8) | Separate active casts from enchantment triggers. Verify triggered spells cannot recurse indefinitely. Compare with `d2rloader/enchantments`.  
  38 briefs | 20 native models | 14 sounds
- [ ] **SorceressSecondPages** (2.13.0) | Complete wind, arcane and poison groups around Gale Burst. Test loader-bank audio and mixed recipes. Existing templates | Gale Burst.  
  30 briefs | 19 native models | 25 sounds
- [ ] **SorceressSpellwright** (0.13.0) | Trace keyed glyphs and effect order into grid recipes. Test replacement, expiration and reload. Compare with `d2rloader/spellwright`.  
  11 briefs | 0 native models | 0 sounds

## Warlock

- [ ] **WarlockArchetypes** (0.8.4) | Map the five archetype pages, shared triggers and pact conditions. Check loader-bank sounds. Compare with `d2rloader/warlockpact`.  
  - [x] Install Possess as a Spell Grid component from `Build/WarlockPossess/Data`. Aim at an active player Flux summon, a deployed Xeno Master teammate (slots 001–400), or Robo Kitten. The controller temporarily sends input and the camera to the actual actor. The original player is hidden and ghosted during control. No demon requirement. The base reach is 15 m and duration is 40 s + 10 s per Conduit rank. Tune both in the recipe. The initial Mend and custom effects apply to the player. Only separate self spells can accompany it. No impact trigger.
  - [x] Offline checks passed for the native build, controller compile, eligibility and timer test, Grid imports, and packed recipe parity.
  - [x] Install an exit at the possessed summon’s last valid position on expiry, banishment or detonation. The summon alone is removed. Wait up to 1.25 seconds for departure, check the same cell, ground and standing space, and otherwise restore in place. Ordinary spell timeout, unrelated summons and non-summon companions do not relocate the player. Reset pending exits on load. Offline state tests passed.
  - [ ] Verify expiry and banishment behind a moving summon in game, including simultaneous timers, delayed removal, ledges, ceilings and save reload.
  - [x] Install native attack indexing, live NPC/race power filtering, creature favorites and Robo Kitten commands. The game loads the active file list at data load. The plugin writes `%LOCALAPPDATA%/ArcaneConduit/CreatureAbilities.active.json`. Saved layouts live separately in `PossessHotbars.json`. Keys 1–8 use actions. Press 9 to choose an ability and assign, swap or clear a slot. Press 0 outside the menu to return. Equipment requirements remain active. Summoning powers and scripted spawns are excluded.
  - [x] Verified 16 installed files (15 changed), backup `Build/WarlockPossess/before-20261229-233845`. Offline native reader and independent Default profile scan agreed on 1,232 melee event entries across 168 records in 140 plugins including implicit masters. Synthetic input tests covered favorites rendering, swaps, clearing and host switches.
  - [ ] Verify pilot input and camera transfer, appearance, graph acceptance, actual melee hits, innate casting, pounces, tail gear, menu focus, persistent favorites, live database output and return after death, dismissal, timeout and reload for all three companion types. Check Gale and Thorn interaction. Creature-specific graphs and scripted abilities can require adapters.
  51 briefs | 32 native models | 56 sounds
- [ ] **WarlockEldritchHorror** (0.5.1) | Inventory the twenty added skills. Separate authored effects from prerequisites in the original tree.  
  20 briefs | 0 native models | 0 sounds
- [ ] **WarlockRiftcaller** (0.5.2) | Reconcile twelve skills and 25 modifiers with existing templates. Test paired rifts, collapse and duplicate triggers. Compare with `d2rloader/riftcaller`. Existing templates | Dimensional Collapse, Event Horizon, Reality Fracture, Rift Bolt, Rift Pair, Spatial Compression.  
  0 briefs | 3 native models | 4 sounds
- [ ] **WarlockVoidMagic** (0.7.2) | Twenty Grid starts and all 21 passive and 12 amplifier labels installed. See [Hollow and blood](#hollow-and-blood) for approximations and live checks.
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

- [x] Expose SteelRain in the Spell Grid field selector. Reuse Storm dispatch with its own timing, ground targeting and contact effects. Each field requests one pooled dynamic STAT using d2_fx_akn_rain_knife. The blade locks a landing point before it falls. Check for hostiles within 0.9 m there, inside the field and in the casterâ€™s cell. The preset splits 12 payload points across eight landings per actor. Timed effects apply once. Earlier saved Storm recipes retain their previous behavior.
- [x] Staged MadScience SHA-256 6d58ec22a622beef092d5d4bd5b3aa607aff2427b907b6b3ee37167bd94523d6. Verified installed dagger mesh, staged template, timing and payload limits at 1, 15, 30, 60 and 144 FPS. Decoded and restored 5,165 editor recipes with the catalog reversed.
- [ ] Test simultaneous impacts, moving targets, narrow rooms, low ceilings, audio and damage timing. Check the transient reference returns to the pool after save loading, leaving the cell and expiry. Verify the source skillâ€™s two-second cast delay and progression once implemented. The current fixed cadence is an adaptation.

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
- [ ] Test optional spare knife consumption and decide how weapon damage and on-hit effects interact with essence. Knife Juggler uses projectile speed or rain cadence and virtual retention. Attack speed is 8 + 3 per level percent and retention chance is 10 + 3 per level percent, each capped at 60%.

## Compatibility and cleanup

DualThrow is outside this list. BestOf, BestOfEarly, FastLeveling and SkillLimitTest are also outside scope.

- [x] Audited source and live SpellDB catalogs on 2026-12-18. Before the HD rebuild, both listed `d2_body_rv_giant_raven` and `d2_body_qr_quill_bear`. The historical inventory has 601 entries, including these two bodies and 27 active Poison Disaster assets. The new selection has 599 eligible models.
- [x] Removed only the two excluded bodies from the source registry and staged projectile and explosion lists. Verified the remaining entries were unchanged. The matching SpellDB build in Build/D2HD/SpellDB passed its pack round trip.
- [ ] Verify that older saved recipes using either excluded body remain recoverable and do not silently redirect to another model.

### Cindertusk

- [x] Compare DruidCindertusk 0.4.0 with Soulash 2 arendeth_cindertusk. Use all four authored boar models and five authored effects. Verified nine materials, 56 geometry files and 32 texture files. Wild Boar transformation remains separate.
- [x] Install all 18 craft:new templates (arendeth_ctk_*) and dynamic presets from spells/d2_elements.json. The C++ decoder checked each after renaming and adding timed Decay. Verified 18 matching live Grid imports and 18 projectile_ctk_* templates from the coordinated preset conversion. The Grid donor run exercised 54 direct recipes and 198 follow-up recipes across all 18 fields. Run tools/test_d2_elements.py against the installed SpellDB for portable recipe checks.
- [x] Use ArcCinderMomentum (8 stacks, 10 seconds), ArcCinderGored (4 stacks, 8 seconds), ArcCinderImpact and ArcCinderHerdPower (default 1, range 0â€“20). First two are transient. Charging and Bristle build Momentum. Gored bleeds and ruptures. Direct movement uses a collision-tested impulse.
- [x] Deliver Boar Charge, Tusk Gore, Pinning Charge, Ember Bellow, Bulldoze and Cinder Quake through moving fronts, cones and expanding rings. Spirit Boar and Dire Boar are individual temporary constructs. Call of the Herd sends three spirits and three sows. Detonate Herd primes only the caster's nearby boars for three seconds at base duration. Each boar is consumed once. Blast and outer shard rays share a hit per victim per boar.
- [x] Adapt Bristle, Impact, Thick Hide, Herd Instinct, Primal Echo, Rolling Thunder, Boar Mastery and Herd Calling to timed buffs. Weapon damage refunds approximate defense. Runt procs use a temporary visual strike. Boar Mastery affects this school. D2R skill ranks, permanent attribute bonuses and autonomous pet health are not reproduced.
- [ ] Test mixed payloads, projectile follow-ups, trigger origins, stairs, walls, overlapping summons and different owners. Check Rampage, bleed expiry, stagger, actual charge distance, pin slowing, herd steering and repeated detonations. Verify reset on death, changing cells and loading saves. Assess balance and animation. Constructs use procedural movement of static models, with no independent skeleton animation or NPC AI.


### Hollow and blood

2027-01-01 | Build/VoidFinish | Default MO2 and physical Data | WarlockVoidMagic 0.7.2 and NecromancerSanguimancy 0.2.1 compared with Soulash 2 data/mods/arendeth_void_magic and arendeth_sanguimancy. The files abilities/*.json, passives.json and ability_amplifiers.json define the original effects.

- [x] Void Relay, Wail of the Hollow, Toxic Backlash, Void Corrosion Beam, Ghostform, Void Purge, Heat Leach, Spectral Shot, Void Fade, Void Drift and Slip Into Nothing are editable missile starts. Their reactions also work as selectable impact shapes. The beam is a quick bolt. The dash is a horizontal impulse. Wail shoves and dazzles in a cone. Spectral Shot sends up to two guided missiles in parallel. Additional slow requires space in the child effects. Relay uses owned caps near impact as launch sites. Caps have a three-second ranged cycle and a short ground-checked retreat.
- [x] Ghostform adds speed and a 40-second hostile chill aura. Self frostbite is an internal ten-stack meter. Purge and Heat Leach restore four health per stack. Fade adds temporary invisibility. Movement and defensive actor bonuses apply to the player. Utility missiles still carry a small editable contact hit.
- [x] Void Magic Mastery adds 10% field power. Death Cap Resonance adds two power and two points to a spell-local 5% crit roll. Void Detonation adds decay on crit. Death Cap Hunger tracks a two-second kill window. Hollow Step grants short speed. Void Vigil, Void Ethereal, Toxic Ascendance and Death Cap Poison Ward grant timed resistances. Constructs already ignore poison, so Ward shares protection on nearby bursts. Resistance bonuses do not guarantee immunity. Death Resonance and Death Pressure convert Contact to Arc and boost subsequent closing poison by 30% or 10% for six seconds. Overchannel raises direct damage by 25% and adds two strain per impact. Five rapid hits trigger a hostile cloud. Delay models attack slowdown.
- [x] Pressure Spike, Capillary Rupture, Circulatory Lock and Pressure Dump carry separate eight-second pressure and bleed state per caster and target. Fifteen stacks release the last five rated hits, capped at 150 per hit. Dump spends both meters and leaves one pressure. Rupture siphons 15%. Blood Lock and Circulatory Lock slow. Vascular Overpressure, Hemorrhagic Intensification, Pulse Rebound, Vein Tap, Blood Lock, Arterial Siphon and Systolic Reservoir are selectable. Decay represents bleed. Oxygen represents stamina. Vein Tap omits Bloodlust.
- [x] Rebuild SpellVisuals FF9-FFB via tools/d2_native/pressure_art.py. Existing Hollow mask and ring use local HD meshes. The pressure burst uses eight reduced and rotated SGM needles from AAMT Granny extraction. 4,680 vertices, 10,784 triangles, 87 meshlets. The local pack and editable DB agree. Build/VoidFinish/test4.log covers 24 presets, alternate missiles, mixed effects, stack tests and 4,844 editor recipes.
- [ ] Check real collisions, PMIS child effects, pressure damage and ownership, cloak visibility, save/load cleanup, cover, cap orientation, slopes, dash safety, mesh seams and transparency in game. Remaining parity includes true fear, quiet movement, fall immunity, native ghost transformation, spectral piercing, persistent cap AI, swap and taunt, cooldowns and exact resistance semantics.
### Blood Grid

2027-01-01 | Build/BloodGrid, physical Data and Default MO2. See install.json and BeforeInstall. The shared DLL also contains other local workspace code.

- [x] Compared NecromancerSanguimancy 0.2.1, loader Pressure and Shed rules and Soulash 2 arendeth_sanguimancy. Added Hypertensive Field, Blood Puppetry, Sanguine Channel, Contagious Rupture, Bloodshed Spawn, Bloodward, Sanguine Corruption and Sanguine Rupture (Sanguine_Revenge_Counter_Explosion). All twelve impact choices support other missile bodies and Storm mixtures. Eight passives and twenty amplifiers are selectable per blood spell.
- [x] Adapted the seven arendeth_cinderstorm_magic passives to the DruidWeatherMagic contact path. Meteoric Cinders sends three real molten missiles from above when contact crosses twenty embers. Weather contact substitutes for fire triggers, native fire resistance for immunity and direct power for all-attribute mastery.
- [x] Built a twelve-part Bloodward halo using AAMT Granny, welded tendril geometry and existing UVs and material. Added FFC and FFD to SpellVisuals for the halo and existing Blood Slime model. Only FFE and FFF remain in the small plugin. Verified 1578 prior records, 1580 total, 82 halo meshlets, pack consistency and 18 deployed hashes.
- [ ] Live test movement shedding (four stationary firing constructs per owner, sixteen total), floor placement, visibility, stepping across cells, repeated casts, reload cleanup, collision and leech. Corruption fires from one marked foe per owner without faction changes. Puppetry uses three damage pulses. Rupture samples up to five frame health losses since marking, capped at 150 each. Pressure history covers blood hits. Slime AI, true self-attacks, exact damage events, blood costs and complete conversion remain open.
- [ ] Test mixed modifiers and balance. Bloodward leeches direct blood hits. Player resistances substitute for several defenses. Fortitude uses poison resistance and regeneration. Thrombus and Blood Lock slow movement. Reach adds contact and search radius. Rupture Mastery launches another shot. Cascade checks direct kills. Trickle and Reservoir give fixed refunds. Ascension builds on impacts. Test meteor clearance indoors. Other conversions, projectile and mesh checklists remain open.

### Death Caps

2027-01-01 | Build/CapGrid | WarlockVoidMagic/mod.js and Soulash 2 arendeth_void_magic/abilities, passives.json and ability_amplifiers.json

- [x] Void Spawn, Spore Lash and Void Bloom use aimed PMIS with sporepod, voidspore and bloombud donors. Death Cap Burst is a placed command. These four and the previous Void Collapse and Unmake support alternate missile bodies, placed fields and mixed impacts. All nine Void fields now appear in the native impact catalog.
- [x] Soul Drain returns 60% of measured direct field health loss. Corrosive Pulse uses a forward cone from the impact and applies two corrosion stacks. Corruption Chain sends up to two extra guided PMIS at separate targets. These child shots use Spore Lash with the original editable effects, no triggers and no recursive chain. Corruption Spread adds two missiles and one closing poison. Corrosive Affinity boosts immediate field power and closing poison by 10%. Secondary hits fan out from contact instead of a sequence of target-to-target jumps.
- [x] D2R starts Void Spawn at three. Soulash supplies the stack threshold of ten, ten-second standard and eighty-second eternal life, 20-second seed recovery window and 12% Eternal Spawning chance with a ten-second recovery. Counts are limited to ten per caster and 24 overall. These are transient stationary spell constructs. They have no AI, attackable health or save persistence. Spawn consumes seed stacks. Spore Lash and Void Bloom use authored direct field power per hostile contact for stacks. Ten stacks bloom near the owner.
- [x] Added Empowered Death Caps, Spore Mend, Chain Reaction, Eternal Spawning, five Lingering Spawns tiers, Death Cap Empowerment, Void Surge, Death Cap Feed and Choir of Caps. Spore Mend heals the owner within two metres. Closing bursts can prime other caps. Direct field bonuses and conversion use the field portion of the payload. The initial missile contact remains separate.
- [x] tools/d2_native/cap_art.py uses the original HD LOD2 bodies with separate native materials and one shared external geometry. FF5-FF8 reference two swarm statics, capring and bloombud. The meshes have 9,214 triangles per cap. The original actor NIFs remain unchanged.
- [ ] Check ground placement, owner separation, cover, expiry, multiple triggers, command timing and mesh visibility in game. Check slot exhaustion with other SpellArt effects. Validate poison balance and the distinction between primary engine contact and the field. No dedicated live spell run yet.

### Chain Magic

2027-01-01 | Build/ChainPlus | Local D2RMM and Soulash 2 data

Default MO2 verified against install.json. The existing 27 loose VDM files matched the rebuilt output. Added two SpellVisuals statics and linked them to the fields. Whip View Fix supplies the combined MadScience.dll (8F183478). Offline checks in verify6.log include 657 Chain variants and 4,844 editor round trips. Gameplay verification remains open.

- [x] All eight Chain Magic passives and nineteen amplifiers have matching Grid labels. Weaponbound grants a Link on armed impact and rolls 5% for bonus weapon damage using equipped base damage capped at 150. Unbroken restores O2 on shatter and bonus-hit kills. Crushing Weight boosts forced movement damage. These are spell-specific effects.
- [x] Light refunds two O2. Long adds two reach. Weighted shoves. Spectral and Forged select Arc and Contact damage, respectively. Draining estimates healing from direct payload and chain bonus damage before armor. Shackle Forge halves direct damage for stacks. Gaoler's Lock trades damage for stacks and knockdown. Lattice adds two branches, one area unit and 10% direct damage. Soulbound grants a Link and maximum guidance, still respecting collision. Quick accelerates the missile. Momentum grants a Link and refunds one Essence. There is no spell cooldown pool.
- [x] DruidCindertusk and arendeth_cindertusk now add Rooting Momentum on attacks, Cinder Hide burns on summoned boar and blast hits, and Endless Herd recruitment rolls on Rampage, Gore Burst and Detonate Herd (50/30/60%). Uses the existing owner cap of four spirits. Cinder Hide approximates the original chain of secondary actions.
- [x] WarlockVoidMagic and arendeth_void_magic add Toxic Echo (8% extra closing contact), Corroded Flesh (15% more closing poison), Toxic Reach (area), Corrosion Convergence (wider field and half instant damage converted to stacks), Void Tempo (shorter delay and one Essence refund). Rebuild FF3/FF4 using tools/d2_native/void_art.py. Assets use original HD models and texture maps.
- [ ] Check Chain and Void effects in play, including fast impacts, Whirl and Volley on mixed bodies, O2 attribution, boar ownership and mesh placement. Check other enabled MO2 overlays before replacing shared builds.

2027-01-01 | Local Grid and Default MO2 profile | Build/ChainGrid/install.json

- [x] Checked BarbarianChainMagic 0.2.1 against Soulash 2 arendeth_chain_magic passives.json and ability_amplifiers.json. The nine imports now expose their chain reactions as first impacts or mixed components on other PMIS bodies. Choose one chain reaction per missile. Explicit selection supersedes the donor. The existing first-hit gate excludes fragments. Standalone Whirl and Volley add Chaos Balls and Needle Shower respectively, unless another branching part is already present.
- [x] Grid choices include Chain Magic Mastery, Breaking Point, Echoing Chains, Reeling In, Endless Chain, Extra Links, Tightening Links, Heavy Shackles, Hook and Shackle, Binding Links, Unleashed Links and Biting Shackles. Extra Links increases available side shots while Tightening increases Link gain. Echoes use additional physical missiles on eligible contact at the source probabilities. Mastery adds to damage. Attack speed, attributes and turn timing remain approximations. Legacy unmodified chain bodies retain the old Extra Links and Breaking Point switches.
- [x] Added a cuff, three binding hoops and an iron gaol in SpellVisuals FF0-FF2. Rebuild with assets/spell_meshes/chain_restraints.py using the fitted TRELLIS link. Existing static records stay unchanged.
- [ ] Check actor fit, overlapping casts, death, cell changes, invisibility and cleanup in game. Check branch targets behind cover, combined triggers and link consumption.

- [x] Port nine editable starts from BarbarianChainMagic 0.2.1, mods/ChainMagic and Soulash 2 arendeth_chain_magic. Grid imports use the original chm projectile donors. Custom Arc and Decay additions pass the native decoder. Use real PMIS for branch shots. The impact owns one chain reaction per missile. Side missiles carry direct effects, with no repeated summons, explosions or triggers.
- [x] Map ArcChainLinks (10, six seconds) and ArcChainShackled (ten, four seconds) as transient DynamicAVs. ArcChainMastery, ArcChainBreakingPoint, ArcChainExtraLinks, ArcChainHeavyShackles and ArcChainGaolersLock are persistent, with Effective readouts using character and Unity progression. Extra Links starts off. Other ranks start at one. Set zero to disable. Breaking Point and Extra Links are switches.
- [ ] Validate in play. Grapple uses tether reeling. Swap is a reciprocal pull, Anchor needs a struck enemy for caster movement, Whirl uses a forward spread, and Bind and Gaol apply strong temporary speed penalties. Lash and Sever fire secondary missiles from the impact rather than sequential jumps. Verify real collisions, nearby cover, hit ownership, expiry, rapid recasts, player movement and save transitions. Remaining work includes attack speed, full sequential targeting and testing the fitted restraints.

## Cinderstorm and actor summons — Build/CinderGrid

- [x] Compare arendeth_cinderstorm_magic abilities, passives and ability_amplifiers with local DruidWeatherMagic. Heatstroke remains in the Druid set. The Soulash 2 / Cinderstorm group adds 12 aimed recipes and two caster auras, with all seven passives and ten amplifiers available per spell. Backdraft, Meteor Storm and Eye pulses are secondary effects. The training drill is excluded. Smoldering now retains half the direct damage and Mastery, Kindling and Spread can read power independently.
- [x] Enable 176 Disaster patterns as custom missile impacts. Legacy Deluge keeps Hydro wave pricing and Thornblight retains its own delivery. Arcane, Frost and Void Charge add to existing Ballistics charge counters on matching channels, devices or infusions. Third stacks fire terminal missiles. Frost uses slow and Void drains oxygen.
- [x] Raining Men, blood slimes, Death Caps, Astral swarm, recrystallized and Omega wisps, water and air guardians and Ballistics devices use GridSummon and arc_summonactor. Reuse existing installed actor bases. Each cast or device lane owns a separate ticket. Revoke on expiry, death, cell departure, consumption or reset. Original constructs remain available when dispatch or binding fails. Attached art is separate from actor skeletons. Fixed devices use scaled decoys.
- [x] Export three cleaned D2R mesh assemblies using the toolkit Granny reader and Starfield mesh converter. Dynamic statics resolve scorch, guard and pitch meshes without new plugin IDs. Audit the active MO2 winner and physical Data against install.json. Backups include both superseded Papyrus build copies.
- [ ] Live checks include projectile direction, friendly fire, actor health and alignment, target selection, core movement, bind timeout, deaths, multiple casters, relay and sacrifice, cell transitions, save reload and Papyrus deletion. Registry tests cover ownership and cancellation only. Verify caster aura visuals, indoor bolt clearance and lingering patch balance. Heatwave uses oxygen, Haze uses dazzle and tracked poison, Pitch uses an ignitable slow ring, and Quickened changes cadence. Ward clears Conduit burn. Exact Soulash cooldowns, creature rigs, barrel collision, training progression and native status parity remain open.

## ABFinish local install, January 2 2027

- [x] Compared local AmazonArcaneBallistics DESIGN.md and Soulash 2 arendeth_arcane_ballistics abilities, passives and ability_amplifiers. Added Capacitor Burst, Coil Barrage, Corrosive Slug, Glacial Lance, Lensed Volley, Magnetic Draw, Resonant Rend and Venom Bolt. Magnetic Snare Arrow now snares one target. Magnetic Draw pulls toward the caster. Existing 28 templates retained. Practice stays outside combat and device shots and charge releases remain secondary effects.
- [x] Ballistics has 18 passives and 34 augments including its own Astral Charge. Three charges release a burst and the matching passive adds a terminal missile. Piercing rounds extends the three and two target budgets on Glacial Lance and Resonant Rend. Two clustered dynamic models use local D2R geometry and materials. Use Soulash 2 / Ballistics Bows for field templates or Ballistics / Projectile impacts for 31 aimed starts. Five self buffs stay direct in the picker. All 36 support custom impacts.
- [x] DruidBaromancy and Soulash 2 arendeth_baromancy now match 14 passive names and 16 augment names. Added eight passives. Momentum Overflow refunds oxygen on Lance spend. Momentum Surge uses the strongest recent target for dash speed. Draft Shield and Shear Reflex return weapon damage as health on three wind auras. Cyclone Heart uses deterministic extra strikes and dash speed.
- [x] Build/ABFinish contains install.json, BeforeInstall, audit.py, reports, installed.log and source.zip. Installed 293 dynamic presets and 338 total Grid modifiers. Tests include 184 component impacts and 4875 editor recipe round trips.
- [ ] Test native hits, sloped surfaces and cover, simultaneous summons, charge ownership and save cleanup. Compare actual damage and exposure in combat. Slow approximates roots, dazzle substitutes for stun and fear, timed decay substitutes for burn, poison and corrosion, marks substitute for armor loss. Verify returning shots against moving targets and check new models for clipping. Remaining mesh, sound and other class work above is open.
