# Nova Drift–inspired living weapons option (Starfield)

Optional pack: **living weapons**, **living shields**, and **mods** whose
moodboards / combat habits were inspired by
[Nova Drift](https://store.steampowered.com/app/858210/Nova_Drift/).
**Original generated art** — not affiliated with or endorsed by that game.

**Ships / hulls are not in this pack** — they are already imported and reworked
in MadScience / Arcane Conduit. Use this for chambers, shields, projectiles, and
mod icons (+ registry combat notes / `iconAssignments`).

## Buckets

| Bucket | Examples |
|--------|----------|
| Living weapon chambers | Blaster, Blade, Sword, Torrent, Thermal Lance, Railgun, Dart, Flak, Pulse, Vortex |
| Living shields | Siphon, Halo, Aegis-family shield module icons |
| Mods | Fire / Blade / Sword modules, Tier, Wild, Evolved-Ship (ES) mod icons |
| Projectiles / FX | `ptLiving*`, Discord orb, level FX |
| Registry glue | Full combat notes + `iconAssignments` → `itIWL*` / `itES*` item ids |

## Layout

```
manifest.json
option.ini                 # [NovaDriftOption] bEnabled=0|1
README.md
REWRITE_NOTES.md
docs/
registry/
  weapon_registry.json     # living-weapon registry with ships stripped
  index.json               # concept map for included asset ids
  iconAssignments.json     # itIWL* / itES* → lw* icon id
assets/
  Concepts/                # PNGs (re-TRELLIS / UI)
  Meshes/                  # GLB when present
  Textures/{id}/           # SD PBR skins
  Baked/
Data/                      # merge into Starfield Data/
  Textures/ArcaneConduit/NovaDrift/
  Materials/ArcaneConduit/
  Sound/ArcaneConduit/
```

## Enable

MadScience reads `[NovaDriftOption]` from `ShipWeaponPowers.ini` (`bEnabled=1`,
`bRegisterShips=0`). This pack is **weapons / shields / mods for biometal ships**
— hulls stay in the Transcendence registry. **SFSE only** (no Papyrus).

1. Keep under `ArcaneConduit/assets/NovaDriftOption/`
2. Rebuild MadScience (copies registry JSON + merges `Data/` textures/sounds/mats)
3. Sit a biometal hull: default chamber is `lwBlasterChamber`. Switch with SFSE
   `ApplyMutagen` 50–60 (chambers) / 61–75 (fire mods) / 27 Halo / 28 Siphon.

Spec: `SFCoreFixes/docs/SPEC-BiometalLivingWeapon.md`.

Refresh pack export:

```
python Tools/Transcendence/tx_export_nova_drift_option.py
```
