# Flux Motion

Install FluxMotion-v7-MO2.zip as a separate loose-file mod in MO2 with higher asset priority than the existing FluxSummons installation. Keep FluxSummons.esm enabled. This is an override for the checked unmanaged installation or FluxFliers, with no plugin or DLL. Disable this entry to revert. The tested profile allows loose assets. No game session has verified the result yet.

The package replaces the shared FluxStoneGolem animation set as a unit because the older installed event files and offset table differ from Fliers. Of 102 slots, 52 use newly authored poses. The other 50 retain Fliers data. All 102 event files and the matching animation offsets are from Fliers. Combat impact phases use the existing hit or fire frames. Distances, heading curves and frame counts are preserved relative to Fliers. The same animation changes affect other humanoids using this rig. The five visual overrides are Clay Golem, Iron Golem, Stone Golem, Skeleton Warrior and Crystal Skeleton. Animals, wisps and turret rigs are outside this pass.

## Revision 7

Stone, Clay and Iron have smaller fists with curled, tapered fingers and a thumb crossing the index and middle fingers. Each fist moves as one piece on the existing hand joint. Wrist rotation changes apply to all users of the shared rig. Finger curl stays fixed, including at rest.

Run wrist_check.py in Blender after sampling the ten motions. It checks hand and forearm surface contact on both sides of all five models. Run fist_preview.py in Blender to render Clay close-ups. The optional v6backup folder under Build/FluxMotion holds the older animated Clay file and sampled attack for comparison. Keep the supplied Hands.png if rebuilding without the previous release.

## Revision 6

Replace earlier FluxMotion entries with this version. Clay and Iron now have exposed elbow and knee pivots, narrow cuffs and tapered armor. Shoulder travel, arm swing and punch flexion change across the shared biped rig. The existing hit event, travel distance, skin joints and foot pivots are retained. The included Grip movie shows the updated walk and punch from the striking side. Use the model-specific Motion Blender files to inspect all ten actions. The animated Stone file now uses the same model naming convention.

## Revision 5

Use this package in place of the earlier FluxMotion versions. Iron and Clay have separate head, torso and limb sculpts, 2048-pixel colour, normal and roughness maps, and the same hand and foot pivots as Stone. They use the same ten editable motions in their Blender files. Stone and both skeletons retain the previous runtime assets. The game rig, controller and materials are unchanged.

For these two variants run kiln.py and kiln_maps.py after generating the Stone Golem and sampled clips. Run Blender with stone_export.py -- --kiln, then motion_library.py -- --model FluxClayGolem and motion_library.py -- --model FluxIronGolem. Run kiln_preview.py once for stills and again with -- --movie for the action comparison. Then run kiln_check.py, motion_skin_check.py, toe_check.py and motion_release.py. With the v6 MO2 ZIP available, run kiln_check.py --release to verify changed entries are restricted to the three golem bodies, their geometry and the motion files. The optional Blender physics editor is not needed to export these render meshes. The installed collision remains in use.

## Revision 4

Each foot has three splayed basalt toes with hooked stone tips. The central tip sits 0.55 m forward of the bind origin and acts as the pivot for toe-off. The foot rotates as a unit. Forward and backward walks have two frames of double support for the shorter feet on the shared rig. During faster gaits, the lighter skeletons have brief airborne phases. No character controller, collision, gameplay speed or traction settings were changed.

Run stone_preview.py again in Blender with -- --feet for the close-up. Run python -B toe_check.py before packaging to check clearance on the Stone Golem and both skeletons. The gait report measures drift at the central claw, with root translation compensated.

## Revision 3

The regular strike and mirrored swipe now pull back on the rear leg and drive the hips ahead of the shoulder. Frame 15 remains the impact for meleeattack_claw01. The Stone Golem has new thigh and shin profiles, broad heel and toe plates, and closed stone hands with separate knuckle forms. Fingers move with the hand bone. No new joints or collision shapes are required. Use this version in place of earlier FluxMotion overrides.

## Rebuild in the Starfield project

Extract the source overlay at the project root alongside the existing ArcaneConduit and SFMAG tools. Start in ArcaneConduit/assets/ArcaneSummons. Use Python with numpy, scipy, trimesh and Pillow and the configured project Blender with Starfield exporters. The BLENDER environment variable overrides the executable for the sampler.

1. Run python -B motion_pack.py with the path to FluxFliers-MO2.zip as its argument. The script decodes the rig, uses Blender for pose generation, writes the AF clips and checks decoded transforms.
2. Run python -B stone.py and python -B stone_maps.py. Run Blender in background with --factory-startup -t 16 --python-exit-code 1 -P stone_export.py then again with stone_preview.py. Append -- --movie to a second preview invocation for the 92-frame motion preview. The preview uses decoded AF data with root translation removed.
3. The skeleton models are from the concurrent Ossuary project. Keep the original Build/FluxOssuary mesh exports and textures, or regenerate with its maps.py and Blender export.py using the identical FluxStoneGolem skeleton.rig. Run python -B motion_skin_check.py for all three skins.
4. Run python -B elbow_check.py to measure flexion from the exported poses. Run python -B punch_check.py to check contact and wrist travel. Use Blender with motion_library.py to generate FluxMotion-v4.blend. The ten in-place actions use quaternion rotations sampled at 30 fps.
5. Run python -B motion_release.py to verify and package. Source comparison and archived notes are included for provenance. The comparison records the state during editing and uses the most recently downloaded copy per relative path. The source ZIP is a project overlay, not a standalone build environment.

## In-game checks

Compare walk to jog transitions, turns, contact sounds, combat impact timing, head movement and bracing on uneven terrain. Check both skeletons and the golem at close range and at distance. Mesh edge checks detect stretching but cannot rule out intersecting plates or gaps. Stance drift measures consecutive planted samples in a root-compensated reference frame at 30 Hz, not game physics.

