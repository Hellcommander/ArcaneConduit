# Flux summons improvement checklist

Baseline review on 2026-12-18. The inventory below reads the installed FluxSummons plugin and main archive. Checkboxes track work and in-game evidence separately. Keep a dated note with the actor, build and result when closing a test. Art tasks are proposed review targets. A missing test does not establish a defect.

## P0 — Confirm what the game uses

- [x] Verify all 114 v9 entries in the installed archive and keep the pre-v9 backup under Build/FluxMotion/Install-v9.
- [x] Trace all NPCs through race, skin and armor addon. Check the referenced skeleton, rig, body and geometry in the main archive.
- [ ] **Spectre compatibility first.** Spirit Guide, Echo Spirit and Holographic Decoy use a 20-bone rig. The archive has zero local Spectre AF clips and its generated subgraph file contains only a header. Trace actual graph and clip resolution before changing assets. Check for dependency on the updated 40-bone Stone Golem bank. Test visibility, idle, movement, attack or cast, hit and dismissal. Preserve any intentional static behavior.
- [ ] **Stone Golem** uses the v9 files directly. Test both Stone Golem and Summon Stone Warrior. Verify relaxed fingers, elbow flexion, windup, contact on frame 15 of meleeattack_claw01, follow-through and grip release. Check claw direction, foot sliding and ground clearance on slopes.
- [ ] **Clay Golem and Iron Golem** use KilnKeeper and IronWarden. Compare their native grips and attack arcs against v9. Test small clay and full-size iron spell variants. Retarget only missing improvements and preserve the extra joints.
- [ ] **Skeleton Warrior and Crystal Skeleton** use GraveGuard and QuartzDead. Compare finger curl, thumb contact and rigid phalanges against v9. Inspect wrist cuffs, sockets, ribs and crystal tips during casts and hits. Adapt missing changes on each active rig.
- [ ] Confirm deployed geometry after a clean rebuild. The v9 archive contains four additional bodies under FluxStoneGolem whose geometry differs from the four active counterparts above. Keep the species rigs. Check for other references before retiring any unused files.

## P1 — Unique skeletons and motion

A rig is ready when its race resolves to the intended skeleton, the mesh weights and animation tracks match its joints, and the NPC passes the game checks below. Preserve existing equipment, spell, projectile, mount and collision nodes where present. Avoid renaming a copied rig solely to mark it unique.

- [ ] **Spirit Guide** — give the guide its own race and rig, a stable cast origin and a distinct hovering follow pose.
- [ ] **Echo Spirit** — separate the rig and clip bindings. Check delayed gestures and recovery without shifting the attack event.
- [ ] **Holographic Decoy** — isolate the projection rig and verify that spawn, distraction and fade work independently of the two spirits.
- [ ] **Silver Wolf** — review shoulder travel, paw roll, spine flex and tail counterbalance. Test chase and bite reach.
- [ ] **Grizzly Bear** — review wider forepaw support, heavy weight transfer and swipe recovery. Check collision when rearing.
- [ ] **Ember Drake** — review neck, jaw and tail chains, wing needs and breath origin. Test turns and landing where supported.
- [ ] Compare the last three rigs by bind positions, proportions, weights and animation curves. Their named hierarchies currently match. Document intentional common joints and author species-specific controls where the current shapes constrain motion.

## P2 — Remaining model and animation reviews

- [ ] **Treant and Fire Ent** — check root planting, branch flex, finger spread and crown motion. Test Summon Treant and Awaken Tree together. Check bark grain, leaf edges and ember placement.
- [ ] **Animated Construct and Granite Golem** — check hinge clearance, backswing, wrist alignment, stride and toe push-off. Break up repeated plates and uniform stone roughness.
- [ ] **Bone Golem and Bone Specter Golem** — inspect joint spacing, grip and rib clearance. Check bone wear and the spectral silhouette against bright and dark backgrounds.
- [ ] **Death Knight and Blood Thrall** — check armor clearance, guard stance, shoulder twist, elbow bend and hand contact through attacks.
- [ ] **Ghoul and Lesser Demon** — check crouch, claw spread, leap or lunge recovery, foot placement and silhouette.
- [ ] **Dream Guardian, Shadow Wraith and Stone Wraith** — compare locomotion and attack silhouettes. Check wrist effects, hover or ground contact, and material readability.
- [ ] **Fire Elemental** — check cast origin, flame attachment, recoil and visibility in bright light.
- [ ] **Fire Wisp, Storm Wisp, Shadow Wisp and Prismatic Wisp** — verify each species casts its own kit. Review hover variation, effect alignment and excessive glow.
- [ ] **Scout Wisp and Elite Scout Wisp** — distinguish patrol turns, reaction speed and visual detail at combat distance.
- [ ] **Scanner Drone and Lightning Charged Dragonfly** — check banking, steering, scanner aim, wing motion and projectile origin. Verify NPC IDs because the dragonfly uses the StormWisp race.
- [ ] **Familiar** — review gait or hover, tail motion, turns, owner follow and idle variety.
- [ ] **Deploy Turret** — tracked separately as a hazard. Check deployment, base contact, crown tracking, lens, muzzle direction and despawn.
- [ ] Reconcile the 105 source sprite sets against implemented actors, variants, shared art and intentionally omitted entries. Record remaining candidates without treating every strip as a separate NPC.

## Acceptance and maintenance

- [ ] Compare idle, walk, run, turn, attack, cast, stagger and death against a comparable base-game creature where applicable. Record visible snapping, sliding, clipping or stretched weights.
- [ ] Inspect color, normal and roughness maps, seams, joint gaps and silhouette in daylight and interiors. Test close and distant views.
- [ ] Summon, dismiss, resummon and test simultaneous variants. Check actual hit timing, controller clearance, effects, armor and mount sockets where applicable.
- [ ] Recheck the active MO2 profile for overrides, capture a short in-game comparison and log the result before marking a release tested.

Run from the Starfield folder with the local Python and Starfield animation toolkit.

- `python -B ArcaneConduit/tools/summon_rig_audit.py` prints a fresh inventory.
- `python -B ArcaneConduit/tools/summon_rig_audit.py --check` fails if the saved inventory differs.
- `python -B ArcaneConduit/tools/summon_rig_audit.py --write` refreshes only the marked section. Review changes and update the manual tasks separately.

## Installed inventory

NPC and race names omit the Arc_NPC_Flux and Arc_Race_Flux prefixes. Users counts NPCs referencing that rig path. Layout compares bone names and parents after normalizing the root name. It excludes bind transforms, animation quality and mesh weights. AFs counts files in the rig's own animation folder. Other folders can supply clips. Body folder identifies the mesh location and does not determine the skeleton.

Match means the selected body, geometry, rig, skeleton and 102 local clips match the v9 ZIP. Alternate means the NPC uses another body path. A dash means v9 has no body of that name. The scan excludes third-party overrides, loose files, live engine behavior and non-NPC effects.

<!-- BEGIN FLUX INVENTORY -->

34 NPCs use 32 rig paths and 30 named bone hierarchies. 31 NPCs have a rig path to themselves.

Installed file fingerprints (SHA-256 prefixes) are `2d85d090b1c2` for the ESM and `a0805a6fb72e` for the main BA2.

| NPC | Race | Rig folder | Users | Bones | Layout | AFs | Body folder | v9 |
|---|---|---|---:|---:|---|---:|---|---|
| AnimatedConstruct | DialKeeper | fluxdialkeeper | 1 | 55 | 9ed4dd | 102 | fluxdialkeeper | — |
| BloodThrall | Vesper | fluxvesper | 1 | 70 | 69a694 | 102 | fluxvesper | — |
| BoneGolem | MarrowHost | fluxmarrowhost | 1 | 56 | 29f004 | 102 | fluxmarrowhost | — |
| BoneSpecterGolem | VeilReaper | fluxveilreaper | 1 | 64 | a10b37 | 102 | fluxveilreaper | — |
| ClayGolem | KilnKeeper | fluxkilnkeeper | 1 | 52 | 553cd4 | 102 | fluxkilnkeeper | Alternate |
| CrystalSkeleton | QuartzDead | fluxquartzdead | 1 | 58 | 46a548 | 102 | fluxquartzdead | Alternate |
| DeathKnight | DuskKnight | fluxduskknight | 1 | 60 | 334bc7 | 102 | fluxduskknight | — |
| DreamGuardian | Somnus | fluxsomnus | 1 | 62 | 79e893 | 102 | fluxsomnus | — |
| EchoSpirit | Spectre | fluxspectre | 3 | 20 | 97b9e7 | 0 | fluxstonegolem | — |
| EliteScoutWisp | EliteScoutWisp | fluxreg | 1 | 43 | 2b922a | 53 | fluxreg | — |
| EmberDrake | EmberDrake | fluxdrake1 | 1 | 58 | bcf18c | 144 | burrowback | — |
| Familiar | Familiar | fluxcat | 1 | 43 | 0c4889 | 53 | fluxcat | — |
| FireElemental | FireElemental | fluxfireelemental | 1 | 48 | b5052a | 102 | fluxfireelemental | — |
| FireEnt | FireEnt | fluxfireent | 1 | 37 | abe640 | 102 | fluxfireent | — |
| FireWisp | FireWisp | fluxpyr | 1 | 43 | 6969d1 | 53 | fluxpyr | — |
| Ghoul | FeralGhoul | fluxferalghoul | 1 | 53 | 7fd420 | 102 | fluxferalghoul | — |
| GraniteGolem | GraniteGolem | fluxgranitegolem | 1 | 31 | a6df4a | 102 | fluxgranitegolem | — |
| GrizzlyBear | GrizzlyBear | fluxbear01 | 1 | 58 | bcf18c | 144 | burrowback | — |
| HolographicDecoy | Spectre | fluxspectre | 3 | 20 | 97b9e7 | 0 | fluxstonegolem | — |
| IronGolem | IronWarden | fluxironwarden | 1 | 57 | c3221c | 102 | fluxironwarden | Alternate |
| LesserDemon | AshenFiend | fluxashenfiend | 1 | 64 | 126e8d | 102 | fluxashenfiend | — |
| LightningChargedDragonfly | StormWisp | fluxarc | 1 | 43 | 9cd513 | 53 | fluxarc | — |
| PrismaticWisp | PrismaticWisp | fluxprm | 1 | 43 | eae0a0 | 53 | fluxprm | — |
| ScannerDrone | ScannerDrone | fluxuav | 1 | 43 | afe9cf | 53 | fluxuav | — |
| ScoutWisp | ScoutWisp | fluxvee | 1 | 43 | fd5a5c | 53 | fluxvee | — |
| ShadowWisp | ShadowWisp | fluxnox | 1 | 43 | 86be41 | 53 | fluxnox | — |
| ShadowWraith | Penumbra | fluxpenumbra | 1 | 79 | c058d5 | 102 | fluxpenumbra | — |
| SilverWolf | Beast | fluxwolf01 | 1 | 58 | bcf18c | 144 | burrowback | — |
| SkeletonWarrior | GraveGuard | fluxgraveguard | 1 | 57 | 33f462 | 102 | fluxgraveguard | Alternate |
| SpiritGuide | Spectre | fluxspectre | 3 | 20 | 97b9e7 | 0 | fluxstonegolem | — |
| StoneGolem | StoneGolem | fluxstonegolem | 1 | 40 | 2e82e0 | 102 | fluxstonegolem | Match |
| StoneWraith | Lithos | fluxlithos | 1 | 77 | d0ff9c | 102 | fluxlithos | — |
| StormWisp | LightningWisp | fluxlightningwisp | 1 | 30 | d1e545 | 102 | fluxlightningwisp | — |
| Treant | FrostEnt | fluxfrostent | 1 | 39 | f3b5a5 | 102 | fluxfrostent | — |

<!-- END FLUX INVENTORY -->
