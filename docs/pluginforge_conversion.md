# Arcane Conduit on PluginForge: where the conversion stands (2026-12-04)

Scope: ArcaneConduit.esm and the plugins that link to it by EditorID (EchoIntercept, ShipWeaponPowers,
MadScience_FluidBombs, MadScience_AlchemistBombs, MadScience_AlchemistBombs_Hydromeycel, MadScience_Biometal,
MadScience_MagitechShifter) and SFMAG, SFMAG_Novawear, SFMAG_Voidwear.

## Done

- **Every plugin write ends in PluginForge.** `<game>/pforge_gate.py` -> `PluginForge/pforge/gate.py`: mend by the rules
  in `ArcaneConduit/tools/record_repairs.json`, write through PluginForge, validate, audit, stop the build when a record
  is wrong or unbacked. Hooked into `sfplugin.write_flat_plugin` (shifter, SFMAG underwear patches, every XEditAssist
  builder through `arcane_factories.write_plugin`), `plugin_doc.PluginDocument.save` (all `inject_*`, `edit_plugin`,
  `map_commit`), `build.py`, `build_biometal_plugin.py`, `build_ship_weapons.py`, `build_test_cell.py`, `patch_record.py`,
  `inject_thornquill_rat.py`, `anim_textdata.py`, `trim_planets.py`.
- **Records mended and staged** (`Build/Data`, nothing installed): see `PluginForge/docs/audit/<plugin>.repair.md`.
  ArcaneConduit.esm: 43 records changed, the other 2,846 byte-identical. The two alchemist-bomb plugins were rebuilt by
  their builders after the builder bug was fixed.
- **Builder bug fixed at the source**: `XEditAssist/tools/build_alchemist_bombs.py` cleared "foreign FormIDs" by zeroing
  every 4 bytes whose top byte was not 0, which wiped floats, sound IDs and particle blobs. It now calls
  `pforge.foreign.scrub`, which clears only the fields that are FormIDs.
- **The plugins themselves are no longer evidence** for PluginForge's layouts (`PluginForge/own_plugins.json`).

## The factories (second round, same day)

The old stack's layout knowledge sat in three places. Where each stands:

| layer | before | now | how it was checked |
|---|---|---|---|
| struct tables (76 tables, 623 fields: SPIT, MGEF_DATA, WDMG, ACBS, ...) used by about 100 factories | written out in `sfform.py` after xEdit, CommonLibSF, Creation Kit notes | built from PluginForge's measured fields when `sfform` is imported (`tools/pf_layouts.py`, old names kept as aliases in `pf_layout_aliases.json`) | `docs/pf_layout_check.md`: 604 fields agree, 3 are a whole number of another width, 1 differs and 3 belong to a table no factory uses. 135 fields PluginForge did not have were put to it as claims and measured on the game's records (`PluginForge/docs/provenance/claims_sfform.md`): all 135 hold |
| single-value subrecords the factories write (321 lines: `f.u32("TNAM")`, `f.formid("BNAM")`, ...) | each factory's own | unchanged code, now checked | `docs/pf_factory_check.md`: 178 have a named PluginForge field of that kind, 139 have exactly that size in every record of the game that carries them, 0 differ, 4 are subrecords no game record has on that type (IDLM RNAM, LIGH FULL, STDT SNAM, STDT HNAM: optional arguments nobody passes; a build that used one would stop at the gate) |
| container (`sfplugin.py`): subrecord coding, compression, validator | own code "measured against CreationKit.exe" | PluginForge's (`pforge/container.py`, `pforge/validate.py`) | all ten builders give byte-identical plugins before and after |

Ten plugins were rebuilt with the old tables and again with the new ones (EchoIntercept, ShipWeaponPowers, FluidBombs,
AlchemistBombs, Hydromeycel, Biometal, MagitechShifter, SFMAG, SFMAG_Novawear, SFMAG_Voidwear): byte for byte the same.
`tools/pf_layout_legacy.json` keeps the old tables for that comparison only.

Changed names: `MGEF_DATA.skill_usage` is gone (PluginForge reads a whole number at byte 120, not a float; no builder used it).
`QUST_DNAM.priority`, `IPCT_DATA.flags` and `RACE_DAT2.flags` are now 4 bytes wide, as PluginForge measures them.

## Not done

- **Which subrecords a factory writes, their defaults, and ready-made byte blocks** (default XCLL, star data, property sheets)
  are still decided in `sfform.py` by hand. PluginForge's own way is the other one: start from a shipped record
  (`Forge.new(type, edid, like=donor, fields={...})`) so that nothing is hand-listed. Moving a factory over changes what
  it writes (it gains the donor's technical subrecords), so each one needs a look at what the donor brings.
  The "missing" findings below are what that would cure.
- **Group building** (`build_group`, `pack_world`, `pack_interiors`, `build_tes4` in `sfplugin.py`) and `plugin_doc.py`
  are still the old code. Their output is read, mended, validated and written again by PluginForge.
- **The main factory build (`build.py`) was not rebuilt for comparison**: it runs longer than 8 minutes. It uses the same
  tables as the ten that were compared. `sfform.self_test()` stops at "cometfall 4200 m" with and without these changes.
- **The mends for order, dropped subrecords and the workbench are still done after the factory writes**, by rule.
- **"missing" findings are reported, not mended**: they need content, not bytes. The ones worth a look:
  94 misc items and 5 hazards without a model; 48 shard projectiles without NAM1 and VNAM; 13 races without sounds and five
  other subrecords nearly all of the game's races have; 31 actors without a property sheet; the 12 planets without their
  generation data (XMPM, PCCC, HNAM); SFMAG.esm as its builder makes it today has 126. Lists: `PluginForge/docs/audit/`.
- **The "charge" statics cannot blow up**: a static has no destructible part in the game. Making that work needs the
  charge to be an activator (ACTI); FluidProbe binds `FLP_Blast_*_Charge` by EditorID, so its code has to be read first.
- **The poisons.esm workbench** is not bound: recipes now show at the game's own pharmaceutical lab.
- **Nothing was tried in the game** (installed 2026-12-04 16:30, see the end of this page).

## An accident on the way (2026-12-04 15:40)

`SFMAG/tools/build_mag_plugin.py` and `rebuild_underwear_patches.py` wrote their output straight into `Data` (every other
builder writes `Build/Data`). Running them for the comparison overwrote `Data/SFMAG.esm` and `Data/SFMAG_Voidwear.esm`
with fresh builder output before PluginForge's refusal to write into Data could stop it. Both builders now write staging.
`Data/SFMAG_Voidwear.esm` has the same content as before (one subrecord in the game's order). `Data/SFMAG.esm` is now the
builder's current output (14,751 bytes) instead of the older installed build (16,516 bytes). The old files are in
`Build/restore_sfmag/` with a note. The user decided on 2026-12-04 to keep the new builds; nothing was copied back.

## Nothing missing: old builds against new builds (2026-12-04, last pass)

`python -m pforge diff <old> <new>` (pages: `PluginForge/docs/audit/<plugin>.diff.md`) for all 11 plugins, the installed
build (or the archived older one for SFMAG.esm and SFMAG_Voidwear.esm) against the staged one:

- **No record is missing** in any plugin; none was added.
- **Subrecords gone, on purpose:** descriptions on 45 misc items and destructible data on 108 statics. What they held
  is kept whole in `docs/removed_content.md` and `tools/removed_content.json`. To keep them in the plugins after all,
  delete the `drop` rules in `tools/record_repairs.json` and rebuild.
- **Subrecords gone by mistake, found by the comparison and put back:** the SFMAG.esm the builder made today (the one
  in `Data` since 15:40) lacks the eight closing subrecords of all 25 armor addons (two light layers, MNAM, TNAM, SNAM,
  VNAM, two BSMP), which the older installed build had and every armor addon of the game has. `sfform.arma` left them
  off; it writes them now. The staged `SFMAG.esm` (16,526 bytes) has everything the old one had plus one FLAG on the
  misc item. The two armor addons of ArcaneConduit.esm, which never had them, got them by rule.
- **Everything else that differs** is a subrecord moved into the game's order, or a value put right (bomb weapons,
  particle data, workbench, three spell descriptions).
- **Installed 2026-12-04 16:30** with `tools/install_build.py --apply` at the user's word: ArcaneConduit.esm, the two alchemist-bomb
  plugins, FluidBombs, MagitechShifter, Biometal, SFMAG.esm and SFMAG_Novawear.esm (SFMAG_Voidwear.esm was already the same).
  Replaced files are in `Backup/install-20261204-163027`. All 11 plugins in `Data` equal staging, pass the validator and
  show no wrong or unbacked record. Not loaded in the game since.

