# Biometal fauna niches — ND BODY kits as *new* organisms

Nova Drift BODY roles are **new** `scFauna*` heads. They are **not** aliases
for space shark, void shark, manta, horn, dragon, or whale. Those families
keep their **own unique kits**. **Leviathan BODY (115)** stamps the existing
TX `leviathan` serpent — it is already fauna-shaped and already has the kit.

Shop ships (`lwViperShip` / `lwCarrierShip` / `lwSentinelShip`) stay
unregistered.

## Unique GBFM families (already shipped — own kits)

| Family | Unique kit (`nd=`) | Silhouette |
|--------|--------------------|------------|
| `spaceShark` | SpaceShark | Scout → Hunter → Apex |
| `voidShark` | VoidShark | Wraith → Hunter → Oracle |
| `spaceManta` | SpaceManta | Gel-wing manta |
| `horn` | Horn | Mandible / elytra brood |
| `biometalDragon` | Dragon | Copper vascular rails |
| `leviathan` | Leviathan | Spiked serpent capital — BODY 115 stamps this family |
| `spaceWhale` | SpaceWhale | Plated song leviathan |

## Interior idea boards (MS Designer — not in-game CELLs)

Filed under `Assets/Transcendence/Interiors/`. Silhouettes are often wrong; keep for zone naming.

| Family | Board | Idea names to keep |
|--------|-------|--------------------|
| `horn` / Ceratotitan | `scHorn_interior_cutaway.png`, `scCeratotitan_interior_cutaway.png` | Crew Nexus, Hive-Forge, Nutrient Garden, Sensory Array |
| `leviathan` | `scLeviathanBase_interior_cutaway.png`, `scLeviathanBase_interior_crew.png` | Cephalic Crest, Command Node, Communal Heart, Life Nexus, Production Sanctum, Engine Grove (silhouette may drift) |
| `spaceShark` | `scSpaceShark_interior_decks.png` + room stills | Gill Atrium, Sharkmouth Dock, Command Nexus |
| `spaceManta` | `scSpaceManta_interior_cutaway.png` | Central Atrium, Navigation Node, Sensory Garden |
| `voidShark` | room stills + `scVoidShark_interior_crew.png` | Main Atrium, Navigation Nexus, Bioforge, Void Dive / Ritual |
| `biometalDragon` | room stills + `scBiometalDragon_interior_crew.png` | Nexus Chamber, Maw Hangar, Navigation Spire, Biodome |
| `spaceWhale` | room stills + `scSpaceWhale_interior_crew.png` | Heart Atrium, Hydroponics, Meditation Chamber, Maintenance Bay |

In-game flyable **Void Shark** ships use Heart / Brood / Gill habs (`0x100–0x102`); pack-ins still Stroud until CK reskin. Space Shark and other lines still temporary Narcissus / ship-builder habs.

## ND BODY → new fauna (mutagen → `scFauna*`)

| ND BODY | ID | Family line | Mutagen |
|---------|-----|-------------|---------|
| Standard | `scFaunaStandard` | `faunaStandard` | 91 |
| Assault | `scFaunaAssault` | `faunaAssault` | 92 |
| Architect | `scFaunaArchitect` | `faunaArchitect` | 93 |
| Engineer | `scFaunaEngineer` | `faunaEngineer` | 94 |
| Research | `scFaunaResearch` | `faunaResearch` | 95 |
| Courser | `scFaunaCourser` | `faunaCourser` | 96 |
| Stealth | `scFaunaStealth` | `faunaStealth` | 97 |
| Viper | `scFaunaViper` | `faunaViper` | 100 |
| Firefly | `scFaunaFirefly` | `faunaFirefly` | 101 |
| Hullbreaker | `scFaunaHullbreaker` | `faunaHullbreaker` | 110 |
| Spectre | `scFaunaSpectre` | `faunaSpectre` | 111 |
| Sentinel | `scFaunaSentinel` | `faunaSentinel` | 112 |
| Carrier | `scFaunaCarrier` | `faunaCarrier` | 113 |
| Battery | `scFaunaBattery` | `faunaBattery` | 114 |

Leviathan BODY is mutagen **115** → existing `leviathan` / `scLeviathanBase`
(segmented serpent). Hull NIF: `hull_scLeviathanBase.nif`. Segment NIF:
`hull_scLeviathanSegment.nif` (cloned head mesh; runtime STAT spine attaches
aft-to-aft as ship level grows). There is no
`scFaunaLeviathan`.

Research is a living-lab carrier — see SPEC-BiometalResearch.md.

## Pipeline

```
python SFMAG/tools/batch_fauna_niche_meshes.py
python SFMAG/tools/patch_fauna_registry.py
python ArcaneConduit/tools/build.py
```

Stills: `assets/scFauna*_trellis_ref.png` (solid-body clay).  
Installed: `Data/Meshes/ArcaneConduit/hull_scFauna*.nif` + mats/DDS.

## Runtime

`ApplyMutagen` body kit → `FaunaFamilyOf` → `SyncHullLocked` → `ResolveId` →
`scFauna*`. Combat habits from `DriftTraitsOf(fauna*)`. Unique families use
`DriftTraitsOf(spaceShark|voidShark|…)`.
