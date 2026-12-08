# Magi-Tech → Starfield Arcane Conduit — todos

Last updated: 2026-09-09.

Destination is Starfield Arcane Conduit (`MadScience.dll`), not Elin, not a new plugin.
Source: `F:\Games\OpenStarbound\mods\Magi-Tech Arcane Alchemy and Sorcery`.

Conduit gun = Echoes of Mystralia (SpellGrid form / element / modifier / trigger). That compile is the **base shot**. Magi-Tech stacks spellshape modifiers onto that base (JSON `weight` × copies, clamp `[0.15, 2.50]`). Unique Magi-Tech SPELs keep a real delivery plus `Arc_Behavior_Magitech`.

Alchemical launcher = physical gun (`Arc_Weap_MagitechLauncher`) whose shells cook a dynamic potion/poison from mixed reagents. `energyMul < 1` ≈ potion-like; `> 1` ≈ poison/explosive.

---

## Hard rules

- Python writers (`sfplugin`, `build.py`, `build_mag_plugin.py`) are unofficial. **Do not rebuild ESM from factories** unless explicitly asked.
- After CK save, compact FormIDs stay (`FE` small / `FD` medium) but TES4 Small/Medium is often dropped. Restore in place; do not regenerate from Python to “fix” HITMEs.
  - `ArcaneConduit.esm` → `python ArcaneConduit/tools/edit_plugin.py set-tes4 --small --author Arendeth`
  - `SFMAG.esm` / `SFMAG_Novawear.esm` / `SFMAG_Voidwear.esm` → `--small`
- Current on-disk `Data/ArcaneConduit.esm` is still Python `01` FormIDs, author MadScience, **not Small**. Setting TES4 Small *before* CK would HITME. Compact to `FE` happens on CK save, then restore the flag.
- Whip / flail / nunchaku / rope / chain are **physical WEAPs**, not SPELs. Do not reuse `Arc_Behavior_Flail` or `Arc_Behavior_HostOfChains`.
- Starfield **cannot rewrite `.mesh` hulls**. Collision stays on tagged NIF children + `FLP::Seg` `worldBound`.
- Magi-Tech melee: `export-magitech-melee`. Conduit guns: `export-conduit-weapon`. Shell: `export-proj`.
- Do **not** hook `MissileProjectile::UpdateImpl`.
- Do **not** call `Bloom::Fire`. Do **not** write a grenade plugin or per-reagent C++ that duplicates bloom/field/chain.
- One complete feature at a time. Mesh work: `SFMAG/tools/HOW_TO_NEW_MESH.md`. Do not ship `.glb`/`.png` in `Data/`.

---

## Done

- [x] Shell mesh — `proj_magitech_shell.nif` MULTI_MESH `Seg_Base` / `Seg_Chamber` / `Seg_Nose` via `export-proj`. Collision is each child’s `worldBound` (`FLP::Seg`). No `.mesh` rewrite.
- [x] Fuse modes — JSON `fuse` + INI `uFuseKey=0x30` (B). Impact / timer (2s) / proximity (2 m → 140 Havok units). Papyrus: `MagitechFuseMode`, `MagitechCycleFuse`, `MagitechSetFuse`. HUD `Grenade [timer]: …`.
- [x] Spellstone socket UI — while Conduit (or `KW_MagitechCaster`) equipped and launcher is not: **G** loads next unused Magi-Tech SPEL; **1/2/3** cycle sockets. Stones not consumed. Dual-cast hex still hangs Magi-Tech SPELs.
- [x] Physical caster WEAPs cloned in place (`clone-casters`, no `build.py` remint). Backup: `ArcaneConduit/tools/_bak/ArcaneConduit.esm`.

  | EditorID | FormID | Slots |
  | --- | --- | --- |
  | `KW_MagitechCaster` | `0100114B` | — |
  | `Arc_Weap_MagitechWand` | `0100114C` | 2 (`stones.slots`) |
  | `co_Arc_Weap_MagitechWand` | `0100114D` | |
  | `Arc_Weap_MagitechStaff` | `0100114E` | 3 (`stones.staffSlots`) |
  | `co_Arc_Weap_MagitechStaff` | `0100114F` | |
  | `Arc_Weap_MagitechOrb` | `01001150` | 2 |
  | `co_Arc_Weap_MagitechOrb` | `01001151` | |
  | `Arc_Weap_MagitechDevice` | `01001152` | 2 |
  | `co_Arc_Weap_MagitechDevice` | `01001153` | |

- [x] Caster runtime — `Conduit::Equipped` matches `Arc_Weap_Conduit` **or** `KW_MagitechCaster`. Staff EDID → `g_staffSlots`; others → `g_wandSlots`. Keyword: `Targeting::kMagitechCasterKeyword`.
- [x] Healing reagent — JSON `heal` (`material: water`, `payload: field`, `energyMul: 0.55`). Burst: Catalog water dump + ally HP restore (`RestoreHealth`, same as Repair). No dedicated ESM vials. Vitalics SPELs mapped in `sockets.items`. Heal+fire/acid/frost/storm → mist/water; heal+shadow → tar. Not `Repair::Fire`, not `Bloom::Fire`.
- [x] Flamelord — loadout patch on the existing launcher when `Arc_Spell_MagitechFlamelordGrenadeGun` is socketed or hex-hung. Faster ember hull, `RememberSchool(Pyrolysis)`, extra ember dump via MaterialFx. Not a new grenade plugin, not `Bloom::Fire`.
- [x] CK load crash — Python `proj()` wrote an 81-byte `PROD` (no muzzle `LenString` after +81, no `NAM1`). CK `BasicStream::Read past end` AV on `Arc_Proj_MagitechShell` (`01000A20`). In-place `edit_plugin.py fix-proj` padded MagitechShell + MyconidraThorn from Fireburst. FormIDs unchanged. Backup: `ArcaneConduit/tools/_bak/ArcaneConduit.esm.pre-fix-proj`.

---

## Next

- [x] **Launcher overheat + mana-per-shot** — `PollLauncherFire` on ammo drop; Essence + Overheat; Mk II/III/Flamelord heat muls. Installed in `MadScience.dll`.
- [x] **Mixer restore** — sockets / sphere / fuse / BindShell+BurstShell mix dump restored into MagiTechRuntime (was stripped); Catalog `MixOf` for pair products.

---

## Waiting (user / CK / ESM)

- [ ] **CK-save `ArcaneConduit.esm`**, then restore TES4 Small + author Arendeth. Do not set `--small` on the current `01`-prefix file.
- [ ] **In-game playtest** — 3 sockets, sphere bounce/expire, fuse, Catalog pair chemistry on burst, heal mix, Flamelord ember dump, casters, launcher mana/heat.
- [x] **Mk II / Mk III launcher tiers** — injected (not waiting on rebuild).

---

## Later (do not start unless asked)

- [ ] Unique caster NIFs (wand / staff / orb / device). Device amplify / stabilize / overcharge ShotPatch presets.
- [ ] Segmented mechs / ship-deployable — hard to scale.
- [ ] Physical Magi-Tech melee WEAPs (whip / flail / nunchaku / rope / chain) via `export-magitech-melee`. Not Flail/HostOfChains SPEL reuse.

---

## Keys / paths

| Key | Default | Action |
| --- | --- | --- |
| G | `uSocketKey=0x22` | Next unused reagent / spellstone |
| V | `uSphereKey=0x2F` | Bouncing sphere vs grenade |
| B | `uFuseKey=0x30` | Cycle impact / timer / proximity |
| 1 / 2 / 3 | | Cycle sockets |

- Runtime: `SFCoreFixes/plugins/ArcaneConduit/src/MagiTechRuntime.{h,cpp}`
- Data: `ArcaneConduit/spells/MagiTechModifiers.json` → `Data/SFSE/Plugins/MadScience/` (xmake copies)
- Notes: `ArcaneConduit/assets/MagiTechExport/weapons/`
- Plugin tools: `ArcaneConduit/tools/edit_plugin.py` (`clone-casters`, `set-tes4`)
- Build: `xmake -y` from `SFCoreFixes`
- Papyrus: `ArcaneConduit/Papyrus/Source/arc_conduitbridge.psc`
