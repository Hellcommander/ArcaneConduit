"""Insert Hydromancy catalog SPELs from Soulash aquamancy identities.

    python tools/_add_hydromancy_spells.py
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
CATALOG = ROOT / "ArcaneConduit" / "spells" / "catalog.json"
SCHOOLS = ROOT / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "schools.json"
SCHOOLS_DEPLOY = ROOT / "Data" / "SFSE" / "Plugins" / "ArcaneConduit" / "schools.json"

# Soulash aquamancy abilities + draft phase/weather identities that Hydro.cpp
# already runs as volumes. Names and mechanics follow the ability JSON;
# descriptions are Conduit gun-delivery (GPU SPH), not tile Wet.
SPELLS = [
    {
        "id": "WaterSplash",
        "name": "Water Splash",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Water Splash — cone, knockback, Soak",
        "archetype": "contact",
        "magnitude": 8,
        "area": 180,
        "duration": 0,
        "cost": 10,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_WaterSplash",
        "desc": "Fan a cone of water from the muzzle. Physical hit, short knockback, Soak coats, and wrings dripping Wet. GPU SPH splash plus a forward spray, not a Liquid glob. Extra emitters fatten the fan, not a second cone. Distinct from Water Jet (cutting line) and Dragon Breath (held elemental stream).",
        "life": 3.5,
    },
    {
        "id": "WaterBolt",
        "name": "Water Bolt",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Water Bolt — pressurized line, Soak",
        "archetype": "contact",
        "magnitude": 12,
        "area": 0,
        "duration": 0,
        "cost": 12,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_WaterBolt",
        "desc": "Hurl a bolt of pressurized water. Physical hit, Soak, wrings dripping Wet. A soaking slug on GPU SPH, not the cutting jet. Extra emitters fatten mass, not count. Distinct from Water Jet (hydraulic bleed cut) and Pressurejet (air hose, no water).",
        "life": 3.5,
    },
    {
        "id": "WaterJet",
        "name": "Water Jet",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Water Jet — cutting line, hydraulic bleed",
        "archetype": "contact",
        "magnitude": 16,
        "area": 0,
        "duration": 0,
        "cost": 14,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_WaterJet",
        "desc": "A cutting jet of water. Physical damage and hydraulic bleed on the line; stamps a jet force so existing pools move with it. Baseline hydromancy pressure attack. Extra emitters fatten mass, not a second hose. Distinct from Water Bolt (soak slug), Pressurejet (atmosphere only), and Liquid (gravity glob).",
        "life": 3.5,
    },
    {
        "id": "SplashStep",
        "name": "Splash Step",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Splash Step — lunge, landing Soak",
        "archetype": "contact",
        "magnitude": 8,
        "area": 140,
        "duration": 0,
        "cost": 12,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_SplashStep",
        "ship": "forbid",
        "desc": "Ride a short current. You lunge along aim; takeoff and landing dump water, Soak nearby, wring dripping Wet. Mobility plus terrain setup, not a dash keyword. Extra emitters fatten the splash, not distance. Distinct from Stutterstep (Kinetics) and Foldstep (phase skip).",
        "life": 3.5,
    },
    {
        "id": "GeyserBurst",
        "name": "Geyser Burst",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Geyser Burst — erupt, knockback, Soak, stun",
        "archetype": "contact",
        "magnitude": 20,
        "area": 220,
        "duration": 0,
        "cost": 18,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_GeyserBurst",
        "desc": "Erupt a geyser under the target. Physical burst, upward knock, Soak, brief pin. Stamps a pressure column and ingests the swim-plane heightfield. Extra emitters fatten radius and lift, not count. Distinct from Groundburst (Bindings slam) and Magma Orb (slow vessel).",
        "life": 3.5,
    },
    {
        "id": "Waterfall",
        "name": "Waterfall",
        "school": "Hydromancy",
        "inspired_by": "Overhead hydromancy column — grenade-arc aim, vertical dump, splash ring, Soak",
        "archetype": "contact",
        "magnitude": 26,
        "area": 280,
        "duration": 0,
        "cost": 22,
        "behaviors": ["mortar", "hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_Waterfall",
        "desc": "Aim the landing with the mouse. The gun lobs a water seed on a high arc so the blast arrives from above: a vertical column falls, a splash ring soaks the ground, and Wet lingers for ice / steam / shock combos. Extra emitters fatten the column, not extra lobs. Cluster splits the dump; Energy Leach siphons on impact; Wildmagic jitters the landing. Distinct from Geyser Burst (up from the floor) and Tidal Wave (forward surge).",
        "life": 4.5,
    },
    {
        "id": "Icefall",
        "name": "Icefall",
        "school": "Hydromancy",
        "inspired_by": "Waterfall delivery, ice column — overhead freeze splash",
        "archetype": "contact",
        "magnitude": 24,
        "area": 260,
        "duration": 0,
        "cost": 22,
        "behaviors": ["mortar", "hydro"],
        "material": "ice",
        "hazard": "Arc_Hazd_Icefall",
        "desc": "Same grenade-arc overhead delivery as Waterfall, dumping an ice column from above. Physical splash, Soak as ice, freeze-adjacent volume at the landing. Extra emitters fatten the fall, not count. Distinct from Ice Lance (collimated cut) and Flash Freeze (placed freeze).",
        "life": 4.5,
    },
    {
        "id": "Undertow",
        "name": "Undertow",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Undertow — pull, pin, Soak",
        "archetype": "contact",
        "magnitude": 18,
        "area": 200,
        "duration": 0,
        "cost": 18,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_Undertow",
        "desc": "Snares a target in a crushing undertow. Pulls them toward you, briefly pins, Soak, wrings dripping Wet. Reverse knockback on GPU SPH + Motion yank. Extra emitters fatten pull radius, not extra snares. Distinct from Mini Twister (air column) and Anchorchain (single hook).",
        "life": 3.5,
    },
    {
        "id": "WaterVortex",
        "name": "Water Vortex",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Water Vortex — pull, Soak",
        "archetype": "float",
        "magnitude": 18,
        "area": 280,
        "duration": 2,
        "cost": 20,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_WaterVortex",
        "desc": "Spin a water vortex that pulls foes, deals physical damage, and Soak. Persistent hydro force (spin/lift/pull), not Mini Twister's air cyclone. Extra emitters fatten radius and shear, not count. Distinct from Whirlpool Blast (soak-wring detonation) and Vortex (Atmospherics air).",
        "life": 8.0,
    },
    {
        "id": "WhirlpoolBlast",
        "name": "Whirlpool Blast",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Whirlpool Blast — detonate, bonus per Soak, wring Wet",
        "archetype": "contact",
        "magnitude": 22,
        "area": 240,
        "duration": 0,
        "cost": 18,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_WhirlpoolBlast",
        "desc": "Detonate a whirlpool. Physical burst plus bonus from Soak coats already on the victims, then wrings dripping Wet. Pressure dump, not a lingering vortex. Extra emitters fatten radius, not count. Distinct from Water Vortex (persistent pull) and Mini Twister (air).",
        "life": 3.5,
    },
    {
        "id": "TidalWave",
        "name": "Tidal Wave",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Tidal Wave — wide surge, knockback, Soak",
        "archetype": "contact",
        "magnitude": 28,
        "area": 360,
        "duration": 0,
        "cost": 24,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_TidalWave",
        "desc": "A wide surge of water. Heavy physical, knocks foes back, Soak, wrings dripping Wet. GPU SPH wave plus a directed hydro force along aim. Extra emitters fatten the front, not a second wave. Distinct from Deluge (catastrophic flood) and Pressurejet (air).",
        "life": 3.5,
    },
    {
        "id": "Deluge",
        "name": "Deluge",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Deluge — catastrophic flood, knockback, Soak",
        "archetype": "contact",
        "magnitude": 40,
        "area": 480,
        "duration": 0,
        "cost": 32,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_Deluge",
        "desc": "A catastrophic flood. Huge physical, knocks foes back, heavy Soak, wrings dripping Wet. Fatter wave than Tidal Wave — more mass, more shove. Extra emitters fatten the front, not count. Distinct from Elin Flash Flood (ported weather) and Tidal Wave (the controlled surge).",
        "life": 3.5,
    },
    {
        "id": "Mistform",
        "name": "Mistform",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Mistform — dissolve into mist, hidden, damage reduce",
        "archetype": "float",
        "magnitude": 6,
        "area": 160,
        "duration": 6,
        "cost": 16,
        "behaviors": ["hydro"],
        "material": "mist",
        "hazard": "Arc_Hazd_Mistform",
        "ship": "forbid",
        "desc": "Dissolve into a drifting mist around you. Emits mist on GPU SPH at the caster — the 3D hide, not a Cloak keyword. Attacking dumps you back into water. Extra emitters fatten the bank, not duration. Distinct from Fog Bank (placed weather) and Cloak (shroud tag).",
        "life": 8.0,
    },
    {
        "id": "BrineSkin",
        "name": "Brine Skin",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Brine Skin — saltwater crust, thorns, damage reduce",
        "archetype": "fortify",
        "magnitude": 8,
        "area": 90,
        "duration": 8,
        "cost": 16,
        "behaviors": ["hydro"],
        "material": "seawater",
        "hazard": "Arc_Hazd_BrineSkin",
        "ship": "forbid",
        "desc": "Crust yourself in saltwater: Soak self in seawater, a pressure shell that soaks and shoves hostiles who close, flat damage reduction as wet armor. Thorns are contact pressure, not a Ward keyword. Extra emitters fatten the crust, not duration. Distinct from Water Shield (same FX in Soulash) and Cloak.",
        "life": 8.0,
    },
    {
        "id": "Riptide",
        "name": "Riptide",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Riptide — leaping jet, chain to 2 foes, Soak",
        "archetype": "contact",
        "magnitude": 14,
        "area": 0,
        "duration": 0,
        "cost": 14,
        "behaviors": ["hydro"],
        "material": "water",
        "hazard": "Arc_Hazd_Riptide",
        "desc": "A leaping jet that chains to two nearby foes. Physical, Soak, wrings dripping Wet. Two hop jets from the first focus, not Chain lightning. Extra emitters fatten each hop, not extra hops. Distinct from Water Jet (single line) and Chain (voltaic).",
        "life": 3.5,
    },
    {
        "id": "SummonWaterElemental",
        "name": "Summon Water Elemental",
        "school": "Hydromancy",
        "inspired_by": "Soulash aquamancy: Summon Water Elemental — bind a water body to fight",
        "archetype": "float",
        "magnitude": 24,
        "area": 0,
        "duration": 12,
        "cost": 28,
        "behaviors": ["host"],
        "material": "water",
        "hazard": "Arc_Hazd_SummonWaterElemental",
        "desc": "Bind a water elemental to fight beside you. Living GPU liquid construct (Host), not an NPC: split droplets keep MaterialID, siblings merge, death is DeathOf with no corpse. Eighty percent of leader damage bills the caster. Distinct from Living Colony (sludge Host) and Elin Summon Elemental.",
        "life": 12.0,
    },
    {
        "id": "FlashFreeze",
        "name": "Flash Freeze",
        "school": "Hydromancy",
        "inspired_by": "Soulash hydromancy draft: Flash Freeze — Wet volume to ice, not Frost",
        "archetype": "contact",
        "magnitude": 16,
        "area": 280,
        "duration": 0,
        "cost": 18,
        "behaviors": ["hydro"],
        "material": "ice",
        "hazard": "Arc_Hazd_FlashFreeze",
        "desc": "Convert water in a radius to ice. Terrain transformation on GPU SPH phase siblings (water\u2192ice), not Cryonics freeze-primary. Bodies in the sphere take a cold physical hit. Extra emitters fatten radius, not a second snap. Distinct from Ice Lance (precision ice jet) and Absolute Zero (Cryonics).",
        "life": 3.5,
    },
    {
        "id": "IceLance",
        "name": "Ice Lance",
        "school": "Hydromancy",
        "inspired_by": "Soulash hydromancy draft: Ice Lance — precision ice finisher",
        "archetype": "contact",
        "magnitude": 20,
        "area": 0,
        "duration": 0,
        "cost": 16,
        "behaviors": ["hydro"],
        "material": "ice",
        "hazard": "Arc_Hazd_IceLance",
        "desc": "A precision jet of ice. Physical cut with ice MaterialID; bonus when the line already holds frozen mass. Not Flash Freeze (volume convert) and not Flame Lance (pyro spear). Extra emitters fatten mass, not count.",
        "life": 3.5,
    },
    {
        "id": "FogBank",
        "name": "Fog Bank",
        "school": "Hydromancy",
        "inspired_by": "Soulash hydromancy draft: Fog Bank — placed mist, vision control",
        "archetype": "float",
        "magnitude": 8,
        "area": 360,
        "duration": 8,
        "cost": 16,
        "behaviors": ["hydro"],
        "material": "mist",
        "hazard": "Arc_Hazd_FogBank",
        "desc": "Dump a bank of mist at the aim point. Vision-control weather on GPU SPH, not Mistform (self dissolve) and not Elin Summon Fog. Extra emitters fatten the bank, not count.",
        "life": 8.0,
    },
    {
        "id": "SteamBurst",
        "name": "Steam Burst",
        "school": "Hydromancy",
        "inspired_by": "Soulash hydromancy draft: Steam Burst — Wet to steam",
        "archetype": "contact",
        "magnitude": 18,
        "area": 220,
        "duration": 0,
        "cost": 16,
        "behaviors": ["hydro"],
        "material": "mist",
        "hazard": "Arc_Hazd_SteamBurst",
        "desc": "Flash water in a radius to steam. Phase convert water\u2192mist, physical/heat burst, wrings Wet into vapor. Extra emitters fatten radius, not count. Distinct from SteamCone (Clockwork jet) and Flash Freeze (the ice sibling).",
        "life": 3.5,
    },
]


def main() -> int:
    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    spells = cat.setdefault("spells", [])
    by_id = {s.get("id"): i for i, s in enumerate(spells)}
    insert_at = by_id.get("MiniTwister", len(spells) - 1) + 1
    added = 0
    updated = 0
    for spec in SPELLS:
        sid = spec["id"]
        if sid in by_id:
            spells[by_id[sid]] = spec
            updated += 1
            continue
        spells.insert(insert_at, spec)
        by_id[sid] = insert_at
        insert_at += 1
        added += 1
    CATALOG.write_text(json.dumps(cat, indent=2) + "\n", encoding="utf-8")

    mapping = {}
    if SCHOOLS.is_file():
        mapping = json.loads(SCHOOLS.read_text(encoding="utf-8"))
    for spec in SPELLS:
        mapping[spec["name"]] = spec["school"]
        mapping[spec["id"]] = spec["school"]
        mapping[f"Arc_Spell_{spec['id']}"] = spec["school"]
    text = json.dumps(mapping, indent=2) + "\n"
    SCHOOLS.write_text(text, encoding="utf-8")
    if SCHOOLS_DEPLOY.parent.is_dir():
        SCHOOLS_DEPLOY.write_text(text, encoding="utf-8")

    print(f"hydromancy catalog: added {added}, updated {updated}, total {len(spells)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
