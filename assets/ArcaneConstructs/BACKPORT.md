# CustomRaceClassCreator • Eight directions

The orc warrior and both ents have dedicated models and movements. The orc shifts its weight and swings its fists. The ents move their root clusters and raise forked branches when casting. ArmReview.png compares nine of the 36 additional humanoid rigs with their earlier poses. Arms.png shows the revised elbow bends and wrist rotation. PixelStudy.png compares the prior models with four views of each replacement. The orc is enlarged 2x and the trees are at native resolution.

Each paperdoll uses one palette of up to 40 opaque colors across all eight views and 15 frames. The renderer resolves subpixel coverage before export to keep edges sharp.

Open Preview.html in the extracted folder. Use Native size to compare different species at 100 pixels per game unit. Choose a monster, turn it in 45-degree steps, scrub the movement or layer a spell. The viewer assumes 10 fps for walking. Flux drives the actual walk timing.

## Install on the matching Flux checkout

The default target is E:\SteamLibrary\steamapps\common\Elin\Package\Mod\CustomRaceClassCreator. Extract outside the Flux installation and keep the extracted directory for rollback. Python 3.10+ and psutil are required. Close Flux before applying or restoring.

- Check.cmd verifies the installed revision and package without writing to Flux.
- Install.cmd installs the 105 matching keys, 111 effects, patched source and compiled BepInEx plugin. It refuses conflicting edits. Existing files are backed up in Backups under the extracted directory.
- To omit the additional 95 monster redesigns, use `python install_crcc.py --apply --core-only` instead. Only the ten main rig matches and effects will change alongside the code.
- To undo the installation, run `python install_crcc.py --restore Backups\YYYYMMDD-HHMMSS` with the printed backup directory. Edited files will block restoration to protect your changes.
- For source-only integration use CRCC.patch from the mod root on the matching original checkout. Include the artwork separately. The patch includes Eight.cs. Avoid applying it again after Install.cmd.

## Art and runtime

The renderer selects the facing from the owner's angle before it is reduced to the four standard paperdoll directions. Angle 0 points northeast in the isometric scene. The next angles in 45-degree steps point E, SE, S, SW, W, NW and N. Native equipment and mount slots remain four-way. The sidecar PNGs in Paperdolls/Eight store S, W, E, N, SE, SW, NE, NW. Each row has four walk, four attack, four cast, two hit and one resting pose. Missing sidecars fall back to the four-row pipeline. A damage hook triggers the hit clip for surviving characters that lost HP. Existing native characters, custom skins and other mods' replacements retain the original eligibility rules.

Overlay contains the ten primary matches and spell art. Bestiary contains the 95 additional designs. The seven sets under Variants have independent summon sheets in Overlay. Ordinary creatures keep their tile-specific art. Summoning and necromancy roles select their own art at draw time. No new save fields are written. The original four-direction versions remain available in Variants for manual use.

| Flux role | Summoned appearance |
| --- | --- |
| Shadow wraith | Shadow Wraith |
| Phantasmal guardian | Dream Guardian |
| Stone golem at its first stage | Clay Golem |
| Fused stone golem | Stone Wraith |
| Lesser demon | Lesser Demon |
| Blood thrall or blood servant | Blood Thrall |
| Necromancy bone golem | Bone Golem |
| Skeleton mage | Crystal Skeleton |
| Risen dead | Ghoul |

Other stone golem stages follow the normal tile. These are appearance choices and leave stats, skills and the underlying creature intact. Native skins and transformations keep their existing eligibility checks. The character can now stand at rest after walking. During an action the direction can change without restarting the animation.

The 53 named strips replace the previous school and ability art, including duplicates. Summoning spells 621300 through 621356 and Blood Servant 621429 get individual strips. Each strip has eight cells and a matching authoring copy. The .alpha marker tells the loader that the strip already has transparency. No spell costs, balance or targeting rules change. The strips use the project's 0.7 second default.

Check front, rear, diagonals, moving attacks, casting, damage, transformations and a scene reload in Flux. The offline tests validate files, compilation and frame coverage. They cannot confirm the live animation timing, camera, shader or pooled actor behavior.

## Rebuild in the Starfield source workspace

The Generators directory holds copies of the authoring scripts from ArcaneConduit/assets/ArcaneConstructs. Use the project's ImportedSpellSources/UnityBases metadata and the ArcaneConstructs and ArcaneSummons model sources. Generate spirits.py first and rebuild the four models with rig.py, actor.py and bake.py using --dream, --shadow, --stonewraith and --blood respectively. Run sample.py inside background Blender to evaluate the rigs. Compile raster.cpp with MSVC /O2 /LD to Build/FluxConstruct/raster.dll. Run bestiary.py then dolls.py, effects.py, audit_el.py and port.py, supplying the CRCC folder to the last four. Run atlas.py. Build the isolated Compile project with MSBuild Release and set GameInstallPath and UnityManagedPath to the Flux directory and its Elin_Data/Managed directory. The local project disables deployment. Run bundle.py with the same CRCC folder to check the result and create archives.


## Sprite scale and rendering

Each eight-way sheet is fitted to the full movement envelope. The dimensions in actors.json record the legacy cell, the new cell, the original standing height and the measured rest height. Very wide creatures have an adjacent .ppu file to retain their display height within the 256-pixel frame limit. These measurements are per creature, so turning and attacking do not change scale. The four-way fallback retains the legacy dimensions and may be smaller.

After recompiling raster.cpp run bestiary.py, dolls.py with the mod path, atlas.py and study.py before bundling. FieldStudy.png contains example poses. The game handles zoom independently of the preview.
