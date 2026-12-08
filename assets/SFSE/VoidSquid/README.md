# Biometal Void Squid (SFSE)

Creature / living-mount / hostile hybrid for Starfield runtime (`MadScience.dll`).

**Not** a Transcendence player ship. See `SFCoreFixes/docs/SPEC-BiometalVoidSquid.md`.

| Path | Contents |
|---|---|
| `Concepts/` | TRELLIS-ready creature + tentacle module concepts |
| `References/` | Moodboards |
| `index.json` | Concept map |

Pipeline: TRELLIS still → `asset_pipeline` FX → `weapon_assets.py bake` → NIF+mat+DDS.
Body installed: `Data/Meshes/ArcaneConduit/npc_void_squid.nif` (+ mat/DDS).
Tentacle + Void Shark line: `python SFMAG/tools/batch_void_predator_meshes.py`.
Keyword: `KW_BiometalVoidSquid` → VoidSquid bind.
