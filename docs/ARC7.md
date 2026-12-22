# ARC-7 sling pistol

In Build a custom Conduit, choose ARC-7 sling pistol. Build two pistols and give them distinct names. Equip one normally and select the other under Dual Wield. Build a layout in the spell grid, then choose Save current grid on the right hand. Change the grid and save it to the left hand. Load for editing recalls the saved layout. Unassigned pistols follow the shared grid.

At a weapons workbench, look for Eon pistol mods. ARC-7 keeps the Conduit receiver and rune slots. The dynamic weapon gains the Eon association and gun slots at craft time and on late save restore. The original Eon and standard Conduit are unchanged. Physical fit of individual attachments and their effects on spell shots still need game testing.

The ARC-7 has a procedural weapon animation in both views. On equip the forks open and wind the filaments over 280 ms. A successful cast releases the crystal, spreads the forks and drives the piston back. The next crystal forms as the drum indexes, then the cords pull it into position by 275 ms. The left and right drums rotate in opposite directions. Shot timing and gravity are independent of this visual cycle.

### Hand and arm animation

The native DualWield camera pass applies the ARC-7 poses after the pistol graph and hand mirroring. In single wield the free hand follows the grip when already within 35 cm of the firing wrist. In dual wield each sling has its own wrist cant, elbow, trigger squeeze and recoil. First person uses 70% of the third-person travel. Aiming down sights reduces travel further. The solver uses the character's animated arm lengths. Native magazine reloads and holstering return control to the game.

Requires the DualWield native camera hook and ConduitVisuals bFormHandPoses (default on). For verification draw one ARC-7 in both views, charge and release, then equip a second, alternate shots and aim. Check the [ARC-7] arms applied entries, palm contact, elbow clearance and the return to a normal weapon. The log confirms the solver ran. Visual fit still needs in-game inspection.

Each newly built ARC-7 requires two Caelumite in addition to fuse cells and any mod costs. Refitting an existing ARC-7 into another ARC-7 retains both anchors. Each fork anchors a magic filament. The pair draws the charge back 16 mm at rest, snaps forward on release and tensions around the next charge. The static GLB shows the unloaded filament position.

The default compressed spell bomb launches at 120 m/s without a lob. Local gravity applies after release. The expected horizontal drop at 30 m is 0.306 m at Earth gravity and zero in zero gravity. Native projectile gravity takes precedence when present. Custom volley carriers use swept movement. Brewed bombs still require a hostile in range and inventory stock. They use the target point at release, so a dodging target can escape the blast. Separately delivered effects, knife carriers and hand-thrown bombs retain their own mechanics.

Dual Throw uses native pistol fire and the existing off-hand attack. Each successful cast indexes its own drum by one eighth of a turn and cycles its forks, piston, crystal and halo. A brewed bomb uses its own single-slot layout and consumes the selected stock. Use the other hand for an independent spell. Channel and placement require the right hand. Left-hand charge uses tap power.

## Asset workflow

The top pistol in ARC-7 clean reference.png supplied the single TRELLIS base in assets/ARC7/base.glb. ARC-7 text only.png informed the top rails, copper lines and charge indicators. The CPU builder removes detached islands, retains the textured receiver and grip, cuts away the fused front and fits articulated geometry. The GLB is a static inspection model in game axes. The NIF and MadScience drive the movement.

Run python tools/arc7.py with the original four-kit receiver at ../Build/ARC7/receiver.nif. Preserve that original when rebuilding. The builder exports to Build/ARC7/FilamentModel and expects an unmodified receiver and rejects a second sling group. Use only the geometry referenced by the generated NIF when packaging. Copy ../Build/ARC7/ARC-7.glb to docs and run python tools/arc7_preview.py for the contact sheet.

## Verification

ConduitRecipesTest covers form 5, invalid form 6, shot isolation, queued travel and unequipping. The exporter checks previous NIF blocks, parent links, mesh counts and material IDs. In-game checks still needed include both camera views, hand fit, firing each grid, paired shots, bomb stock, reload, save and restore.

## Live test record, 2026-12-20

The first arc7_pair run stopped at a test-only DynamicAV Set call (6 passed, 1 failed, 71 skipped). The revised run reached BeginConduitBuild (10 passed, 1 failed, 66 skipped). The installed base weapon has ma_Arc_Conduit and AnimArcConduit but lacks KW_MagitechCaster. The post-test DLL uses the shared caster predicate for creation, equipment and per-hand form checks. The ingredient is mined InorgUniqueCaelumite (MISC 000788D6), whose component is ResInorgUniqueCaelumite (IRES 00252074). The corrected build has not yet been tested in game. The current scenario uses the mined item and a fresh QASmoke world.
