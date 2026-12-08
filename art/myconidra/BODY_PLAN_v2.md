# Myconidra Predatrix — Body Plan Pivot (v2)

Date: 2026-08-28  
Status: Authoritative. Full biological + engine map: `DESIGN_XENO_SERPENT.md`.

## Decision
Hematophytic xeno-serpent: snake locomotion + aimable thorned tendrils + dual feed (blood then maw).

- Body: legless serpentine vine-serpent (~4 m), braided vine + fungal bark
- Head: four radial maw petals + hydraulic tongue
- Tendrils: muscle/plant hybrid vines; thorns = tip launchers / anchors / sensors (not dense body spikes)
- Energy: photosynthesis baseline + blood nitrogen/iron + maw flesh minerals
- Locomotion: SwimmerA eel spine as base (`C_spine`…`C_spine14`); custom tendril/maw bones added
- Combat: tip-sac projectiles (GDD §04) + SFSE drain + maw consume

## Supersedes
- GDD 2.1 Quad-B as the visual body plan
- TRELLIS quadruped mesh (archived `input/archive_quadruped_v1/`)

## Skeleton targets
**Keep SwimmerA eel bone names** for anim compatibility, then add:

- `Tendril_L/R_01–08` → Mid → Tip (parent mid-spine)
- `Maw_Petal_01–04`, `TongueTendril_Root`→`TT_Mid`→`TT_Tip` under `C_head`
- `Spore_Emitter` dorsal mid-spine
- Optional: `L_FinD*` / `C_BackFin*` as photosynthetic fronds

## Art sources
- snake_v2/myconidra_snake_hero_threequarter.png
- snake_v2/myconidra_snake_ortho_sheet.png
- snake_v2/myconidra_snake_ortho_side.png  (primary TRELLIS reference)
- snake_v2/myconidra_snake_detail_tendril_thorn.png
- TRELLIS v2: `SFMAG/dist/jobs/myconidra/input/model.glb` (serpentine + maw + tip sacs)
