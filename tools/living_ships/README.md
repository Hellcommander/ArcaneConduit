# Living ships | interchange packages

Open task 2's scSpaceShark.blend in Blender with cruise_swim active. Choose the other seven clips in the Action Editor. The rig and support meshes share hull-local coordinates. Keep the original SFMAG GLBs as the geometry source.

## Contents

1. Space Shark rig, socket map, fitted supports, two views, source, validation summary and optional encounter candidates.
2. Animated copy of the Shark, editable Blender file and measured motion report. Use one copy of the Shark per scene.
3. Dragon head, segment and tail. Add the translations in dragon_offsets_game_m.json to align the joint anchors in rest pose. Inspect seams and the original nose-up tail orientation before export.
4. Other head hulls, including Research and Sentinel.
5. Other modules and drones.

Task 1 has manual Shark landmarks. Tasks 3–5 are generated rig drafts. The same tool fits each source to its NIF, builds the species chains, then computes skin weights and interior markers. The GLBs use Y up. Skeleton maps and module offsets use game metres with +Y forward. Each visual socket is a child node with a P- connect point in extras. Create native connect points during NIF export. The skeletal nodes use translation-only rest transforms, so use the JSON tails for exact bone display lengths.

## Placement and verification

The survey height is a reference plane. A 10 cm ray grid samples the actual render mesh. Level socket heights include separate support pads. Keep the pads static with the core and provide collision and final organic materials during integration. Validate headroom against final furniture, slopes, pathfinding, door openings and collision in game. The hatch represents the interior arrival point. The ramp and port are proposed anchors. No exterior kitten passenger marker was added. Manta and Manta Scout need decks before pilot or arrival markers can be placed.

The Blender check samples 17 times per Shark clip and compares the rest dimensions to the NIF imported with Void SFG Bridge. The report gives peak displacement and maximum core movement in metres. This does not prove that a ship static evaluates skinning in Starfield. Test rigid and skinned children on a single loaded Shark before committing to fleet art or native exports. Preserve the ship records and static interior. Use rigid segments if the ship cannot evaluate skinning.

## Optional encounters

The task 1 encounter map is authoring input for a separate optional Venworks integration. Verify the manager trigger, link direction, location, navmesh and actor group in a test interior before activation. The Scene A minion slot is only a proposed actor position. Configure a non-hostile rescue group explicitly. Never spawn on each home-ship load. Use a persistent encounter state and skip owned ships. Keep the pilot, crew and kitten out of encounter cleanup. DSE is unnecessary for rig playback. OSF Animation could coordinate actors for boarding separately.

## Rebuild

Place the Python files together under ArcaneConduit/tools/living_ships in the Starfield checkout with sfpaths configured. Use Python with NumPy, SciPy, trimesh and Pillow. Run the following in order from that directory.

    python living_rig.py scSpaceShark scBiometalDragon scBiometalDragonSegment scBiometalDragonTail
    python batch.py
    blender -b --factory-startup --addons void_sfg_bridge --python-exit-code 1 --python blender_check.py
    python package.py

Use the Blender executable registered in sfpaths if it is absent from PATH. All generated output stays under output/. The scripts never install plugins, write game archives or modify the original models.
