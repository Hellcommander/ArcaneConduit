# Myconidra Predatrix — Hematophytic Xeno-Serpent

**Status:** Authoritative design lock (2026-08-28)  
**Supersedes:** GDD MOD-CREATURE-GDD-001 Section 02 Quad-B body plan  
**Art:** `snake_v2/` + TRELLIS `SFMAG/dist/jobs/myconidra/input/model.glb` (v2)

## Biological model (theory → game)

| Biology | Starfield implementation |
|---|---|
| Serpentine trunk (hydrostatic undulation) | **Base rig: SwimmerA eel** — `C_spine`…`C_spine14`, `C_neck`, `C_head`, `C_jaw` |
| Aimable muscle/plant tendril vines | Extra bones + Havok physics chains; SFSE per-tendril aim later |
| Penetration / hook / sensory thorns | Tip bones `TendrilTip_*`; projectile + melee hit; SFSE drain |
| Blood drain (stage 1) | SFSE DoT HP→creature; stagger/paralysis; unused `NotifyMyconidraFeed` |
| Maw consume (stage 2) | `Maw_Petal_01–04` + bite anim event; drag toward COM; kill/loot |
| Photosynthetic fronds | Emissive materials / dorsal mesh partitions (art pass) |
| Root-pad recharge | Existing humid regen in Veil Mire (`KW_VeilHighHumidity`) |
| Distributed intelligence | Ambush AI package + hunger states (Sated/Hungry/Starving) already |

## Two-stage predation (ship order)

1. **Ambush** — sated/rooted idle; low glow  
2. **Strike** — tendril whip / thorn volley (existing `Arc_Proj_MyconidraThorn`)  
3. **Latch + drain** — SFSE blood drain + anchor stagger  
4. **Coil + maw** — drag, petal open, bite damage, feed notify  
5. **Root digest** — humid regen; consecutive feeds → egg (GDD)

## Rig choice (engine truth)

Starfield has **no** dedicated Worm actor. Closest donors extracted under  
`SFMAG/dist/jobs/myconidra/donors/serpent/`:

| Donor | Why |
|---|---|
| **SwimmerA eel (chosen)** | Real serpentine spine (14 segments), head/jaw, fin bones → tendril/frond anchors, vanilla anim folder |
| LarvaA tubule/maggot | Ground crawl family; thinner bone set — keep as fallback locomotion study |
| ParasiteA heatleech | Thematic blood feeder; too small as primary trunk |
| FloaterA longboi / Metropus | Tentacle floaters — physics reference only |

**Race pointers (next ESM slice):**

- Skeleton: start `Actors\SwimmerA\CharacterAssets\skeleton.nif`, then override with  
  `Actors\Myconidra\CharacterAssets\skeleton.nif` (eel bones + Tendril/Maw extras)  
- Animations: `Actors\Myconidra\Animations` (SwimmerA clips; AFX aliases map
  `MeleeAttack_Bite01` / `MeleeAttack_Claw01` onto `meleeattack01` / `meleeattack02`)  
- Graph: `AnimTextData\Tables\Graphs\Myconidra_Root.agx` (Creature_Root copy; rig-switch path rewritten)  
- Skin / BPTD: SwimmerA vanilla FormIDs (pointers only; no clones)

## Custom bones (add to eel hierarchy)

Parent to mid-spine (`C_spine5`–`C_spine8`) and head:

- `Tendril_L/R_01–08` → `TendrilMid_*` → `TendrilTip_*` (tip = thorn launcher)  
- `Maw_Petal_01–04` under `C_head` (alongside / replacing sole reliance on `C_jaw`)  
- `TongueTendril_Root` → `TT_Mid` → `TT_Tip` under `C_head`  
- `Spore_Emitter` dorsal on mid-spine (no umbrella cap)  
- Optional: reuse `L_FinD*` / `R_FinD*` / `C_BackFin*` as photosynthetic frond bones

## SFSE / Conduit hooks (existing → extend)

Already shipped:

- Hunger AV, humid regen, XM FormList inject, Veil Mire cell, egg/descent  
- Thorn projectile + impact/bleed/slow SPELs (bleed/slow not auto-applied on hit yet)  
- `NotifyMyconidraFeed` native — **wire to kill/drain completion**

Next SFSE slice:

1. On thorn/melee hit → apply bleed/slow + start drain DoT (HP transfer)  
2. After N seconds latched / prey limp → maw stage (PlaceAtMe FX optional)  
3. On prey death during feed → `NotifyMyconidraFeed` + consec-egg counter  
4. Later: tendril aim markers / multi-target latch

## Art pipeline status

- Concept refs: `ArcaneConduit/art/myconidra/snake_v2/`  
- TRELLIS v2 GLB: serpentine body + petal maw + tip-sac tendrils (good silhouette)  
- Old quadruped mesh archived under job `input/archive_quadruped_v1/`

## Non-goals (for now)

- Separate MyconidraCreature.dll / MCM  
- Cloning STDT/PNDT/CELL/NPC donors  
- Mastering G231_XenoMaster.esm  
- Full Havok cloth graph polish for every tendril (bind + auto-weight first)
