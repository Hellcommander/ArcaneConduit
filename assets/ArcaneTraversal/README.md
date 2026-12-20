# Flux summon movement test

Use FluxTraversal-MO2.zip as a replacement for the FluxSummons-MO2.zip snapshot in a test profile. Keep the main Arcane Conduit mod and SFSE enabled. Enable FluxSummons.esm. This includes the source package's full MadScience.dll, so avoid combining it with another DLL build. No live files are installed by these scripts.

From the Starfield root, run python -B ArcaneConduit/assets/ArcaneTraversal/build.py followed by python -B ArcaneConduit/assets/ArcaneTraversal/verify.py. The input is Build/FluxSummons/FluxSummons-MO2.zip. Rebuild after changing that package. These scripts require the local animation converter, the ArcaneConduit and SFMAG tools, NumPy, SciPy and Starfield - Animations.ba2. No preview render is needed.

The shared FluxStoneGolem graph uses QuadrupedC slots. The generator reads base-game root and event tracks and solves the biped's joints at 30 fps. Jump, dodge, evade, turn, departure and start/stop slots use the reference durations. Travel distance for these transitions is scaled to 48 percent for the shorter stride. Standard biped loops have two footfalls per cycle and retain custom cadence. The comparison file reports frame counts, distances in metres and final yaw. The separate verification checks the packed files and compares boundary poses with root travel excluded.

Test a Treant and a Skeleton Warrior on flat ground, then across a low obstacle. Observe initial direction, left/right turns, standing stops, takeoff, landing, lateral dodge and return to running. The decoded transforms do not prove how the live controller handles the model's facing or navigation. Also observe whether the hand reaches the target at the hit event, especially on heavy attacks and fast pivots. Confirm the actor settles back to idle without sliding. Check stagger, knockdown and recovery separately. Ragdoll handoff and terrain contact require a game test.


## Full animation pass

This version covers all 102 existing graph slots. The 42 locomotion slots are joined by 60 actions in actions.py. The 17 melee and three ranged actions use the original QuadrupedC event frames. The upper body winds up through the pre-hit event, reaches through the hit or cast event, and settles during recovery. Slots named for quadruped anatomy use corresponding biped gestures. The new body poses are shared by actors using this skeleton. A slot does not by itself enable a new combat ability.

The four standard loops use custom timings. For the other 98 slots, verification compares the packaged AFX and frame counts directly with Starfield - Animations.ba2. The 29 animation offset records retain the original graph keys. Checks compare the attack markers in those records with the sidecar events. Recovery checks exclude root travel. Clips with ragdoll events use the original handoff frame, so their terminal pose depends on the engine.

The source ZIP contains the animation generator and verification code, plus the comparison data. Extract into the Starfield root alongside the original FluxSummons build and local tooling. Run verify.py after build.py to regenerate the source package. The MO2 test package is a complete snapshot and does not automatically include later changes from another build.

## Skinned mesh checks and preview

The skeleton NIF has a half turn on its top node that is absent from the converter rig. The generator solves the weighted joints under that orientation and leaves controller travel in graph coordinates. The audit checks the inverse bind transforms in all twelve body NIFs and reads each skin's actual rigid vertex assignments. A combined convex hull for each joint preserves its lowest point at every sampled pose. The report lists signed clearance relative to a flat floor in millimetres, before per-spell scaling. The sole gap is the largest height of the lower foot and can be positive during airborne movement. The stance slip column applies only to walk, reverse, jog and run cycles.

After build.py and verify.py, run contact.py from this directory with the same Python interpreter. It reads the test ZIP and produces contact.csv and skin-poses.json. The preview uses these decoded matrices on the original Treant and Bone Golem meshes. The camera follows the controller, so translation across the floor is omitted. It shows a walk, run, normal claw action and power claw action, sampled every three frames. It is a Blender preview with studio lighting, not a game capture.

From the Starfield root, set $blender to the guarded Blender executable and run these commands.

```powershell
$d='ArcaneConduit/assets/ArcaneTraversal'
$env:BLENDER_RENDER_GUARD_THREADS='12'
& $blender -b -t 12 --factory-startup --disable-autoexec --python-exit-code 1 -P "$d/preview.py"
python -B "$d/movie.py"
```

The preview depends on ArcaneSummons/Treant.blend and ArcaneConstructs/BoneGolem.blend in the adjacent project directories. movie.py packages the animation source with the measured contact data and decoded preview poses.

## Installed-build update and live test

FluxTraversal-Update.zip contains only FluxSummons.esm, its Main BA2 and its Textures BA2. Keep those three files together. The update assumes the installed MadScience and summon script already support the twelve NPCs. Build it with update.py, which checks the installed NPC numbers, archive members and native NPC names and also generates motion_probe.json. The larger MO2 ZIP still includes a snapshot DLL and script.

The fresh-session motion probe places the twelve NPCs in QASmoke and samples the fifteen weighted joint rotations four times per actor. It checks visible geometry, distinct stable references, rotations, scales and local motion. It does not exercise spell dispatch or prove every attack plays in game. A report of insufficient movement requires inspecting that actor for idle holds or simulation pauses.

Run test_motion.py for the offline checker controls. Run check_motion.py with a ModBot result.json to check a live result. The optional playtest.py --run harness needs the game slot, paths for the three Data files and ModBot.ini, an enabled FluxSummons.esm in MO2, the current ModBot plugin and psutil. It creates a timestamped rollback folder under Build/FluxTraversal/runs, runs a fresh session without loading a save, and verifies the originals on exit. It will not attach to an existing game. If an external change occurs or the game remains open, check the backup and the actual files before restoring anything.
