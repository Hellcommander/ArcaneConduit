# Space Whale — Peak Organic Capital (below Dragon)

Celestial plated leviathan for Transcendence / ArcaneConduit. Peak of the organic ladder; **Biometal Dragon** sits above it. Not a new `SpacewhaleShip` C++ type — it is a living hull on `ShipEntity` with family `spaceWhale`.

Whale = ethereal violet crystal organism. Dragon = copper-ember living-machine. Shark = steel-cyan predator (parallel line).

## Ship IDs (asset pack)

| ID | Role | Frame | Notes |
|---|---|---:|---|
| `scSpaceWhale` | head / capital | 256 | Baleen maw, heart, song sacs |
| `scSpaceWhaleSegment` | body vertebra | 128 | Crystal plates, vascular rails |
| `scSpaceWhaleFluke` | tail | 128 | Forked fluke / counter-thrust |
| `scSpaceWhaleDrone` | brood | 64 | Cargo-maw escorts |

Poses (head): `idle`, `mawOpen`, `bodyCompress`, `bellyGlow`  
Poses (segment/fluke/drone): `idle`, `bodyCompress`

Scout / dreadnought / carrier in the identity brief are **loadouts on this hull**, not extra GLBs.

## Organ → runtime

Same six SWP organs (Heart / Lungs / Mantle / Vascular / Glands / Mesh). Whale-only **Song Sacs** and **Cargo Maw** are family kit on top — do not insert organ IDs in the middle of `OrganId`.

| Organ (concept) | SWP / Conduit | Pose / VFX |
|---|---|---|
| **Aether Heart** | Existing Aether pool + pulse Hz | `bellyGlow` |
| **Flux Lungs** | Pressure → thrust vs stealth (`Glide Drift` / `Camouflage Drift`) | `bodyCompress` |
| **Song Sacs** | Sensor / reveal kit (`songBeacon`, `echoMap`) — Field / gravitics compile, not a new component class | `mawOpen` |
| **Glandular Nodes** | Regen on pulse; **Glandular Bloom** is already `VentBloom` (V tap) | scale discoloration |
| **Cargo Maw** | Swarm bay like dragon Egg Chamber; droneId `scSpaceWhaleDrone` | membrane ripple |
| **Synaptic Mantle** | Spell → ship-weapon compile | spine flicker |

## Actions → what already exists

Do not add Unreal-style `PerformAction` / `SongSackComponent`. Map onto compile + Aether + vents.

| Action | Runtime |
|---|---|
| **Song Beacon** / **Echo Map** | Field Projector / gravitics compile; reveal is overlay + targeting, not a stolen cockpit scanner |
| **Aether Surge** | Heart pulse `OverlayBurst` + Aether spend |
| **Glide Drift** | Cruise lung pressure (low cost, quieter signature) |
| **Camouflage Drift** | Contracted lungs → signature drop |
| **Rift Breath** | `Arc_Spell_DimensionalRift` / `DimRift::Fire` / Rift Projector (rank 3) |
| **Breath Storm** | `Arc_Spell_DragonBreath` sustain (material = whale plasma / mist, not dragon fire) |
| **Scale Volley** | Barrage / extra hexes from cargo stock (same pattern as dragon scale launchers) |
| **Vascular EMP** | `Arc_Spell_BallLightning` / `Arc_Spell_ElectricOrb` |
| **Glandular Bloom** | **Shipped:** `VentBloom` (V tap) |
| **Cargo Maw Deploy** / **Brood Gestate** | Cargo-maw stock rebuild + spend on barrage/orb hexes. No independent Havok drones |
| **Gravity Wake** | `Arc_Spell_Gravitywell` |
| **Phase Flicker** | Void hop / `VentRift` (C tap, rank 3+) |
| **Tail Sweep** | Existing pulse `Havok::Drive` kick — not a scripted melee window |
| **Synaptic Override** | Do not implement mind-control |
| **Sacrifice Spore** | Projectile graph (`proj_records.py` / SFMAG.esm) if wanted later — not SWP GBFM |

Energy = hull **Aether**. Overdraw = instability. Heartbeat cooldowns already live on organs.

## Combat physics

| Ship | mass | thrustRatio | maxSpeed | crashOut | maxDrones |
|---|---:|---:|---:|---:|---:|
| **scSpaceWhale** | **220** | **1.8** | **14** | **1.6** | **6** |
| scSpaceWhaleDrone | 25 | 3.5 | 26 | 0.8 | — |
| scBiometalDragon (above) | 280 | 2.0 | 16 | 2.0 | 8 |

Heavier/slower than shark; lighter than dragon. Song + rift + brood carry the kit; ram is commitment, not a scripted multi-hit.

## Interior concepts (workaround now → custom later)

Pack GLBs are the **outside**. Room stills + MS crew board target the future CK hab kit; vanilla habs are temporary until then.

| File | Space |
|---|---|
| `Interiors/scSpaceWhale_interior_bridge.png` | Bio-mesh neural-sync seat, baleen viewport |
| `Interiors/scSpaceWhale_interior_heart.png` | Aether Heart chamber + gantry |
| `Interiors/scSpaceWhale_interior_cargomaw.png` | Brood / drone bay |
| `Interiors/scSpaceWhale_interior_songsacs.png` | Resonant song-sac chamber |
| `Interiors/scSpaceWhale_interior_cutaway.png` | Silhouette / layout hero |
| `Interiors/scSpaceWhale_interior_crew.png` | MS crew board — Heart Atrium, Private Quarters, Navigation Bridge, Hydroponics, Meditation, Maintenance (mood / naming) |

Still useful later: flux-lung hab, vascular corridor, gland alcove.

## Art direction

- **Palette:** violet `#30145c`, amethyst `#6e37af`, neon lavender `#be8cff`, pale lilac `#e6aaff`, star-white `#fff0ff`
- **Vs dragon:** translucent nebula plates, not copper-ember scales
- **Pipeline (exterior):** already remeshed in the Transcendence pack — do not re-TRELLIS unless asked
- **Pipeline (interior):** Cursor `GenerateImage`; local SD 3.5 for gore / damage states

## Audio (SA3)

| Event | Archetype |
|---|---|
| idle | deep cardiac thrum + whale-song harmonic bed |
| song beacon | low-frequency pulse |
| breath / rift | roar + rift blossom |
| brood deploy | wet creak + chitter |

Files: `nd_scSpaceWhale_*.wav` under `Data/Sound/ArcaneConduit` when the audio batch finishes.

## Concise art prompt

Celestial space whale capital ship, mosaic violet crystal plates, neon lavender rim, translucent starfield interior, glowing Aether Heart, baleen maw, forked fluke, dark nebula, cinematic 3D sculpt.
