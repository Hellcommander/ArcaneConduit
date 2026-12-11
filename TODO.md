# Arcane Conduit — todos

Last updated: 2026-08-29.

Plugin lives in `SFCoreFixes/plugins/ArcaneConduit/` and ships inside `MadScience.dll`.
Spell source of truth: `spells/catalog.json`. Personal templates: `%LOCALAPPDATA%/ArcaneConduit/Templates/`.

---

## Done

- [x] Biblical-accurate angel constructs (Seraph / Cherub / Ophanim) — copy, sounds, NIF + `.mesh`, ESM wiring
- [x] Ball Lightning (`BallLightning`) — one drifting plasma orb; charge/arcs/collapse; extra emitters fatten, they do not spray
- [x] Mini Meteorite (`MiniMeteorite`) — its own molten-volley base spell; kinetic + thermal; shatter/crater; extra emitters multiply count
  - Hailstorm / Iron Shot / Molten Rain / Seeker Cores / Cluster Seed are grid rescales (modifiers + Cluster Seed impact trigger), not extra SPELs
  - Unique mesh `fx_meteorite.nif` + HAZD `Arc_Hazd_Meteorite`; sounds meteor_spawn/hit/break/shatter/crater
- [x] Spell-grid layout snapshot (`ExportLayout` / `ImportLayout`, dirty flag, 8 banks)
- [x] Template v1 — JSON schema `arcane-conduit-template`, `Templates.{h,cpp}`
  - Personal save/load/delete/rename
  - Mod-file templates from `Data/SFSE/Plugins/ArcaneConduit/Templates/*.json`
  - Auto-save current layout every 30s; restore on data load
  - Validator: missing runes are warnings, not hard failures; schema version check
  - Papyrus natives on `arc_conduitbridge` (list / apply / save / delete / rename / reload / last error / fusion line / autoload line)
  - Optional v1 fields (older JSON unchanged): `fusion` + `storedBank`; `autoload` `{ zones, suits, schools }`
  - Starter / theme kits: `chaos_spray`, `razorstorm`, `seraphim`, `ember_amplify`, `abyssal`, `angelic_pair`, `telekinetic`, `vine_maw`, `challenge`, `npc`, `ember_chain`, `ball_lightning`
  - xmake copies Templates folder on install; `MadScience.dll` builds
- [x] `Field::AtPoint` for placing a zone on an existing body (saw entropy bloom, etc.)
- [x] Saw config getters + INI read in `Config.cpp` (`fPullRange`, `fOverspin*`, …)
- [x] Template UI / OSF — `arendeth.arcane-conduit/templates` lists mod vs personal, 8-bank preview, apply / save / rename / delete, missing-rune warnings, fuse-pair line, autoload line; F8 opens templates, F7 opens the hex grid
- [x] Compile template Papyrus natives into the deployed PEX
- [x] Hotkey apply — F2/F3/F4/F6 (stolen while Conduit equipped) apply bound templates; bind/unbind from the template UI; persists in `%LOCALAPPDATA%/ArcaneConduit/hotkeys.json`
- [x] Favorites mapping — keys 1–8 load Grid A + Grid B (element + delivery; triggers ride the banks); bind from the template UI; persists in `%LOCALAPPDATA%/ArcaneConduit/favorites.json`
- [x] Export / import — Export copies a personal JSON to `%LOCALAPPDATA%/ArcaneConduit/Export/`; Import adopts files dropped in `Import/` (unique id on collision) and rescans `Templates/`
- [x] **Per-save persistence** — sidecar JSON under `%LOCALAPPDATA%/ArcaneConduit/Saves/{playerID hex}/` (SFSE has no cosave API). Live `current_layout.json` + `{saveName}.json` on save; restore on load. One-time migrate from the old global `current_layout.json`. Personal templates / hotkeys / favorites stay machine-wide.
- [x] **Safety caps in the snapshot** — compiled capacity / essence / instability / trigger cap / durability / arcane written as `caps`; import strips resource-grant fields; energy (potential) is always 0 in a file
- [x] **Auto-generated suggestions** — F8 Suggested tab: school affinity, favorite-trigger chain, budget fit / leftover capacity, stable vs overclock; Keep saves to personal. Distinct from `autoload` (suggestions generate a layout; autoload applies an existing tagged file).
- [x] **Shipped theme builds** — abyssal, angelic pair (Seraph+Cherub fuse), telekinetic hold, vine-maw, challenge echoing maw, NPC caster, chains-that-burn fuse, ball lightning
- [x] **Saw chaos variants** — `[Saw]` INI keys; pull / overspin / phase-slash / rend / entropy bloom / echo in `Saw.cpp`; catalog `ChaosScatter` / `Phaseslice` / `Vortexsaw`
- [x] **`verify.py` FormID / CK-RECORDS drift** — `sync_docs.py` rewrites CK-RECORDS.md and README.md from the built ESM; verify checks both plus range rows. 258 records, 2285 checks.
- [x] **True hold-to-channel** — player Wave beams/pull/push are a held current; let go and it dies. `Sustained Arc` tagged `beam`.
- [x] **Native cloak** — TES CloakEffect leftover rewritten for guns. `Stormshroud` / `Cindershroud`. Iron sights hold it open.
- [x] **Native slow time** — TES SlowTimeEffect leftover rewritten without touching world timescale. `Clockveil`. Plugin dt + hostile walk; iron sights hold it open.
- [x] **Dual-bank fusion templates** — optional v1 `fusion: true` + `storedBank`; Apply aims Grid A + Grid B (does not auto-hold the fuse modifier); OSF Save as fuse pair; shipped `angelic_pair` and `ember_chain`
- [x] **Zone / suit / school-affinity auto-load** — optional v1 `autoload`; applies an existing tagged file on suit then zone change. First sample after load is a baseline. School-on-draw off by default so save restore is not overwritten. INI `[AutoLoad]`. Distinct from F8 suggestions.
- [x] **Non-Lethal Framework** — soft support. `Arc_Behavior_Stun` redirects kinetics to ElectromagneticHealth and SetUnconscious at zero so NLF can restrain. Spells: NeuralStun, Sleepwave, EMPBloom, Shackle. Modifier `NonLethal`. No NLF master.

- [x] **Repair Sphere** — high-cost Vitalics delivery (`Arc_Behavior_Repair`). Sustain drains essence into a reserve; pulses heal allies and mend nearby DEST. Overflow → CorruptionPool at 2×, DOT after `fActivationThreshold`. Safe ally clamp; hostiles can be weaponized. Variants: Repair Sphere (field), Mender Bolt (beam), Repair Drone (homing). INI `[Repair]`.

- [x] **Crystalline Shardball** — Flight shatter (`bounce`+`cluster` → `Shape::kShatter`). Ice FLP + Core/Shard_00..11 MULTI_MESH; SA3 `shardball_*.wav`; HAZD `Arc_Hazd_Shardball`.

- [x] **Caustic Vine Orb** — `VineOrb` module (`Arc_Behavior_VineOrb`). Hold draws plant-muscle vines onto a hostile (elastic potential), release flings a pressurized acid vessel. Segmented MULTI_MESH: `Shell_00..05` peel as HP drains over time (each plate vents liquid+gas from hollow Brew); `Vine_*` detach after half shell; final pop OilFire dump. Mats 49/50/51; FLP; SA3; INI `[VineOrb]`; `export-vineorb` installed.

The v1 template spec is complete. New optional fields stay on schema v1 (same pattern as `fusion`).

---

## Blocked

- [ ] Version-migrate old templates when schema goes past v1

Do not bump the template schema to v2 just to add a field. Optional v1 objects (`fusion`, `autoload`) are the pattern until something actually cannot parse as v1.

---

## Ideas

- [ ] **Biometal ships as living animals you pilot from inside** (user, 2026-12-08). The goal: true space
  creatures, living beings that happen to be ships, not ships dressed as animals. Creatures can already be ridden
  (CreatureMount, the kitten's ride mode). Go further for the Biometal ships: each ship is a real creature with its
  own skeleton and bones (a rig, not a static hull), animated (breathing, flexing fins/wings, turning its head
  toward targets, reacting to hits), and the player steps inside it and flies it from an inner cockpit.
  - Decided (user, 2026-12-08): it stays a **real ship**. The ship records stay the source of truth, so the game's
    ship UI (ship builder, ship status, cargo, crew, the ship menu) keeps tracking and showing it to the player.
    It is **also a real creature with a skeleton and bones**, not just an animated mesh: several Biometal designs
    are segmented (linked body sections), and those segments only move as intended when each one rides its own
    bone. So: ship records for the game's ship systems and UI, plus a creature body (own rig, bones per segment)
    that is driven from the ship's state.
  - Our own UI on top (user, 2026-12-08): while a pilot sits in the seat, show extra creature panels alongside the
    game's ship UI (e.g. the animal's mood/hunger/stamina, segment damage, bone/limb state), through the mod's own
    UI (OSF UI web views, like the F7/F8 Arcane Conduit menus). Shown only while seated; the game's ship UI stays.
  - The Robo-Kitten can mount it too (a seat or perch inside, like its creature riding).
  - Open questions: how the ship's module parts map onto one skinned, animated body; interior: walkable
    inside of the animal (see the Biometal interiors pipeline); collision while it moves.
  - Builds on: [Biometal ships are organic modules], Astra's creature skeleton work (own bones, mount points,
    armor slots), creature_scaffold.py, CreatureMount seats.
- **Robo-Kitten modular armor and equipment** (ChatGPT chat advice, 2026-12-10; user: add to plans; not built): pieces by body area, proposed attachment nodes, five armor families, utility modules, seven material tiers, build order. Full text and the points to check against the installed rig and the Mk marks: docs/ROBO_KITTEN.md, "Modular armor and equipment".
