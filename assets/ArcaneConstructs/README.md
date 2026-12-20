# Flux seal reload and material handling

FluxRebound-MO2.zip supersedes FluxSeals-MO2.zip. Use its matching master, archives, script, behaviours and full shared MadScience DLL in a separate profile. Back up local behaviour edits first. Only the three skeleton name tables changed inside the main archive. The DLL was linked from the current shared build without debug symbols.

MadScience recognizes group=fluxseal as a visual breakable. The three pieces no longer inherit the living actor default of flesh and limb damage. Other actor segments keep their existing defaults. A summon waits for loaded 3D before using its discovery retries. When the scene root changes it rechecks the group and restores tracked fill and broken pieces without restarting the arrival pulse. Short-lived changes within one quarter second may not be detected. If the engine drops the entire tracked state during a long unload, the old fill may no longer be available.

Rebuild MadScience with the included source overlay and run link_reload.py after compiling the target. Use magic_nodes.py to stage the grouped skeletons from the Beasts baseline, then reload_pack.py with the previous FluxSeals archives for regression checks. Install the final Rebound archive only. The intermediate FluxGrouped build is for assembly.

Run seal_probe.json with the matching build in a fresh MO2 test profile. Check MadScience.log for each binding. For a manual reload test use a long-lived familiar and check for the restored after reload entry, retained crown damage, and unchanged body scale. This scenario has not been run in game.

# Flux seal activation

FluxSeals-MO2.zip supersedes FluxMadScience-MO2.zip. It includes the full shared MadScience DLL linked without debug symbols. Use the companion and base requirements below. Only the DLL changed in this release.

The summon checks MadScience's segment registry for seed, band and crown up to eight times, with a quarter second between attempts. Only the complete set enables the opening morph. The opening targets 84 percent fill in 0.52 seconds. The seal can respond to other magic during the summon. With 1.25 seconds remaining the seal contracts toward zero fill. Summon cleanup releases tracked effects. Fallback summons bypass this feature.

Rebuild from the previous MadScience archives using link_seal.py and seal_pack.py. The test executable uses the real FluidTags parser with the three-name offline material fixture and the summon state machine. Run seal_probe.json via ModBot in a fresh test profile with the companion enabled for runtime verification. The test casts a shadow wisp, blood servant and bear. Inspect MadScience.log for the matching summon ticket and FluxSeal entry. A missing mask bit indicates seed (1), band (2) or crown (4). Check that the body stays the same size while the seal reacts. Live tests are pending.

# MadScience summon nodes

FluxMadScience-MO2.zip supersedes FluxBound-MO2.zip. Use one Flux overlay in the Arcane Conduit profile. The only changed package file is the main BA2. The previous shader, DLL, script, textures, behaviour configuration and master remain unchanged.

MadScience's EmitQueue.cpp uses C_Head to aim creature streams and recognizes C_Spine2, C_Spine and C_Hips for alternate origins. The new attachments follow the head, torso and pelvis or their nearest equivalents on the three summon rigs. The earlier Magic-prefixed anchors are specific to FluxRuntime.

Each summon carries a three-piece seal above its back. The visible BSGeometry names use MadScience's FLP parser. Seed swells and shrinks, Band expands, and Crown compresses along local Z. Each accepts water, plasma and ember. Break hides the affected piece only. No collision scaling or whole-creature material override is requested. The tags make the seal available to existing effects. They do not teach NPCs new spells. Fallback bodies from the base mod do not get these nodes.

Run spell_seal.py in Blender with the FluxBases profile before magic_nodes.py. The comparison also requires FluxBound-MO2.zip. The packer reads back all three skeletons, checks geometry and materials, compiles the local FluidTags.cpp parser with a three-name material lookup fixture, and feeds it the actual packed node names. The fixture is only used in the offline test. The parser test requires the local MSVC toolchain. The game uses its own material catalog.

In game, test a walking summon, an airborne familiar and a quadruped. Check stream origins, visibility of all seal pieces, material reactions, independent break effects and cleanup on expiry. Runtime discovery and appearance have not yet been playtested.

# Bound summons

FluxBound-MO2.zip supersedes FluxBeasts-MO2.zip. Use the Arcane Conduit and SFSE profile described below. Enable FluxSummons.esm and give this package priority for both archives, the master, arc_summonactor.pex and MadScience.dll. Preserve local behaviours.json edits. Disable older Flux overlays. No shared base race or loose skeleton is replaced.

All temporary actors created by arc_summonactor receive the Starborn entry shader, Parallel Self while bound and Starborn departure before removal. The script waits for loaded 3D, restores the bond on streaming and stops effects on removal. These are references to Starfield.esm. Fallback summons also use the effect. The 31 companion bodies share three skeletons with seven attachment points each. Ordinary fallback templates lack the new sockets and keep their original effect positions.

MagicCore follows the torso, MagicHead the head or dome, MagicLeft and MagicRight the hands, forepaws or vents. MagicCast and ProjectileNode mark the release point. MagicGround follows the root. MagicNodes.json lists the joint and bind position for each attachment. Native effects use the core on expiry and decoy pulses, head on scans, hands on overdrive and casting point on transferred bolts. MagicGround and ProjectileNode are available to additional effects. No particle loop is added.

Build the Beasts baseline first. Compile the updated summon script with compile_magic.ps1 from the Starfield root. Run link_magic.py and magic_nodes.py to produce both Bound archives. The latter patches isolated skeleton copies after the regular body export. Keep the original game data and previous build inputs available. Link output excludes debug symbols.

Live verification remains pending. In a fresh profile check the winged familiar, stone golem and silver wolves during arrival, movement, cell transitions, death and dismissal. Check for hidden bodies or a shader left behind. Inspect the decoy, scanner, transferred bolt origin and alternating overdrive bursts. Verify the base FogWisp and Burrowback remain unchanged.

# Flux Beasts

FluxBeasts-MO2.zip supersedes FluxMoonwing-MO2.zip. Enable the companion master and give the package priority over earlier Flux packages in an isolated Arcane Conduit and SFSE profile. Keep the base Burrowback and FogWisp rig, graph and animation files. The archive includes a full MadScience DLL linked without debug symbols, shared behaviours and the summon script. Preserve custom settings before switching profiles.

Silver Wolf, Grizzly Bear and Ember Drake are modeled after the silverwolf, grizzlyBear and drake directional sheets in CustomRaceClassCreator/Paperdolls/Anim. The drake is wingless. All three use the Burrowback quadruped graph, with distinct weighted meshes, palettes, health and scale. Body proportions and scale are adaptations. No separate flight or custom gait clips are included. The preview is a Blender bind pose at common rig scale. The wolf pair still requires two free slots.

Run beast_bones.py in Blender, beasts.py in Python, beast_skin.py in Blender, beast_materials.py in Python and beast_preview.py in Blender with the existing FluxBases profile. Run routes.cmd, link_orders.py, stage.py, pack.py, verify_base.py and scenarios.py (use --combined on the last four), then refresh_port.py with the Moonwing baseline. The source archive overlays the checkout.

Live checks still needed include paw slip and ground clearance on slopes, scale and capsule fit, jaw tracking on bites, drake tail motion, wolf pack spacing and dismissal. Run companion and fallback scenarios in separate sessions. A disabled companion keeps the original three fallback templates.

# Moonwing Familiar and Call Wolves

FluxMoonwing-MO2.zip replaces FluxOrders-MO2.zip. Follow the profile instructions below. Keep a backup of any customized behaviours.json. The package contains the full shared MadScience DLL without debug symbols.

The SummoningSchool familiar allows cat, fairy and carbuncle variants. This adaptation is one hovering winged cat on the existing 34-joint Fog Wisp rig. Its wings use the vent motions. Check orientation, wing separation, paw clearance and summon dismissal in Starfield. The image is a Blender render.

The familiar lasts 60 seconds and reserves one bond per caster from gathering to expiry. A living, bound familiar within eight metres increases the Flux shot damage multiplier by 10% at cast time. This translates the original eight-tile Magic effect for the native shot system. It does not modify the player stat sheet or all magic schools. Compare identical bolt hits inside and outside the radius, after death, and with two different casters. Call Wolves requests two actors subject to free capacity. Wolves retain fallback bodies until their own meshes are ready.

Run wisps.py --familiar, wisp_skin.py in Blender with -- --familiar, wisp_materials.py --familiar and wisp_preview.py in Blender with -- --familiar. Run routes.cmd, link_orders.py, the four combined checks below and refresh_port.py. Keep FluxOrders-MO2.zip available for comparison. The archive checks all previous records and requires unchanged behaviours and Papyrus script bytes.

# Flux golem commands

FluxOrders-MO2.zip supersedes FluxDevices-MO2.zip. Keep the Arcane Conduit base and SFSE. This update changes the shared MadScience DLL only and includes the previous companion files. Use one update at a time in a separate MO2 profile.

Summon an iron, clay, stone or bone construct first. Without a placement marker the closest live construct you own within 24 metres receives the order. With a marker, the construct must also be within four metres of the marker. A missed order does not spawn an actor. Commands work with companion and fallback models and do not extend the summon lifetime.

* Golem Overdrive adds a six-point close-range pulse and speeds up spell payload delivery for six seconds. The AI controls the physical attacks.
* Reinforce Golem repairs six health per second for six seconds. This adapts the defensive effect as repair.
* Transfer Consciousness projects Flux bolts from one linked construct for eight seconds. Aim with the caster. Movement and camera remain with the player.
* Golem Self-Destruct retires one summon and hits hostiles within five metres for up to 45 damage, falling to zero at the edge.

Recasting refreshes timers. Check ownership, missed markers, both plugin configurations, simultaneous summons, expiry, recasts, full summon slots, and cleanup in Starfield. In particular check aiming from a lateral offset and native AI reactions.

Run routes.cmd, then link_orders.py against the existing MadScience build dependencies. It recompiles FluxRuntime and VmBridge locally and links without debug symbols. Run refresh_port.py with the previous device archive and the inputs below to compare the five unchanged files and produce both archives. The coverage report separates 40 summon routes from four commands.

# Flux Devices

FluxDevices-MO2.zip supersedes FluxWisps-MO2.zip. Follow the profile and priority instructions below. Keep the shared MadScience DLL (release relink without debug symbols) and its matching compiled script together.

Scanner Drone scans for up to four nearby hostiles per sweep. The owner's Flux bolts deal 15% more damage to scanned enemies. Holographic Decoy uses a fixed projected spacesuit and periodically tries to draw a hostile within 14 metres into combat. It receives no scripted follow orders. Check AI retaliation, target changes, expiration and cleanup in Starfield. Both spells fall back to the existing Fog Wisp when the companion is absent.

SummonCoverage.json lists 44 actor routes. Wolf, Bear, Familiar, Drake and the four golem commands still use fallback records. The companion includes 27 actors for 36 routes. Keep local IDs 0x874 and 0x877 synchronized with arc_summonactor.psc.

## Rebuilding the update

Overlay the source on the existing checkout with FluxPact-MO2.zip and FluxWisps-MO2.zip in their original build folders for regression checks. Generate the suit with projection.py, then run rig.py and actor.py in Blender with -- --decoy and bake.py in Python with --decoy. Run the wisp steps below for the scanner. Use -- --scanner on the Blender skin and preview steps and --scanner on the Python material step to limit the export. Run contact.py in Blender. Compile MadScience and run routes.cmd and link_invocations.py as below.

Compile Papyrus from the Starfield root using PowerShell.

```powershell
$w='Build/FluxConstruct'
New-Item -ItemType Directory -Force "$w/DroneScripts" | Out-Null
$out=(Resolve-Path "$w/DroneScripts").Path;$source=(Resolve-Path 'ArcaneConduit/Papyrus/Source').Path;$game=(Resolve-Path 'Data/Scripts/Source').Path;$inputDir=(New-Item -ItemType Directory -Force "$w/DroneSource").FullName;Copy-Item "$source/arc_summonactor.psc" $inputDir;& './Tools/Papyrus Compiler/PapyrusCompiler.exe' "$inputDir" -all "-import=$inputDir;$game\User;$game\Base;$game" "-output=$out" "-flags=$game\Base\Starfield_Papyrus_Flags.flg" -release -final -optimize
```

Run stage.py, pack.py, verify_base.py and scenarios.py each with --combined, then refresh_port.py without arguments. The previews show the authored meshes in Blender. Starfield lighting and NPC behavior still need live testing.

# Flux Wisps

FluxWisps-MO2.zip supersedes the Invocations and Refresh packages below. Install it as a single mod in an isolated MO2 profile running Arcane Conduit and SFSE. Keep the base mod's FogWisp skeleton, animations and graph available. Enable FluxSummons.esm and give this update priority over older copies of the master, both BA2s, MadScience.dll, behaviours.json and arc_summonactor.pex. Disable this update to roll back. Preserve any custom behaviour edits.

The top row of Wisps.png shows Fire, Storm and Shadow. The lower row shows Prismatic, Scout and Elite Scout. Fire pulses within 3.5 metres against up to three foes. Storm jumps to two additional nearby hostiles. Shadow exposes its marked enemy to 15% more Flux bolt damage. Prismatic cycles through those effects. Both scouts mark their current enemy and grant the owner's bolts the same hit tolerance as Spirit Guide. Elite marks refresh twice as often. Light Wisp retains its repair delivery. Concealment and area discovery remain incomplete.

Rebuild in this workspace using the writable FluxBases Blender profile. Run wisp_skin.py with --bones in Blender to capture the current bind points. Run wisps.py in Python, wisp_skin.py in Blender, wisp_materials.py in Python and wisp_preview.py in Blender. Compile the shared plugin, run routes.cmd and link_invocations.py, then run stage.py, pack.py, verify_base.py --combined, scenarios.py and refresh_port.py. The source archive overlays the existing development checkout.

Test all six spells with the companion enabled and disabled. Inspect hover height, orientation, clipping, target selection, expiration and owner isolation. The race deliberately follows Arc_Race_FogWisp. PluginForge flags five uncommon omissions also present on that source race (NAM4, WED0, WED1, QNAM and ZNAM). No substitute body attachment from a ground animal has been added.

# Flux Invocations

FluxInvocations-MO2.zip updates an existing Arcane Conduit and SFSE setup. Use one matching FluxSummons.esm and its two BA2s. The package includes the full shared MadScience.dll, behaviours.json and arc_summonactor.pex. Give it file priority over older copies in a separate MO2 profile. Preserve any local behaviour edits before enabling. The previous package can be restored by disabling this one.

Summon Elemental, Spirit Guide and Spirit Call select the Fire Elemental, Spirit Guide and Echo Spirit. Each uses the established ground movement bank. The flame crest is geometry. The original Fog Wisp remains the fallback. A bound Spirit Guide grants the owner's Flux bolts 20% more hit tolerance against the enemy it marks. Multiple guides do not compound the bonus.

Run invocations.py, then rig.py and actor.py in Blender and bake.py in Python for --fireelemental, --spiritguide and --echospirit. Build the MadScience target. Run link_invocations.py after compilation to create the isolated DLL without debugging symbols. Run routes.cmd, route.py, stage.py, pack.py, verify_base.py --combined, scenarios.py and refresh_port.py. Run contact.py and refresh_preview.py -- --invocations in Blender. The earlier refresh is included. Use the matching companion and fallback ModBot scenarios in separate fresh sessions and inspect actor_probe.json for model checks.

# Starfield summon refresh

FluxSummons-Refresh-MO2.zip is a three-file replacement for the FluxPact companion in an existing Arcane Conduit setup. Install as a separate MO2 mod with higher file priority than the old FluxSummons master and both BA2s. Keep the existing compatible SFSE plugin and summon script enabled. Disable the replacement to roll back. No native DLL is included.

The Skeleton Warrior incorporates the revised CRCC berserker colors, shoulder silhouette and hand articulation. The Crystal Skeleton shares the new finger geometry. The Ghoul and Lesser Demon use tapered forearms and hands aligned to their existing pivots. The Ghoul draws from the zombie and mummy, the Lesser Demon from the imp. These four use the existing skeleton and movement bank. The five edited actions per model are for Blender and GLB previews. They do not replace the 102 in-game animation slots.

Rebuild with skeletons.py and creatures.py. Run rig.py and actor.py in background Blender, then bake.py in Python, once per flag --skeleton, --crystal, --ghoul and --demon. Run contact.py and refresh_preview.py in Blender. Use stage.py, pack.py, pact_routes.py and refresh_port.py from Python in the established workspace. The last step requires the baseline Build/FluxTraversal/FluxPact-MO2.zip. The source archive is an overlay for that workspace.

Run refresh_fx.py separately after generating the CRCC backport. FluxFX-Refresh.zip is an authoring resource. Its new DDS strips need game effect records before they can play. Check body visibility, elbow bends, ground contact and dismissal in an isolated game profile.

# Flux summon actors

FluxSummons-Actors-Test.zip is an offline actor test package. It contains the small master and both BA2s. It includes the prior turret, stone, clay, iron and Treant records. It is a snapshot of the base build used here. Rebuild against newer shared work before combining releases. No DLL or scripts are bundled. The integrated distribution is Build/FluxSummons/FluxSummons-MO2.zip. It includes the full workspace MadScience.dll and arc_summonactor.pex. Test it in an isolated profile with Arcane Conduit and SFSE. Avoid mixing the master and archives from different builds.

| Spell | New NPC | Local ID | Base health | Existing fallback |
| --- | --- | --- | --- | --- |
| SummonDeathKnight | Arc_NPC_FluxDeathKnight | 81D | 540 | Bone Garden Reclaimer at 92% |
| AnimatedConstruct | Arc_NPC_FluxAnimatedConstruct | 81A | 490 | Magitech Mech Biped at 70% |
| RaiseSkeleton and SummonSkeleton | Arc_NPC_FluxSkeletonWarrior | 820 | 320 | Bone Garden Reclaimer at 68% |
| SkeletonWarrior | Arc_NPC_FluxSkeletonWarrior | 820 | 320 | Bone Garden Reclaimer at 68% |
| CrystalSkeleton | Arc_NPC_FluxCrystalSkeleton | 823 | 390 | Bone Garden Reclaimer at 68% |
| AnimateDead and RaiseGhoul | Arc_NPC_FluxGhoul | 826 | 350 | Bone Garden Reclaimer at 68% |
| SummonLesserDemon | Arc_NPC_FluxLesserDemon | 829 | 410 | Mycohydra Strider at 62% |
| CallBoneGolem | Arc_NPC_FluxBoneGolem | 82C | 560 | Bone Garden Reclaimer at 92% |
| BoneSpecterGolem | Arc_NPC_FluxBoneSpecterGolem | 82F | 470 | Bone Garden Reclaimer at 92% |

The Bone Golem uses full scale. Its curled horns, tusks and shoulder skulls follow the ancient golem silhouette with skeletal details. The 94% Bone Specter Golem uses the Spartoi reference. Its halo follows the head and the cyan highlights are painted into the atlas. Both use ground movement.

Animate Dead uses 85% scale, Raise Ghoul 90% and Summon Lesser Demon 78%. The zombie and mummy references informed the Ghoul. The Lesser Demon follows the imp sheet. Its wings follow the spine and the tail follows the pelvis. It moves on the ground.

Death Knight and Animated Construct use full scale. Raise Skeleton and Summon Skeleton use 85%, Skeleton Warrior uses 92% and Crystal Skeleton uses 90%. These values and health are provisional. All eight additions share the Stone Golem race, collision, motion bank and melee behavior. The buckler and crystals are cosmetic. The armor-death, mech-golem and skeleton-warrior sheets informed the silhouettes. The crystal growths are an original variation. The five Blender actions preview shared motion and are separate from the Starfield animation bank.

## Rebuild

Run in ArcaneConduit/assets/ArcaneConstructs inside the existing development tree. Use Blender 5.2 with Void SFG Bridge and the same BLENDER_USER_SCRIPTS as ArcaneSummons. Build the shared FluxSummons package first.

1. Run python construct.py, python deathknight.py, python skeletons.py and python creatures.py followed by python bone.py in separate processes.
2. Run Blender in background mode with -t 16 --factory-startup --python-exit-code 1 -P rig.py and then with -P actor.py. Run python bake.py. Repeat those three commands for each flag --knight, --skeleton, --crystal, --ghoul, --demon, --bone and --specter. Append -- followed by the flag for Blender. Pass the flag directly to bake.py.
3. Run python stage.py, python pack.py and python verify_base.py --combined. Only distribute the packed archives with their matching master. Overlay is intermediate and can contain obsolete files.
4. Compile and run ../ArcaneSummons/route_test.cpp with MSVC C++20. Build MadScience from the integrated header. Run python ../ArcaneSummons/package.py to verify the native markers, assemble the actors and produce both distribution ZIPs. Test all eleven spells with and without the companion. Confirm the native log, combat, walking, turning, dismissal and concurrent summons.
5. Render the knight with Blender -b -t 16 --factory-startup -P preview.py -- --knight --full-preview and run python gif.py --knight.

6. For the skeleton pair run Blender with -b -t 16 --factory-startup -P preview.py -- --skeleton --pair --full-preview and then python gif.py --skeleton --pair.

7. For the Ghoul and Lesser Demon pair use --ghoul --pair --full-preview with preview.py and --ghoul --pair with gif.py. Run contact.py in Blender to test the evaluated foot vertices in all five actions per model.
8. Regenerate summon_companion.json and summon_fallback.json using python scenarios.py after any INI reordering. Use ModBot only in a fresh test game with a matching plugin profile for each case. The tests check native dispatch and exact log matches. Review screenshots for model visibility and observe actual movement separately. A ticket only confirms a spawn request.

9. Render the golem pair using --bone --pair --full-preview with preview.py and --bone --pair with gif.py. Run scenarios.py after pack.py to generate the three tests from the matching plugin and INI. Run actor_probe.json in a fresh test session and pass the resulting result.json to check_probe.py. It validates the linked base, body visibility flags and bounds at both samples.
