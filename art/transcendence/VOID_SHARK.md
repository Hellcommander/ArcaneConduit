# Void Shark — Parallel Biometal Void-Predator Line

Spectral / rift-touched biometal predator family **beside** the Space Shark line. Emphasizes **phase mobility, camouflage, and sensor predation** over steel-jaw ramming. Same living-hull organs and Aether bloodstream as other biometal ships — not a separate actor class.

Space Shark = hydrodynamic steel-cyan hunter (hit-and-run).  
**Void Shark** = night-sea biometal predator (phase / veil / eye-brood).  
Dragon = apex biometal capital.  

## Moodboard → refined concepts

Microsoft art-gen moodboards live in `Assets/Transcendence/References/`.  
TRELLIS-ready refined concepts live in `Assets/Transcendence/Concepts/`:

| ID | Concept | Moodboard seed |
|---|---|---|
| `scVoidShark` (Hunter) | `Concepts/void_shark_concept.png` | `void_shark_tide_ref.jpeg` |
| `scVoidSharkWraith` | `Concepts/scVoidSharkWraith_3d.png` | `void_shark_wraith_ref.jpeg` |
| `scVoidSharkOracle` | `Concepts/scVoidSharkOracle_3d.png` | `void_shark_oracle_ref.jpeg` |
| `scVoidSharkSegment` | `Concepts/scVoidSharkSegment_3d.png` | segment plate language |
| `scVoidSharkTail` | `Concepts/scVoidSharkTail_3d.png` | crescent fluke |
| `scVoidSharkDrone` | `Concepts/scVoidSharkDrone_3d.png` | eye-spore dart |

Moodboards may be soft/eldritch; refined concepts stay **biometal ships** (steel-void plates, cyan-magenta emission), not beach dioramas.

## Leveling / lines

| Line | Progression |
|---|---|
| Organic capitals | Horn → Leviathan → Space Whale → Biometal Dragon |
| Biometal predators | Space Shark Scout → Hunter → Apex |
| **Biometal void predators** | **Void Shark Wraith → Hunter → Oracle** |
| Biometal support | Scout Manta → Manta → Guardian / Rift |

Hunter is the default pack (`scVoidShark`). Wraith / Oracle are head variants sharing segment / tail / drone kits.

**Hull by ship level** (no damage-state art required). `ShipEntity` resolves the head from `Arc_AV_BiometalLevel` and the rank gates (`5 / 10 / 15 / 20`):

| Ship level | Head | Brood | thrustRatio | weaponMult |
|---|---|---:|---:|---:|
| 1–4 | `scVoidSharkWraith` | 2 | 3.8 | 0.70 |
| 5–14 | `scVoidShark` (Hunter) | 5 | 3.1 | 0.78 |
| 15–20 | `scVoidSharkOracle` | 7 | 2.5 | 0.85 |

Detected via `KW_BiometalVoidShark`, editor ID containing `VoidShark`, or `SetHullFamily("voidShark")`. Physics / brood / weapon mult swap immediately; OverlayBurst on morph.

**Starfield meshes installed** (2026-09-01 batch): loose `Data/Meshes/ArcaneConduit/hull_scVoidShark*.nif` + BC7 DDS + `.mat` per module. Lookup: `ship_registry.json` → `starfieldMeshes` or per-ship `starfieldMesh`.

**CK ship-builder plugin** (`Data/MadScience_Biometal.esm`, Small master): `python ArcaneConduit/tools/build_biometal_plugin.py` authors hull GBFMs (cloned Stroud Cap05 fore-top structs), Void Shark Heart/Brood/Gill habs (`0x100–0x102`, FormLinks intact), and flyable Narcissus-based prefabs. Masters Starfield.esm only. Swap **struct** modules for the living head — never a hull in a hab slot. Hab pack-ins are still Stroud until CK reskins; hero props via `batch_void_shark_interiors.py`.

**In-game smoke test:** `SFCoreFixes/docs/SMOKE-TEST-Biometal.md` — form IDs: `python ArcaneConduit/tools/print_biometal_forms.py`.

## Ship IDs

| ID | Role | Variant | Frame |
|---|---|---|---:|
| `scVoidShark` | head | **Hunter** (baseline) | 192 |
| `scVoidSharkWraith` | head | Wraith — lighter, stealth, smaller brood | 160 |
| `scVoidSharkOracle` | head | Oracle — eye-mantle, rift brood, limited stealth | 224 |
| `scVoidSharkSegment` | body | shared | 96 |
| `scVoidSharkTail` | fluke | crescent + tendril latch | 96 |
| `scVoidSharkDrone` | drone | eye-spore / micro-rift buoy | 64 |

Poses (heads): `idle`, `mawOpen`, `bodyCompress`, `bellyGlow`, `finFlar`  
Poses (segment/tail/drone): `idle`, `bodyCompress` (+ `eyeBloom` later for Oracle)

## Organ → TX / ArcaneConduit

| Organ (lore) | Runtime organ | Notes |
|---|---|---|
| **Aether Heart** | Heart | Fast pulse; phase windows over sustained DPS |
| **Flux Lungs** | Lungs | Phase Flicker + Camouflage Drift fuel |
| **Jaw Glands** | Glands / Mantle fire | Void breath / corrosive mist |
| **Vascular Rails** | Vascular | Tendril latch routing (Host of Chains–style) |
| **Synaptic Mantle** | Mantle | Eye-sensor weave + weapon compiler |
| **Shock Sacs** | Mesh / absorb | Kinetic → Aether (weaker ram than Space Shark) |
| **Brood Pouch** | EggChamber | Eye-spores / micro-rift buoys |

## Signature abilities → combat kit

| Ability | Kit tag | TX sketch |
|---|---|---|
| Void Burst | `voidBurst` | Predator Burst cousin; arcane wake, short damage window |
| Void Song | `voidSong` | Reveal / mark pulse (whale Song Beacon cousin) |
| Tendril Latch | `tendrilLatch` | Tail / Host of Chains tether |
| Void Breath | `voidBreath` | Maw cone; spell-compiled |
| Eye Spore | `eyeSpore` | Brood OverlayBurst hexes (not independent Havok drones) |
| Camouflage Drift | `camouflageDrift` | Dim lateral lines; drains lung pressure |
| Phase Flicker | `phaseFlicker` | Lateral micro-teleport; instability spike |
| Rift Seed | `riftSeed` | DimRift mouth for escape / spore deploy |

## Physics & balance anchors

Weapon mult **below** Space Shark (phase predator, not ram capital). High phase / camo Aether cost.

| Variant | mass | thrustRatio | maxSpeed | crashOut | brood | weaponMult | camo |
|---|---:|---:|---:|---:|---:|---:|---|
| Wraith | 80 | 3.8 | 30 | 0.9 | 2 | 0.70 | strong |
| **Hunter** | **120** | **3.1** | **25** | **1.2** | **5** | **0.78** | medium |
| Oracle | 180 | 2.5 | 20 | 1.5 | 7 | 0.85 | weak |
| Drone | 18 | 4.4 | 34 | 0.6 | — | — | — |

Strengths: stealth approach, phase escape, sensor brood, Aether absorb on graze.  
Weaknesses: sustained frontal DPS, heavy capital brawls, Aether starve if flickering constantly.

## Art direction

- **Palette:** void black `#0a1018`, steel `#3a4a5a`, cyan `#40e0ff`, magenta `#ff4ad4`, amber organ `#ff8a2a`
- **Silhouette:** torpedo predator like Space Shark, but softer lateral glow and tendril rails instead of serrated dorsal iron
- **Vs Space Shark:** night-sea veil, not steel-cyan chase hunter
- **Vs Manta:** still a predator, not a support wing platform

## Interior (Void Shark kit in progress)

Pack GLBs are the **outside**. Prefabs wire `Arc_GBFM_Hab_VoidShark_Heart` / `_Brood` / `_Gill` (ID_HAB) — walkable Stroud pack-ins under biometal names. Hero props: `batch_void_shark_interiors.py` (Heart core, Brood node) for CK placement. Do not put a hull GBFM in a hab slot.

Room stills: `Interiors/scVoidShark_interior_{cockpit,heart,brood,cutaway}.png`.  
MS crew board: `Interiors/scVoidShark_interior_crew.png` — Main Atrium, Navigation Nexus, Bioforge & Repair, Crew Quarters, Nutrient Garden, Sensory Observatory, Void Dive Chamber, Ritual Chamber (mood / naming; capital-scale).  
TRELLIS prop refs: `Concepts/scVoidShark_heart_core_trellis_ref.png`, `scVoidShark_brood_node_trellis_ref.png`.

## Concise art prompt (TRELLIS hero)

Biometal void shark capital ship, torpedo piscine hull, black-steel dermis, cyan-magenta bioluminescent lateral lines, crescent tail with tendril rails, jaw maw weapon ports, soft phase wake, dark starfield, cinematic 3D sculpt, no beach, no soft flesh.

## Pipeline

Microsoft moodboard → biometal hero concept → TRELLIS 1024 → Ucupaint → 120 facings → Starfield GLB/DDS + `nd_scVoidShark_*.wav`.

## Runtime notes

- No `VoidSharkShip` actor. Same `ShipEntity` living hull + `PerformAbility` organ actions.
- Brood = egg stock + OverlayBurst extra hexes.
- Do not invent unmapped Havok wells or independent flying drones.
