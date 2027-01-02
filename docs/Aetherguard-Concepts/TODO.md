# Aetherguard — weapon, armor overlays, and martial arts

This file is the project handoff. Keep the design and asset links with the backlog so the original decisions survive across sessions. Mark items complete after their stated verification passes. Record the game version, tested configuration, and result for each live check.

## Design reference

The [original concept sheet](original-concept.png) shows the fighter silhouette, open palm and fist, closed-to-deployed grapple hatch, cyan impact flare, and a detached guard beside the shoe it fits. The four sheets break out that equipment for modeling.

| Limb | Details to carry into the game asset |
|---|---|
| [Right gauntlet](right-gauntlet-chain-lunge.png) | Fingerless glove with individually articulated knuckle plates, a padded palm heel, layered wrist collar, and an angular forearm brace. The first physical chain launcher is recessed into this brace. Model the hatch closed and open and keep the chain origin visible. |
| [Left gauntlet](left-gauntlet-guard.png) | Matching articulated glove and palm padding with a broad segmented outer forearm plate for blocks. Preserve finger, thumb, and wrist movement for fists and open-hand guards. |
| [Left overshoe](left-overshoe-guard.png) | Removable open-frame cage with a segmented toe cap, rune-lit instep spine, external heel bracket, and two adjustable straps. The shoe or boot remains visible through the cage. |
| [Right overshoe](right-overshoe-guard.png) | Matching right-side cage. Use the underside and flex views to preserve exposed shoe tread, heel clearance, and free ankle movement during kicks. |

- **Equipment.** Aetherguard is an armor–weapon hybrid primarily equipped and controlled as a melee weapon. Gloves and foot guards protect impact surfaces and overlay the player's clothing, gloves, shoes, and spacesuit. Preserve the player's chosen outfit and its ordinary equipment slots.
- **Material.** Use angular brushed metal, charcoal ceramic and flexible textile, dark straps, small warm brass fittings, and fine cyan inlays. Magitech ore lets even hard plates resize with the wearer. Keep bevels and engraved details readable, with subdued idle glow and a brief cyan flare on impact.
- **Combat.** Fight on the equipped lead side with high and low guards, punches, and kicks. Use timed input windows, buffering, hit-confirmed cancels, and selectable martial-arts styles. Chain Lunge has its own binding and pulls the player to the target. A buffered strike or guard can follow on successful arrival.
- **Compatibility.** Fit the actual visible body or outfit layer, including spacesuit sleeves and boots. Body mods can supply different mesh topology and named sliders. Third-party combat packs can contribute database entries to existing styles without replacing an entire moveset or creating a new ESM record.

## Verified work

- [x] Generate four textured TRELLIS.2 GLBs from isolated views. Keep them as base meshes in [TRELLIS](TRELLIS/).
- [x] Refine all four meshes. Trim generated fingertips and underfoot geometry. Rebuild the knuckle bevels, forearm plates, grapple hatch, and cyan inlays. See the [refined mesh preview](Refined/refined-mesh-preview.png) and [neutral exports](Refined/).
- [x] Build the [editable fit scene](Refined/Aetherguard-Fit.blend) and Geometry Nodes for ore, straps, and liners. Verify compact and heavy spacesuit proxies, an independent target mesh, transverse clearance, and unchanged UVs. The nodes fit an aligned target's exterior bounds and limit each axis to 62–165% of rest size. See the [fitting guide](Refined/FIT.md).
- [x] Add the [named slider bake](Refined/bake_aetherguard_sliders.py). On test bodies, transfer width and length keys, skip a torso-only slider, compare mixed signed slider poses with live Blender fit, and check that GLB export retains morph names.
- [x] Build the [native combat core](Combat/README.md), [default moveset](Combat/Movesets/aetherguard.aeg), and [optional knee add-on](Combat/example-knee.aeg). Offline scenarios pass for both lead sides, guards, timing, hit-confirmed cancels, lunge transitions and interruption, and add-on selection and removal. These checks used a simulated gameplay host.

- [x] Add [Centerline, Kyokushin, Muay Thai and Iron Gate movesets and reference credits](Combat/STYLES.md). The offline checker exercises all 85 added routes on both sides, including manual guard counters, strike cancels and six arrival options per style. Verify a separate pack can add a counter and that a missing dependency disables its routes.

- [x] Compile the [MadScience gameplay adapter](../../MadScience/plugins/ArcaneConduit/src/Aetherguard.cpp) and stage the five style packs. The adapter handles mapped equipment, input, style cycling, save-sidecar preferences, action cues, hostile selection, guard contact and a ray-tested player pull. [Controls, staging and live test notes](Combat/README.md).
- [x] Stage [two lead-side unarmed weapons and two workbench recipes](../../tools/build_aetherguard.py) with an independent database mapping. PluginForge validated the small master. The native checker loaded the staged catalog and verified both lead mappings, switching kits before contact, high/low inputs, guard lane classification and simultaneous lunge plus strike.

- [x] Add [Yang-style Tai Chi](Combat/Movesets/tai-chi.aeg) and [credits](Combat/STYLES.md). The first six styles provided 50 moves and 121 routes. Exercise the new style on both leads.
- [x] Build the [native wearable and motion stage](../../tools/aetherguard/README.md) under `Build/Aetherguard-Wear`. Bind 200 clips, export four guards for both sexes on four layers, and stage four wearable records. Confirm source to native bind accuracy and narrow/wide test fits offline. The right forearm carries the launcher in both stances.

- [x] Extend the [style catalog and credits](Combat/STYLES.md) with Hapkido, Jow Ga, standing MMA, Turning Gate and three more Yang movements. The source and staged catalogs passed with 10 styles, 89 moves and 221 routes. Verified 356 AF clips across both leads and views, 755 archive records and 82 stage files offline. Review the right-lead motions in `Build/Aetherguard-Wear/Manual-Techniques.mp4` and the pose sheet beside it.

- [x] Add Taekwondo, two Wing Chun returns, optional Turning Gate receiver clips and upper-body-preserving kick variants. The offline stage now has 11 styles, 100 moves and 250 routes. Review `Taekwondo.mp4` and `Counters-and-Reaps.mp4` under `Build/Aetherguard-Wear`.
- [x] Stage two hand weapons, two leg weapons, overshoes, database loadouts, per-actor style selection and [oxygen charged over elapsed move time](Combat/EQUIPMENT.md). Verify all 78 move prices and both endpoints of 37 guard windows across 21 moves on both leads. Check interruptions, mixed-price combos, early arrival, stalls and duplicate ticks offline.

- [x] Remove the oxygen reserve check. Send each player cost slice to Starfield's oxygen-use routine and apply NPC overflow to that actor's CO₂ meter. Offline tests cover zero oxygen, crossing to CO₂, guard cancellation after overflow, recovered oxygen and Chain Lunge follow-ups at zero oxygen.

- [x] Apply NPC health costs for effort beyond full CO₂ using the game’s conversion and minimum health settings and the actor’s ModOxygenUse perks. Verify exact fill, partial overflow, guard cancellation, floor protection, meter isolation and multiple update intervals offline.

- [x] Add [gear-dependent NPC decisions](Combat/EQUIPMENT.md#npc-combat-decisions) for fighters with existing hostile targets. Use current O₂, CO₂, projected effort, available limbs, range and legal follow-ups to select attacks, rest or guard. Include melee weapon plus overshoes and preserve gun aiming.

- [x] Add 44 database links across 11 styles from native melee contact into a limb strike and back to the weapon. Test both leads, inclusive entry and return windows, missed and blocked contacts, guard interruption, NPC oxygen and CO₂ decisions, rejected swings and legacy packs offline.

- [x] Link the four [custom behavior graphs](../../tools/aetherguard/README.md#animation-behaviors) and generate dedicated melee transitions for both rigs. Check the packed routes, guard cancels, handoff and independent reaction exits offline.

- [x] Build weapon-specific knife, sword, impact and long-weapon transitions. Keep the generic profile and allow [primary overrides](Combat/EQUIPMENT.md#weapon-animation-profiles) for mod weapons, DynamicForms and NPC graph ownership.

- [x] Add 264 clips for free-arm strikes, guards and shin checks across both rigs. Verify 1,760 weapon-compatible clip masks, 1,489 custom events, both SHiFT and Stride priority orders with StarPhone, and 119 weapon records across five local mods offline. Rebuild the local compatibility overrides.

- [x] Allow [custom swing timing](Combat/EQUIPMENT.md#weapon-animation-profiles) and a bounded extension for slow attack graphs. Test the default sword → jab → body punch → roundhouse → sword return, blocked jab, unmatched move, old pack defaults and invalid timing rows offline.

- [x] Add [paired Chain Lunge](Combat/EQUIPMENT.md#chain-lunge-with-a-melee-weapon) with a gauntlet on either side and a one-handed melee weapon in the opposite slot. Generate 312 clips in both views combined. Check the braced wrist, original strike contact frames, support-foot drift below 0.25 mm, all 66 arrival routes on each side, guard takeover, missed pulls and a multi-hit weapon return offline. See `Build/Aetherguard-Wear/Chain-Lunge.mp4` for the motion study.

- [x] Verify all 44 paired landing strikes can return to the weapon. Keep the 33 matching melee links and add 11 landing-specific windows. Leave both guard routes in each style defensive.
- [x] Build the [MO2 pre-launch animation patcher](../../tools/aetherguard/README.md#automatic-mo2-patching-for-the-local-workspace) and test the SHiFT update, both Stride priorities, StarPhone events, Drones banks and mock launch callbacks offline.

## Weapon combinations and segmented weapons

### Adaptive whip design references

Both forms remain articulated whips. The compact sword in the designer sheet is incidental. Exclude sword mode, blade locking and sword transformation moves from this weapon. Ordinary swords still have their own combo support.

- [Flexible form](<../Starfield magitech spell-whip with smooth, flexible metallic segments linked by violet energy. Compa flexible form.png>) uses rounded starsteel shells with cyan channels, visible violet connections, a wrapped grip and a crystal focus with rune rings. Preserve the same shells when coiled and extended.
- [Bladed form](<../Create a high-detail sci-fi fantasy weapon concept for the Arcane Conduit Starfield mod, inspired by blade form.png>) uses the extended rows and terminal close-up. Each dark titanium segment has a swept cutting fin with bright bevels. Preserve flexible joints and energy links during attacks and recovery.
- [ ] Check both forms in first and third person against these sheets. Verify grip contrast, the cyan and violet separation, readable negative space between segments, and consistent tip alignment in motion.

- [x] Compare reduced and paired archives with Gyre enabled on Default. Reduced passed 44 automation steps. Paired crashed during loading. See [run IDs and dump signature](../../tools/aetherguard/whip/SEGMENTS.md#live-comparison-on-2026-12-31).
- [x] Extend the whip and delay tip rollout. Verify one simulated hit per test at 120, 144 and 240 FPS. Confirm 12 mesh-only stroke starts after 12 rejected attack events in QASmoke. Restore the original whip files and Gyre DLL after testing.
- [x] Merge the reduced whip graphs with the installed DualWield melee roots for both player views. Run 20270101-000040 accepted 12 attacks but all 35 sampled bounds collapsed and no damage registered.
- [ ] Verify high guard and Sky Lash input, NPC boot events and arm motion. Bisect the paired archive crash separately.
- [ ] Measure grip, tip and target positions during real combat. Compare full extension, obstruction, armor and health loss. Check oxygen use for simultaneous native and custom costs. A QASmoke stroke start proves neither damage nor successful arm animation.

- [x] Stage two mutually exclusive 155-file overlays. The reduced build carries the whip graphs. The paired build changes only the main BA2. Offline verification traced 1,515 events across six graphs and 1,105 banks. See [build and test notes](../../tools/aetherguard/whip/SEGMENTS.md#verification-boundaries).
- [x] Add equipment-based style selection and per-transition restrictions through [the moveset database](../../tools/aetherguard/whip/SEGMENTS.md#weapon-combination-styles). Keep manual style choices per actor and layout.
- [ ] Try sword and fist in both orders, swap boots mid-combo, then restore the first loadout. Check automatic selection, manual choice, reset and native fallback independently for two actors. Confirm a manual style cannot bypass a missing limb requirement.
- [ ] Verify uninterrupted modifier gestures, including an interrupted down-left sequence and a buffered follow-up. Check ordinary mouse look after release.
- [ ] Compare whip, chain, flail, nunchaku and rope contact at 120, 144 and 240 FPS. Record the striking link, hit event, health delta and combo credit for a clean hit, miss, shield and sustained overlap. Check delayed damage and upgraded boot attribution with a firearm equipped.

### Gyre gravity spellblade

- [ ] Test the [Gyre Gravity Poleaxe](../../tools/aetherguard/poleaxe/README.md) in the right hand with a left fist and both overshoe cores. Remove each core separately. Check that Chain remains available with just the fist and that the full magic set requires both feet. Repeat in native mode and with a manually selected style.
- [ ] Reproduce the separate `gyre_flight_20261231-222252` result (22 passed, one failed). GetEssence returned 100 when the check expected less than 100. Record cast acceptance, cost and regeneration at input, lift and landing before attributing the failure.
- [ ] Test Whirlwind entry, heat vent, helicopter lift, airborne release and landing in both views. Check Chain handoff, guard cancel, collision, grip and camera recovery. Confirm that switching from Gyre back to the whip clears the spin state and restores the whip controls.

## TODO — playable combat and equipment

- [ ] Check the mapper in MO2 with the matching staged archive. Confirm the virtual graphs and banks win, then test a Drones deployment and paired lunge in both views. Confirm profile switching clears the mappings. Investigate the Drones registry reference to `1204528236.txt` if the game reports a missing bank.

- [ ] Test both paired casts at short and maximum range in both views. Check that a modded left weapon reports the expected equip slot and receives its own native swing. Test a moving enemy behind another hostile and verify that only the grappled actor can receive the initial landing hit. Compare low frame rates against the 850 ms timeout. Test cancellation on a weapon swap and guard takeover. The preview sword and tether are visual guides. The live cable, launch hatch and left-side socket are still pending.

- [ ] In a fresh test cell, check the left fist plus a one-handed mod weapon in both views. Compare a neutral jab, a guard counter, the Muay Thai shin check and the extended sword combo. Measure the primary wrist on the transition between a linked strike and an unlinked action. Check the full-body Chain Lunge separately. Watch for input delayed from a prior block. Test a replacement swing past 600 ms with and without a timing override.

- [ ] Check the optional loose patches in game with each source mod enabled individually. Compare each weapon family with a fast and a slow swing. Verify stance blending, camera motion, two-handed grip, NPC return events, native handoff, and visible contacts under replacement animations.

- [ ] Verify the idle layer stays transparent, both NPC numbered attacks register hits, and holstering, opening a menu or switching views during a linked kick releases the pose. Compare the fastest punch and highest kick with different weapon animation replacers. Check the log for rejected graph starts.

- [ ] Verify sword → kick → sword with equipped boots in first and third person, including NPC attack graph acceptance, hit source IDs, hit timing, native upgrades, oxygen and duplicate damage checks. Repeat with other weapon animation mods and a left fist.

- [ ] Verify live NPC behavior with a weapon alone, a knife with overshoes, a single foot weapon, and a gun plus boots. Check native attack overlap, high and low guards, weapon block release, combo cancellation, recovery, unequip and handoff to another AI mod.

- [ ] Compare a live player at zero oxygen against ordinary melee, compare health penalties at full CO₂ with a matched NPC, verify perk effects and the minimum health limit, and check NPC meter and HUD isolation. Test weapon mods, DynamicAV multipliers, exhaustion, regeneration and guard cancels before and after contact. Check equipped gun aiming and fire during kicks, leg slots, melee plus left fist, native handoff and other graph owners. Test the paired stumble and breakfall on slopes and interrupted hits.

- [ ] **Manual-based techniques.** In both views, try Cloud Hands → Single Whip → Golden Rooster → Push and test the blocked Cloud Hands branch. Check level elbow range, high kicks over bulky sleeves and the two Turning Gate foot heights. Review transitions at the earliest cancel on both leads. Guards use static holds. Paired grips, throws, landings and locks still need synchronized actor actions and interruption handling.

- [ ] **Equipment and host.** Test crafting both lead kits and fitted overlays, draw/holster, stance and world transitions. Replace the prototype recipe's Caelumite with the intended special ore once its record is identified. Define protection while actively guarding and while wearing the holstered kit. Verify outfit slot coexistence, owned fit switching, and input restoration after unequip.
- [ ] **Bindings.** Live-test both devices, remapping, low and kick chords, native guard pass-through, menu input and cancellation. Confirm Chain Lunge works on middle mouse and right stick click.
- [ ] **Style selection and counters.** Check per-weapon selection across saves and removed packs. Confirm native blocked hit events provide the guard contact position and correct side. Check the [signature combos](Combat/STYLES.md) in game, including Roll Back → Press → Push, the knee/teep branch, a missed counter and both guard heights.
- [ ] **Animation and rig.** Verify the staged melee graph actually receives the unarmed kit events in both views. Test standing and crouched stances, camera transitions, recovery, interruptions and all arrivals. Check visible contacts against gameplay timing.
- [ ] **Strike and guard behavior.** Resolve one hit at contact and return hit, blocked, or whiff to the combo core. Keep high punch quick and interrupting, low punch a setup, high kick a slower stagger or finisher, and low kick a sweep that creates an opening. Guard covers the chosen height on the equipped side. Tune separately how a guarded arrival handles incoming gunfire.
- [ ] **Chain Lunge movement.** Use a collision-checked player pull toward an acquired target. Validate line of sight, capsule path, and safe footing at the stop distance. Start with the prototype's 18 m range, 1.3 m stop distance, 850 ms deadline, and 2.2 s cooldown as tuning values. A blocked path, invalid target, interruption, or timeout must clear the pull without a follow-up. Keep the target in control of its own movement.
- [ ] **Grapple presentation and handedness.** Animate the recessed cover, chain deployment, return, and cyan impact response. Resolve where the chain visibly originates when the left side leads. Keep the selected action's physical launch point aligned with its animation and equipment.
- [ ] **Combat scenarios.** Test high punch → low punch → low sweep → Chain Lunge, low punch into high kick, neutral lunge into high punch or held guard, and sweeping one enemy before lunging toward a second. Verify both lead sides, failed and blocked routes, cooldown, equipment changes, and first-/third-person timing against a live gunner.

## TODO — mesh production and body compatibility

- [ ] **Finish the wearable meshes.** Refine glove hems and inner clearances. Keep the palm and digits mobile. Remove remaining insole-like geometry where it covers the host tread. Check heel, cuff, and ankle articulation. Separate the right hatch and chain attachment from the sleeve. Finish game textures, materials, impact effects, skin weights, attachment nodes, and LODs.
- [ ] **Fit real outfits.** Bare, Miner, UC Marine and X-001 layers have sampled fits. Add clothing gloves and shoes. Verify clearance at knuckles, cuffs, toes, heel, and instep through the moves and check the cage stays open under load. Add regional corrections where sampled fitting leaves local clipping.
- [ ] **Test body mods.** Test an installed slider mod and an alternate body with different topology. Include narrower and wider limbs, length differences, mixed extremes, and a spacesuit worn over the modded body. Record the actual suit, source mesh, slider IDs, and clipping results.
- [ ] **Bind runtime morphs.** Convert the authoring shapes into game-ready morphs. Map stable body-mod and slider IDs to the guard morphs, with refresh on slider, body, outfit, and spacesuit changes. Verify save/load, repeated gear swaps, and a base fit when a mod or slider is unavailable. Blender proxy tests do not establish in-game fitting.

## TODO — third-party moveset support

- [ ] Verify the host loads an independently supplied weapon and namespaced pack in a live profile, including lookup of its plugin-local FormID and lead side. Use the staged small master as the control.
- [ ] Expose route choices for conflicting follow-ups and persist the choice by stable ID. Report invalid or missing dependencies and fall back cleanly after an optional pack is removed.
- [ ] Install the sample knee pack and show that it can add a high-kick arrival option to an already-equipped kit. Remove it and verify the default roundhouse resumes. Test two providers competing for the same input and an independently provided weapon record.

## First live milestone

Stage one isolated playable kit with the default stance, both lead sides, four strikes, two guards, and Chain Lunge into a buffered strike or guard. Verify it over one clothing set and one spacesuit. Use the workspace's local ModBot skill before launching. Record what the test actually observed before marking the live checks complete.
