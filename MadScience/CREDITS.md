# Credits

MadScience is the shared SFSE DLL for this collection. Each gameplay mod keeps
its own records, INI, and design credits.

## Mods in this collection

| Mod | What it is | Credits |
|---|---|---|
| **Arcane Conduit** | Spell grid, essence, dual-cast; biometal hull assets | [ArcaneConduit/CREDITS.md](../ArcaneConduit/CREDITS.md) |
| **Fluid Probe** | GPU liquids, MULTI_MESH segments | Lives in this repo (`plugins/FluidProbe`) |
| **SFMAG** | Mesh / FX batch (TRELLIS, NIF export, BA2 staging) | Tooling for Conduit art |
| **Echo Intercept** | Conjured orbs intercept missiles | This plugin |
| **Ship Weapon Powers** | Ship guns as spell weapons; living biometal hull (organs, armor, shields) | This plugin — `docs/SPEC-Biometal*.md` |

## Design inspiration

**Nova Drift** — Chute Games / GHT Entertainment.
Several families borrow *silhouette or role vibes* (Horn / Ceratotitan, Leviathan
serpent, **Space Whale** as a **rare encounter only** — not a normal playable ND
hull). Many others are **original for-fun prompt drafts** (Space Shark, Void Shark
as a void take on that same prompt, Dragon, Void Squid). All Starfield meshes are
generated art, not game rips. Family table:
[ArcaneConduit/docs/DESIGN-INSPIRATION.md](../ArcaneConduit/docs/DESIGN-INSPIRATION.md).

**Transcendence** — Kronosaur Productions.
**Armor mechanics only** (segment absorb, hull spill, family plate layouts) —
not ship art, not mod naming. See `docs/SPEC-BiometalArmor.md`.

**Mages of Mystralia** — Borealys Games; **Warframe** — Digital Extremes.
Spell grid and Host of Chains respectively. Full table:
[ArcaneConduit/CREDITS.md](../ArcaneConduit/CREDITS.md).

## Tools and libraries

| Project | Used for |
|---|---|
| [SFSE](https://github.com/ianpatt/sfse) — ianpatt, behippo | Script extender |
| [CommonLibSF](https://github.com/libxse/commonlibsf) — libxse | Engine bindings |
| Address Library for SFSE Plugins | Optional ID fallback when `versionlib-<game>.bin` is present |
| [SF-LongerNames](https://github.com/igromanru/SF-LongerNames) — [igromanru](https://github.com/igromanru) ([Nexus 5046](https://www.nexusmods.com/starfield/mods/5046)) | Address-shift AOB scan: unique byte patterns locate engine code after a patch moves it; unmatched code is left alone. GPL-3.0 |
| [DKUtil](https://github.com/gottyduke/DKUtil) — gottyduke | `search_pattern` used by Longer Names; we scan `.text` the same way (unique match only) |
| Investigamer | Original [Longer Ship Outpost and Item Names](https://www.nexusmods.com/starfield/mods/1635), which Longer Names rebuilt |
| [xEdit / SF1Edit / BSArch](https://github.com/TES5Edit/TES5Edit) — ElminsterAU et al. | Record authoring, plugin validation, BA2 pack |
| [Starfield Geometry Bridge](https://starfieldgeometrybridge.github.io/) | GLB → NIF + hashed `.mesh` |
| [TRELLIS](https://github.com/microsoft/TRELLIS) (Microsoft, MIT; TRELLIS 1, TRELLIS.2 and StableProjectorz builds, which include non-commercial NVIDIA code) | Image → 3D for most of the meshes across the mods (not for sale) |
| Cursor image tool | Most spell concept art (reference only) |
| Cursor (agent), Claude (Anthropic, via Claude Code) and ChatGPT (OpenAI) | Much of the plugin code, the asset tools and many asset edits and improvements, directed and reviewed by the mod author |
| [xmake](https://xmake.io) | Build |
| Starfield — Bethesda Game Studios | The game this plugins |

Starfield, Nova Drift, Transcendence, Warframe, and Mages of Mystralia are
trademarks of their owners. This collection is unofficial fan work; it is not
affiliated with those studios.

## Stability fixes for other mods (2026-12-07)

| What | Credits / notes |
|---|---|
| `SFCF::TaskUnlock`: SFSE's `addTask` is redirected to a queue that never holds its lock while tasks run | Behaviour read from the [SFSE](https://github.com/ianpatt/sfse) source (`sfse/Hooks_Command.cpp`; ianpatt, behippo). The task-interface record mirrors `sfse/PluginAPI.h` (Copyright (c) 2023 Ian Patterson, MIT). No SFSE code is copied; SFSE's own function is patched in memory only after its interface pointer and prologue bytes check out. Fixes a deadlock seen between Tactical Cover and DyMC (Stride - Dynamic Movement and Camera); neither mod is changed. |
| `SFCF::HangWatch`: minidump when the game window stops responding | Windows DbgHelp `MiniDumpWriteDump` (Microsoft) |
| Deadlock diagnosis | Microsoft WinDbg / cdb (thread dump of the frozen game); [Capstone](https://www.capstone-engine.org) (BSD) to read the SFSE binary. Analysis only; neither ships. |

## Robo-Kitten support code (2026-12-07)

| What | Credits / notes |
|---|---|
| `ARC::SurfaceMesh` (tops-as-navmesh, climb links, living mounts) | Own code; raycasts via `WorldRay`, ported from the Climb plugin's `hknpBSWorld::CastRay` research |
| `CMT::SeatNode` | Own code (CreatureMount seat pick, now public) |
| `tools/creature_collision.py` (ArcaneConduit) | Base-game Critter skeleton physics (Bethesda Game Studios) as the template; tagfile layout after [fo4sf / fo4-to-starfield](https://github.com/fo4sf/fo4-to-starfield) (MIT) |
| Blender add-ons used by the asset tools | Void SFG Bridge (VoidLightCreations, MIT; upstream SesamePaste233 StarfieldMeshConverter, MIT), sf_animation_io (Deveris, Calaverah & Jojo, MIT) |
| Generators (run locally) | TRELLIS.2 (Microsoft, MIT; StableProjectorz build by IgorAherne includes non-commercial NVIDIA code), Stable Diffusion 3.5 (Stability AI Community License), Stable Audio 3 (Stability AI; MIT code, Community License weights) |
