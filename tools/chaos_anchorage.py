"""Chaos Anchorage — from-scratch star system for ArcaneConduit.esm.

The system is the origin of this mod's entities and items (hulls, reagents,
fauna) and a nursery for worlds that vanilla physics would not allow. Rift
currents twist mass, gravity, and clocks, so later planets can be strange
without a second explanation.

Carbon life (the living xenos) is Veil Nursery only — liquid water, oxygen
air. Silicon biochemistry is Cryosil Prime (Arc_Pndt_Pyrezero): thick
reducing methane air (AtmoOrange), methane–ethane solvent, cryovolcanic
vents. Chemosilicon xenos live there; carbon xenos stay on Veil. Taming
stays Xeno Master (FormList inject); Anchorage only *places* the creatures.

No cloned donors. STDT / PNDT / LCTN / CELL / REFR / GBFM / SPEL are authored
through sfform factories. The vanilla SUNP FormID on STDT.PNAM is a pointer
(same pattern as EQUP_EITHER_HAND), not a copied record.

Returns the space-cell pack for sfplugin.pack_interiors so the warp marker
and claim activators sit in the cell children GRUP.
"""
from __future__ import annotations

import math
import struct
from typing import Callable

from pathlib import Path

from cryosil import FLOR_EDID as PYRE_FLOR_EDID
from cryosil import PPBD_FAUNA as _PYRE_PPBD_FAUNA
from cryosil import RESIN_EDID as PYRE_RESIN_EDID
from cryosil import emit as emit_cryosil
from cryosil import landing_achrs as cryosil_landing_achrs
from sfform import (
    ARCH_SCRIPT,
    AV_VARIABLE,
    AVFL_DEFAULT_1,
    BIOME_DEFAULT,
    BIOME_MOUNTAIN,
    BIOME_OCEAN,
    BIOME_POLAR,
    BIOME_SWAMP,
    BODY_ASTEROID_BELT,
    BODY_ORBITAL,
    BODY_PLANET,
    BODY_STATION,
    CAST_FIRE_FORGET,
    CELL_TYPE_SPACE,
    DELIVER_SELF,
    GBFT_SPACESHIP,
    KYWD_NONE,
    MGEF_FX_PERSIST,
    MGEF_NO_AREA,
    MGEF_NO_HIT_EVENT,
    SFBK_PCM_BA2_NAME,
    SPELL_SPELL,
    WATR_OVERLAY_METHANE,
    JNAM_OVERLAY_POLAR,
    acti,
    apply_planet_landing,
    avif,
    biom,
    biom_terrain_kind,
    cell,
    flst,
    gbfm,
    kywd,
    landing_world,
    load_houdini_donor,
    load_sftr_donor,
    location,
    mgef,
    overlay_block,
    pack_ppbd,
    planet,
    planet_biome_noise,
    planet_ppbd_flora,
    ppbd_paint_id,
    phzd,
    phzd,
    refr,
    spel,
    star,
    stat,
    surface_tree,
    count_world_pack,
    ensure_landing_btd,
    landing_btd_anam,
    landing_btd_donor,
    landing_sfbk_edid,
    landing_sftr_donor,
    landing_sftr_edid,
    landing_sftr_nam1,
    landing_hda_asset,
    landing_hda_path,
    landing_houdini_donor,
    landing_houdini_preset,
    landing_pccc_idx,
    landing_ground_profile,
    landing_ground_spec,
    overlay_ground_fields,
    rewrite_houdini_pccc,
)
from sfplugin import Record, Sub, pack_world

SYSTEM_ID = 91001
SUNP_VANILLA = 0x0013424C  # pointer into Starfield.esm, not a cloned record
SPACE_CELL_EDID = "ArcCELLChaosAnchorage"

# Vanilla pointers (not cloned records). Dense blue ATMO + survey traits the
# star map already knows how to show. Custom keywords cover what vanilla lacks.
ATMO_BLUE_DENSE = 0x0000288B          # AtmoBlueBaseDense01
ATMO_ORANGE_DENSE = 0x0000288F        # AtmoOrangeBaseDense01 (reducing methane haze)
TRAIT_SOLAR_STORMS = 0x00225586       # PlanetTrait22SolarStormSeasons
TRAIT_TURBULENT_CRUST = 0x00225584    # PlanetTrait24TurbulentLithosphere
TRAIT_PRIMORDIAL_NET = 0x0029081A     # PlanetTrait17PrimordialNetwork
TRAIT_CONSORTIUM = 0x00225590         # PlanetTrait09EcologicalConsortium
TRAIT_CRYSTALLINE = 0x00246C66        # PlanetTrait07CrystallineCrust

# Veil Nursery orbit: bright insolation, elliptical enough for harsh seasons.
# perihelion = semi * (1-e), aphelion = semi * (1+e).
VEIL_SEMI_MAJOR = 1.65e8
VEIL_ECCENTRICITY = 0.14
VEIL_SEMI_MINOR = VEIL_SEMI_MAJOR * math.sqrt(1.0 - VEIL_ECCENTRICITY ** 2)
VEIL_APHELION = VEIL_SEMI_MAJOR * (1.0 + VEIL_ECCENTRICITY)
VEIL_TILT = math.radians(38.0)

# Foldwake: mass, gravity, and orbit refuse to agree. That's the point —
# rift currents here let a survey world be physically illegal.
FOLD_SEMI_MAJOR = 3.4e8
FOLD_ECCENTRICITY = 0.58
FOLD_SEMI_MINOR = FOLD_SEMI_MAJOR * math.sqrt(1.0 - FOLD_ECCENTRICITY ** 2)
FOLD_APHELION = FOLD_SEMI_MAJOR * (1.0 + FOLD_ECCENTRICITY)
FOLD_INCLINE = math.radians(51.0)
FOLD_TILT = math.radians(97.0)

# Must match [Anchorage] fEdgeInnerRadius / fEdgeOuterRadius in ArcaneConduit.ini.
EDGE_INNER = 2800.0
EDGE_OUTER = 3800.0
EDGE_ORIGIN = (0.0, 0.0, 512.0)
EDGE_HAZD_SCALE = 16.0

# Gravity Teeth belt. Must match [Anchorage] fTeethRadius.
TEETH_RADIUS = 1400.0
TEETH_HAZD_SCALE = 10.0
TEETH_COUNT = 12

# BODY_PLANET stems that get a PCMShipLanding01-shaped overlay WRLD.
# Stations / belts / orbitals stay survey-only (space cell only).
_CORE_LANDING_STEMS = [
    "VeilNursery",
    "Foldwake",
    "Patchwork",
    "Skyneedle",
    "Hollowmere",
    "Fluxmere",
    "Pyrezero",
    "Alkahest",
    "Shattercrust",
]
_VEIL_LANDING_BIOMES = (
    "Arc_BIOM_VeilMire",
    "Arc_BIOM_VeilFungalWeft",
    "Arc_BIOM_VeilAshCanopy",
)
_VEIL_PPBD_FAUNA = (
    "Arc_NPC_MyconidraPredatrix",
    "Arc_NPC_MyconidraJuvenile",
    "Arc_NPC_HydromeycelMistCrawler",
    "Arc_NPC_IronShellGrazer",
    "Arc_NPC_SporeFlier",
)

# Pyrezero = cryogenic silicon biosphere (Titan-like, chemically active).
# Surface −125 °C (band −90 to −160). Thick N2/CH4/H2 air. Methane–ethane
# solvent, not water. Chemosilicon mats / shores / seas; no PPBD fauna yet.
# Magi-Tech TEMPERATURE_EXTREMES. Anchorage's rift sun is not a K-dwarf;
# Pyrezero sits far out and the orange ATMO cuts UV.
_PYRE_LANDING_BIOMES = (
    "Arc_BIOM_PyreVentWeft",
    "Arc_BIOM_PyreShore",
    "Arc_BIOM_PyreFog",
    "Arc_BIOM_PyrePlains",
    "Arc_BIOM_Pyrezero",
)

# Cold worlds reserved for later slow non-carbon life. No PPBD fauna/flora
# until that pass. Carbon xenos stay on Veil Nursery. Pyrezero is the
# designed silicon nursery; the others stay empty crust.
COLD_XENOCRUST_STEMS = frozenset({
    "Pyrezero",
    "Skyneedle",
    "Holowake",
    "Cometfall",
    "Bladeworld",
    "Shattercrust",
})
SILICON_BIOSPHERE_STEM = "Pyrezero"

# 2D OpenStarbound prototypes → overlay stems. Magi-Tech bizarrePlanets.lua
# plus alternative universe template/assets/planets/*.md. Starfield landings
# remap vanilla LTEX/WATR/ATMO; tiles are not imported.
PLANET_PROTOTYPES: dict[str, str] = {
    "VeilNursery": "BIOLOGICAL_ANOMALY",
    "ToothBelt": "GRAVITY_ANOMALY",
    "Foldwake": "TEMPORAL_DISTORTION",
    "Patchwork": "BIOME_MOSAIC",
    "Skyneedle": "MEGA_MOUNTAINS",
    "Hollowmere": "CAVERN_WORLD",
    "Fluxmere": "LIQUID_CHAOS",
    "Pyrezero": "TEMPERATURE_EXTREMES",
    "Alkahest": "MATERIAL_CHAOS",
    "Shattercrust": "DIMENSIONAL_FRACTURE",
    "InversionSea": "inversion_sea",
    "Lospoiean": "lospoiean",
    "Railspan": "planet_of_rails",
    "Stormspire": "stormspire_archipelago",
    "Conflux": "world_of_dimensional_conflux",
    "Summonwake": "world_of_summons",
    "Holowake": "hologram_world",
    "Convergence": "oceanic_convergence",
    "Skylands": "shattered_skylands",
    "Cometfall": "world_of_comets",
    "Forgefront": "world_of_spellstones_and_magitech_mechs",
    "Ruincity": "ruincity_expanse",
    "Synthgrid": "synthwave_planet",
    "Sandsea": "arrakis_prime",
    "Bladeworld": "bladeworld",
    "Clockwork": "clockwork_expanse",
    "Watcherwake": "eldritch_abyss",
    "Fractalforest": "fractal_forest",
}

# Draft worlds as star-map bodies (planet_id 14–31).
# Arrakis Prime ships as Sandsea (same dune-worm world, no licensed name).
ALT_UNIVERSE_WORLDS: list[dict] = [
    {
        "stem": "InversionSea", "name": "Inversion Sea", "planet_id": 14,
        "biom_type": BIOME_OCEAN, "biom_full": "Sky Ocean", "has_water": True,
        "color": (48, 96, 140, 255), "surface1": (36, 72, 110, 255),
        "surface2": (88, 64, 40, 255), "rock_tint": (160, 180, 200, 255),
        "orbit": (1.42e8, 0.18, 12.0, 171.0),
        "radius_km": 5600.0, "mass": 5.4e24, "gravity": 0.06, "density": 6.1,
        "temperature_c": 16.0, "atmo_density": 0.62, "rayleigh": 0.007, "mie": 0.016,
        "traits": [TRAIT_SOLAR_STORMS, TRAIT_PRIMORDIAL_NET],
    },
    {
        "stem": "Lospoiean", "name": "Lospoiean", "planet_id": 15,
        "biom_type": BIOME_SWAMP, "biom_full": "Fae Weft", "has_water": True,
        "color": (72, 140, 88, 255), "surface1": (96, 64, 120, 255),
        "surface2": (48, 110, 72, 255), "rock_tint": (180, 140, 60, 255),
        "orbit": (2.18e8, 0.24, 16.0, 38.0),
        "radius_km": 6400.0, "mass": 4.9e24, "gravity": 0.88, "density": 4.2,
        "temperature_c": 22.0, "atmo_density": 0.40, "rayleigh": 0.0045, "mie": 0.008,
        "traits": [TRAIT_CONSORTIUM, TRAIT_PRIMORDIAL_NET],
    },
    {
        "stem": "Railspan", "name": "Railspan", "planet_id": 16,
        "biom_type": BIOME_DEFAULT, "biom_full": "Moving Iron", "has_water": False,
        "color": (78, 72, 64, 255), "surface1": (54, 50, 46, 255),
        "surface2": (110, 88, 48, 255), "rock_tint": (160, 140, 90, 255),
        "orbit": (2.36e8, 0.09, 4.0, 8.0),
        "radius_km": 4800.0, "mass": 7.2e24, "gravity": 1.55, "density": 8.4,
        "temperature_c": 28.0, "atmo_density": 0.29, "rayleigh": 0.002, "mie": 0.006,
        "traits": [TRAIT_TURBULENT_CRUST, TRAIT_CRYSTALLINE],
    },
    {
        "stem": "Stormspire", "name": "Stormspire", "planet_id": 17,
        "biom_type": BIOME_OCEAN, "biom_full": "Lightning Bridges", "has_water": True,
        "color": (40, 48, 88, 255), "surface1": (32, 40, 72, 255),
        "surface2": (180, 200, 255, 255), "rock_tint": (90, 110, 140, 255),
        "orbit": (1.95e8, 0.29, 22.0, 49.0),
        "radius_km": 4300.0, "mass": 2.8e24, "gravity": 0.34, "density": 3.1,
        "temperature_c": 9.0, "atmo_density": 0.51, "rayleigh": 0.003, "mie": 0.02,
        "traits": [TRAIT_SOLAR_STORMS, TRAIT_TURBULENT_CRUST],
    },
    {
        "stem": "Conflux", "name": "Conflux", "planet_id": 18,
        "biom_type": BIOME_SWAMP, "biom_full": "Overlapping Realities", "has_water": True,
        "color": (88, 52, 110, 255), "surface1": (64, 40, 86, 255),
        "surface2": (40, 72, 58, 255), "rock_tint": (200, 120, 80, 255),
        "orbit": (3.18e8, 0.41, 35.0, 77.0),
        "radius_km": 5900.0, "mass": 5.6e24, "gravity": 0.63, "density": 4.7,
        "temperature_c": 14.0, "atmo_density": 0.37, "rayleigh": 0.005, "mie": 0.012,
        "traits": [TRAIT_PRIMORDIAL_NET, TRAIT_CONSORTIUM],
    },
    {
        "stem": "Summonwake", "name": "Summonwake", "planet_id": 19,
        "biom_type": BIOME_SWAMP, "biom_full": "Circle Fields", "has_water": True,
        "color": (70, 48, 96, 255), "surface1": (52, 36, 78, 255),
        "surface2": (96, 72, 40, 255), "rock_tint": (140, 80, 180, 255),
        "orbit": (2.48e8, 0.21, 11.0, 29.0),
        "radius_km": 5200.0, "mass": 3.9e24, "gravity": 0.79, "density": 3.6,
        "temperature_c": 19.0, "atmo_density": 0.34, "rayleigh": 0.0038, "mie": 0.009,
        "traits": [TRAIT_CONSORTIUM, TRAIT_SOLAR_STORMS],
    },
    {
        "stem": "Holowake", "name": "Holowake", "planet_id": 20,
        "biom_type": BIOME_POLAR, "biom_full": "Flicker Grid", "has_water": False,
        "color": (40, 180, 200, 255), "surface1": (20, 40, 64, 255),
        "surface2": (180, 220, 255, 255), "rock_tint": (80, 255, 220, 255),
        "orbit": (2.88e8, 0.15, 9.0, 4.0),
        "radius_km": 3700.0, "mass": 1.6e24, "gravity": 0.52, "density": 2.2,
        "temperature_c": -28.0, "atmo_density": 0.09, "rayleigh": 0.001, "mie": 0.004,
        "traits": [TRAIT_CRYSTALLINE, TRAIT_SOLAR_STORMS],
    },
    {
        "stem": "Convergence", "name": "Convergence", "planet_id": 21,
        "biom_type": BIOME_OCEAN, "biom_full": "Deep Cities", "has_water": True,
        "color": (20, 64, 96, 255), "surface1": (16, 48, 78, 255),
        "surface2": (48, 72, 48, 255), "rock_tint": (90, 70, 40, 255),
        "orbit": (1.72e8, 0.08, 3.0, 18.0),
        "radius_km": 8100.0, "mass": 6.1e24, "gravity": 0.97, "density": 5.8,
        "temperature_c": 12.0, "atmo_density": 0.44, "rayleigh": 0.0065, "mie": 0.011,
        "traits": [TRAIT_CONSORTIUM, TRAIT_PRIMORDIAL_NET],
    },
    {
        "stem": "Skylands", "name": "Skylands", "planet_id": 22,
        "biom_type": BIOME_MOUNTAIN, "biom_full": "Drifting Archipelagos", "has_water": True,
        "color": (120, 160, 180, 255), "surface1": (72, 96, 64, 255),
        "surface2": (160, 140, 110, 255), "rock_tint": (200, 180, 140, 255),
        "orbit": (2.62e8, 0.26, 28.0, 61.0),
        "radius_km": 6900.0, "mass": 1.9e24, "gravity": 0.12, "density": 1.1,
        "temperature_c": 7.0, "atmo_density": 0.22, "rayleigh": 0.0025, "mie": 0.007,
        "traits": [TRAIT_TURBULENT_CRUST, TRAIT_SOLAR_STORMS],
    },
    {
        "stem": "Cometfall", "name": "Cometfall", "planet_id": 23,
        "biom_type": BIOME_POLAR, "biom_full": "Impact Glass", "has_water": False,
        "color": (180, 200, 220, 255), "surface1": (140, 160, 180, 255),
        "surface2": (60, 48, 40, 255), "rock_tint": (80, 120, 180, 255),
        "orbit": (4.55e8, 0.71, 52.0, 96.0),
        "radius_km": 3100.0, "mass": 2.4e24, "gravity": 0.68, "density": 6.4,
        "temperature_c": -140.0, "atmo_density": 0.04, "rayleigh": 0.0006, "mie": 0.015,
        "traits": [TRAIT_SOLAR_STORMS, TRAIT_CRYSTALLINE],
    },
    {
        "stem": "Forgefront", "name": "Forgefront", "planet_id": 24,
        "biom_type": BIOME_MOUNTAIN, "biom_full": "Spellstone Foundries", "has_water": False,
        "color": (96, 48, 36, 255), "surface1": (72, 36, 28, 255),
        "surface2": (40, 32, 48, 255), "rock_tint": (200, 80, 40, 255),
        "orbit": (2.28e8, 0.17, 13.0, 24.0),
        "radius_km": 5500.0, "mass": 5.8e24, "gravity": 1.28, "density": 7.1,
        "temperature_c": 48.0, "atmo_density": 0.31, "rayleigh": 0.0028, "mie": 0.01,
        "traits": [TRAIT_TURBULENT_CRUST, TRAIT_CRYSTALLINE],
    },
    {
        "stem": "Ruincity", "name": "Ruincity", "planet_id": 25,
        "biom_type": BIOME_MOUNTAIN, "biom_full": "Crooked Skyline", "has_water": False,
        "color": (64, 72, 48, 255), "surface1": (48, 54, 36, 255),
        "surface2": (88, 48, 96, 255), "rock_tint": (110, 100, 70, 255),
        "orbit": (2.95e8, 0.33, 21.0, 44.0),
        "radius_km": 4600.0, "mass": 4.1e24, "gravity": 0.58, "density": 5.3,
        "temperature_c": 8.0, "atmo_density": 0.27, "rayleigh": 0.0032, "mie": 0.013,
        "traits": [TRAIT_TURBULENT_CRUST, TRAIT_PRIMORDIAL_NET],
    },
    {
        "stem": "Synthgrid", "name": "Synthgrid", "planet_id": 26,
        "biom_type": BIOME_DEFAULT, "biom_full": "Neon Lattice", "has_water": False,
        "color": (255, 40, 140, 255), "surface1": (20, 16, 40, 255),
        "surface2": (40, 220, 255, 255), "rock_tint": (180, 60, 255, 255),
        "orbit": (2.12e8, 0.06, 7.0, 2.0),
        "radius_km": 4100.0, "mass": 3.3e24, "gravity": 0.84, "density": 4.9,
        "temperature_c": 21.0, "atmo_density": 0.26, "rayleigh": 0.002, "mie": 0.005,
        "traits": [TRAIT_CRYSTALLINE, TRAIT_CONSORTIUM],
    },
    {
        "stem": "Sandsea", "name": "Sandsea", "planet_id": 27,
        "biom_type": BIOME_DEFAULT, "biom_full": "Worm Dunes", "has_water": False,
        "color": (186, 148, 72, 255), "surface1": (160, 120, 56, 255),
        "surface2": (120, 88, 40, 255), "rock_tint": (200, 170, 90, 255),
        "orbit": (1.28e8, 0.04, 2.0, 22.0),
        "radius_km": 6000.0, "mass": 4.7e24, "gravity": 0.92, "density": 4.4,
        "temperature_c": 54.0, "atmo_density": 0.18, "rayleigh": 0.0018, "mie": 0.022,
        "traits": [TRAIT_SOLAR_STORMS, TRAIT_TURBULENT_CRUST],
    },
    {
        "stem": "Bladeworld", "name": "Bladeworld", "planet_id": 28,
        "biom_type": BIOME_POLAR, "biom_full": "Razor Ice", "has_water": False,
        "color": (200, 210, 220, 255), "surface1": (160, 170, 180, 255),
        "surface2": (80, 88, 96, 255), "rock_tint": (180, 190, 200, 255),
        "orbit": (3.35e8, 0.12, 18.0, 31.0),
        "radius_km": 3500.0, "mass": 6.6e24, "gravity": 1.42, "density": 9.8,
        "temperature_c": -62.0, "atmo_density": 0.14, "rayleigh": 0.0012, "mie": 0.006,
        "traits": [TRAIT_CRYSTALLINE, TRAIT_TURBULENT_CRUST],
    },
    {
        "stem": "Clockwork", "name": "Clockwork", "planet_id": 29,
        "biom_type": BIOME_MOUNTAIN, "biom_full": "Paradox Gears", "has_water": False,
        "color": (120, 96, 48, 255), "surface1": (88, 72, 36, 255),
        "surface2": (48, 40, 32, 255), "rock_tint": (160, 140, 80, 255),
        "orbit": (2.74e8, 0.38, 41.0, 163.0),
        "radius_km": 5000.0, "mass": 5.0e24, "gravity": 1.05, "density": 6.6,
        "temperature_c": 17.0, "atmo_density": 0.24, "rayleigh": 0.0024, "mie": 0.008,
        "traits": [TRAIT_CRYSTALLINE, TRAIT_SOLAR_STORMS],
    },
    {
        "stem": "Watcherwake", "name": "Watcherwake", "planet_id": 30,
        "biom_type": BIOME_SWAMP, "biom_full": "Gaze Fields", "has_water": True,
        "color": (72, 24, 36, 255), "surface1": (54, 18, 28, 255),
        "surface2": (28, 12, 40, 255), "rock_tint": (140, 40, 48, 255),
        "orbit": (3.88e8, 0.46, 39.0, 82.0),
        "radius_km": 6700.0, "mass": 8.2e24, "gravity": 0.71, "density": 5.9,
        "temperature_c": 6.0, "atmo_density": 0.41, "rayleigh": 0.004, "mie": 0.017,
        "traits": [TRAIT_PRIMORDIAL_NET, TRAIT_SOLAR_STORMS],
    },
    {
        "stem": "Fractalforest", "name": "Fractal Forest", "planet_id": 31,
        "biom_type": BIOME_SWAMP, "biom_full": "Chained Canopy", "has_water": True,
        "color": (48, 96, 52, 255), "surface1": (36, 78, 42, 255),
        "surface2": (88, 64, 40, 255), "rock_tint": (120, 160, 90, 255),
        "orbit": (2.08e8, 0.19, 15.0, 36.0),
        "radius_km": 5800.0, "mass": 3.4e24, "gravity": 0.45, "density": 2.7,
        "temperature_c": 17.0, "atmo_density": 0.38, "rayleigh": 0.0042, "mie": 0.009,
        "traits": [TRAIT_CONSORTIUM, TRAIT_PRIMORDIAL_NET],
    },
]

# VMAD (same layout as build.py)
VMAD_VERSION = 6
VMAD_OBJECT_FORMAT = 2
PROP_INT32 = 3


def _wstring(text: str) -> bytes:
    raw = text.encode("utf-8")
    return struct.pack("<H", len(raw)) + raw


def pack_vmad(script_name: str, props: list[tuple[str, int, object]] | None = None) -> bytes:
    props = props or []
    body = struct.pack("<hhh", VMAD_VERSION, VMAD_OBJECT_FORMAT, 1)
    body += _wstring(script_name)
    body += b"\x00"
    body += struct.pack("<H", len(props))
    for name, ptype, value in props:
        body += _wstring(name)
        body += bytes((ptype, 1))
        if ptype == PROP_INT32:
            body += struct.pack("<i", int(value))
        else:
            raise ValueError(f"unsupported VMAD property {ptype}")
    return body


def _attach_vmad(rec: Record, script: str, props: list[tuple[str, int, object]] | None = None) -> None:
    rec.subs.append(Sub(b"VMAD", pack_vmad(script, props)))
    rec.sync()


def _shell_points(radius: float, rings: list[tuple[float, int]]) -> list[tuple[float, float, float]]:
    ox, oy, oz = EDGE_ORIGIN
    pts: list[tuple[float, float, float]] = []
    for lat_deg, count in rings:
        lat = math.radians(lat_deg)
        cz = math.sin(lat)
        cr = math.cos(lat)
        for i in range(count):
            ang = (2.0 * math.pi * i / count) + (0.17 if lat_deg else 0.0)
            pts.append(
                (
                    ox + radius * cr * math.cos(ang),
                    oy + radius * cr * math.sin(ang),
                    oz + radius * cz,
                )
            )
    return pts


def _edge_curtain(
    next_id: Callable[[], int],
    *,
    warp_hazard: int,
    rift_hazard: int,
) -> list[Record]:
    """Visual fold around the system. Physics lives in Anchorage::EdgeWarp."""
    if not warp_hazard and not rift_hazard:
        return []
    refs: list[Record] = []
    shells = (
        (EDGE_INNER + (EDGE_OUTER - EDGE_INNER) * 0.22, [(0.0, 16), (42.0, 10), (-42.0, 10), (90.0, 1), (-90.0, 1)]),
        (EDGE_INNER + (EDGE_OUTER - EDGE_INNER) * 0.82, [(0.0, 20), (28.0, 8), (-28.0, 8)]),
    )
    n = 0
    for radius, rings in shells:
        for pos in _shell_points(radius, rings):
            base = rift_hazard if (n & 1) and rift_hazard else (warp_hazard or rift_hazard)
            refs.append(
                phzd(
                    f"Arc_REFR_EdgeWarp_{n:02d}",
                    next_id(),
                    base=base,
                    pos=pos,
                    scale=EDGE_HAZD_SCALE,
                    persistent=True,
                )
            )
            n += 1
    return refs


def _teeth_belt(
    next_id: Callable[[], int],
    *,
    sink_hazard: int,
    well_hazard: int,
) -> list[Record]:
    """Visual Gravity Teeth. Physics lives in Anchorage::TeethWarp."""
    base_a = sink_hazard or well_hazard
    base_b = well_hazard or sink_hazard
    if not base_a:
        return []
    ox, oy, oz = EDGE_ORIGIN
    refs: list[Record] = []
    for i in range(TEETH_COUNT):
        ang = (2.0 * math.pi * i / TEETH_COUNT)
        refs.append(
            phzd(
                f"Arc_REFR_Tooth_{i:02d}",
                next_id(),
                base=base_b if (i & 1) else base_a,
                pos=(
                    ox + TEETH_RADIUS * math.cos(ang),
                    oy + TEETH_RADIUS * math.sin(ang),
                    oz,
                ),
                scale=TEETH_HAZD_SCALE,
                persistent=True,
            )
        )
    return refs


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    warp_hazard: int = 0,
    rift_hazard: int = 0,
    sink_hazard: int = 0,
    well_hazard: int = 0,
) -> tuple[Record, list[Record], list[Record]]:
    kw_system = add(kywd(
        "KW_ChaosAnchorage",
        next_id(),
        type=KYWD_NONE,
        full="Chaos Anchorage",
        notes="Living chaos star system. Phase nodes, rift blossoms, gravity teeth.",
        color=(180, 40, 220, 0),
    ))
    kw_hull = add(kywd(
        "KW_BiometalHull",
        next_id(),
        type=KYWD_NONE,
        full="Biometal Hull",
        notes="Living hull. Crafted Conduit ship weapons require this; Starborn powers do not.",
        color=(80, 180, 90, 0),
    ))
    kw_poor = add(kywd(
        "KW_VeilNutrientPoor",
        next_id(),
        type=KYWD_NONE,
        full="Nutrient-Poor Crust",
        notes=(
            "Veil Nursery. Soil has almost no nitrogen or phosphorus. Iron and "
            "copper sit in the crust but not in a form roots can take, so plants "
            "hunt, fungi digest outward, and bacteria only live as symbionts."
        ),
        color=(72, 96, 48, 0),
    ))
    kw_hybrid = add(kywd(
        "KW_VeilHybridKingdoms",
        next_id(),
        type=KYWD_NONE,
        full="Blurred Kingdoms",
        notes=(
            "Veil Nursery. Fast rot, chaotic cycling, and mandatory symbiosis "
            "erase the line between plant, fungus, and animal. Hybrid bodies "
            "are the default, not the exception."
        ),
        color=(48, 160, 92, 0),
    ))
    add(avif(
        "Arc_AV_BiometalLevel",
        next_id(),
        full="Biometal Level",
        default=1.0,
        flags=AVFL_DEFAULT_1,
        type=AV_VARIABLE,
        minimum=1.0,
        maximum=20.0,
    ))

    add(star(
        "Arc_Star_ChaosAnchorage",
        next_id(),
        name="Chaos Anchorage",
        system_id=SYSTEM_ID,
        parsecs=(1.8, 0.0, 1.0),
        sun_preset=SUNP_VANILLA,
        catalogue="ANCH",
        color=(186, 72, 255, 255),
        keywords=[kw_system.form_id],
        full="Chaos Anchorage",
    ))

    # Surface biomes name the ecology. emit_landings packs PNDT PPBD paints
    # (unique paint id, BIOM RNAM, endemic fauna, palette flora).
    add(biom(
        "Arc_BIOM_VeilMire",
        next_id(),
        full="Veil Mire",
        biome_type=BIOME_SWAMP,
        has_water=True,
        color=(42, 86, 58, 255),
        keywords=[kw_system.form_id, kw_poor.form_id, kw_hybrid.form_id],
        terrain=landing_ground_spec("VeilNursery").palette,
    ))
    add(biom(
        "Arc_BIOM_VeilFungalWeft",
        next_id(),
        full="Fungal Weft",
        biome_type=BIOME_SWAMP,
        has_water=True,
        color=(88, 54, 112, 255),
        keywords=[kw_system.form_id, kw_hybrid.form_id],
        terrain=landing_ground_spec("VeilNursery").palette,
    ))
    add(biom(
        "Arc_BIOM_VeilAshCanopy",
        next_id(),
        full="Ash Canopy",
        biome_type=BIOME_MOUNTAIN,
        has_water=False,
        color=(96, 72, 58, 255),
        keywords=[kw_system.form_id, kw_poor.form_id],
        terrain=landing_ground_spec("VeilNursery").palette,
    ))

    add(planet(
        "Arc_Pndt_VeilNursery",
        next_id(),
        name="Veil Nursery",
        star_system_id=SYSTEM_ID,
        planet_id=1,
        body_type=BODY_PLANET,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        major_axis=VEIL_SEMI_MAJOR,
        minor_axis=VEIL_SEMI_MINOR,
        aphelion=VEIL_APHELION,
        eccentricity=VEIL_ECCENTRICITY,
        mean_orbit=VEIL_SEMI_MAJOR,
        axial_tilt=VEIL_TILT,
        radius_km=4120.0,
        mass=1.89e24,
        surface_gravity=0.78,
        density=6.4,
        temperature_c=29.0,
        atmosphere=ATMO_BLUE_DENSE,
        atmo_density=0.42,
        rayleigh=0.0035,
        mie=0.006,
        keywords=[
            kw_system.form_id,
            kw_poor.form_id,
            kw_hybrid.form_id,
            TRAIT_SOLAR_STORMS,
            TRAIT_TURBULENT_CRUST,
            TRAIT_PRIMORDIAL_NET,
            TRAIT_CONSORTIUM,
            TRAIT_CRYSTALLINE,
        ],
        full="Veil Nursery",
        **planet_biome_noise("VeilNursery"),
    ))
    add(planet(
        "Arc_Pndt_Midwife",
        next_id(),
        name="Midwife Station",
        star_system_id=SYSTEM_ID,
        planet_id=2,
        parent_planet_id=1,
        body_type=BODY_STATION,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        radius_km=18.0,
        surface_gravity=0.08,
        keywords=[kw_system.form_id],
        full="The Midwife Station",
    ))
    add(planet(
        "Arc_Pndt_ToothBelt",
        next_id(),
        name="Gravity Teeth",
        star_system_id=SYSTEM_ID,
        planet_id=3,
        body_type=BODY_ASTEROID_BELT,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        keywords=[kw_system.form_id],
        full="Gravity Teeth",
    ))
    add(planet(
        "Arc_Pndt_LeviathanWake",
        next_id(),
        name="Leviathan Wake",
        star_system_id=SYSTEM_ID,
        planet_id=4,
        body_type=BODY_ORBITAL,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        radius_km=220.0,
        keywords=[kw_system.form_id],
        full="Leviathan Wake",
    ))

    loc_sys = add(location(
        "Arc_Lctn_ChaosAnchorage",
        next_id(),
        full="Chaos Anchorage",
        star_id=SYSTEM_ID,
        planet_id=0,
        keywords=[kw_system.form_id],
    ))
    add(location(
        "Arc_Lctn_VeilNursery",
        next_id(),
        full="Veil Nursery",
        star_id=SYSTEM_ID,
        planet_id=1,
        parent=loc_sys.form_id,
        keywords=[kw_system.form_id, kw_poor.form_id, kw_hybrid.form_id],
    ))
    add(location(
        "Arc_Lctn_Midwife",
        next_id(),
        full="Midwife Station",
        star_id=SYSTEM_ID,
        planet_id=2,
        parent=loc_sys.form_id,
        keywords=[kw_system.form_id],
    ))

    marker_stat = add(stat("Arc_Stat_PhaseNode", next_id(), full="Phase Node"))
    salvage = add(acti(
        "Arc_ACTI_SalvageWreck",
        next_id(),
        full="Biometal Wreck",
        color=(80, 180, 90, 0),
    ))
    _attach_vmad(salvage, "arc_anchorageactivator", [("Mode", PROP_INT32, 0)])
    seed = add(acti(
        "Arc_ACTI_RiftSeed",
        next_id(),
        full="Rift Blossom",
        color=(180, 40, 220, 0),
    ))
    _attach_vmad(seed, "arc_anchorageactivator", [("Mode", PROP_INT32, 1)])
    gift = add(acti(
        "Arc_ACTI_ContractGift",
        next_id(),
        full="Midwife Contract",
        color=(220, 180, 60, 0),
    ))
    _attach_vmad(gift, "arc_anchorageactivator", [("Mode", PROP_INT32, 2)])

    add(gbfm(
        "Arc_GBFM_HatchlingHull",
        next_id(),
        template=GBFT_SPACESHIP,
        full="Hatchling Biometal Hull",
        keywords=[kw_hull.form_id, kw_system.form_id],
    ))

    fx = add(mgef(
        "Arc_MGEF_RiftWarp",
        next_id(),
        full="Rift Warp",
        desc="Tears a short-lived lane into Chaos Anchorage. The plugin spends essence; the script MoveTo's the ship.",
        archetype=ARCH_SCRIPT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_SELF,
        flags=MGEF_NO_HIT_EVENT | MGEF_NO_AREA | MGEF_FX_PERSIST,
        dual_cast_scale=1.0,
    ))
    _attach_vmad(fx, "arc_riftwarp")
    add(spel(
        "Arc_Spell_RiftWarp",
        next_id(),
        full="Rift Warp",
        desc="Open a rift lane to Chaos Anchorage. Costs Arcane Essence. Lockdown windows refuse inbound jumps.",
        effect=fx.form_id,
        magnitude=0,
        duration=1,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_SELF,
        keywords=[kw_system.form_id],
    ))

    space = cell(
        SPACE_CELL_EDID,
        next_id(),
        full="Chaos Anchorage",
        interior_type=CELL_TYPE_SPACE,
        # CELL record flag Is Unique. MoveTo rejects cross-cell arrivals
        # in instanceable space even when PNDT marks its orbit unique.
        record_flags=0x00000004,
        location=loc_sys.form_id,
        gravity_scale=0.15,
    )

    persist = [
        refr(
            "Arc_REFR_AnchorageWarp",
            next_id(),
            base=marker_stat.form_id,
            pos=(0.0, 0.0, 512.0),
            persistent=True,
            location=loc_sys.form_id,
        ),
        refr(
            "Arc_REFR_SalvageWreck",
            next_id(),
            base=salvage.form_id,
            pos=(420.0, -180.0, 40.0),
            persistent=True,
            location=loc_sys.form_id,
        ),
        refr(
            "Arc_REFR_RiftSeed",
            next_id(),
            base=seed.form_id,
            pos=(-260.0, 310.0, 80.0),
            persistent=True,
            location=loc_sys.form_id,
        ),
        refr(
            "Arc_REFR_ContractGift",
            next_id(),
            base=gift.form_id,
            pos=(80.0, 520.0, 24.0),
            persistent=True,
            location=loc_sys.form_id,
        ),
    ]
    persist.extend(
        _edge_curtain(
            next_id,
            warp_hazard=warp_hazard,
            rift_hazard=rift_hazard,
        )
    )
    persist.extend(
        _teeth_belt(
            next_id,
            sink_hazard=sink_hazard,
            well_hazard=well_hazard,
        )
    )
    return space, persist, []


def _orbit(semi: float, eccentricity: float, incline_deg: float, tilt_deg: float) -> dict:
    e = max(0.0, min(0.92, eccentricity))
    return {
        "major_axis": semi,
        "minor_axis": semi * math.sqrt(1.0 - e * e),
        "aphelion": semi * (1.0 + e),
        "eccentricity": e,
        "incline": math.radians(incline_deg),
        "mean_orbit": semi,
        "axial_tilt": math.radians(tilt_deg),
    }


def _twisted_world(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    stem: str,
    name: str,
    planet_id: int,
    loc_system: int,
    kw_system: int,
    kw_twist: int,
    biom_type: int,
    biom_full: str,
    has_water: bool,
    color: tuple[int, int, int, int],
    surface1: tuple[int, int, int, int],
    surface2: tuple[int, int, int, int],
    rock_tint: tuple[int, int, int, int],
    orbit: dict,
    radius_km: float,
    mass: float,
    gravity: float,
    density: float,
    temperature_c: float,
    atmo_density: float,
    rayleigh: float,
    mie: float,
    traits: list[int],
    extra_kw: list[int] | None = None,
    atmosphere: int = ATMO_BLUE_DENSE,
) -> None:
    """One twisted-physics world. Survey numbers are allowed to contradict."""
    kws = [kw_system, kw_twist, *(extra_kw or [])]
    gs = landing_ground_spec(stem, biom_type)
    add(biom(
        f"Arc_BIOM_{stem}",
        next_id(),
        full=biom_full,
        biome_type=biom_type,
        has_water=has_water,
        water=gs.water_form if has_water else 0,
        water_material=gs.water_mat if has_water else "",
        color=color,
        surface1=surface1,
        surface2=surface2,
        rock_tint=rock_tint,
        keywords=kws,
        terrain=gs.palette,
    ))
    add(planet(
        f"Arc_Pndt_{stem}",
        next_id(),
        name=name,
        star_system_id=SYSTEM_ID,
        planet_id=planet_id,
        body_type=BODY_PLANET,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        radius_km=radius_km,
        mass=mass,
        surface_gravity=gravity,
        density=density,
        temperature_c=temperature_c,
        atmosphere=atmosphere,
        atmo_density=atmo_density,
        rayleigh=rayleigh,
        mie=mie,
        keywords=[kw_system, kw_twist, *traits, *(extra_kw or [])],
        full=name,
        **orbit,
        **planet_biome_noise(stem),
    ))
    add(location(
        f"Arc_Lctn_{stem}",
        next_id(),
        full=name,
        star_id=SYSTEM_ID,
        planet_id=planet_id,
        parent=loc_system,
        keywords=kws,
    ))


def emit_source(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    loc_system: int,
    kw_system: int,
    source_items: list[int],
    source_npcs: list[int],
) -> list[Record]:
    """Auction, Choir, Foldwake, twisted worlds, source catalogs.

    Appended after Veil fauna so earlier FormIDs stay put. Taming is not
    authored here — Xeno Master already injects the endemic NPCs.

    Twisted-physics bodies after Foldwake:
      Patchwork, Skyneedle, Hollowmere, Fluxmere, Pyrezero, Alkahest,
      Shattercrust, then draft worlds 14–31 (Inversion Sea through
      Fractal Forest).
    """
    kw_twist = add(kywd(
        "KW_TwistedPhysics",
        next_id(),
        type=KYWD_NONE,
        full="Twisted Physics",
        notes=(
            "Chaos Anchorage. Rift currents let orbital mass, surface gravity, "
            "and seasonal clocks disagree. Worlds with this keyword are allowed "
            "to be physically illegal by vanilla survey standards."
        ),
        color=(160, 48, 220, 0),
    ))
    kw_crust = add(kywd(
        "KW_XenocrustReserve",
        next_id(),
        type=KYWD_NONE,
        full="Xenocrust Reserve",
        notes=(
            "Cold Chaos Anchorage crusts. Carbon life stays on Veil Nursery "
            "(liquid water, oxygen). Silicon biochemistry is Pyrezero: "
            "reducing methane air and methane–ethane solvent, never H2O. "
            "A later hot-silicate world would use sulfuric solvent. PPBD "
            "fauna is empty until the ceramic-organism pass."
        ),
        color=(180, 220, 255, 0),
    ))
    kw_silicon = add(kywd(
        "KW_Chemosilicon",
        next_id(),
        type=KYWD_NONE,
        full="Chemosilicon Biosphere",
        notes=(
            "Pyrezero. Silane / organosilicon polymers in methane–ethane "
            "solvent. No liquid water, no free oxygen. Producers are vent "
            "mats that fix silane gas; plankton are porous silicate shells "
            "in the lakes; grazers and filter-feeders are slow ceramic bodies; "
            "predators use brief catalytic heat; decomposers etch tissue back "
            "to silanes. PPBD fauna is empty until those organisms are built."
        ),
        color=(72, 88, 160, 0),
    ))

    def _cold_kw(stem: str) -> list[int]:
        kws = [kw_crust.form_id] if stem in COLD_XENOCRUST_STEMS else []
        if stem == SILICON_BIOSPHERE_STEM:
            kws.append(kw_silicon.form_id)
        return kws

    add(biom(
        "Arc_BIOM_Foldwake",
        next_id(),
        full="Foldwake Scarp",
        biome_type=BIOME_MOUNTAIN,
        has_water=False,
        color=(72, 40, 96, 255),
        keywords=[kw_system, kw_twist.form_id],
        terrain=landing_ground_spec("Foldwake").palette,
    ))

    add(planet(
        "Arc_Pndt_Choir",
        next_id(),
        name="Choir of Veins",
        star_system_id=SYSTEM_ID,
        planet_id=5,
        body_type=BODY_STATION,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        radius_km=12.0,
        surface_gravity=0.05,
        keywords=[kw_system],
        full="The Choir of Veins",
    ))
    add(planet(
        "Arc_Pndt_Foldwake",
        next_id(),
        name="Foldwake",
        star_system_id=SYSTEM_ID,
        planet_id=6,
        body_type=BODY_PLANET,
        space_cell=SPACE_CELL_EDID,
        unique_cell=True,
        major_axis=FOLD_SEMI_MAJOR,
        minor_axis=FOLD_SEMI_MINOR,
        aphelion=FOLD_APHELION,
        eccentricity=FOLD_ECCENTRICITY,
        incline=FOLD_INCLINE,
        mean_orbit=FOLD_SEMI_MAJOR,
        axial_tilt=FOLD_TILT,
        radius_km=8900.0,
        mass=3.1e24,
        surface_gravity=1.85,
        density=2.1,
        temperature_c=71.0,
        atmosphere=ATMO_BLUE_DENSE,
        atmo_density=0.08,
        rayleigh=0.001,
        mie=0.012,
        keywords=[
            kw_system,
            kw_twist.form_id,
            TRAIT_SOLAR_STORMS,
            TRAIT_TURBULENT_CRUST,
            TRAIT_CRYSTALLINE,
        ],
        full="Foldwake",
        **planet_biome_noise("Foldwake"),
    ))

    add(location(
        "Arc_Lctn_Choir",
        next_id(),
        full="Choir of Veins",
        star_id=SYSTEM_ID,
        planet_id=5,
        parent=loc_system,
        keywords=[kw_system],
    ))
    add(location(
        "Arc_Lctn_Foldwake",
        next_id(),
        full="Foldwake",
        star_id=SYSTEM_ID,
        planet_id=6,
        parent=loc_system,
        keywords=[kw_system, kw_twist.form_id],
    ))

    # Magi-Tech bizarrePlanets.lua → Chaos Anchorage.
    # Already in-system: Veil Nursery (BIOLOGICAL_ANOMALY), Gravity Teeth
    # (GRAVITY_ANOMALY), Foldwake (TEMPORAL_DISTORTION).
    _twisted_world(
        add, next_id,
        stem="Patchwork",
        name="Patchwork",
        planet_id=7,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_SWAMP,
        biom_full="Shattered Biomes",
        has_water=True,
        color=(86, 72, 48, 255),
        surface1=(64, 88, 52, 255),
        surface2=(120, 78, 40, 255),
        rock_tint=(48, 96, 110, 255),
        orbit=_orbit(2.05e8, 0.22, 8.0, 64.0),
        radius_km=5100.0,
        mass=4.4e24,
        gravity=0.91,
        density=3.8,
        temperature_c=18.0,
        atmo_density=0.36,
        rayleigh=0.004,
        mie=0.009,
        traits=[TRAIT_SOLAR_STORMS, TRAIT_CONSORTIUM],
    )
    _twisted_world(
        add, next_id,
        stem="Skyneedle",
        name="Skyneedle",
        planet_id=8,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_MOUNTAIN,
        biom_full="Needles and Voids",
        has_water=False,
        color=(118, 96, 78, 255),
        surface1=(92, 72, 58, 255),
        surface2=(54, 46, 40, 255),
        rock_tint=(168, 140, 110, 255),
        orbit=_orbit(2.55e8, 0.11, 19.0, 72.0),
        radius_km=7200.0,
        mass=2.2e24,
        gravity=2.15,
        density=1.4,
        temperature_c=-12.0,
        atmo_density=0.11,
        rayleigh=0.0015,
        mie=0.004,
        traits=[TRAIT_TURBULENT_CRUST, TRAIT_CRYSTALLINE],
        extra_kw=_cold_kw("Skyneedle"),
    )
    _twisted_world(
        add, next_id,
        stem="Hollowmere",
        name="Hollowmere",
        planet_id=9,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_MOUNTAIN,
        biom_full="Cavern Skin",
        has_water=False,
        color=(36, 42, 58, 255),
        surface1=(28, 32, 44, 255),
        surface2=(18, 22, 30, 255),
        rock_tint=(88, 120, 140, 255),
        orbit=_orbit(3.05e8, 0.19, 6.0, 14.0),
        radius_km=9800.0,
        mass=9.4e23,
        gravity=0.18,
        density=0.42,
        temperature_c=4.0,
        atmo_density=0.55,
        rayleigh=0.002,
        mie=0.011,
        traits=[TRAIT_TURBULENT_CRUST, TRAIT_PRIMORDIAL_NET],
    )
    _twisted_world(
        add, next_id,
        stem="Fluxmere",
        name="Fluxmere",
        planet_id=10,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_OCEAN,
        biom_full="Impossible Flow",
        has_water=True,
        color=(32, 78, 110, 255),
        surface1=(24, 64, 96, 255),
        surface2=(48, 36, 72, 255),
        rock_tint=(180, 90, 40, 255),
        orbit=_orbit(1.88e8, 0.31, 27.0, 41.0),
        radius_km=6300.0,
        mass=6.8e24,
        gravity=0.22,
        density=7.9,
        temperature_c=11.0,
        atmo_density=0.48,
        rayleigh=0.006,
        mie=0.014,
        traits=[TRAIT_SOLAR_STORMS, TRAIT_PRIMORDIAL_NET],
    )
    _twisted_world(
        add, next_id,
        stem="Pyrezero",
        name="Cryosil Prime",
        planet_id=11,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_POLAR,
        biom_full="Methane Sea",
        has_water=True,
        color=(168, 96, 40, 255),
        surface1=(48, 56, 72, 255),
        surface2=(24, 80, 64, 255),
        rock_tint=(160, 140, 200, 255),
        orbit=_orbit(4.15e8, 0.44, 33.0, 118.0),
        radius_km=4700.0,
        mass=3.6e24,
        gravity=1.12,
        density=5.1,
        temperature_c=-125.0,
        atmo_density=0.88,
        rayleigh=0.0028,
        mie=0.026,
        atmosphere=ATMO_ORANGE_DENSE,
        traits=[TRAIT_SOLAR_STORMS, TRAIT_CRYSTALLINE, TRAIT_PRIMORDIAL_NET],
        extra_kw=_cold_kw("Pyrezero"),
    )
    pyre_gs = landing_ground_spec("Pyrezero")
    pyre_kw = [
        kw_system,
        kw_twist.form_id,
        kw_crust.form_id,
        kw_silicon.form_id,
    ]
    add(biom(
        "Arc_BIOM_PyreVentWeft",
        next_id(),
        full="Vent Weft",
        biome_type=BIOME_MOUNTAIN,
        has_water=False,
        color=(48, 36, 96, 255),
        surface1=(24, 80, 64, 255),
        surface2=(88, 48, 140, 255),
        rock_tint=(160, 140, 200, 255),
        keywords=pyre_kw,
        terrain=pyre_gs.palette,
    ))
    add(biom(
        "Arc_BIOM_PyreShore",
        next_id(),
        full="Methane Shore",
        biome_type=BIOME_POLAR,
        has_water=True,
        water=WATR_OVERLAY_METHANE,
        water_material=JNAM_OVERLAY_POLAR,
        color=(40, 64, 96, 255),
        surface1=(36, 72, 88, 255),
        surface2=(168, 96, 40, 255),
        rock_tint=(140, 160, 180, 255),
        keywords=pyre_kw,
        terrain=pyre_gs.palette,
    ))
    add(biom(
        "Arc_BIOM_PyreFog",
        next_id(),
        full="Ammonia Fog Basin",
        biome_type=BIOME_POLAR,
        has_water=False,
        color=(72, 96, 110, 255),
        surface1=(48, 80, 96, 255),
        surface2=(140, 180, 200, 255),
        rock_tint=(180, 200, 210, 255),
        keywords=pyre_kw,
        terrain=pyre_gs.palette,
    ))
    add(biom(
        "Arc_BIOM_PyrePlains",
        next_id(),
        full="Silicate Plains",
        biome_type=BIOME_MOUNTAIN,
        has_water=False,
        color=(140, 120, 88, 255),
        surface1=(96, 88, 72, 255),
        surface2=(48, 56, 72, 255),
        rock_tint=(180, 160, 140, 255),
        keywords=pyre_kw,
        terrain=pyre_gs.palette,
    ))
    emit_cryosil(
        add,
        next_id,
        kw_system=kw_system,
        kw_crust=kw_crust.form_id,
        kw_silicon=kw_silicon.form_id,
    )
    _twisted_world(
        add, next_id,
        stem="Alkahest",
        name="Alkahest",
        planet_id=12,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_SWAMP,
        biom_full="Living Stone",
        has_water=True,
        color=(96, 48, 72, 255),
        surface1=(72, 40, 58, 255),
        surface2=(120, 88, 36, 255),
        rock_tint=(64, 160, 90, 255),
        orbit=_orbit(2.72e8, 0.27, 14.0, 55.0),
        radius_km=5400.0,
        mass=5.1e24,
        gravity=0.74,
        density=2.9,
        temperature_c=36.0,
        atmo_density=0.33,
        rayleigh=0.003,
        mie=0.01,
        traits=[TRAIT_CONSORTIUM, TRAIT_TURBULENT_CRUST],
    )
    _twisted_world(
        add, next_id,
        stem="Shattercrust",
        name="Shattercrust",
        planet_id=13,
        loc_system=loc_system,
        kw_system=kw_system,
        kw_twist=kw_twist.form_id,
        biom_type=BIOME_MOUNTAIN,
        biom_full="Fractured Geometry",
        has_water=False,
        color=(48, 28, 72, 255),
        surface1=(36, 22, 58, 255),
        surface2=(88, 40, 96, 255),
        rock_tint=(200, 160, 255, 255),
        orbit=_orbit(3.62e8, 0.67, 48.0, 88.0),
        radius_km=3900.0,
        mass=8.8e24,
        gravity=0.41,
        density=11.2,
        temperature_c=-6.0,
        atmo_density=0.19,
        rayleigh=0.0022,
        mie=0.007,
        traits=[TRAIT_CRYSTALLINE, TRAIT_PRIMORDIAL_NET],
        extra_kw=_cold_kw("Shattercrust"),
    )

    for spec in ALT_UNIVERSE_WORLDS:
        world = dict(spec)
        semi, ecc, inc, tilt = world.pop("orbit")
        _twisted_world(
            add, next_id,
            loc_system=loc_system,
            kw_system=kw_system,
            kw_twist=kw_twist.form_id,
            orbit=_orbit(semi, ecc, inc, tilt),
            extra_kw=_cold_kw(world["stem"]),
            **world,
        )

    auction = add(acti(
        "Arc_ACTI_AuctionFind",
        next_id(),
        full="Drifting Bazaar",
        color=(220, 160, 40, 0),
    ))
    _attach_vmad(auction, "arc_anchorageactivator", [("Mode", PROP_INT32, 3)])
    choir = add(acti(
        "Arc_ACTI_ChoirVeins",
        next_id(),
        full="Choir of Veins",
        color=(140, 40, 200, 0),
    ))
    _attach_vmad(choir, "arc_anchorageactivator", [("Mode", PROP_INT32, 4)])

    add(flst(
        "Arc_FLST_AnchorageSource",
        next_id(),
        *source_items,
        full="Anchorage Source Catalog",
    ))
    add(flst(
        "Arc_FLST_AnchorageFauna",
        next_id(),
        *source_npcs,
        full="Anchorage Fauna Catalog",
    ))

    persist = [
        refr(
            "Arc_REFR_AuctionBazaar",
            next_id(),
            base=auction.form_id,
            pos=(640.0, 40.0, 24.0),
            persistent=True,
            location=loc_system,
        ),
        refr(
            "Arc_REFR_ChoirVeins",
            next_id(),
            base=choir.form_id,
            pos=(-420.0, 680.0, 60.0),
            persistent=True,
            location=loc_system,
        ),
    ]
    return persist


def landing_stems() -> list[str]:
    """Veil Nursery + Foldwake + Magi-Tech / ALT BODY_PLANET stems."""
    return list(_CORE_LANDING_STEMS) + [w["stem"] for w in ALT_UNIVERSE_WORLDS]


def _landing_biomes(stem: str) -> list[str]:
    if stem == "VeilNursery":
        return list(_VEIL_LANDING_BIOMES)
    if stem == SILICON_BIOSPHERE_STEM:
        return list(_PYRE_LANDING_BIOMES)
    return [f"Arc_BIOM_{stem}"]


LANDING_XENOS = {
    "Foldwake": ("Arc_NPC_RatSwarm",),
    "Patchwork": ("Arc_NPC_RatSwarm", "Arc_NPC_ThornquillRat"),
    "Hollowmere": ("Arc_NPC_ThornquillRat",),
    "Shattercrust": ("Arc_NPC_ThornquillRat",),
}


def _landing_fauna(by_edid: dict[str, Record], stem: str) -> list[int]:
    """Endemic NPC FormIDs for PPBD."""
    if stem == "VeilNursery":
        keys = _VEIL_PPBD_FAUNA
    elif stem == SILICON_BIOSPHERE_STEM:
        keys = _PYRE_PPBD_FAUNA
    else:
        keys = LANDING_XENOS.get(stem, ())
    return [by_edid[edid].form_id for edid in keys if edid in by_edid]


def _landing_flora(
    stem: str,
    kind: str,
    by_edid: dict[str, Record] | None = None,
) -> list[tuple[int, int, int]]:
    """PPBD flora. Carbon Huygens flora is Veil only. Cryosil uses silicrete."""
    if stem == "VeilNursery":
        return planet_ppbd_flora(kind)
    if stem == SILICON_BIOSPHERE_STEM and by_edid:
        flor = by_edid.get(PYRE_FLOR_EDID)
        resin = by_edid.get(PYRE_RESIN_EDID)
        if flor and resin:
            return [(flor.form_id, resin.form_id, 100)]
    return []


def _biom_rnam(rec: Record) -> int:
    blob = rec.sub(b"RNAM")
    if blob and len(blob) >= 4:
        return struct.unpack_from("<I", blob, 0)[0]
    return 0


def _landing_biom_type(stem: str) -> int | None:
    if stem == "VeilNursery":
        return BIOME_SWAMP
    if stem == "Foldwake":
        return BIOME_DEFAULT
    if stem == SILICON_BIOSPHERE_STEM:
        return BIOME_POLAR
    for world in ALT_UNIVERSE_WORLDS:
        if world["stem"] == stem:
            return int(world["biom_type"])
    return None


def _planet_id(rec: Record) -> int:
    after = False
    for sub in rec.subs:
        if sub.tag == b"BDST":
            after = True
            continue
        if after and sub.tag == b"GNAM" and len(sub.data) >= 12:
            return struct.unpack_from("<III", sub.data, 0)[2]
    return 0


# Pins checked in game (latitude, longitude in degrees). The overlay block is
# laid flat at the planet's height under the pin, so a pin on a hillside leaves
# the pad on a butte: Foldwake's computed pin (-4, 42) put the pad at z 85 with
# the ground 250 m east at z 23; at (-4, 60) pad and ground are within 4 m
# (bot runs foldwake_terraces_20261205-003401 and -005405). Installed plugins
# are moved with pin_landing_worlds.py --move.
LANDING_PIN_DEGREES: dict[str, tuple[float, float]] = {
    "Foldwake": (-4.0, 60.0),
}


def _landing_pin(planet_id: int) -> tuple[float, float]:
    """Deterministic lat/lon (radians) so pins do not stack on the globe."""
    lat = math.radians(((planet_id * 11) % 140) - 70)
    lon = math.radians(((planet_id * 37) % 360) - 180)
    return lat, lon


def _landing_full(stem: str) -> str:
    if stem == "VeilNursery":
        return "Veil Nursery"
    if stem == SILICON_BIOSPHERE_STEM:
        return "Cryosil Prime"
    for spec in ALT_UNIVERSE_WORLDS:
        if spec["stem"] == stem:
            return str(spec["name"])
    return stem


def emit_landings(
    next_id: Callable[[], int],
    *,
    records: dict[str, list[Record]],
    master: Path,
    write_assets: bool = True,
    assets_dir: Path | None = None,
) -> tuple[list[bytes], int]:
    """Per-planet overlay landing WRLDs + unique SFBK/BTD/SFTR + CNAM/PPBD/PCCC.

    Appended after Veil fauna / emit_source so earlier FormIDs stay put.
    Returns `pack_world` bundles for a top-level WRLD GRUP. Unique-cell
    space cells stay the orbit encounter; walkable ground is the overlay.
    Each landing gets its own SFBK (`Arc_SFBK_{stem}Landing`), loose BTD
    (`Data/Terrain/Arc_{stem}Landing.btd`), SFTR (`Arc_SFTR_{stem}Landing`),
    and Houdini PCCC names (`Arc_{stem}PlanetData` / unique .hda path) plus
    named PSI_PRESET opvalues (`planet_name`, biomecount, rock_*, ocean) —
    named-field factories, no vanilla overlay/tree clone.
    """
    by_edid = {
        r.editor_id: r
        for sig in ("PNDT", "BIOM", "LCTN", "NPC_", "ACTI")
        for r in records.get(sig, [])
    }
    pccc_lin, _, model = load_houdini_donor(master)
    pccc_by = {landing_houdini_donor("swamp"): pccc_lin}
    data_dir = Path(master).resolve().parent
    ba2 = data_dir / SFBK_PCM_BA2_NAME
    bundles: list[bytes] = []
    packed_n = 0
    for stem in landing_stems():
        pndt = by_edid.get(f"Arc_Pndt_{stem}")
        if pndt is None:
            continue
        loc = by_edid.get(f"Arc_Lctn_{stem}")
        loc_id = loc.form_id if loc else 0
        biom_recs = []
        for bedid in _landing_biomes(stem):
            brec = by_edid.get(bedid)
            if brec:
                biom_recs.append(brec)
        if not biom_recs:
            continue
        pid = _planet_id(pndt) or 1
        lat, lon = _landing_pin(pid)
        if stem in LANDING_PIN_DEGREES:
            lat, lon = (math.radians(v) for v in LANDING_PIN_DEGREES[stem])
        anam = landing_btd_anam(stem)
        ground_spec = landing_ground_spec(stem, _landing_biom_type(stem))
        if write_assets:
            # Terrain files are build products: they go to `assets_dir` (staging), never Data.
            dest = (assets_dir or data_dir) / "Terrain" / anam.replace("\\", "/").rsplit("/", 1)[-1]
            ensure_landing_btd(
                dest,
                ba2=ba2,
                inner_name=landing_btd_donor(stem),
                spec=ground_spec,
            )
        donor = load_sftr_donor(master, landing_sftr_donor(stem))
        sftr = surface_tree(
            landing_sftr_edid(stem),
            next_id(),
            nam1=landing_sftr_nam1(_landing_full(stem)),
            layers=donor["layers"],
            edge=donor["edge"],
            cnam=donor["cnam"],
        )
        records.setdefault("SFTR", []).append(sftr)
        fnam, nam4 = overlay_ground_fields(ground_spec)
        sfbk = overlay_block(
            landing_sfbk_edid(stem),
            next_id(),
            btd_path=anam,
            fnam=fnam,
            nam4=nam4,
            # Every planet-pinned vanilla overlay block names its base block (NAM5);
            # PCMShipLanding01, the layout copied here, uses OverlayBlockLandingOverlay05.
            nested_block=0x0007F56F,
        )
        records.setdefault("SFBK", []).append(sfbk)
        world, persist_cell, exteriors, persist_refs = landing_world(
            stem,
            next_id,
            full=_landing_full(stem),
            location=loc_id,
            gravity=1.0,
            surface_block=sfbk.form_id,
            spec=ground_spec,
            star_id=SYSTEM_ID,
            planet_id=pid,
        )
        if stem == SILICON_BIOSPHERE_STEM:
            persist_refs.extend(
                cryosil_landing_achrs(next_id, by_edid, location=loc_id)
            )
        # Veil Nursery: pad → ArcCELLVeilMire cave (Mode 2). Descent Mode 0
        # lands on COC; cave Return Mode 1 climbs back to the pad.
        if stem == "VeilNursery":
            cave_acti = by_edid.get("Arc_ACTI_VeilCaveMouth")
            if cave_acti is not None:
                persist_refs.append(
                    refr(
                        "Arc_REFR_VeilCaveMouth",
                        next_id(),
                        base=cave_acti.form_id,
                        pos=(42.0, 52.0, float(ground_spec.z)),
                        persistent=True,
                        location=loc_id,
                    )
                )
        # PPBD chances: first biome takes the remainder so they sum to 100.
        n_biom = len(biom_recs)
        if n_biom == 1:
            chances = [100.0]
        elif n_biom == 2:
            chances = [60.0, 40.0]
        else:
            head = [max(10.0, 100.0 / n_biom) for _ in biom_recs[:-1]]
            chances = head + [max(1.0, 100.0 - sum(head))]
        kind = biom_terrain_kind(
            ground_spec.palette,
            _landing_biom_type(stem) or BIOME_DEFAULT,
        )
        fauna = _landing_fauna(by_edid, stem)
        flora = _landing_flora(stem, kind, by_edid)
        ocean = kind == "ocean"
        donor_edid = landing_houdini_donor(kind)
        if donor_edid not in pccc_by:
            pccc_by[donor_edid] = load_houdini_donor(master, donor_edid)[0]
        pccc = pccc_by[donor_edid]
        ppbds = []
        for slot, (brec, chance) in enumerate(zip(biom_recs, chances, strict=True)):
            rsgd = 0 if ocean else _biom_rnam(brec)
            ppbds.append(
                pack_ppbd(
                    brec.form_id,
                    chance,
                    paint_id=ppbd_paint_id(stem, slot),
                    resource_gen=rsgd,
                    fauna=[] if ocean else fauna,
                    flora=[] if ocean else flora,
                )
            )
        apply_planet_landing(
            pndt,
            wrld_id=world.form_id,
            lat=lat,
            lon=lon,
            surface_tree=sftr.form_id,
            ppbd_blobs=ppbds,
            pccc=rewrite_houdini_pccc(
                pccc,
                component_idx=landing_pccc_idx(stem),
                hda_path=landing_hda_path(stem),
                asset_name=landing_hda_asset(stem),
                preset=landing_houdini_preset(
                    kind,
                    planet_name=_landing_full(stem),
                    biome_count=n_biom,
                    stem=stem,
                ),
            ),
            model=model,
        )
        bundles.append(
            pack_world(
                world,
                persistent=persist_cell,
                persistent_refs=persist_refs,
                cells=exteriors,
            )
        )
        packed_n += count_world_pack(persistent_refs=persist_refs, cells=exteriors)
    return bundles, packed_n

