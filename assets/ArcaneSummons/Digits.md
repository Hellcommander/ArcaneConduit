# Flux Motion v9

This optional loose asset override targets the integrated FluxSummons build with the v7 bodies, clips, materials and event tables. Keep the base installation enabled. Give the override higher asset priority than older FluxMotion assets in MO2. Keep the skeleton pair, 102 clips and five skinned bodies together. Disable the entire override to roll back. Other summons sharing this skeleton rely on its original 20 bones. Each updated body adds two joints per digit with a coupled curl for the last two phalanges. No gameplay or collision changes are included. In-game validation is pending.

## Rebuild in the local Starfield toolkit

Use the original integrated Data archive as input. The source package includes the closed-grip geometry and packed Blender projects. Preserve the paths under the game root. Run Python scripts from ArcaneConduit/assets/ArcaneSummons. Use Blender in background mode with the FluxBases add-ons and the listed arguments after a double dash.

1. Run digits.py with Python. This adds the joints, generates the weights and converts and verifies all 102 animations against the installed archive.
2. Run stone_export.py in Blender twice with --digits --stone and --digits --kiln.
3. Run motion_library.py in Blender with --digits --model NAME for FluxStoneGolem, FluxClayGolem and FluxIronGolem. Each animated project includes ten actions.
4. Run wrist_check.py with --digits in Blender and redirect output to Build/FluxMotion/Digits/wrist.log as UTF-8. Run digit_preview.py once without arguments and again with --movie.
5. Run digit_release.py with Python. The close-up movie is slowed to half speed. The game clips retain original timing.

Test a walk, idle, strike and cast on each golem and verify mounts, hit reactions and effects on other shared-rig summons before releasing.

## Skeleton Warrior and Crystal Skeleton

Version 9 replaces v8. Only the two new body files and their external meshes are added to the runtime override. The Ossuary hand pieces use rigid weights. The last two segments on each long finger share a joint.

After the golem steps run marrow.py with Python. Run stone_export.py in Blender with --digits --ossuary. Run motion_library.py with --digits --model for FluxSkeletonWarrior and FluxCrystalSkeleton. Run digit_preview.py with --ossuary and again with --ossuary --movie. Run wrist_check.py with --digits --ossuary and marrow_check.py without arguments in Blender. Save their UTF-8 outputs under Build/FluxMotion/Digits as wrist9.log and joints.log respectively. Finally run digit_release.py --ossuary with Python. A local v8 MO2 archive enables a byte comparison of all carried-forward assets.
