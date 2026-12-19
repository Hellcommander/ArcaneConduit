# Creature conversion

Run from the Starfield root using the Python environment for d2_native. The converter uses the local AAMT DiabloII toolkit resolved by sfpaths, NumPy and Pillow. For compressed files it uses the installed BitKnit reader. Set D2R_BITKNIT or pass --bitknit with its directory if necessary.

```powershell
$enemy = '..\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\QuillRatDruid\hd\character\enemy'
$tool = 'ArcaneConduit\tools\d2_native\creature_glb.py'
python $tool "$enemy\qr_thornbear" --png Build\ArendethD2Native\png\d2_body_qr_thornbear_c.png
python $tool "$enemy\qr_spikecoat"
```

Use the HD character directory. The exporter follows the character JSON skeleton dependency, including shared rigs, and reads the rig owner's animation bank and state machine. It checks joints, skin weights, inverse bind matrices, triangle indices and animation curves. It supports single-mesh torsos with four influence slots. Missing normals are reconstructed from adjacent triangles.

The default albedo is decoded directly from the HD texture referenced by LOD0. Use --png only for a UV-matched authored override. No normal or ORM maps are embedded in the GLB. Source units and Y-up coordinates are retained. Animated shear is rejected. glTF interpolation may differ between keys.

From ArcaneConduit, run the following commands to rebuild the index and rigged intermediates. Omit the mod filter for a full batch. Run the export test after a full batch.

```powershell
python tools/import_arendeth_d2.py "..\..\Diablo II Resurrected\D2RMM Custom 2.0.2\mods" --index-only
python tools/d2_native/export_hd_rigs.py --mod DruidPoisonDisaster
python tools/test_d2_hd.py --exports
```

--out defaults to Build/Thornblight/Converted. Every LOD is an independent rigged GLB. The companion JSON records clip durations, mesh counts and the source state machine when present. Re-running replaces matching output names after all LODs pass readback checks. The state machine is reference data. Starfield requires a separate runtime animation integration. This tool does not install game files.

## Native Starfield conversion

Run these from the Starfield root. The directory form rebuilds GLB intermediates first. The short name alone uses the existing verified GLBs. Add --assemble to repeat native readback and assembly without Blender.

```powershell
$enemy = '..\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\QuillRatDruid\hd\character\enemy'
python ArcaneConduit\tools\d2_native\creature_sf.py "$enemy\qr_thornbear"
python ArcaneConduit\tools\d2_native\creature_sf.py "$enemy\qr_spikecoat"
```

Requires the workspace Blender bridge, SF animation IO, actor scaffolding tools, local Burrowback rig metadata and existing ArendethD2 base color PNGs, materials and DDS sets. Profiles specify forward orientation, head joint and size. Thornbear is 2.60 m long and Spikecoat is 1.25 m long. Root motion defaults are 1.2 m/s walking, 3.8 m/s running and 5.5 m/s charging where those clips exist.

Build/Thornblight/Native/<actor>/Data contains the native rig and skeleton NIF, collision, skinned body NIFs, external geometry, materials, DDS and source-named AF files. The unsuffixed body is LOD0. LOD1 through LOD4 are separate alternatives with their original topology. verified.json records alignment, dimensions, triangle and track counts. Automatic LOD selection, animation graph bindings, events and player transformation attachment require runtime integration. No plugin records or live Data files are modified by this build.
