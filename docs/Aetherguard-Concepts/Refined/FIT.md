# Aetherguard mesh fitting

Open Aetherguard-Fit.blend in Blender 5.2. The four armor objects carry the Aether Ore Fit Geometry Nodes modifier. The GLBs are neutral, baked mesh exports. Their source TRELLIS files are in the adjacent TRELLIS folder.

## Preview or fit a layer

1. In the Outliner, show the matching Player Limb member of the Player limb fitting targets collection. Its Compact and Heavy Spacesuit shape keys preview shrinking and expansion. Leave both at zero for the neutral fit.
2. For a specific player configuration, isolate the exterior geometry covered by each guard in a separate fit mesh. Use the bare hand or fitted glove and sleeve for the gauntlet. Use the shoe or the spacesuit boot and its lower cuff for the overshoe.
3. Align the fit mesh to the part's Rest Limb envelope in the same local axes and rest pose. Set that mesh as Player Limb on the armor modifier. The armor updates as the target bounds change.
4. Increase Clearance to allow room perpendicular to the long axis. Fit blends the entire resize. Detail Retention preserves the local depth of bevels, rune inlays, and surface relief while allowing the ore shell itself to resize.

The modifier measures the target's exterior bounds in armor-local coordinates. It maps the rest envelope to those bounds and limits each axis to 62–165% of rest size. It preserves the UV layout and uses a stored local detail field. The fit does not resolve individual contact points, so verify knuckle, cuff, heel, and ankle clearance with each target and pose before exporting. The bundled spacesuit target is a sizing proxy. A specific game suit requires its own aligned targets and a clipping pass.

The build script verifies shrink, expansion, transverse clearance, unchanged UVs, and fallback to the neutral shape when the target is removed. It rebuilds the blend and four neutral GLBs from the adjacent TRELLIS sources. These are Blender authoring assets. Live resizing in Starfield still needs a game-side implementation.

## Modded bodies and named sliders

Use the modded body or its fitted outfit as Player Limb. Keep the hand, wrist, and forearm or the boot and ankle in the fit mesh. Remove unrelated geometry from the fitting copy. The node group reads the evaluated mesh, so fitting reacts in Blender as the body shape or outfit changes. For a spacesuit, use its visible outer sleeve or boot after the body fit has been applied.

To bake slider compatibility, give that fitting copy undriven relative Blender shape keys. Select the matching armor in Object Mode, open bake_aetherguard_sliders.py in Blender's Text Editor, and run it. The script creates a separate armor object with the same names for sliders that affect its fit. It skips unchanged fits, restores the source slider settings, and warns when a mixed or reverse slider result diverges from the live fit. An armor patch can use a different source topology, since the fitting measurement uses the target's exterior bounds.

For a command-line export, open the blend containing the assigned body or outfit target and run Blender with `--background path-to-fit.blend --python bake_aetherguard_sliders.py -- --part "Right Glove" --output path-to-guard.glb`. To transfer selected keys only, repeat `--slider "Slider Name"` for each one. The GLB contains named morph targets for use in the game-specific conversion pipeline.

Validation used independently assigned test-body meshes on all four guards. Width and length sliders transferred, a torso-only slider was skipped, a mixed shrink/stretch sample matched the live fit, and the GLB retained the two target names. Binding those morphs to a specific Starfield body mod's in-game sliders still requires a compatibility mapping and a game-side consumer.
