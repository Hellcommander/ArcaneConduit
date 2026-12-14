# Aster Conduit

This alternate assembly uses the raised Conduit sights and the existing casting controller. The original painted v3 model remains in ConduitOrrery.

## Rebuild from the game directory

    python ArcaneConduit/tools/conduit_aster.py export
    python ArcaneConduit/tools/conduit_aster.py check
    python ArcaneConduit/assets/ConduitAster/preview.py
    python ArcaneConduit/assets/ConduitAster/preview.py --motion

The Aster exporter stages the art in Build/ConduitAster/Data, using the installed Main archive as its base. Use the Aster command for future art edits. The generic conduit_weapon.py export still builds the previous skin. Rebuild MadScience with xmake in SFCoreFixes after changing ConduitVisuals.cpp. The DLL in a previously staged Aster folder is a snapshot. Refresh it from Build/Data/SFSE/Plugins before installing the complete folder.

## Source

Aster.png is the image reference. model.glb is the textured TRELLIS.2 output, seed 8129, resolution 512, 12 steps, 2048 texture, mesh simplification 60. Body.glb contains the swept crescent chassis, raised dial, rib cage, rings, faceted petals, bezel edges and crystal focus with Body_color.png and Body_rough.png and the pivot table Body.json. Bloom.glb holds the matching tip emitters, light strands and inner glow. Both masters share the same petal nodes. Braces.glb carries the sight bridges. Keep the named groups and glTF Y-up convention.

The explicit fit command runs sculpt.py using hand-authored cross-sections, curves, and the color atlas from Aster.png. This regenerates the meshes and texture atlas. The raw-fit option reproduces the old TRELLIS approximation. The bloom command rebuilds the emitters and braces and updates the pivot table. Both overwrite hand edits. Use export for normal work. Keep the shared templates, school irises and material definitions from ConduitOrrery.

Run preview.py from a Visual Studio developer shell for the UV-textured preview. It compiles raster.cpp in the temporary folder. Without cl it falls back to flat triangle colors. Aster-poses.png shows the closed and fully open assemblies.

## Motion

The upper notch sits between two petals. The eight hinges open during the first 60% of charge. Each strand scales from its own fully open tip to the focus at 86%, then the core grows to full size. The focus is at (0, 785, 60) mm in assembly space. Full hinge travel is 1.6 rad: AsterMotion::kPetalTravel in SFCoreFixes and conduit_orrery.ASTER_TRAVEL here must match (conduit_aster.py export/check asserts it). The bloom command places each strand tip at its petal's rest tip turned through that travel; rerun bloom and preview.py after changing it. The runtime only selects this sequence on a mesh with Conduit_FluxCore. Quick releases play a compressed visual sequence without delaying gameplay. The spin and charge curves live in SFCoreFixes/plugins/ArcaneConduit/src/AsterMotion.h. ConduitVisuals.cpp rotates each hinge and strand about the common barrel axis. The exporter checks clearance at every spin angle. Keep the 16 mm hinge radius when editing the petals. Run tests/AsterMotion.cpp with C++20 and tests/ConduitCasting.py from a Visual Studio developer shell for the native regressions.

Placement holds the bud partly open. Channel casts sustain the assembled focus while held. Ward and cloak effects keep a guard or rippling petal pattern. Self casts draw the focus back through the chamber. Dual casting alternates the two petal banks.

Reload cancels a pending pull or marker and suppresses held attack input until release. Cancellation refunds the pending Arcane Essence cost once, including the reserved partner cost for a composite. Already applied spell effects and their costs remain in place.

The left and right dial pivots and six spark pivots live in Body.glb and Body.json. Keep the sparks in the barrel group with the axis at local X and Z zero. The five cage sectors share one rotation. The collar spins in the opposite direction. Each focusing ring can approach its partner by 7 mm, leaving at least 25 mm between pivot planes. Self and cloak casts reverse the spark flow.

Flame Lance, Dragon Breath, Vine Orb and Electric Charge report their player charge every frame before the visual update. The first frame without a report finishes the bloom unless canceled. Run preview.py --motion in an MSVC developer shell with the adjacent SFCoreFixes checkout to sample AsterMotion.h via sample.cpp. Without MSVC the preview uses an approximate petal animation.

The preview is a mesh visualization without the game's lighting, transparency or camera effects.

## Summoning

Run python ArcaneConduit/assets/ConduitAster/preview.py --motion --summons in an MSVC developer shell to render Summons.gif. The clip plays at 0.56x speed for comparison. It samples the placement pose and confirmed cast, without world effects.

Creature casts open in sequence. Elin spirits assemble for 0.32 to 0.50 seconds, then idle around the confirmed marker for 1.25 seconds before following. They can engage during that interval. When arc_summonactor.pex and the native Command binding are installed, 44 Elin placements request actors using eight existing Starfield bodies. The wolf uses Thornquill Rat and the bear uses Burrowback. A failed binding or full eight-actor pool falls back to a spirit. The script and DLL must ship together. Native creature modules retain their own movement and lifetime.

Turret casts open in opposed pairs. Elin Deploy Turret uses an anchored Device slot. Existing hardpoints keep their mobility rules. The installer needs the updated MadScience.dll even when the mesh has already been exported.

## Hand-shaped crystal loom

The four compass points, eight articulated marquises and their gold calyces, central star, cubic cage arches, narrowed ribs, pendant and rounded capacitor profiles are authored in sculpt.py. Keep Aster.png for the texture atlas and model.glb for the optional raw-fit path. Run the following from the game folder after changing contours.

    python ArcaneConduit/tools/conduit_aster.py fit
    python ArcaneConduit/tools/conduit_aster.py export
    python ArcaneConduit/tools/conduit_aster.py check

Use export without fit for direct GLB edits. Fit regenerates the editable meshes. Run preview.py in an MSVC developer shell for the textured views. At rest the eight crystal blades form a closed bud: they curve in from the 16 mm hinge ring (widest 26.5 mm) and meet 60 mm ahead of the hinge, each spanning 28% more than its eighth so neighbours overlap; odd blades sit 1.3 mm further out. Full travel lays them out into the open flower (about 150 mm across). The petal sweep is at the sight limit: 8.8 mm below the notch, 1.8 mm under the check's bound, so the blades cannot grow longer. Body.json petal_tips records each blade's rest tip for the bloom command. Aster-bud-flower.png shows both poses with in-game tier opacities.

## Volume review

Run preview.py --orbit to generate Volume.gif and preview.py --depth for Depth.png. Depth-before.png records the previous side-projection version under the same light. The camera moves while the open bloom holds still. The CPU renderer shades the atlas using the face normals and omits game transparency and postprocessing.

The rear body is built from the enamel, vessel and section routines in sculpt.py. Each enamel station sets longitudinal position, elevation, transverse radius and radius in the bend in millimetres. The two chambers use separate optical shells and internal conductors. The central bearing is a drum turned about the lateral axis. Body.json retains the legacy source tag for compatibility with the bloom exporter.

## Aim glyphs

The Aster optic replaces the old iron sights and bridge. Its two low prism mounts, open blue arcs and broken white diamond are authored by braces() in conduit_aster.py. Use the bloom command to rebuild Braces.glb and Bloom.glb. The exporter keeps both glyph meshes hidden at rest. Ship MadScience.dll with the new sight asset. ConduitVisuals.cpp projects the camera forward axis onto both glyph planes in the iron sights camera state and restores the hidden flags on unequip.

Run preview.py --aim from an MSVC developer shell for Sightline.png. Left is closed and right is open. This is a magnified geometry check at a nominal viewpoint. Confirm placement, brightness and the camera transition in Starfield.

## Character hand alignment

Edit aether_grip() in sculpt.py. Run the fit, export and check commands in tools/conduit_aster.py after changing the grip. Body.json carries hand_y (-0.228 m) into the exporter. Apply this translation once under WEAPON to the chassis, part sockets and projectile marker. Keep the individual part meshes and bloom pivots in their local frames.

Run grip_compare.py to compare side silhouettes in the WEAPON frame against Big Bang and Orion from the local game archives. Use preview.py --grip for the detail view and preview.py --aim for both bloom states. These static projections cannot establish animated glove contact or first-person camera placement.

## Glass levels

Every surface is one of the conduit_orrery TIER_OPACITY levels: solid (gold trim, pins, grip, trigger), enamel 94% frosted (the navy shell, leaves, drum housing and navy rails; Aster only), smoked 65% frosted (upper lattice), crystal 72% (petals, painted deep blue to cyan from the blue swatch; capacitor, pendant), glass 55% (chambers and blue inlays), energy 75% emissive. By area the body is about 35% solid. sculpt.py picks the level from the paint: leaf and rail paint 1 is enamel, leaf paint 2 is glass, paint 0 stays solid.
