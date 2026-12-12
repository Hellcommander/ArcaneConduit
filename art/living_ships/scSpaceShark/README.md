# Space Shark • Task 1 review and Task 1b

Open scSpaceShark.blend at frame 0. Play through frame 12 for the pod opening. The Action Editor contains ten actions at 30 fps. Adjust the playback range for longer actions using the frame counts in review_motion.json. Enable overlays to inspect the rig.

scSpaceShark_clips.glb carries the complete animated Shark. scSpaceShark_rigged.glb is its rest version. Use one of these per scene. Both include the nine pads as one skinned mesh. The source hull retains 87,052 vertices. Core_04 owns the pads, pod cradle, cushion, pod sockets and docking patch. Each of the six membrane segments has its own hinge and contracts while opening to clear the dorsal ridges.

KittenTether.glb is a separate four-metre cable in the local forward direction. Attach Tether_00 to Kitten_Tether_Anchor. The hook and spring gate follow Tether_23. Mount_TetherClip is the proposed receiving point on Clothing_Back. The kitten rig is unchanged. Runtime deployment, reeling, collision, occupancy glow changes and harness attachment require game-side integration.

Rebuild from the original task 2 Blender file in the project checkout. Put the source scripts under ArcaneConduit/tools/living_ships, run shark_maps.py with system Python, then run Blender in background mode on the original task 2 file with shark_review.py. Run shark_test.py in Blender on the revised task 1 file and shark_package.py with system Python. Use the configured project Blender executable. Keep the original task 2 file as the input for this revision.

