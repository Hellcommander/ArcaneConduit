# Knife Arts in SpellDB

The nine active skills from AssassinKnifeArts 0.4.0 use the editable source in `spells/d2_knife_arts.json`. Each preset selects a school, material, payload and delivery pattern. Steel Rain selects a second payload for landings. Shared payload edits affect every preset that uses the same key. To change just one skill, copy its payload to a new key first.

The pack uses `d2:arendeth_<skill>` in dynamicPresets. The nine portable templates retain the original IDs, art names and inline craft:new recipes. Existing player exports remain independent. No form table entries or fixed numeric FormIDs are needed.

## Hollow voxel knife

In Spell Grid, open a Knife Arts recipe or create a custom spell. Choose **Hollow voxel knife** under Delivery. This replaces the primary delivery, including orbit, ricochet or an aimed projectile record. Effects, material, school, bolt modifiers and compatible follow-ups remain editable. Leave the original recipe alone to keep its authored delivery.

The skewer uses the AssassinKnifeArts HD mesh. Carry a Combat Knife, Tanto, Painblade, Osmium Knife or Barrow Knife to unlock that shape. The model is a reusable pattern. Casting leaves the weapon, its stats and its mods untouched. The catalog checks inventory when refreshed. The caster is checked again at launch. A missing weapon uses the skewer until the weapon returns.

Select a material and choose **Material fill**. Empty casts use ordinary kinetic impact. Filled casts require liquid simulation and a registered material. The configured quantity is shared across the volley. Each blade releases its share at first contact within the selected 1–6 m radius. Misses discard their share. The hollow shell uses four shell sections, Core, Swell_Ring and a hidden Internal_Plasma mesh. FluidProbe drives fill on the segments. The payload is a simulated quantity without a rendered liquid surface.

Recipes store a stable knife key such as `"knife":"tanto"` and optionally `"cargo":[50,2,0]` for half fill and a two-metre spill. The dynamic form owner is `ArcaneConduit.VoxelKnife`. The six built-in patterns are always supported. Additional patterns come from the optional local registry.

Run `python tools/voxel_knives.py` against the local archives, followed by `node tools/test_voxel_knives.cjs`. Generated assets go to `Build/D2KnifeArts/Voxel/Data` under the Starfield root. Stage the matching MadScience build and grid script with them. The base Arcane Conduit energy material and SpellDB pack are required.

- [x] Check sealed cavities, all 42 mesh references, segment bindings and designer choices offline.
- [x] Decode all nine recipes with each shape dry and filled, including missing-weapon fallback and invalid keys.
- [ ] In game check flight alignment, fill response, first-contact spills, short-range visibility, inventory changes, save/reload and cleanup after rapid casts.

## Weapon packs

Run the converter from ArcaneConduit with the unpacked mod directories in low-to-high priority order. Supply all desired packs together. Each run replaces the staged registry. Run it again when a mod changes its mesh or adds weapons.

```powershell
python tools/mod_knife_patterns.py "D:\ModOrganizer\Starfield\mods\Melee Madness" "D:\ModOrganizer\Starfield\mods\Melee Weapons Pack RELOADED"
python tools/test_mod_knife_patterns.py
node tools/test_voxel_knives.cjs
```

The converter reads WEAP model paths in ESM, ESP and ESL files. It uses the editor ID or model filename to recognize knives, daggers, tantos and throwing knives. It skips conflicting weapon names, ammunition, projectile-only records and models with no identifiable knife name. Names are a heuristic. Check the staged registry before deployment. A pack must supply the visible NIF and linked geometry as loose files or in general BA2 archives, or include the supplying mod directory in the same run.

Deploy the generated meshes, geometries, segments and SFSE/Plugins/ArcaneConduit/knife_patterns.json with the matching DLL and Spell Grid script. Restart the game after changing the registry. Spell Grid lists carried patterns only. A matching full model path unlocks a shape, including variants sharing that model. Keys are derived from that normalized path so load order and duplicate filenames in different directories do not change a saved recipe. If the pattern or weapon is unavailable, the skewer substitutes until it returns.

The local test build includes 8 patterns from Melee Madness and 6 from Melee Weapons Pack RELOADED. Neither pack was enabled for this test. Thrown knives were tested with synthetic WEAP data. Check orientation and visual fit in game, especially for weapons authored with reversed axes or separate moving parts.

## Rebuild from ArcaneConduit

1. Run `python tools/d2_knife_arts.py "<D2RMM mods directory>"` to regenerate the templates and check source art.
2. Run `python tools/spell_db.py build` and `python tools/spell_db.py check`. During parallel development use the same `--out` folder on both commands.
3. Run `python tools/test_d2_knife_arts.py` with the output directory as the optional argument.
4. Deploy the pack, readable database, component files, templates and compatible MadScience build together after coordination.

## Installed build

On 2026-12-18 the isolated installer verified 204 files in Data, including the shared SpellDB, 18 D2R templates and 20 hollow knife patterns. The active MO2 UI links to the source tree. The optional weapon mods remain disabled. MadScience.dll SHA-256 is 9229c984441ec9bc7cb8d3eef4e23c4617f0131c2c0014eb125f3700b91e9cd8.

Run python tools/stage_knife_arts.py from ArcaneConduit after refreshing the voxel assets, grid and DLL. It stages the matching database and templates in Build/D2KnifeArts/Install/Data under the Starfield root. Backups are in Backup/install-20261218-201848 and Backup/install-20261218-202012. In-game verification remains open.

## Verification

On 2026-12-18 the isolated build under `Build/D2KnifeArts/ArcaneConduit/SpellDB` passed the compatibility check. All nine pre-migration recipes matched exactly. Binary, JSON and portable recipes agreed. The native decoder restored all nine and a Cryonics remix of Skewer using the Staggering Throw payload. Invalid projectile, explosion and fragment references were rejected. The 18 source PNGs matched.

- [ ] Load both the packed and portable versions in game. Save a personal remix, reload it and switch characters.
- [ ] Verify Steel Rain and Razor Wake contact timing, pooled models and cleanup. Check piercing and ricochets against friendlies.
- [ ] Finish level scaling, knife consumption, Knife Juggler and weapon effects. The migration preserves the earlier gameplay approximations.
