Open ceramic Paw Guards for RoboKitten v3b

Install RoboKitten-OpenGuard.zip as a separate MO2 mod that wins loose file conflicts over the current RoboKitten mod. Equip Paw Guards at the dock as usual. Disable this override to restore the original look. Rebuild after any change to the body NIFs or gear atlas. Includes no gameplay records.

The Blender source uses an open segmented shell fitted to the current v3b skin. guard_s7103.png is the separate design reference. The mesh is procedural. To rebuild from the Starfield directory with the existing SFMAG v3b gear job and Blender add-ons, place these scripts in ArcaneConduit/art/kitten_guard and run

blender -b --python-exit-code 1 -P ArcaneConduit/art/kitten_guard/build.py
python ArcaneConduit/art/kitten_guard/pack.py

Use a fresh Build/RoboKitten-OpenGuard/Mod folder for packaging. The saved Blender scene and maps are under gear. Only the Paw Guards slot uses the custom mesh.
