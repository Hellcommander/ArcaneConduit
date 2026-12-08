# Transcendence → ArcaneConduit asset pack

Reusable living-hull / living-weapon assets from the Transcendence AAMT pipeline.

## Layout

| Path | Contents |
|---|---|
| `Assets/Transcendence/{id}.glb` | TRELLIS 1024 mesh (Starfield in-game / convert to NIF) |
| `Assets/Transcendence/{id}.json` | Sidecar: source path, bytes, concept |
| `Assets/Transcendence/Concepts/*.png` | Exterior 3D studio concepts (re-run TRELLIS if needed) |
| `Assets/Transcendence/Interiors/*` | Hab / organ-chamber concept boards (MS Designer / Cursor; art only) |
| `Assets/Transcendence/Textures/{id}/*.png` | SD PBR skins (diffuse/normal/rough/metal/emission) |
| `Assets/Transcendence/Baked/{id}_baked.glb` | Ucupaint-baked mesh when available |
| `Assets/Transcendence/index.json` | Concept → PNG map |
| `Assets/Transcendence/ship_registry.json` | Roles, organs, combat kit, physics, `starfieldMeshes` |
| `Assets/Transcendence/catalog.json` | Full inventory of published assets |
| `art/transcendence/*.md` | Design docs (Dragon / Shark / Void Shark / Manta) |
| `Assets/Transcendence/References/` | Moodboards (incl. Microsoft art-gen Void/Space Shark refs) |
| `Data/Textures/ArcaneConduit/NovaDrift/{id}_*.dds` | Runtime DDS (when texture batch finished) |
| `Data/Materials/ArcaneConduit/{id}.mat` | Runtime materials |
| `Data/Sound/ArcaneConduit/nd_{id}_*.wav` | SA3 clips (when audio batch finished) |

## New biometal lines

- **Dragon (apex):** `scBiometalDragon` + Segment / Tail / Drone
- **Shark (predator):** `scSpaceShark` Scout / Hunter / Apex + Segment / Tail / Drone
- **Void Shark (void predator):** `scVoidShark` Wraith / Hunter / Oracle + Segment / Tail / Drone — **Starfield NIF+DDS installed** (`hull_scVoidShark*`)
- **Manta (support):** `scSpaceManta` Scout / Guardian / Rift + Wing / Tail / Drone

## Exterior vs interior

The pack GLBs / skins / registry are **hull exterior**. Void Shark flyable prefabs now ship **named hab modules** in `ID_HAB` (`Arc_GBFM_Hab_VoidShark_Heart` / `_Brood` / `_Gill`) that keep Stroud pack-in CELLs walkable. Hero interior props (Heart core, Brood node) remesh via `python SFMAG/tools/batch_void_shark_interiors.py` for CK placement. Space Shark still uses Narcissus vanilla habs. Do not put an exterior hull GBFM in a hab slot. TRELLIS hull NIFs are not interior CELLs.

Interior concept boards:
- Closer room stills: Dragon / Whale / Void Shark / Space Shark (`*_interior_*.png`)
- MS Designer crew/cutaway boards — **mood / naming**; not accurate blocking.
- Void Shark TRELLIS prop refs: `Concepts/scVoidShark_heart_core_trellis_ref.png`, `scVoidShark_brood_node_trellis_ref.png`

## Produce / refresh meshes

Concepts are already remeshed. To regenerate one hull:

```
python Tools/Shared/trellis_http_client.py --image Concepts/<png> --output <id>.glb --resolution 1024 --steps 28 --guidance-scale 8.0 --mesh-simplify 120 --texture-size 1024
```

Or from Tools: `python Transcendence/tx_concept_remesh_batch.py --id <id> --force`

**Starfield plugin:** `python ArcaneConduit/tools/build_biometal_plugin.py` → `Data/MadScience_Biometal.esm` (Small master, Starfield.esm only). Void + Space Shark hulls (swappable struct parts), Void Shark Heart/Brood/Gill habs (`0x100–0x102`), flyable Narcissus-based prefabs. Space Shark insides still temporary Narcissus. Never put an exterior hull in a hab slot.

**BA2 release:** `python SFMAG/tools/pack_arcane_ba2.py` → `SFMAG/dist/release/` (optional `--install` to `Data/`).

**Pre-flight:** `python ArcaneConduit/tools/verify_transcendence_install.py` — smoke checklist in `SFCoreFixes/docs/SMOKE-TEST-Biometal.md`.
