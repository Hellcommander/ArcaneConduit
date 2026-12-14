# Orrery Conduit

Edit Orrery.glb and one IrisN.glb in Blender. The five irises occupy the same space. Export them individually with their existing names. Assembly.png and Sightline.png are workbench views of the six-sided variant with closed vents. The camera in the second image is an approximation.

## Rebuild

From ArcaneConduit/tools in the Starfield workspace, run the following commands with NumPy, SciPy, trimesh, Pillow and the configured DirectXTex texconv.

    python conduit_weapon.py cut
    python conduit_weapon.py export
    python conduit_weapon.py check
    python conduit_weapon.py files

Cut checks the master scenes. Export reads them directly and stages the mesh files, NIFs, two materials, atlas maps and rebuilt Main archive. Files prints the paths for the selective installer. Keep the mod's existing base, collision meshes, rig, parts and sight records. Rebuild the native controller from SFCoreFixes/plugins/ArcaneConduit/src/ConduitVisuals.cpp with xmake build MadScience after changing animations.

Use conduit_orrery.py --sculpt NEW_DIRECTORY only to regenerate the initial procedural design into a separate directory. This leaves manual edits to the masters intact. The legacy-art switch on conduit_weapon.py deliberately selects the earlier TRELLIS path.

## Heavy classification and animation

After rebuilding the base WEAP record run `python conduit_weapon.py identity --stage` from ArcaneConduit/tools. This keeps ma_Arc_Conduit and assigns the heavy skill and display categories. The sound switch still points to the donor audio. The casting resource remains fuse cells and essence.

The native controller plays a 0.72 second equip sequence and a 0.48 second cast recovery on the existing mesh pivots. The body fans the eight blades in staggered pairs and turns the two rings in opposition. The view model synchronizes the blades and uses 38% of the extra stroke to keep sights clear. Preserve both ring pivots on the core axis and the tangent hinges. The animation layer leaves the actor skeleton and hand grips to the game.

## Authoring

Keep object names as slot__label__finish. The finish index selects graphite, steel, brass, ceramic, blue, purple, orange or white in that order. Colors in Blender are previews. The exporter bakes the face UVs and generates the surface and emission materials. Model the assembled scene in metres. Blender forward is +Y and up is +Z. Preserve node names and update PIVOTS in the exporter if moving hinges or spin axes. The template NIFs supply attachment and shader structures.

The original bones.json and both FLP files document the rig and absorption profiles. The exporter checks the FLP names and binds local artwork at the new pivots. The runtime uses its own matching profiles. Keep both synchronized when adding nodes. The main rail, sights and slot roots stay rigid. Five rods rotate and slide, the rings react to magnitude, and the lens contracts. Side vents respond to discharge. Iris Ports require Arc_OMOD_Barrel_IrisPorts. The optional whole-player tint is independent of these motions.

## Iris selection

| Sides | Schools |
| --- | --- |
| 3 | Pyrolysis, Entropy, Kinetics, Tactics |
| 4 | Bindings, Synthetics, Clockwork, Osmotics and fallback |
| 5 | Abyssal, Phasics, Gravitics, Vitalics |
| 6 | Cryonics, Hydromancy, Atmospherics, Celestial |
| 8 | Voltaics, Illumination, Photonics, Runics |

School selection uses the root branch and the existing bSchoolTint switch. The eight outer vanes have independent tangential pivots. Check both sight types in game at idle, with a charged spell, during lockout and after changing schools. Static bounds checks cannot reproduce camera bob or a particular animation pack.
