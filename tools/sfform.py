"""Named-field record authoring for Starfield plugins.

sfplugin.py is the binary container (headers, GRUP, TES4). This module writes
*inside* a record: subrecords and known structs, from values, with no template.

Where the layouts come from (since 2026-12-04): the struct tables (SPIT, MGEF_DATA,
WDMG, ...) are built from PluginForge's measured fields when this module is
imported (pf_layouts.py; docs/pf_layout_check.md compares them with the tables
that used to be written out here after xEdit and CommonLibSF). The subrecords a
factory writes one value at a time are held against PluginForge and the game's
own records by pf_factory_check.py (docs/pf_factory_check.md). What is still
decided here by hand: which subrecords a factory writes, their defaults, and
ready-made byte blocks copied from shipped records. Every plugin a builder
writes is mended and checked by PluginForge afterwards (pforge_gate.py).

Records whose art lives in undecoded BFCB/PTCL/REFL/PCCC blobs (WEAP, EXPL,
PROJ, HAZD, EFSH, OMOD, SUNP, ATMO, Houdini stars/planets) can still be cloned
for the art and then patched through the same named fields.

Space / ship / creature / gun factories (measured on SolStar, JemisonPlanetData,
SpaceshipCannon01, Eon, PCM_Kumasi_Kumasi-I_Critter01, CCT_DummyRace,
Skin_HopperA_AAhopper, DefaultCombatStyle, dtEnergy, PlayerFaction):

    star, planet, location, sun_preset_from_record
    ammo, omod, ship_part, gun_part, armor_part, pack_omod_property, pack_obts
    weap, weapon_from_record, ship_weapon_from_record
    gbfm, gbft, ship_from_record
    npc, creature, npc_from_record, race, race_from_record, lvln
    armo, arma, dmgt, clas, fact, csty, lvli
    misc, keym, book, alch, ench, stat, acti, cont, amdl, ipds, equp, ires, furn
    pack, perk, bptd, ipct, idle, idlm, ligh, cell, movt, flor, pack_ctda
    wrld, landing_wrld, overlay_block, surface_tree, refr, achr, pack_xtel, pack_xesp, pack_world, pack_interiors
    lvsc, lvlb, flst, glob, biom, pkin

    from sfform import Form, kywd, avif, spel, mgef, cobj, quest, patch
    from sfform import star, planet, weap, npc, creature, race, ammo
    from sfform import armo, fact, csty, gun_part
"""
from __future__ import annotations

import hashlib
import math
import re
import struct
from collections import Counter
from dataclasses import dataclass, replace
from functools import lru_cache
from pathlib import Path

from sfplugin import (  # noqa: E402
    FLAG_COMPRESSED,
    FLAG_DISABLED,
    FLAG_PERSISTENT,
    HEADER_FORM_VERSION,
    Record,
    Sub,
    encode_subs,
    new_record,
    pack_interiors,
    pack_world,
    zstring,
)

# Starfield.esm FormIDs used when a SPEL/MGEF needs a vanilla hook.
EQUP_EITHER_HAND = 0x00013F44
EQUP_BOTH_HANDS = 0x00013F45  # CombatKnife / RescueAxe ETYP
EQUP_SPACESHIP_WEAPON = 0x00000046  # SpaceshipCannon01 ETYP
MAAM_MELEE_BASE = 0x001E810B  # MeleeBase_AA (WAIM.melee_aim)
AVIF_HEALTH = 0x000002D4
GBFT_SPACESHIP = 0x0000346E         # Generic Base Form Template "Spaceship"

# PNDT body CNAM (xEdit Body type)
BODY_UNDEFINED = 0
BODY_STAR = 1
BODY_PLANET = 2
BODY_MOON = 3
BODY_ORBITAL = 4
BODY_ASTEROID_BELT = 5
BODY_STATION = 6

# BIOM.TNAM
BIOME_DEFAULT = 0
BIOME_OCEAN = 1
BIOME_POLAR = 2
BIOME_MOUNTAIN = 3
BIOME_SWAMP = 4
BIOME_ARCHIPELAGO = 5
BIOME_GAS_GIANT = 6

# LVLB.LVLF
LVLF_CALC_ALL_LEVELS = 0x0001
LVLF_CALC_EACH = 0x0002
LVLF_CALC_ALL = 0x0004
LVLF_ALLOW_SHIFT_UP = 0x0040
LVLF_DO_ALL_BEFORE_REPEAT = 0x0100
LVLF_SPACESHIP_BASE_FORMS = 0x0200

# WEAP.WGEN type (wbTypeEnum). 1–6 measured on CombatKnife / PainBlade /
# RescueAxe; 9–12 already used by Conduit guns and ship cannons.
WEAPON_UNARMED = 0
WEAPON_ONEHAND_SWORD = 1
WEAPON_ONEHAND_DAGGER = 2
WEAPON_ONEHAND_AXE = 3
WEAPON_ONEHAND_MACE = 4
WEAPON_TWOHAND_SWORD = 5
WEAPON_TWOHAND_AXE = 6
WEAPON_BOW = 7
WEAPON_STAFF = 8
WEAPON_GUN = 9
WEAPON_GRENADE = 10
WEAPON_MINE = 11
WEAPON_MOUNTED = 12  # ship guns

# WMEL.attack_speed (FO4 / Starfield melee rate enum)
MELEE_ATTACK_VERY_SLOW = 0
MELEE_ATTACK_SLOW = 1
MELEE_ATTACK_AVERAGE = 2
MELEE_ATTACK_FAST = 3
MELEE_ATTACK_VERY_FAST = 4

# WEAP.WFIR firing type
FIRE_SINGLE = 0
FIRE_BURST = 1
FIRE_AUTO = 2

# NPC_.ACBS flags
NPC_FEMALE = 1 << 0
NPC_ESSENTIAL = 1 << 1
NPC_RESPAWN = 1 << 3
NPC_UNIQUE = 1 << 5
NPC_PC_LEVEL_MULT = 1 << 7
NPC_PROTECTED = 1 << 11
NPC_SUMMONABLE = 1 << 14
NPC_SIMPLE_ACTOR = 1 << 20
NPC_GHOST = 1 << 29
NPC_INVULNERABLE = 1 << 31

# Handheld gun equip slot (Eon / BigBang ETYP).
EQUP_GUN = 0x0004334D
# CombatKnife / RescueAxe ETYP.
EQUP_BOTH_HANDS = 0x00013F45
# Thrown grenade ETYP (FragGrenade / PSN_Grenade_*).
EQUP_GRENADE = 0x00046AAC
MAAM_MELEE_BASE = 0x001E810B  # MeleeBase_AA (WAIM.melee_aim)
RACE_HUMAN = 0x0000347D

# AA_Clothes_Swimsuit biped bits — apparel layer, not the body-replacing skin slot.
ARMO_BO64_APPAREL = bytes.fromhex("0004000000000000")

# OMOD instance-data names (xEdit DATA Name enum).
OMOD_SPACESHIP = "Spaceship_InstanceData"
OMOD_WEAPON = "TESObjectWEAP_InstanceData"
OMOD_ARMOR = "TESObjectARMOR_InstanceData"

# OMOD.DATA property value-type / function (xEdit wbObjectModProperties).
OMOD_INT = 0
OMOD_FLOAT = 1
OMOD_BOOL = 2
OMOD_STRING = 3
OMOD_FORMID_INT = 4
OMOD_ENUM = 5
OMOD_FORMID_FLOAT = 6
OMOD_SET = 0
OMOD_MULADD = 1  # AND (bool) / REM (formid)
OMOD_ADD = 2     # OR (bool)

# ENCH.ENIT type enum; ALCH.ENIT flags.
ENCH_TYPE_ENCHANTMENT = 6
ENCH_TYPE_STAFF = 12
ALCH_FOOD = 0x00000002
ALCH_MEDICINE = 0x00010000
ALCH_POISON = 0x00020000
BOOK_SLATE_NONE = 0
BOOK_SLATE_TEXT = 1
FURN_BENCH_NONE = 0
FURN_BENCH_WEAPONS = 2
FURN_BENCH_ALCHEMY = 5
FURN_BENCH_ARMOR = 7
FURN_BENCH_RESEARCH = 11
IRES_COMMON = 0
IRES_UNCOMMON = 1
IRES_RARE = 2
IRES_EXOTIC = 3
CONT_RESPAWNS = 0x02

# PACK.PKDT type / speed. PERK.DATA flags. CELL.DATA / WRLD.
PACK_TYPE_PACKAGE = 18
PACK_TYPE_TEMPLATE = 19
PACK_SPEED_WALK = 0
PACK_SPEED_JOG = 1
PACK_SPEED_RUN = 2
PACK_SPEED_FAST_WALK = 3
PERK_TRAIT = 0x01
PERK_PLAYABLE = 0x02
PERK_HIDDEN = 0x04
PERK_CREW = 0x08
PERK_EFFECT_QUEST = 0
PERK_EFFECT_ABILITY = 1
PERK_EFFECT_ENTRY = 2
CELL_INTERIOR = 0x00000001
CELL_HAS_WATER = 0x00000002
CELL_CANT_TRAVEL = 0x00000004
CELL_NO_LOD_WATER = 0x00000008
CELL_PUBLIC = 0x00000020
CELL_SHOW_SKY = 0x00000080
CELL_USE_SKY_LIGHTING = 0x00000100
CELL_HIDDEN_FROM_LIST = 0x00000400
CELL_USE_LOCATION_NAME = 0x00010000
CELL_USE_PLANET_GRAVITY = 0x00020000
CELL_NO_BIOME_LAYER = 0x00100000  # DATA flag 20; overlay Ext must stay clear
CELL_XCLW_NONE = bytes.fromhex("ffff7f7f")
CELL_GRID_PERSISTENT = 0x7FFFFFFF  # world persistent cell XCLC (PCMShipLanding01)
CELL_TYPE_INTERIOR = 0
CELL_TYPE_SHIP = 1
CELL_TYPE_SPACE = 2
CELL_TYPE_PACKIN = 3
CELL_TYPE_INSTANCEABLE = 4
CELL_SIZE = 100.0  # Starfield exterior cell edge (xEdit wbCellSizeFactor)
LGTM_DEFAULT = 0x000300E2          # DefaultLightingTemplate
IMGS_DEFAULT = 0x000016C4          # DefaultImageSpaceStarfield
IMGS_PACKIN = 0x0006AD68           # DefaultImagespacePackin
CLMT_DEFAULT = 0x0000015F          # DefaultClimate
WATR_CLEAR = 0x00000018            # WaterClear
WRLD_SMALL = 0x01
WRLD_NO_FAST_TRAVEL = 0x02
WRLD_NO_LOD_WATER = 0x08
WRLD_NO_LANDSCAPE = 0x10
WRLD_NO_SKY = 0x20
WRLD_FIXED_DIMENSIONS = 0x40
WRLD_NO_GRASS = 0x80
WRLD_SHOW_SPACE = 0x02
WRLD_PREVENT_MERGE = 0x04
WRLD_ALLOW_PROCGEN = 0x08
WRLD_ALLOW_CELL_CONTENT = 0x10

# PCMShipLanding01 / LinnaeusIV-b donors (vanilla pointers, not clones).
# OverlayBlockPCMShipLanding01 is the *measured* SFBK layout, not a record
# we copy. Landings author unique SFBK + unique ANAM via overlay_block().
SFBK_PCM_LANDING = 0x00233DE9          # OverlayBlockPCMShipLanding01 (fallback pointer)
SFBK_KIND_OVERLAY = "OverlayBlock"
SFBK_PCM_GRID = (3, 3)
SFBK_PCM_HEIGHT = (-500.0, 1000.0)
# FNAM is 9×u16 packed against PCMShipLanding01.btd overlay fields, not FormIDs.
SFBK_PCM_FNAM = bytes.fromhex("8155965573556355b95551568255eb553856")
SFBK_PCM_BTD_INNER = "terrain/pcmshiplanding01.btd"
SFBK_PCM_BA2_NAME = "Starfield - Terrain01.ba2"
# Overlay BTD payloads differ across PCM 01–04; pick by stem so unique
# filenames are not identical copies. Measured headers share BTDB v6 / 384².
LANDING_BTD_DONORS = (
    "terrain/pcmshiplanding01.btd",
    "terrain/pcmshiplanding02.btd",
    "terrain/pcmshiplanding03.btd",
    "terrain/pcmshiplanding04.btd",
)
# Overlay BTD zlib tiles: 65536 B = 128² u16 height + 128² u16 materials.
# Height is ENAM-linear: z = zmin + h/65535 * (zmax-zmin). PCM header is
# −500/1000, so pad z 4.5 → u16 22042, not 0 (−500 m). Do not apply the
# fo76utils Starfield *8 Z-scale (their own FIXME). Cell XY in the header
# is 0,0,0,0 (Starfield); nCells is res/128. Tiles 6–14 = LOD0 3×3 cells
# (center = Ext 0,0). Tiles 0–5 = LOD3 (48), LOD2 (96), LOD1 2×2 (128,
# left-64, top-64, 64) — occupancy-masked. Prefix after LTEX: 72 B cell
# min/max, 288 B quadrant ltexMap, 1152+1152 B LOD4 (24² u16 height/ltex),
# 120 B zlib (rel_off, packed_size) for the 15 tiles.
LANDING_PAD_Z = 4.5
# PCM overlay DNAM: land −2048, water −200 (below the pad). Wet bowls
# override water to the moat; they do not change land height.
LANDING_LAND_HEIGHT = -2048.0
LANDING_WATER_HEIGHT = -200.0
OVERLAY_BTD_TILE = 65536
OVERLAY_BTD_HEIGHT = 32768
OVERLAY_BTD_EDGE = 128
OVERLAY_BTD_CELLS = 3
OVERLAY_BTD_RES = OVERLAY_BTD_EDGE * OVERLAY_BTD_CELLS
OVERLAY_BTD_LOD0 = 6
OVERLAY_BTD_TILES = 15
OVERLAY_BTD_OFFSET_BYTES = OVERLAY_BTD_TILES * 8
OVERLAY_BTD_MINMAX_LEN = OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS * 8
OVERLAY_BTD_LTEXMAP_LEN = OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS * 32
OVERLAY_BTD_LOD4_STRIDE = OVERLAY_BTD_CELLS * 8
OVERLAY_BTD_LOD4_SAMPLES = OVERLAY_BTD_LOD4_STRIDE * OVERLAY_BTD_LOD4_STRIDE
OVERLAY_BTD_LOD4_OFF = OVERLAY_BTD_MINMAX_LEN + OVERLAY_BTD_LTEXMAP_LEN
OVERLAY_BTD_ZLIB_TABLE_OFF = OVERLAY_BTD_LOD4_OFF + OVERLAY_BTD_LOD4_SAMPLES * 4
# LOD3 / LOD2 / LOD1 (2×2 groups). Occupied edge is 3 cells at that LOD.
OVERLAY_BTD_MIPS = (
    (0, 48),
    (1, 96),
    (2, 128),
    (3, 128),
    (4, 128),
    (5, 64),
)
# Kit ship marker ~ (50, 50) in Ext (0,0) = BTD center cell (1,1).
LANDING_PAD_SAMPLE = (
    OVERLAY_BTD_EDGE + 50,
    OVERLAY_BTD_EDGE + 50,
)
LANDING_PAD_RADIUS = 40.0
GROUND_PAD = "pad"
GROUND_KEEP = "keep"
GROUND_BOWL = "bowl"
GROUND_BERM = "berm"
GROUND_TERRACE = "terrace"
# OverlayHeightModifier 384² motifs on top of pad/bowl/berm/terrace.
# Motion is the runtime wave OverlayHeightModifier slots 3/4 add after merge.
MOTIF_RIPPLE = "ripple"
MOTIF_RAILS = "rails"
MOTIF_DUNES = "dunes"
MOTIF_NEEDLES = "needles"
MOTIF_CRATERS = "craters"
MOTIF_RIBS = "ribs"
MOTIF_ISLANDS = "islands"
MOTIF_FISSURE = "fissure"
MOTION_RIPPLE = "ripple"
MOTION_RAILS = "rails"
MOTION_HEAVE = "heave"
MOTION_DUNES = "dunes"

# Overlay BTD header ntex order matches BIOM TX00–YX00, not LNAM mask enum:
# Base, Flow, FlatOut, FlatIn, Talus, Solid. Vanilla LTEX pointers, not clones.
# PCM donors ship LDefault006…001. Palettes below are measured BIOM LNAM
# remapped into that header order. xEdit LNAM mask: 0 Base, 1 Solid, 2 FlatOuter,
# 3 FlatInner, 4 Talus, 5 Flow. Header index per mask is BIOM_LNAM_TO_HEADER.
BIOM_LNAM_TO_HEADER = (0, 5, 2, 3, 4, 1)
# Per-texel u16: bit 15 unused, five 3-bit weights (0–7) for header slots 1–5.
# Slot 0 (Base) is the remainder. A zero code is LOD occupancy, not Base.
MAT_BASE = 0
MAT_FLOW = 1
MAT_FLAT_OUT = 2
MAT_FLAT_IN = 3
MAT_TALUS = 4
MAT_SOLID = 5
LTEX_OVERLAY_DEFAULT = (
    0x00010861,  # LDefault006Base
    0x00010860,  # LDefault005Flow
    0x0001085F,  # LDefault004FlatOut
    0x0001085E,  # LDefault003FlatIn
    0x0001085D,  # LDefault002Talus
    0x0001085C,  # LDefault001Solid
)
LTEX_OVERLAY_SWAMP = (
    0x00220E5C,  # LDirtMudDebris01
    0x001E9BE5,  # LRockRough01_Brown
    0x0016884E,  # LDirtMudPacked01_Brown
    0x00220E59,  # LMossDebris02
    0x00220E58,  # LDirtMudRough02_Marsh
    0x002777B5,  # LDirtMudRough01
)
LTEX_OVERLAY_OCEAN = (
    0x00208DD3,  # LSandFine01
    0x00286AFE,  # LRockRough01
    0x00030131,  # LSandRough02
    0x000557E6,  # LSandRipple02
    0x0024F06C,  # LRiverRocks01
    0x000557E3,  # LSandPacked03
)
LTEX_OVERLAY_POLAR = (
    0x000364EB,  # LSnowSmooth01
    0x000364EA,  # LIceCliff01
    0x000364E5,  # LSnowCrunchy01
    0x000364E4,  # LSnowRough01
    0x000364E6,  # LSnowLayered01
    0x000364EA,  # LIceCliff01
)
LTEX_OVERLAY_MOUNTAIN = (
    0x002C5754,  # LRockRedBuried03_black
    0x001E9BDE,  # LRockSharp03_Black
    0x0005592D,  # LDirtPacked07
    0x000557C1,  # LDirtPacked02
    0x001E9BF7,  # LLooseRocksSharp01_Black
    0x0003013A,  # LDirtPacked01
)
LTEX_OVERLAY_DESERT = (
    0x002073E9,  # LDirtPacked04_Pale
    0x00286AFE,  # LRockRough01
    0x002073DA,  # LDirtPacked09_Pale
    0x0023F5B5,  # LGrassAridSparse01
    0x001CC5C9,  # LGravelRoughSmall01
    0x002073E5,  # LDirtPacked05_Pale
)

# Vanilla pointers (not clones). PCM density GLOBs + Wetlands/Ocean/… GCVR.
GLOB_PCM_DENSITY_NORMAL = 0x002EDD36
GLOB_PCM_DENSITY_LOW = 0x002EDD37
GLOB_PCM_DENSITY_NONE = 0x002EDD3B
BIOM_TX16 = r"Data\Textures\landscape\ground\rock\rockgranitebroken01_normal.dds"
BIOM_NOISE_GRUNGE1 = r"Data\Textures\Shared\NoiseGrunge01_mask.DDS"
BIOM_NOISE_SPOTS = r"Data\Textures\Shared\NoiseSpots01_mask.DDS"
BIOM_NOISE_PERLIN = r"Data\Textures\Shared\noiseperlin_mask.dds"
BIOM_NOISE_CRYSTAL = r"Data\Textures\Shared\NoiseCrystal_mask.DDS"
BIOM_NOISE_GRUNGE2 = r"Data\Textures\Shared\NoiseGrunge02_mask.DDS"
# Header-order GCVR for the six LNAM layers. Path (mask 6) is omitted.
GCVR_OVERLAY_SWAMP = (0, 0x0028B4C3, 0x001A248A, 0x00187461, 0, 0x001E60AB)
GCVR_OVERLAY_OCEAN = (0, 0, 0x001E090C, 0x001E090D, 0x002B29B7, 0)
GCVR_OVERLAY_POLAR = (0, 0, 0, 0, 0, 0)
GCVR_OVERLAY_MOUNTAIN = (0, 0, 0x0005C0D8, 0x0006953A, 0x00293848, 0)
GCVR_OVERLAY_DESERT = (0, 0x0026892C, 0x002C9795, 0x002CC3F9, 0x002B29B7, 0)
# Header-order ANAM LTEX. Zero means omit that layer (donors skip Base/Path).
# GCVR on ANAM is always 0 on the five donors.
ANAM_OVERLAY_SWAMP = (0, 0x0014C009, 0x0028EB36, 0x00220E5C, 0x001CC5C9, 0x0022B2E2)
ANAM_OVERLAY_OCEAN = (0, 0, 0, 0, 0, 0)
ANAM_OVERLAY_POLAR = (0, 0, 0x000364E6, 0x000364E6, 0x000364E5, 0x000364EB)
ANAM_OVERLAY_MOUNTAIN = (0, 0x001E9BE2, 0x001E9BF7, 0x0005592D, 0x002C5754, 0)
ANAM_OVERLAY_DESERT = (0, 0, 0x002073F0, 0x0023F5B4, 0x000557C6, 0x002073E1)
# LNAM mask 6 Path. Only swamp/mountain donors ship a Path LTEX.
LTEX_OVERLAY_PATH_SWAMP = 0x0029B44F  # LDirtMudFootprints01
LTEX_OVERLAY_PATH_MOUNTAIN = 0x001235C2  # LDirtFootprints01
# Noise TX tag per xEdit mask (Base, Solid, FlatOuter, FlatInner, Talus, Flow).
BIOM_NOISE_BY_MASK = ("TX00", "YX00", "VX00", "WX00", "XX00", "UX00")
BIOM_EFSD_SWAMP = r"materials/globallayersystem/gl_dirtfine01_brown.mat"
BIOM_EFSD_POLAR = r"materials/globallayersystem/gl_snow_light_01.mat"
BIOM_EFSD_MOUNTAIN = r"materials/globallayersystem/gl_dirtfine01_grey.mat"
# Donor BMC1/2/3 as RGB. biom() writes BGRA (WetlandsLifeNiira / OceanLife09 /
# FrozenLifeLondinion / MountainsLife05 / DesertRockyLife06).
BIOM_BMC_SWAMP = ((120, 116, 67, 255), (121, 98, 65, 255), (90, 56, 51, 255))
BIOM_BMC_OCEAN = ((50, 80, 89, 255), (73, 154, 147, 255), (156, 109, 89, 255))
BIOM_BMC_POLAR = ((214, 216, 222, 255), (229, 231, 238, 255), (255, 255, 255, 255))
BIOM_BMC_MOUNTAIN = ((99, 96, 106, 255), (196, 175, 166, 255), (54, 53, 57, 255))
BIOM_BMC_DESERT = ((154, 147, 120, 255), (207, 178, 119, 255), (155, 85, 69, 255))
BIOM_BMC_GREY = ((128, 128, 128, 255), (96, 96, 96, 255), (80, 80, 80, 255))
PTST_OVERLAY_SWAMP = 0x000B2634  # PatternStyleFieldsPoolsFieldsMixed
PTST_OVERLAY_OCEAN = 0x0023DE86  # PatternStyleFieldsDunesFieldsWarped
PTST_OVERLAY_POLAR = 0x0023DE9F  # PatternStyleFieldsPoolsFieldsCrevasses
PTST_OVERLAY_MOUNTAIN = 0x0021FD0F  # PatternStyleMountainsRidgedFieldsFlat
PTST_OVERLAY_DESERT = 0x0023DE7E  # PatternStyleHillsRockyFieldsRocky
FLOR_BIOME_ARCHIPELAGO = 0x001854B1  # FloraBiomeArchipelago01 (all five donors)
# PPBD flora (FLOR, MISC, freq). Measured Huygens WetlandsLife10 / Kreet / Akila.
# Do not invent pairings. Ocean paints stay empty like Jemison OceanLife04.
FLOR_BIOME_WETLANDS10 = 0x00185469
FLOR_BIOME_FOREST_TROPICAL04 = 0x001854B8
FLOR_BIOME_FROZEN03 = 0x0018547A
FLOR_BIOME_MOUNTAINS07 = 0x002F80B7
FLOR_BIOME_SAVANNA01 = 0x001854F7
MISC_ORG_SEALANT_SAP = 0x00260DC4
MISC_ORG_TOXIN_FLOWER = 0x00260DE1
MISC_ORG_NUTRIENT_LEAF = 0x00260DF5
MISC_ORG_FIBER_STALK = 0x00260DEF
MISC_ORG_FIBER_LEAF = 0x00260DEE
PPBD_FLORA_ENTRY = 9
PPBD_FLORA_SWAMP = (
    (FLOR_BIOME_WETLANDS10, MISC_ORG_SEALANT_SAP, 100),
    (FLOR_BIOME_FOREST_TROPICAL04, MISC_ORG_TOXIN_FLOWER, 50),
)
PPBD_FLORA_POLAR = ((FLOR_BIOME_FROZEN03, MISC_ORG_NUTRIENT_LEAF, 100),)
PPBD_FLORA_MOUNTAIN = ((FLOR_BIOME_MOUNTAINS07, MISC_ORG_FIBER_STALK, 100),)
PPBD_FLORA_DESERT = ((FLOR_BIOME_SAVANNA01, MISC_ORG_FIBER_LEAF, 100),)
PPBD_FLORA_OCEAN: tuple[tuple[int, int, int], ...] = ()
RSGD_OVERLAY_SWAMP = 0x000083EB  # WetlandsDefaultRes
RSGD_OVERLAY_OCEAN = 0x000083ED  # OceanDefaultRes
RSGD_OVERLAY_POLAR = 0x00203E9D  # FrozenBarrenDefaultResSettled
RSGD_OVERLAY_MOUNTAIN = 0x00007EDD  # MountainDefaultRes
RSGD_OVERLAY_DESERT = 0x000083DE  # DesertRocksDefaultRes
LMSW_OVERLAY_SWAMP = (0x000BF07A, 0x000D7458)
LMSW_OVERLAY_OCEAN: tuple[int, ...] = ()
LMSW_OVERLAY_POLAR = (0x000D754D, 0x000BF07B, 0x000BF084, 0x001C9D5E, 0x000BF08C)
LMSW_OVERLAY_MOUNTAIN = (0x000BF08A, 0x001C9D65, 0x000BF093)
LMSW_OVERLAY_DESERT = (0x000D7695, 0x000BF07E, 0x000BF089, 0x001C9D62, 0x000BF090)
# Donor BIAS/BIMT (vanilla AMBS/MUSC). Climate ENAM is omitted.
AMBS_OVERLAY_SWAMP = 0x00243973  # AmbienceSet_WS_Biome_Wetlands_Pool_Water
AMBS_OVERLAY_OCEAN = 0x00243975  # AmbienceSet_WS_Biome_OceanCoast_A
AMBS_OVERLAY_POLAR = 0x00006F46  # AmbienceSet_WS_Biome_Frozen_Pool_Ice
AMBS_OVERLAY_MOUNTAIN = 0x00243976  # AmbienceSet_WS_Biome_Mountains_Pool_Mud_Microbial
AMBS_OVERLAY_DESERT = 0x0024FB3A  # AmbienceSet_WS_Biome_DesertRocky_Pool_Tar_ExtremeHeat
MUSC_OVERLAY_SWAMP = 0x002C7AC7  # MUSGenesisPlanetC_Forest
MUSC_OVERLAY_OCEAN = 0x001A6EF2  # MUSGenesisPlanetF_FrozenAndOcean
MUSC_OVERLAY_POLAR = 0x001A6EF2  # MUSGenesisPlanetF_FrozenAndOcean
MUSC_OVERLAY_MOUNTAIN = 0x0000C5D2  # MUSGenesisPlanetA_Mountains
MUSC_OVERLAY_DESERT = 0x002C2EAC  # MUSGenesisPlanetE_Desert
# Donor BIOM INAM/JNAM. Overlay WRLD NAM2/NAM7 use the wet-palette pair.
# Mountain donor has MNAM but no INAM and empty JNAM.
WATR_OVERLAY_SWAMP = 0x001806D3  # WaterMudBrown
WATR_OVERLAY_OCEAN = 0x000560CF  # WaterOceanClear
WATR_OVERLAY_POLAR = 0x0001C0CC  # WaterClearLake (H2O — Veil / wet carbon only)
WATR_OVERLAY_DESERT = 0x00190D1F  # WaterSilt
WATR_OVERLAY_METHANE = 0x00396C64  # WaterClearMethane (cryogenic silicon solvent)
WATR_OVERLAY_NITROGEN = 0x00396C63  # WaterClearNitrogen
WATR_OVERLAY_SULFURIC = 0x000017E9  # WaterSulfuric (hot silicate solvent, unused yet)
JNAM_OVERLAY_SWAMP = r"materials/water/watercalmgrime.mat"
JNAM_OVERLAY_OCEAN = r"materials/water/waterchoppylarge.mat"
JNAM_OVERLAY_POLAR = r"materials/water/watercalmice.mat"
JNAM_OVERLAY_DESERT = r"materials/water/watercalm.mat"
# Donor BIOM ENAM climates, authored on overlay WRLD CNAM only.
# Do not write BIOM ENAM (BGSBiome::climate offset is stale).
CLMT_OVERLAY_SWAMP = 0x00174E32  # ClimateUniqueNiira
CLMT_OVERLAY_OCEAN = 0x0013EC21  # ClimateOcean01
CLMT_OVERLAY_POLAR = 0x0013EC24  # ClimateFrozen01
CLMT_OVERLAY_MOUNTAIN = 0x0013EC22  # ClimateMountains01
CLMT_OVERLAY_DESERT = 0x0013F0CA  # ClimateDesertRocky01
# Kit BMMOs (ShrubPrimary / Rock / Tree). No vents/pools on the 3x3 pad.
KYWD_MARKER_SHRUB_PRIMARY = 0x0023E009
KYWD_MARKER_ROCK = 0x00051EF0
KYWD_MARKER_TREE = 0x0023E008
KYWD_BIOME_SHRUB_DEAD = 0x002C9C84
KYWD_BIOME_SHRUB_DWARF_CEDAR_SNOWY = 0x0012C357
KYWD_BIOME_SHRUB_LICHEN = 0x001C0820
KYWD_BIOME_ROCK_ROUGH = 0x00185644
KYWD_BIOME_ROCK_ICE = 0x0028A70F
KYWD_BIOME_ROCK_SHARP = 0x00185645
KYWD_BIOME_ROCK_LAYERED = 0x00185647
KYWD_BIOME_TREE_DEAD = 0x002F95C7
KYWD_BIOME_TREE_SPRUCE_SNOWY = 0x0007C30F
KYWD_BIOME_TREE_LICHEN = 0x002F95CE
KNAM_OVERLAY_SWAMP = (
    (KYWD_MARKER_SHRUB_PRIMARY, (KYWD_BIOME_SHRUB_DEAD,)),
    (KYWD_MARKER_ROCK, (KYWD_BIOME_ROCK_ROUGH,)),
    (KYWD_MARKER_TREE, (KYWD_BIOME_TREE_DEAD,)),
)
KNAM_OVERLAY_OCEAN = ((KYWD_MARKER_ROCK, (KYWD_BIOME_ROCK_ROUGH,)),)
KNAM_OVERLAY_POLAR = (
    (KYWD_MARKER_SHRUB_PRIMARY, (KYWD_BIOME_SHRUB_DWARF_CEDAR_SNOWY,)),
    (KYWD_MARKER_ROCK, (KYWD_BIOME_ROCK_ICE,)),
    (KYWD_MARKER_TREE, (KYWD_BIOME_TREE_SPRUCE_SNOWY,)),
)
KNAM_OVERLAY_MOUNTAIN = (
    (KYWD_MARKER_SHRUB_PRIMARY, (KYWD_BIOME_SHRUB_LICHEN,)),
    (KYWD_MARKER_ROCK, (KYWD_BIOME_ROCK_SHARP,)),
    (KYWD_MARKER_TREE, (KYWD_BIOME_TREE_LICHEN,)),
)
KNAM_OVERLAY_DESERT = (
    (KYWD_MARKER_SHRUB_PRIMARY, (KYWD_BIOME_SHRUB_DEAD,)),
    (KYWD_MARKER_ROCK, (KYWD_BIOME_ROCK_LAYERED,)),
    (KYWD_MARKER_TREE, (KYWD_BIOME_TREE_DEAD,)),
)
# Sparse overlay GNAM: Base/rim rocks only. Full donor tree/shrub tables would
# fill the 3x3 landing pad. PKIN pointers are vanilla, not clones.
PKIN_ROCKS_ROUGH_SMALL = (0x0002B039, 0x0002B065, 0x002CE45A)
PKIN_ROCKS_LAYERED_SMALL = (0x0002B136, 0x000743E9, 0x001A3107)
PKIN_ROCKS_SHARP_SMALL = (0x002BB8AE, 0x002BB8A8, 0x002BB8A4)
BIOM_FNAM_BNAM = b"\x01\x00\x00\x00"
BIOM_GNAM_CLIP_MAX = struct.unpack("<f", b"\xff\xff\x7f\x7f")[0]
# BTPS UV offsets are 5/6 … 0 per layer (measured on all five donor biomes).
_BTPS_UV = (
    (0.833, 0.833),
    (0.667, 0.667),
    (0.5, 0.5),
    (0.333, 0.333),
    (0.167, 0.167),
    (0.0, 0.0),
)


def _pack_btps_rows(rows: list[tuple[float, float, float, float, float]]) -> bytes:
    """Seven BTPS layers: (scale, contrast, coverage, alt_min, alt_max) + path zeros."""
    chunks: list[float] = []
    for i, uv in enumerate(_BTPS_UV):
        scale, contrast, coverage, alt_min, alt_max = rows[i]
        chunks.extend(
            (uv[0], uv[1], scale, scale, contrast, coverage, alt_min, alt_max)
        )
    chunks.extend((0.0,) * 8)
    return struct.pack("<56f", *chunks)


def _pack_biom_gnam(
    pkin: int,
    density: float,
    *,
    enabled: float = 1.0,
    clip: float = 0.0,
) -> bytes:
    """84-byte BIOM GNAM: vanilla PKIN + 20 floats (density at float[14])."""
    row = [0.0] * 20
    row[4] = 1.0
    row[12] = 1.0
    row[14] = density
    row[15] = enabled
    row[17] = clip
    return struct.pack("<I20f", pkin & 0xFFFFFFFF, *row)


def _biom_rocks(
    pkins: tuple[int, ...],
    density: float,
    **kw: float,
) -> list[bytes]:
    return [_pack_biom_gnam(p, density, **kw) for p in pkins]


def _write_biom_land_objects(f: Form, prof: dict) -> None:
    """SNAM/PNAM/RNAM + FNAM footprint groups + NAM1 LMSW. Vanilla pointers."""
    snam = str(prof.get("snam") or "")
    if snam:
        f.string("SNAM", snam)
    pnam = int(prof.get("pnam") or 0)
    if pnam:
        f.formid("PNAM", pnam)
    rnam = int(prof.get("rnam") or 0)
    if rnam:
        f.formid("RNAM", rnam)
    for mask, foots, gnams in prof.get("scatter") or ():
        f.string("FNAM", mask)
        f.add("BNAM", BIOM_FNAM_BNAM)
        for blob in gnams:
            f.add("GNAM", blob)
        f.add("DNAM", struct.pack("<ffff", *foots))
    for fid in prof.get("nam1") or ():
        f.formid("NAM1", int(fid) & 0xFFFFFFFF)


def _write_biom_markers(f: Form, groups: tuple) -> None:
    """KNAM marker type + KWDA biome-type. Matches landing-kit BMMOs."""
    for marker, kws in groups:
        ids = [int(k) & 0xFFFFFFFF for k in kws if k]
        f.formid("KNAM", int(marker) & 0xFFFFFFFF)
        f.u32("KSIZ", len(ids))
        f.add("KWDA", b"".join(struct.pack("<I", k) for k in ids))


# Measured WetlandsLifeNiira / OceanLife09 / FrozenLifeLondinion /
# MountainsLife05 / DesertRockyLife06. Path slot is always zeros.
BTPS_OVERLAY_SWAMP = _pack_btps_rows(
    [
        (1.0, 0.0, 1.0, 0.0, 1.0),
        (0.0333, 0.0, 1.0, 0.0, 0.7),
        (0.0167, -0.1469, 1.1931, 0.17, 0.7),
        (0.025, -0.09, 0.91, 0.2, 0.9),
        (0.02, 0.0, 1.0, 0.1, 0.9),
        (0.0059, 0.15, 1.0, 0.0, 0.8),
    ]
)
BTPS_OVERLAY_OCEAN = _pack_btps_rows([(1.0, 0.0, 1.0, 0.0, 1.0)] * 6)
BTPS_OVERLAY_POLAR = _pack_btps_rows(
    [
        (1.0, 0.0, 1.0, 0.0, 1.0),
        (0.02, 0.15, 1.15, 0.0, 1.0),
        (0.02, 0.1, 1.1, 0.0, 1.0),
        (0.02, 0.1, 1.1, 0.0, 1.0),
        (0.02, 0.125, 1.125, 0.0, 1.0),
        (1.0, 0.0, 1.0, 0.0, 1.0),
    ]
)
BTPS_OVERLAY_MOUNTAIN = _pack_btps_rows(
    [
        (0.025, -0.32, 1.32, 0.0, 1.0),
        (1.0, 0.0, 1.0, 0.0, 1.0),
        (0.0167, 0.04, 1.04, 0.0, 0.8),
        (0.025, -0.258, 1.302, 0.1, 0.8),
        (0.0167, 0.2524, 0.9324, 0.0, 0.9),
        (0.01, 0.0896, 1.2096, 0.0, 0.75),
    ]
)
BTPS_OVERLAY_DESERT = _pack_btps_rows([(0.02, 0.0, 1.0, 0.0, 1.0)] * 6)
BDFS_OVERLAY_SWAMP = struct.pack(
    "<11f", 0.2, 0.1, 0.0038, 0.0045, 0.0, 1.0, 0.0, 1.0, 0.3, 0.1, 0.25
)
BDFS_OVERLAY_OCEAN = struct.pack(
    "<11f", 0.2, 0.1, 0.0031, 0.0031, 0.0, 1.0, 0.0, 1.0, 0.1, 0.1, 0.25
)
BDFS_OVERLAY_POLAR = struct.pack(
    "<11f", 0.2, 0.1, 0.0045, 0.0051, 0.0, 1.0, 0.0, 1.0, 0.38, 0.1, 0.25
)
BDFS_OVERLAY_MOUNTAIN = struct.pack(
    "<11f", 0.2, 0.1, 0.0031, 0.0031, 0.0, 1.0, 0.0, 1.0, 0.6, 0.1, 0.25
)
BDFS_OVERLAY_DESERT = struct.pack(
    "<11f", 0.2, 0.1, 0.0051, 0.0053, 0.0, 1.0, 0.0, 1.0, 0.425, 0.1, 0.25
)


def biom_terrain_kind(palette: tuple[int, ...], biome_type: int = BIOME_DEFAULT) -> str:
    head = tuple(palette[:6])
    if head == LTEX_OVERLAY_SWAMP:
        return "swamp"
    if head == LTEX_OVERLAY_OCEAN:
        return "ocean"
    if head == LTEX_OVERLAY_POLAR:
        return "polar"
    if head == LTEX_OVERLAY_MOUNTAIN:
        return "mountain"
    if head == LTEX_OVERLAY_DESERT:
        return "desert"
    if biome_type == BIOME_SWAMP:
        return "swamp"
    if biome_type == BIOME_OCEAN:
        return "ocean"
    if biome_type == BIOME_POLAR:
        return "polar"
    if biome_type == BIOME_MOUNTAIN:
        return "mountain"
    return "desert"


def biom_terrain_profile(kind: str) -> dict:
    """Named Genesis-seam extras for one overlay palette. Vanilla pointers only."""
    table = {
        "swamp": {
            "gcvr": GCVR_OVERLAY_SWAMP,
            "anam": ANAM_OVERLAY_SWAMP,
            "path": LTEX_OVERLAY_PATH_SWAMP,
            "nnam": PTST_OVERLAY_SWAMP,
            "efsd": BIOM_EFSD_SWAMP,
            "snam": "Wetlands",
            "pnam": FLOR_BIOME_ARCHIPELAGO,
            "rnam": RSGD_OVERLAY_SWAMP,
            "nam1": LMSW_OVERLAY_SWAMP,
            "markers": KNAM_OVERLAY_SWAMP,
            "bias": AMBS_OVERLAY_SWAMP,
            "bimt": MUSC_OVERLAY_SWAMP,
            "inam": WATR_OVERLAY_SWAMP,
            "jnam": JNAM_OVERLAY_SWAMP,
            "clmt": CLMT_OVERLAY_SWAMP,
            "wnam": 1.0,
            "ynam": 1.0,
            "unam": 1.0,
            "bmc": BIOM_BMC_SWAMP,
            "scatter": (
                ("FlatInner", (1.0, 0.22, 0.16, 0.12), ()),
                ("Talus", (1.0, 0.10, 0.10, 0.08), ()),
                ("FlatOuter", (1.0, 1.0, 0.10, 0.07), ()),
                (
                    "Base",
                    (1.0, 1.0, 0.06, 0.06),
                    _biom_rocks(
                        PKIN_ROCKS_ROUGH_SMALL,
                        0.162,
                        enabled=1.0,
                        clip=BIOM_GNAM_CLIP_MAX,
                    ),
                ),
            ),
            "btps": BTPS_OVERLAY_SWAMP,
            "bdfs": BDFS_OVERLAY_SWAMP,
            "nam2": GLOB_PCM_DENSITY_NORMAL,
            "nam3": GLOB_PCM_DENSITY_NORMAL,
            "nam4": GLOB_PCM_DENSITY_NORMAL,
            "noise": {
                "UX00": BIOM_NOISE_GRUNGE1,
                "VX00": BIOM_NOISE_SPOTS,
                "WX00": BIOM_NOISE_PERLIN,
                "XX00": BIOM_NOISE_CRYSTAL,
                "YX00": BIOM_NOISE_GRUNGE2,
            },
        },
        "ocean": {
            "gcvr": GCVR_OVERLAY_OCEAN,
            "anam": ANAM_OVERLAY_OCEAN,
            "path": 0,
            "nnam": PTST_OVERLAY_OCEAN,
            "efsd": "",
            "snam": "Ocean",
            "pnam": FLOR_BIOME_ARCHIPELAGO,
            "rnam": RSGD_OVERLAY_OCEAN,
            "nam1": LMSW_OVERLAY_OCEAN,
            "markers": KNAM_OVERLAY_OCEAN,
            "bias": AMBS_OVERLAY_OCEAN,
            "bimt": MUSC_OVERLAY_OCEAN,
            "inam": WATR_OVERLAY_OCEAN,
            "jnam": JNAM_OVERLAY_OCEAN,
            "clmt": CLMT_OVERLAY_OCEAN,
            "wnam": 0.0,
            "ynam": 1.0,
            "unam": 0.0,
            "bmc": BIOM_BMC_OCEAN,
            "scatter": (
                ("Talus", (1.0, 0.10, 0.10, 0.10), ()),
                ("FlatInner", (0.20, 0.25, 0.20, 0.11), ()),
                ("FlatOuter", (0.10, 0.10, 0.12, 0.15), ()),
                (
                    "Base",
                    (1.0, 1.0, 0.10, 0.10),
                    _biom_rocks(PKIN_ROCKS_ROUGH_SMALL, 0.2024, enabled=0.0),
                ),
            ),
            "btps": BTPS_OVERLAY_OCEAN,
            "bdfs": BDFS_OVERLAY_OCEAN,
            "nam2": GLOB_PCM_DENSITY_NONE,
            "nam3": GLOB_PCM_DENSITY_LOW,
            "nam4": GLOB_PCM_DENSITY_NONE,
            "noise": {},
        },
        "polar": {
            "gcvr": GCVR_OVERLAY_POLAR,
            "anam": ANAM_OVERLAY_POLAR,
            "path": 0,
            "nnam": PTST_OVERLAY_POLAR,
            "efsd": BIOM_EFSD_POLAR,
            "snam": "Frozen",
            "pnam": FLOR_BIOME_ARCHIPELAGO,
            "rnam": RSGD_OVERLAY_POLAR,
            "nam1": LMSW_OVERLAY_POLAR,
            "markers": KNAM_OVERLAY_POLAR,
            "bias": AMBS_OVERLAY_POLAR,
            "bimt": MUSC_OVERLAY_POLAR,
            "inam": WATR_OVERLAY_POLAR,
            "jnam": JNAM_OVERLAY_POLAR,
            "clmt": CLMT_OVERLAY_POLAR,
            "wnam": 1.0,
            "ynam": 1.0,
            "unam": 0.25,
            "bmc": BIOM_BMC_POLAR,
            "scatter": (
                ("Flow", (0.25, 0.25, 0.25, 1.0), ()),
                ("FlatInner", (0.20, 0.40, 0.45, 0.35), ()),
                ("FlatOuter", (0.26, 0.20, 0.15, 0.11), ()),
            ),
            "btps": BTPS_OVERLAY_POLAR,
            "bdfs": BDFS_OVERLAY_POLAR,
            "nam2": GLOB_PCM_DENSITY_LOW,
            "nam3": GLOB_PCM_DENSITY_LOW,
            "nam4": GLOB_PCM_DENSITY_LOW,
            "noise": {},
        },
        "mountain": {
            "gcvr": GCVR_OVERLAY_MOUNTAIN,
            "anam": ANAM_OVERLAY_MOUNTAIN,
            "path": LTEX_OVERLAY_PATH_MOUNTAIN,
            "nnam": PTST_OVERLAY_MOUNTAIN,
            "efsd": BIOM_EFSD_MOUNTAIN,
            "snam": "",
            "pnam": FLOR_BIOME_ARCHIPELAGO,
            "rnam": RSGD_OVERLAY_MOUNTAIN,
            "nam1": LMSW_OVERLAY_MOUNTAIN,
            "markers": KNAM_OVERLAY_MOUNTAIN,
            "bias": AMBS_OVERLAY_MOUNTAIN,
            "bimt": MUSC_OVERLAY_MOUNTAIN,
            "inam": 0,
            "jnam": "",
            "clmt": CLMT_OVERLAY_MOUNTAIN,
            "wnam": 1.0,
            "ynam": 1.0,
            "unam": 1.0,
            "bmc": BIOM_BMC_MOUNTAIN,
            "scatter": (
                (
                    "FlatOuter",
                    (1.0, 0.06, 0.12, 0.30),
                    _biom_rocks(PKIN_ROCKS_SHARP_SMALL, 0.0163),
                ),
                ("Talus", (1.0, 0.40, 0.30, 0.25), ()),
                ("FlatInner", (1.0, 0.27, 0.25, 0.21), ()),
            ),
            "btps": BTPS_OVERLAY_MOUNTAIN,
            "bdfs": BDFS_OVERLAY_MOUNTAIN,
            "nam2": GLOB_PCM_DENSITY_NORMAL,
            "nam3": GLOB_PCM_DENSITY_NORMAL,
            "nam4": GLOB_PCM_DENSITY_NORMAL,
            "noise": {
                "TX00": BIOM_NOISE_GRUNGE1,
                "WX00": BIOM_NOISE_GRUNGE1,
                "YX00": BIOM_NOISE_CRYSTAL,
            },
        },
        "desert": {
            "gcvr": GCVR_OVERLAY_DESERT,
            "anam": ANAM_OVERLAY_DESERT,
            "path": 0,
            "nnam": PTST_OVERLAY_DESERT,
            "efsd": "",
            "snam": "DesertRocky",
            "pnam": FLOR_BIOME_ARCHIPELAGO,
            "rnam": RSGD_OVERLAY_DESERT,
            "nam1": LMSW_OVERLAY_DESERT,
            "markers": KNAM_OVERLAY_DESERT,
            "bias": AMBS_OVERLAY_DESERT,
            "bimt": MUSC_OVERLAY_DESERT,
            "inam": WATR_OVERLAY_DESERT,
            "jnam": JNAM_OVERLAY_DESERT,
            "clmt": CLMT_OVERLAY_DESERT,
            "wnam": 1.0,
            "ynam": 1.0,
            "unam": 1.0,
            "bmc": BIOM_BMC_DESERT,
            "scatter": (
                ("FlatInner", (1.0, 1.0, 0.15, 0.15), ()),
                ("Talus", (1.0, 0.22, 0.40, 0.30), ()),
                ("FlatOuter", (1.0, 1.0, 0.30, 0.20), ()),
                (
                    "Base",
                    (1.0, 1.0, 1.0, 0.25),
                    _biom_rocks(PKIN_ROCKS_LAYERED_SMALL, 0.0893),
                ),
            ),
            "btps": BTPS_OVERLAY_DESERT,
            "bdfs": BDFS_OVERLAY_DESERT,
            "nam2": GLOB_PCM_DENSITY_LOW,
            "nam3": GLOB_PCM_DENSITY_LOW,
            "nam4": GLOB_PCM_DENSITY_LOW,
            "noise": {},
        },
    }
    return table[kind if kind in table else "desert"]


@dataclass(frozen=True)
class GroundSpec:
    """Named overlay ground for one landing world.

    Height is the 384² ENAM-linear plane OverlayHeightModifier merges.
    Palette is the six header LTEX FormIDs OverlayMerge samples. Pad z
    stays 4.5 so the kit STATs sit on the plane. pad_layer / rim_layer
    are header indices (1–5); the u16 is five 3-bit weights, bit 15 clear.
    `moat` drops a ring below the pad (true bowl). `water` is WRLD DNAM
    water_height; it must sit in (z-moat, z) so the pad stays dry.
    `water_form` is NAM2 (vanilla WATR pointer). 0 omits NAM2 like PCM.
    `water_mat` is NAM7 (donor water .mat). Empty omits NAM7 like PCM.
    `ambience` / `music` are WRLD WAMB/ZNAM (same donor AMBS/MUSC as
    BIOM BIAS/BIMT). Overlay cells are a unique worldspace; BIOM audio
    does not automatically play there. 0 omits both, like PCM.
    `climate` is WRLD CNAM (donor CLMT). PCM omits it. BIOM ENAM is not
    written. `dirt` is CELL XCGD (same path as BIOM EFSD). `inherit_biome`
    is CELL XCIB so overlay Ext cells apply BIOM NAM1 LMSW. PCM omits both.
    `motif` extra-sculpts the 384² plane (ripple / rails / dunes / needles /
    craters / ribs / islands / fissure). `motion` is the runtime wave
    TerrainOverlay applies on overlay-gen (same names as MOTION_*).
    """

    profile: str = GROUND_PAD
    z: float = LANDING_PAD_Z
    pad_r: float = LANDING_PAD_RADIUS
    lip: float = 2.4
    rim_extra: float = 32.0
    berm_h: float = 3.2
    berm_inner: float = 6.0
    berm_outer: float = 22.0
    terrace_step: float = 1.2
    terrace_w: float = 18.0
    noise: float = 0.0
    salt: int = 0
    palette: tuple[int, ...] = LTEX_OVERLAY_DEFAULT
    pad_layer: int = MAT_TALUS
    pad_blend: int = MAT_SOLID
    rim_layer: int = MAT_TALUS
    rim_blend: int = -1
    moat: float = 0.0
    water: float = LANDING_WATER_HEIGHT
    water_form: int = 0
    water_mat: str = ""
    ambience: int = 0
    music: int = 0
    climate: int = 0
    dirt: str = ""
    inherit_biome: bool = False
    motif: str = ""
    motion: str = ""
    landmark: str = ""


# SFTR identity is EDID + NAM1. FNAM/GNAM are 256² donor grids (not ESM clones).
# Measured on LinnaeusIV-bSurfaceTree: CNAM=2, DNAM edge=256, two FNAM/GNAM
# pairs, no BFCB/DAT2. 1473/1505 vanilla trees share that tag sequence.
SFTR_CNAM_PLANET = 2
SFTR_EDGE = 256
SFTR_LANDING_DONORS = (
    "LinnaeusIV-bSurfaceTree",
    "PodiusSurfaceTree",
    "Ophion1-aSurfaceTree",
    "AranaeISurfaceTree",
)
XPRM_SPHERE = 2
MAP_TNAM_POI = 45
MAP_FNAM_VISIBLE_TRAVEL = 0x3  # Visible | Can Travel To (xEdit FNAM bits 0–1)
# PCMShipLanding01Ext landingZoneTrigger XPRM (sphere ~40.7, type 2).
LANDING_ZONE_XPRM = bytes.fromhex(
    "dec72242dec72242dec7224200000000c0bf3f3f0000803f9a99993e02000000"
)
PATROL_IDLE_SECONDS = 15.0
STAT_SHIP_LANDING_MARKER = 0x00007145  # ShipLandingMarker_80m_Large
STAT_COC_MARKER = 0x00000032           # COCMarkerHeading
STAT_XMARKER = 0x0000003B              # XMarker
STAT_XMARKER_HEADING = 0x00000034      # XMarkerHeading
STAT_MAP_MARKER_SHORT = 0x00254245     # MapMarker_ShortRange
STAT_NAVMESH_SEED = 0x000001F8         # NavMeshSeedMarker
IDLM_PATROL_IDLE = 0x00002CE2          # PatrolIdleMarker
BMMO_SHRUB_PRIMARY = 0x0023CF65        # BiomeMarker_PlanetShrubPrimary
BMMO_ROCK_SMALL = 0x0023CF67           # BiomeMarker_PlanetRockSmall
BMMO_ROCK_MEDIUM = 0x0023CF68          # BiomeMarker_PlanetRockMedium
BMMO_TREE = 0x0023CF6A                 # BiomeMarker_PlanetTree
ACTI_LANDING_ZONE = 0x00267F4C         # landingZoneTrigger
LCRT_SHIP_LANDING = 0x00076E88         # REShipLanding01 (ship-pad location ref type)
SFTR_LANDING_DONOR = 0x0016884C        # LinnaeusIV-bSurfaceTree
PNDT_HOUDINI_DONOR_EDID = "LinnaeusIV-bPlanetData"
# 67/67 ice_colorful 1-biome fat presets. Do not copy onto Linnaeus (78 parms).
PNDT_HOUDINI_DONOR_POLAR = "BohrVI-bPlanetData"
HOUDINI_BIOME_FROZEN = "Frozen_default"
HOUDINI_PLANET_NIF = "Data/Meshes/Planets/HoudiniPlanets/HoudiniPlanet.nif"
LANDING_NAM0 = (-100.0, -100.0)
LANDING_NAM9 = (200.0, 200.0)

# PCMShipLanding01 persist + Ext (0,0), dumped via world_map. Skip REOverlay*
# pack-ins and PrefabPackinPivotDummy — those are vanilla encounter/pack-in
# internals. Each row is (edid_suffix, base, pos, rot_z, persistent).
LANDING_KIT: list[tuple[str, int, tuple[float, float, float], float, bool]] = [
    ("ShipMarker", STAT_SHIP_LANDING_MARKER, (49.58, 49.72, 4.29), 0.0, True),
    ("Patrol01", IDLM_PATROL_IDLE, (13.5, 35.5, 4.62), 3.927, True),
    ("XMarker", STAT_XMARKER, (49.08, 48.97, 21.4), 0.0, True),
    ("XHeading", STAT_XMARKER_HEADING, (2.95, 3.69, 2.42), 0.785, True),
    ("COC", STAT_COC_MARKER, (4.58, 2.87, 2.44), 0.785, True),
    ("Patrol02", IDLM_PATROL_IDLE, (48.5, 91.0, 4.37), 0.0, True),
    ("MapMarker", STAT_MAP_MARKER_SHORT, (49.59, 50.36, 4.35), 0.0, True),
    ("Patrol03", IDLM_PATROL_IDLE, (32.5, 7.5, 4.45), 3.572, True),
    ("Patrol04", IDLM_PATROL_IDLE, (9.5, 66.0, 4.5), 5.788, True),
    ("LandingZone", ACTI_LANDING_ZONE, (49.58, 49.72, 4.29), 0.0, False),
    ("Patrol05", IDLM_PATROL_IDLE, (91.5, 64.0, 4.47), 0.785, False),
    ("Patrol06", IDLM_PATROL_IDLE, (94.0, 13.0, 4.59), 2.103, False),
    ("Shrub01", BMMO_SHRUB_PRIMARY, (87.56, 89.32, 4.64), 0.157, False),
    ("Shrub02", BMMO_SHRUB_PRIMARY, (92.61, 78.12, 4.25), 0.092, False),
    ("Shrub03", BMMO_SHRUB_PRIMARY, (7.83, 24.54, 4.18), 4.926, False),
    ("NavSeed", STAT_NAVMESH_SEED, (45.8, 46.4, 4.23), 0.0, False),
    ("Shrub04", BMMO_SHRUB_PRIMARY, (87.23, 85.45, 4.62), 1.144, False),
    ("Shrub05", BMMO_SHRUB_PRIMARY, (4.19, 21.97, 4.09), 3.241, False),
    ("RockS01", BMMO_ROCK_SMALL, (14.57, 90.75, 4.21), 2.855, False),
    ("Shrub06", BMMO_SHRUB_PRIMARY, (69.42, 17.27, 4.24), 5.585, False),
    ("RockS02", BMMO_ROCK_SMALL, (13.99, 96.6, 4.36), 5.803, False),
    ("Shrub07", BMMO_SHRUB_PRIMARY, (12.2, 41.12, 4.26), 4.158, False),
    ("Shrub08", BMMO_SHRUB_PRIMARY, (83.77, 4.65, 4.7), 1.134, False),
    ("Shrub09", BMMO_SHRUB_PRIMARY, (10.92, 37.0, 4.42), 0.164, False),
    ("Shrub10", BMMO_SHRUB_PRIMARY, (1.17, 36.48, 3.92), 0.617, False),
    ("RockS03", BMMO_ROCK_SMALL, (1.82, 23.75, 4.22), 4.773, False),
    ("Tree01", BMMO_TREE, (90.97, 7.9, 4.56), 3.147, False),
    ("RockS04", BMMO_ROCK_SMALL, (4.15, 26.23, 4.19), 5.643, False),
    ("Shrub11", BMMO_SHRUB_PRIMARY, (93.89, 82.23, 4.27), 4.016, False),
    ("Shrub12", BMMO_SHRUB_PRIMARY, (90.19, 80.75, 4.27), 4.471, False),
    ("RockS05", BMMO_ROCK_SMALL, (0.1, 27.53, 3.8), 1.899, False),
    ("RockS06", BMMO_ROCK_SMALL, (95.81, 3.18, 4.76), 3.655, False),
    ("RockM01", BMMO_ROCK_MEDIUM, (9.28, 94.47, 3.68), 1.214, False),
    ("Shrub13", BMMO_SHRUB_PRIMARY, (3.59, 92.1, 4.4), 1.355, False),
]
# XMarker sits at z=21.4 on purpose. COC/XHeading were on the cell corner;
# bowls put that XY in the moat, so they plant on the pad instead.
LANDING_KIT_Z_KEEP = frozenset({"XMarker"})
LANDING_KIT_PAD = frozenset({"COC", "XHeading"})
LANDING_KIT_PAD_XY = {
    "COC": (46.0, 47.0),
    "XHeading": (44.37, 47.82),
}
LANDING_KIT_WATER_LIP = 0.08
XTEL_NO_ALARM = 0x1
XTEL_NO_LOAD_SCREEN = 0x2
XTEL_RELATIVE = 0x4
XESP_OPPOSITE = 0x1
XESP_POP_IN = 0x2
IPCT_NO_DECAL = 0x01
LIGH_OMNI = 0
LIGH_SHADOW_SPOT = 1
BPT_TORSO = 0
BPT_HEAD1 = 1
BPT_ROOT = 18
BPT_COM = 19

# ARMO / ARMA header flags.
ARMO_NON_PLAYABLE = 0x00000004
ARMA_IS_SKIN = 0x00000080
ARMA_NO_MODEL = 0x00000400

# FACT.DATA / XNAM combat reaction (wbFactionRelations).
FACT_HIDDEN = 0x00000001
FACT_SPECIAL_COMBAT = 0x00000002
FACT_TRACK_CRIME = 0x00000040
FACT_VENDOR = 0x00004000
FACT_CAN_BE_OWNER = 0x00008000
FACT_NEUTRAL = 0
FACT_ENEMY = 1
FACT_ALLY = 2
FACT_FRIEND = 3

# CSTY.DATA flags (DefaultCombatStyle is 0x61).
CSTY_DUELING = 0x01
CSTY_FLANKING = 0x02
CSTY_ALLOW_DUAL_WIELD = 0x04
CSTY_CHARGING = 0x08
CSTY_RETARGET_MELEE = 0x10
CSTY_PREFER_WALK_STRAFE = 0x20
CSTY_GROUP_COHESION = 0x40
CSTY_COVER_UNTIL_SUPPRESSED = 0x80
CSTY_DEFAULT_FLAGS = CSTY_DUELING | CSTY_PREFER_WALK_STRAFE | CSTY_GROUP_COHESION

# DefaultCombatStyle space / template blobs -- named ground structs overlay
# these; space maneuver tables stay measured (nested power-weighting).
_CSTY_CSGD = bytes.fromhex(
    "0000003f0000003f0000803f0000803f0000803f0000803f0000803f0000803f"
    "0000803fcdcc4c3fcdcc4c3ecdcc4c3e000000000000803f0000803f"
)
_CSTY_CSME = bytes.fromhex(
    "0000803f0000803f0000803f0000803f0000803f0000803f0000803fcdcccc3d"
    "0000803f0000803f"
)
_CSTY_CSRA = bytes.fromhex("0000403fcdcc4c3e0000803f0000803f0000803f0000803f")
_CSTY_CSCR = bytes.fromhex(
    "cccc4c3ecccc4c3ecccc4c3ecccc4c3e00000000000000000000000000000000"
    "00000000000000000000003f000000000000003f"
)
_CSTY_CSLR = bytes.fromhex(
    "0000003f0000003f0000003f0000003f0000003fcdcc4c3e000000000000003f"
    "0000003f"
)
_CSTY_CSCV = bytes.fromhex("0000003f0000003f")
_CSTY_CSFL = bytes.fromhex(
    "0000003f0000803f0000003f0000003f0000003f0000003f0000003f0000403f"
)
_CSTY_CSTN = bytes.fromhex(
    "0000803f0000803f00007a440000803f0000004000000041000020410000a040"
)
_CSTY_CSSG = bytes.fromhex(
    "0000003f0000003fcccc4c3e0000803f0000803f0000803f0000803f0000803f"
    "0000803f0000803f0000803f0000803f0000803f0000803f0000803f0000803f"
    "0000803f000000000000803f00007042010100009999993ecccc4c3e9999993e"
    "0000803ecccc4c3d3333333f0000803e3333333fcccc4c3d"
)
_CSTY_CSSM = bytes.fromhex(
    "0000a040000070410000a0400000a0400000204100000000000000000000a040"
    "0000404000002041000040400000404000007041000000000000000000000000"
)
_CSTY_CSSR = bytes.fromhex(
    "0000003f0000003f0000003f9a99993ecdcc4c3e9a99993e0000803ecdcc4c3d"
    "3333333f0000803e3333333fcdcc4c3d9a99993ecdcc4c3e9a99993e0000803e"
    "cdcc4c3d3333333f0000803e3333333fcdcc4c3d"
)
_CSTY_CSSA = bytes.fromhex(
    "0000003f9a99993ecdcc4c3e9a99993e0000803ecdcc4c3d3333333f0000803e"
    "3333333fcdcc4c3d"
)
_CSTY_CSSD = bytes.fromhex("0000fa4400007a450080bb45")

# NPC_Sneak_MT.SPED -- 252 bytes. Pack-in interior XCLL. GenLight1 extras.
_MOVT_SPED = bytes.fromhex(
    "00000000ec51383fa4709d3f52b8de3f6666f640db0f4940db0f494000000000"
    "ec51383fa4709d3f52b8de3f00000000000000000000b44200000000ec51383f"
    "a4709d3f52b8de3f0000b44200004d430040c24300000000ec51383fa4709d3f"
    "52b8de3fdb0fc93fdb0f4940db0f494000000000db0f4940db0f4940db0f4940"
    "db0fc93f00000000000000000000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000000000000000000000000000"
    "0000000000000000000000000000000000000000000000000000000000000000"
    "db0fc940db0fc940db0fc940db0fc940db0fc9400000000000000000"
)
_CELL_XCLL = bytes.fromhex(
    "000000000000000000000000000000000000000000000000000000000000803f"
    "000000000000803f000000000000803f00000000000000009f07000000000000"
    "00401c4600000000000000000000803f0000803f0000803f0000803f0000803f"
    "0000000000401c4603ababab"
)
# DebugRange.XCLL -- playable interior lighting (DefaultLightingTemplate cells).
_CELL_XCLL_LIT = bytes.fromhex(
    "282417003f4749004b6361000000000000803b4500000000000000000000803f"
    "000000003333333f2c24180023241500282517002822170013110a003c362300"
    "000000000000803f635f4b003333333fff07000000000000e004000000000000"
    "00401c464b63610000ababab"
)
# DefaultWorld unbounded map bounds / land data / map offset.
_WRLD_NAM0 = bytes.fromhex("0000c8510000c851")
_WRLD_NAM9 = bytes.fromhex("0000c8d10000c8d1")
_WRLD_ONAM = bytes.fromhex("0000803f000000000000000000000000")
_WRLD_XCLW = bytes.fromhex("ffffffff")
_WRLD_WHGT = bytes.fromhex("ffff7fff")
_LIGH_DAT2 = bytes.fromhex(
    "ffffffff0000c040dcf2fa00010000000000803f0000b4420000803f0000803f"
    "0000000000000000000000000000000000002041900100000200000000000000"
    "000080c00000604100008040"
)
_LIGH_FLBD = bytes.fromhex("00000000000000000000803f0000803f0000c84201000000")
_LIGH_FLRD = bytes.fromhex("0000000000000000000000000000803f00000000")
_LIGH_FLGD = bytes.fromhex(
    "00000000000000000000003f0000003f00000000000000000000000000000000"
    "0000803f0000803f000000000000000000000000000000000000000000000000"
    "000000000000000000000000000000000000000000000000"
)
_LIGH_LLLD = bytes.fromhex("0f000000")
_LIGH_FLAD = bytes.fromhex("0000803f0000803f0000803f00000000")
_LIGH_FVLD = bytes.fromhex("0000803f")

# Skin_HopperA_AAhopper BO64 (biped object). Apparel uses ARMO_BO64_APPAREL.
_ARMO_BO64_SKIN = bytes.fromhex("0800000000000000")

# DEST stage: destroy + VATS-targetable. Measured on FragGrenadeProjectile.
DSTD_DESTROY = 0x04
DSTD_VATS_TARGETABLE = 0x02


def _add_dest(f: "Form", explosion: int, *, health: int = 5) -> None:
    """DEST / DSTD / DSTF. dataSize still excludes the 24-byte record header."""
    f.add("DEST", struct.pack("<i", health) + bytes((1, 0, 0, 0)))
    f.add(
        "DSTD",
        bytes((0, 0, 0, DSTD_DESTROY | DSTD_VATS_TARGETABLE))
        + struct.pack("<iIIif", 0, explosion, 0, 0, 0.0),
    )
    f.marker("DSTF")


# CLAS.DATA on Citizen / SecurityGuardClass.
_CLAS_DATA = bytes.fromhex("0000fcff")

# Trailing numeric payload of BGSStarDataComponent after the catalogue
# len-string. Measured on _Test2Star (empty catalogue); SolStar prepends "SOL".
_STDT_STAR_DATA_TAIL = bytes.fromhex(
    "020000004735c74bc73f000000000000403fae47e13f9c02000000000000c6160000"
)
# BGSOrbitedDataComponent on SolStar / _Test2Star.
_STDT_ORBITED_DEFAULT = bytes.fromhex("00000000000000004bf0c871c0fe29490000803f")

# Keyword.TNAM (wbKeywordTypeEnum)
KYWD_NONE = 0
KYWD_ATTACH_POINT = 2  # ap_gun_* / workbench sockets (vanilla TNAM)
KYWD_MOD_ASSOCIATION = 5
KYWD_RECIPE_FILTER = 9

# AVIF.NAM1
AV_DERIVED = 0
AV_ATTRIBUTE = 1
AV_SKILL = 2
AV_RESOURCE = 9
AV_VARIABLE = 8

# AVIF.AVFL
AVFL_DEFAULT_0 = 0x00000400
AVFL_DEFAULT_1 = 0x00000800
AVFL_DEFAULT_100 = 0x00001000
AVFL_MAXIMUM_100 = 0x00400000

# SPEL.SPIT / MGEF.DATA
CAST_CONSTANT = 0
CAST_FIRE_FORGET = 1
CAST_CONCENTRATION = 2

DELIVER_SELF = 0
DELIVER_TOUCH = 1
DELIVER_AIMED = 2
DELIVER_TARGET_ACTOR = 3
DELIVER_TARGET_LOCATION = 4

SPELL_SPELL = 0
SPELL_ABILITY = 4

# MGEF.DATA archetype (wbEnum / EffectArchetypes::ArchetypeID)
ARCH_VALUE_MODIFIER = 0
ARCH_SCRIPT = 1
ARCH_INVISIBILITY = 11
ARCH_CLOAK = 35
ARCH_SLOW_TIME = 37
ARCH_SPAWN_HAZARD = 40

# MGEF.DATA flags
MGEF_HOSTILE = 1 << 0
MGEF_RECOVER = 1 << 1
MGEF_DETRIMENTAL = 1 << 2
MGEF_NO_HIT_EVENT = 1 << 4
MGEF_DISPEL_WITH_KEYWORDS = 1 << 8
MGEF_NO_DURATION = 1 << 9
MGEF_NO_MAGNITUDE = 1 << 10
MGEF_NO_AREA = 1 << 11
MGEF_FX_PERSIST = 1 << 12
MGEF_HIDE_IN_UI = 1 << 15

# QUST.DNAM flags
QUEST_START_GAME_ENABLED = 0x000001
QUEST_STARTS_ENABLED = 0x000010
QUEST_RUN_ONCE = 0x000100


@dataclass(frozen=True, slots=True)
class Layout:
    """Fixed-offset binary struct. Unknown bytes stay intact when overlaying."""

    size: int
    fields: dict[str, tuple[str, int]]  # name -> (struct fmt, offset)

    def unpack(self, data: bytes) -> dict:
        out = {}
        for name, (fmt, off) in self.fields.items():
            n = struct.calcsize(fmt)
            if off + n > len(data):
                continue
            vals = struct.unpack_from(fmt, data, off)
            out[name] = vals[0] if len(vals) == 1 else vals
        return out

    def overlay(self, data: bytes | None = None, **fields) -> bytes:
        buf = bytearray(data if data is not None else bytes(self.size))
        if len(buf) < self.size:
            buf.extend(bytes(self.size - len(buf)))
        for name, value in fields.items():
            if name not in self.fields:
                raise KeyError(f"{name!r} is not a field of this layout "
                               f"(have {', '.join(self.fields)})")
            fmt, off = self.fields[name]
            if isinstance(value, tuple):
                struct.pack_into(fmt, buf, off, *value)
            else:
                struct.pack_into(fmt, buf, off, value)
        return bytes(buf)

    def pack(self, **fields) -> bytes:
        return self.overlay(None, **fields)


# The struct tables below used to be written out here by hand (after xEdit, CommonLibSF and notes on the
# Creation Kit). They are now built from PluginForge's measured fields: pf_layouts.py, with the names the
# builders use kept as aliases (pf_layout_aliases.json). docs/pf_layout_check.md compares old and new.
import sys as _sys  # noqa: E402

if str(Path(__file__).resolve().parent) not in _sys.path:      # sfform is also loaded by file path (XEditAssist, SFMAG)
    _sys.path.append(str(Path(__file__).resolve().parent))
import pf_layouts as _pf  # noqa: E402


def _sig(tag: bytes | str) -> bytes:
    if isinstance(tag, str):
        tag = tag.encode("ascii")
    if len(tag) != 4:
        raise ValueError(f"subrecord tag must be 4 bytes, got {tag!r}")
    return tag


SPIT = Layout(*_pf.table("SPIT"))

EFIT = Layout(*_pf.table("EFIT"))

# 136 bytes. Every byte is named so unpack/pack is lossless.
MGEF_DATA = Layout(*_pf.table("MGEF_DATA"))

# EXPL.ENAM -- 164 bytes on ParticleFuseLightExplosion.
ENAM = Layout(*_pf.table("ENAM"))

# PROJ.PROD -- 127 bytes on ParticleProjectilePistol; prefix is fixed, the
# muzzle-flash particle name after +81 is a length-prefixed string, then 29
# bytes of muzzle params. CK reads that trailer unconditionally: an 81-byte
# PROD alone triggers "BasicStream:: Read past end" (see Arc_Proj_MyconidraThorn).
PROD = Layout(*_pf.table("PROD"))

# Empty muzzle-flash name (u32 strlen=0) + ParticleProjectilePistol params.
# Total synthesized PROD = 81 + 33 = 114 (same shape as merged MS_ABomb PROJs).
# CK always reads this trailer; Layout.size alone is not CK-safe.
PROD_EMPTY_MUZZLE_TAIL = (
    b"\x00\x00\x00\x00"
    + bytes.fromhex("a69b443b02000000020000000000004842cdcc4c3e9a99193e00000000")
)
PROD_MIN_CK_SIZE = PROD.size + len(PROD_EMPTY_MUZZLE_TAIL)  # 114


def ensure_prod_ck_trailer(blob: bytes | None) -> bytes:
    """Pad PROJ.PROD so Creation Kit can finish reading the muzzle-flash trailer.

    Measured 2026-09-05: loading ArcaneConduit.esm crashed CK with
    ``BasicStream:: Read past end`` / ACCESS_VIOLATION while parsing
    ``Arc_Proj_MyconidraThorn`` (PROD was exactly Layout.size=81, no trailer).
    Stack held ``BGSProjectile*`` for that form. Empty-name trailer (114) is
    enough; donor clones may be 127 with a non-empty ``Muzzle Flash`` string.
    """
    if blob is None:
        return bytes(PROD.size) + PROD_EMPTY_MUZZLE_TAIL
    if len(blob) < PROD_MIN_CK_SIZE:
        if len(blob) < PROD.size:
            blob = blob + bytes(PROD.size - len(blob))
        if len(blob) == PROD.size:
            return blob + PROD_EMPTY_MUZZLE_TAIL
        # Partial trailer — still too short for CK. Re-seed a known-good empty tail.
        return blob[: PROD.size] + PROD_EMPTY_MUZZLE_TAIL
    return blob


# HAZD.DNAM -- 92 bytes. Bytes 0-39 are a Wwise sound reference.
HAZD_DNAM = Layout(*_pf.table("HAZD_DNAM"))

QUST_DNAM = Layout(*_pf.table("QUST_DNAM"))

OBND = Layout(*_pf.table("OBND"))

# OPDS -- 80 bytes (wbObjectPaletteDefaults). EncShip_C_Stroud_Vanquisher01.
OPDS = Layout(*_pf.table("OPDS"))

# STDT.BNAM -- parsec XYZ. STDT orbited component is 20 bytes (double+double+float).
STDT_BNAM = Layout(*_pf.table("STDT_BNAM"))

STDT_ORBITED = Layout(*_pf.table("STDT_ORBITED"))

# PNDT body ENAM -- 72 bytes on JemisonPlanetData (xEdit Orbital Data).
PNDT_ORBITAL = Layout(*_pf.table("PNDT_ORBITAL"))

# PNDT body FNAM -- 24 bytes (xEdit Orbited Data).
PNDT_ORBITED = Layout(*_pf.table("PNDT_ORBITED"))

PNDT_GALAXY = Layout(*_pf.table("PNDT_GALAXY"))

PNDT_ATMO = Layout(*_pf.table("PNDT_ATMO"))

# WEAP -- SpaceshipCannon01.
WAM2 = Layout(*_pf.table("WAM2"))

WAIM = Layout(*_pf.table("WAIM"))

WDMG = Layout(*_pf.table("WDMG"))

WFIR = Layout(*_pf.table("WFIR"))

WCHG = Layout(*_pf.table("WCHG"))

WGEN = Layout(*_pf.table("WGEN"))

WFLG = Layout(*_pf.table("WFLG"))

AMMO_DATA = Layout(*_pf.table("AMMO_DATA"))

AMMO_DNAM = Layout(*_pf.table("AMMO_DNAM"))

LCTN_DATA = Layout(*_pf.table("LCTN_DATA"))

WTUR = Layout(*_pf.table("WTUR"))

WMEL = Layout(*_pf.table("WMEL"))

QNAM = Layout(*_pf.table("QNAM"))

WRLO = Layout(*_pf.table("WRLO"))

WVAR = Layout(*_pf.table("WVAR"))

WVIS = Layout(*_pf.table("WVIS"))

WTRM = Layout(*_pf.table("WTRM"))

# NPC_.ACBS -- 16 bytes on PCM_Kumasi_Kumasi-I_Critter01.
ACBS = Layout(*_pf.table("ACBS"))

AIDT = Layout(*_pf.table("AIDT"))

NPC_DNAM = Layout(*_pf.table("NPC_DNAM"))

MWGT = Layout(*_pf.table("MWGT"))

# RACE.DAT2 -- 221 bytes (xEdit through EM-shock immunity duration).
RACE_DAT2 = Layout(*_pf.table("RACE_DAT2"))

# Whole vanilla DAT2 (Starfield.esm 1.16.244) of the races whose graphs our creatures use: Creature_NonStrafing
# (QuadrupedC), Creature_Strafing (HexapodA), Creature_Wrapping_SwimmerA (SwimmerA). race(movement=...) starts
# from one of these. patch_record.py race_movement applies the same to installed plugins.
RACE_DAT2_VANILLA = {
    "QuadrupedCRace": bytes.fromhex("0000803f0000803f4ca6aa3e4ca6aa3e4ca6aa3eabaaaa3eabaaaa3eabaaaa3e39891000004292000000403f0000004001000000ffffffffffffffff00000000ffffffffffffffff030000000000a041000000000000803e0000344200000000000000000000000000000000000000000000000000000000000096c300000000ffffffff00000000000000000000000000000000000000000000b4420000b4420000803e0000803ecdcccc3d00000041000080410ad7233c0300000000000000010000803f00001644000016440000803f000000000000803f0000803f"),
    "SwimmerARace": bytes.fromhex("0000803f0000803f4ca6aa3e4ca6aa3e4ca6aa3e4ca6aa3e4ca6aa3e4ca6aa3e69811040004202000000403f0000403f03000000ffffffffffffffff000000001e000000ffffffff030000000000a041000000000000803e0000704100000000000000000000000000000000000000000000000000000000000096c300000000ffffffff00000000000000000000000000000000000000000000b4420000b4420000000000000000000000000000000000000000000000000300000001000000010000803f00004040000040400000803f000000000000803f0000803f"),
    "HexapodARace": bytes.fromhex("0000803f0000803f4ca6aa3e4ca6aa3e4ca6aa3eabaaaa3eabaaaa3eabaaaa3e39011000004282000000403f0000403f02000000ffffffffffffffff00000000ffffffffffffffff030000000000a041000000000000803e0000a04000000000000000000000000000000000000000000000000000000000000096c300000000ffffffff00000000000000000000000000000000000000000000b4420000b4420000803e0000803ecdcccc3d00000041000080410ad7233c0300000000000000010000803f00001644000016440000803f000000000000803f0000803f"),
}

# RACE.ATKD -- 48 bytes on CritterRace (xEdit Attack Data).
ATKD = Layout(*_pf.table("ATKD"))

# ARMO.DATA / FNAM. ARMA.DNAM is 13 bytes of zeros on AA_OctopedeA_ScorpionNoTailA.
ARMO_DATA = Layout(*_pf.table("ARMO_DATA"))

ARMO_FNAM = Layout(*_pf.table("ARMO_FNAM"))

ARMA_DNAM = Layout(*_pf.table("ARMA_DNAM"))

# FACT.CRVA -- 24 bytes on PlayerFaction / CrimeFactionUC.
FACT_CRVA = Layout(*_pf.table("FACT_CRVA"))

FACT_VENV = Layout(*_pf.table("FACT_VENV"))

# CSTY ground-combat structs. Sizes match DefaultCombatStyle.
CSGD = Layout(*_pf.table("CSGD"))

CSME = Layout(*_pf.table("CSME"))

CSRA = Layout(*_pf.table("CSRA"))

CSCR = Layout(*_pf.table("CSCR"))

CSLR = Layout(*_pf.table("CSLR"))

CSCV = Layout(*_pf.table("CSCV"))

CSFL = Layout(*_pf.table("CSFL"))

CSTN = Layout(*_pf.table("CSTN"))

MISC_DATA = Layout(*_pf.table("MISC_DATA"))

KEYM_DATA = Layout(*_pf.table("KEYM_DATA"))

# ENCH.ENIT -- 27 unaligned bytes on Ench_Legendary_Armor_Incendiary.
ENCH_ENIT = Layout(*_pf.table("ENCH_ENIT"))

# ALCH.ENIT -- 56 bytes (16 gameplay + 40-byte Wwise sound, zeroed).
ALCH_ENIT = Layout(*_pf.table("ALCH_ENIT"))

# STAT.DNAM -- 8 bytes on DoorMarker (max angle + pad float).
STAT_DNAM = Layout(*_pf.table("STAT_DNAM"))

# BOOK.DNAM -- 17 bytes on CF_KryxHistoryInterview_Slate001.
BOOK_DNAM = Layout(*_pf.table("BOOK_DNAM"))

# AMDL.ANAM -- 65 bytes on BaseSniperRifle_AM.
AMDL_ANAM = Layout(*_pf.table("AMDL_ANAM"))

PACK_PKDT = Layout(*_pf.table("PACK_PKDT"))

PACK_PSDT = Layout(*_pf.table("PACK_PSDT"))

PACK_PKCU = Layout(*_pf.table("PACK_PKCU"))

PACK_PLDT = Layout(*_pf.table("PACK_PLDT"))

PERK_DATA = Layout(*_pf.table("PERK_DATA"))

BPD2 = Layout(*_pf.table("BPD2"))

IPCT_DATA = Layout(*_pf.table("IPCT_DATA"))

LIGH_DAT2 = Layout(*_pf.table("LIGH_DAT2"))

MOVT_SPED = Layout(*_pf.table("MOVT_SPED"))

CELL_XCLL = Layout(*_pf.table("CELL_XCLL"))

CELL_XCLC = Layout(*_pf.table("CELL_XCLC"))

REFR_DATA = Layout(*_pf.table("REFR_DATA"))

XPRM = Layout(*_pf.table("XPRM"))

XTEL = Layout(*_pf.table("XTEL"))

XESP = Layout(*_pf.table("XESP"))

WRLD_DNAM = Layout(*_pf.table("WRLD_DNAM"))

WRLD_ONAM = Layout(*_pf.table("WRLD_ONAM"))

CTDA = Layout(*_pf.table("CTDA"))

LAYOUTS = {
    b"SPIT": SPIT,
    b"EFIT": EFIT,
    b"ENAM": ENAM,
    b"PROD": PROD,
    b"DNAM": HAZD_DNAM,  # HAZD; QUST.DNAM is QUST_DNAM -- patch() takes layout
    b"OBND": OBND,
    b"OPDS": OPDS,
    b"WAM2": WAM2,
    b"WAIM": WAIM,
    b"WDMG": WDMG,
    b"WFIR": WFIR,
    b"WCHG": WCHG,
    b"WGEN": WGEN,
    b"WFLG": WFLG,
    b"WTUR": WTUR,
    b"WMEL": WMEL,
    b"QNAM": QNAM,
    b"WRLO": WRLO,
    b"WVAR": WVAR,
    b"WVIS": WVIS,
    b"WTRM": WTRM,
    b"ACBS": ACBS,
    b"AIDT": AIDT,
    b"ATKD": ATKD,
    b"CSGD": CSGD,
    b"CSME": CSME,
    b"CSRA": CSRA,
    b"ENIT": ENCH_ENIT,
    b"PKDT": PACK_PKDT,
    b"CTDA": CTDA,
    b"XCLC": CELL_XCLC,
    b"XCLL": CELL_XCLL,
}


class Form:
    """A record assembled from named subrecords. No donor record required."""

    def __init__(
        self,
        signature: bytes | str,
        form_id: int,
        *,
        edid: str = "",
        flags: int = 0,
        form_version: int = HEADER_FORM_VERSION,
    ) -> None:
        self.signature = _sig(signature)
        self.form_id = form_id
        self.flags = flags
        self.form_version = form_version
        self._subs: list[Sub] = []
        if edid:
            self.add("EDID", zstring(edid))

    def add(self, tag: bytes | str, data: bytes) -> Form:
        self._subs.append(Sub(_sig(tag), data))
        return self

    def set(self, tag: bytes | str, data: bytes) -> Form:
        tag_b = _sig(tag)
        for s in self._subs:
            if s.tag == tag_b:
                s.data = data
                return self
        return self.add(tag_b, data)

    def string(self, tag: bytes | str, text: str) -> Form:
        return self.add(tag, zstring(text))

    def u32(self, tag: bytes | str, value: int) -> Form:
        return self.add(tag, struct.pack("<I", value))

    def u16(self, tag: bytes | str, value: int) -> Form:
        return self.add(tag, struct.pack("<H", value))

    def u8(self, tag: bytes | str, value: int) -> Form:
        return self.add(tag, struct.pack("<B", value))

    def f32(self, tag: bytes | str, value: float) -> Form:
        return self.add(tag, struct.pack("<f", value))

    def f64(self, tag: bytes | str, value: float) -> Form:
        return self.add(tag, struct.pack("<d", value))

    def i32(self, tag: bytes | str, value: int) -> Form:
        return self.add(tag, struct.pack("<i", value))

    def marker(self, tag: bytes | str) -> Form:
        return self.add(tag, b"")

    def vec3(self, tag: bytes | str, x: float, y: float, z: float) -> Form:
        return self.add(tag, struct.pack("<fff", x, y, z))

    def formid(self, tag: bytes | str, value: int) -> Form:
        return self.u32(tag, value)

    def component(self, class_name: str, *fields: tuple[bytes | str, bytes]) -> Form:
        """BFCB ... BFCE block. `class_name` is the C++ component class."""
        self.add("BFCB", zstring(class_name))
        for tag, data in fields:
            self.add(tag, data)
        self.add("BFCE", b"")
        return self

    def rgba(self, tag: bytes | str, r: int, g: int, b: int, a: int = 0) -> Form:
        return self.add(tag, bytes((r & 0xFF, g & 0xFF, b & 0xFF, a & 0xFF)))

    def bgra(self, tag: bytes | str, r: int, g: int, b: int, a: int = 0) -> Form:
        """xEdit wbByteBGRA: Blue, Green, Red, Alpha. `r,g,b` stay RGB in Python."""
        return self.add(tag, bytes((b & 0xFF, g & 0xFF, r & 0xFF, a & 0xFF)))

    def bounds(
        self,
        xmin: float = 0,
        ymin: float = 0,
        zmin: float = 0,
        xmax: float = 0,
        ymax: float = 0,
        zmax: float = 0,
    ) -> Form:
        return self.add("OBND", OBND.pack(
            xmin=xmin, ymin=ymin, zmin=zmin, xmax=xmax, ymax=ymax, zmax=zmax,
        ))

    def odty(self, value: float = 0.0) -> Form:
        return self.f32("ODTY", value)

    def keywords(self, *form_ids: int) -> Form:
        ids = [fid for fid in form_ids if fid]
        self.add("KSIZ", struct.pack("<I", len(ids)))
        self.add("KWDA", b"".join(struct.pack("<I", fid) for fid in ids))
        return self

    def struct(self, tag: bytes | str, layout: Layout, **fields) -> Form:
        return self.add(tag, layout.pack(**fields))

    def model(self, path: str, *, light_layer: int = 1) -> Form:
        self.string("MODL", path)
        self.u32("FLLD", light_layer)
        return self

    def build(self) -> Record:
        return new_record(
            self.signature,
            self.form_id,
            encode_subs(self._subs),
            flags=self.flags,
            form_version=self.form_version,
        )


def patch(rec: Record, tag: bytes | str, layout: Layout, **fields) -> Record:
    """Overwrite named fields inside an existing subrecord, keep the rest."""
    tag_b = _sig(tag)
    raw = rec.sub(tag_b)
    if raw is None:
        rec.set_sub(tag_b, layout.overlay(None, **fields))
        return rec
    rec.set_sub(tag_b, layout.overlay(raw, **fields))
    return rec


def _kwda(rec: Record) -> list[int]:
    raw = rec.sub(b"KWDA")
    if not raw:
        return []
    return [struct.unpack_from("<I", raw, i)[0] for i in range(0, len(raw) - 3, 4)]


# --------------------------------------------------------------------------
# from-scratch factories
# --------------------------------------------------------------------------


def kywd(
    edid: str,
    form_id: int,
    *,
    color: tuple[int, int, int, int] = (255, 255, 255, 0),
    type: int = KYWD_NONE,
    notes: str = "",
    full: str = "",
) -> Record:
    """Keyword. CK writes EDID CNAM DNAM TNAM FNAM FULL (FNAM is zeros)."""
    f = Form("KYWD", form_id, edid=edid)
    f.rgba("CNAM", *color)
    if notes:
        f.string("DNAM", notes)
    f.u32("TNAM", type)
    f.u32("FNAM", 0)
    if full:
        f.string("FULL", full)
    return f.build()


def avif(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    default: float = 0.0,
    flags: int = AVFL_DEFAULT_0,
    type: int = AV_VARIABLE,
    minimum: float | None = None,
    maximum: float | None = None,
) -> Record:
    """Actor value. Matches QuantumEssence unless min/max are set."""
    f = Form("AVIF", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    f.f32("NAM0", default)
    f.u32("AVFL", flags)
    f.u32("NAM1", type)
    if minimum is not None:
        f.f32("NAM2", minimum)
    if maximum is not None:
        f.f32("NAM3", maximum)
    return f.build()


def spel(
    edid: str,
    form_id: int,
    *,
    full: str,
    desc: str = "",
    effect: int,
    magnitude: float = 0.0,
    area: float = 0.0,
    duration: int = 0,
    keywords: list[int] | None = None,
    cost: int = 0,
    spell_type: int = SPELL_SPELL,
    cast_type: int = CAST_FIRE_FORGET,
    delivery: int = DELIVER_TOUCH,
    charge_time: float = 0.0,
    cast_duration: float = 0.0,
    range: float = 0.0,
    casting_perk: int = 0,
    spit_flags: int = 0,
    equip_type: int = EQUP_EITHER_HAND,
    effect_index: int = 1,
    extra_effects: list | None = None,
) -> Record:
    """A complete SPEL. Effect block is EFID/EFIT/EFIF/MUID like vanilla.

    `extra_effects` is extra (effect, magnitude, duration) or
    (effect, magnitude, area, duration) tuples after the primary.
    """
    f = Form("SPEL", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    # CK: KSIZ/KWDA before ETYP/DESC/SPIT. After SPIT, xEdit flags them unexpected.
    if keywords:
        f.keywords(*keywords)
    if equip_type:
        f.formid("ETYP", equip_type)
    f.string("DESC", desc)
    f.struct(
        "SPIT",
        SPIT,
        cost=cost,
        flags=spit_flags,
        spell_type=spell_type,
        charge_time=charge_time,
        cast_type=cast_type,
        delivery=delivery,
        cast_duration=cast_duration,
        range=range,
        casting_perk=casting_perk,
    )
    chain: list[tuple[int, float, float, int]] = [
        (effect, float(magnitude), float(area), int(duration))
    ]
    for item in extra_effects or ():
        if len(item) == 3:
            ef, mag, dur = item
            chain.append((int(ef), float(mag), 0.0, int(dur)))
        else:
            ef, mag, ar, dur = item
            chain.append((int(ef), float(mag), float(ar), int(dur)))
    for i, (ef, mag, ar, dur) in enumerate(chain, start=effect_index):
        _add_effect(f, ef, magnitude=mag, area=ar, duration=dur, index=i)
    return f.build()


def mgef(
    edid: str,
    form_id: int,
    *,
    full: str,
    desc: str = "",
    keywords: list[int] | None = None,
    data: bytes | None = None,
    **fields,
) -> Record:
    """Magic effect. Pass DATA fields by name, or `data=` as a starting blob."""
    blob = MGEF_DATA.overlay(data, **fields)
    f = Form("MGEF", form_id, edid=edid)
    f.string("FULL", full)
    if keywords:
        f.keywords(*keywords)
    f.add("DATA", blob)
    f.string("DNAM", desc)
    return f.build()


# SFBGS00D.esm GWED GravitationalEffectData (0108C99E). BETH/STRT reflection
# blob for BGSGravityWielderEffectData: Speed=20, StoppingDistance=1.8.
# Verified against the live class (sizeof 0x40, members at +0x38 / +0x3C).
GWED_REFL_MASSHOLD = bytes.fromhex(
    "424554480800000004000000050000005354525433000000"
    "424753477261766974795769656c6465724566666563744461746100"
    "53706565640053746f7070696e6744697374616e636500"
    "545950450400000001000000"
    "434c4153240000000000000000000000000002001c00000011ffffff18010400"
    "2200000011ffffff1c010400"
    "4f424a540c000000000000000000a0416666e63f"
)


def gwed(edid: str, form_id: int, *, refl: bytes = GWED_REFL_MASSHOLD) -> Record:
    """Gravity wielder data (GWED). REFL is the mapped donor blob, not guessed."""
    f = Form("GWED", form_id, edid=edid)
    f.add("REFL", refl)
    return f.build()


def cobj(
    edid: str,
    form_id: int,
    *,
    workbench: int,
    created: int,
    count: int = 1,
    components: list[tuple[int, int]] | None = None,
    value: int = 0,
    desc: str = "",
    menu_priority: float = 0.0,
    tier: int = 0,
    learn_method: int = 3,
) -> Record:
    """Constructible object. FVPA entries are (component FormID, count)."""
    f = Form("COBJ", form_id, edid=edid)
    f.string("DESC", desc)
    f.formid("BNAM", workbench)
    if components:
        fvpa = b"".join(struct.pack("<III", fid, qty, 0) for fid, qty in components)
        f.add("FVPA", fvpa)
    f.formid("CNAM", created)
    f.u16("NNAM", count)
    f.f32("SNAM", menu_priority)
    f.u8("TNAM", tier)
    f.u8("LRNM", learn_method)
    f.u32("DATA", value)
    f.add("RECF", bytes(8))
    return f.build()


def quest(
    edid: str,
    form_id: int,
    *,
    vmad: bytes = b"",
    flags: int = QUEST_START_GAME_ENABLED | QUEST_STARTS_ENABLED | QUEST_RUN_ONCE,
    priority: int = 0,
) -> Record:
    """Minimal start-game-enabled quest (script host). NEXT + ANAM required."""
    f = Form("QUST", form_id, edid=edid)
    if vmad:
        f.add("VMAD", vmad)
    f.struct("DNAM", QUST_DNAM, flags=flags, priority=priority)
    f.add("NEXT", b"")
    f.u32("ANAM", 0)
    return f.build()


def expl(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    data: bytes | None = None,
    **enam,
) -> Record:
    """Explosion with named ENAM fields. No particle component -- visual is MODL."""
    f = Form("EXPL", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    f.add("ENAM", ENAM.overlay(data, **enam))
    return f.build()


def proj(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    data: bytes | None = None,
    dest_explosion: int = 0,
    dest_health: int = 5,
    nam1: str = "",
    **prod,
) -> Record:
    """Projectile with named PROD fields. Muzzle-flash tail is preserved if `data` is set."""
    f = Form("PROJ", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    if dest_explosion:
        _add_dest(f, dest_explosion, health=dest_health)
    # Without a donor, seed the empty-muzzle trailer so CK can finish reading PROD.
    blob = PROD.overlay(ensure_prod_ck_trailer(data), **prod)
    blob = ensure_prod_ck_trailer(blob)
    f.add("DATA", b"")
    f.add("PROD", blob)
    if nam1:
        f.string("NAM1", nam1)
        f.u32("FLLD", 1)
    return f.build()


def hazd(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    data: bytes | None = None,
    **dnam,
) -> Record:
    """Hazard with named DNAM fields. PTCL art is not synthesized here."""
    f = Form("HAZD", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    f.add("DNAM", HAZD_DNAM.overlay(data, **dnam))
    return f.build()


def mgef_from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str,
    desc: str = "",
) -> Record:
    """Re-author a MagicEffect through named DATA fields (no record clone)."""
    data = src.sub(b"DATA") or bytes(MGEF_DATA.size)
    fields = MGEF_DATA.unpack(data)
    return mgef(edid, form_id, full=full, desc=desc, keywords=_kwda(src), **fields)


def from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str | None = None,
    desc: str | None = None,
    flags: int | None = None,
) -> Record:
    """Copy a donor record under a new EditorID. Payload is always decompressed.

    Localized FULL/DESC (4-byte string-table IDs from Starfield.esm) become
    inline text when `full` / `desc` are passed. Blueprint / Houdini / REFL
    blobs are kept byte-for-byte -- that is the point of cloning art.
    """
    rec = Record(
        signature=src.signature,
        form_id=form_id,
        flags=src.flags if flags is None else flags,
        version=src.version,
        payload=src.payload,
    )
    rec.flags &= ~FLAG_COMPRESSED
    rec._subs = [Sub(s.tag, s.data) for s in src.subs]
    seen_full = False
    seen_desc = False
    found_edid = False
    for s in rec.subs:
        if s.tag == b"EDID":
            s.data = zstring(edid)
            found_edid = True
        elif s.tag == b"FULL" and not seen_full:
            seen_full = True
            if full is not None:
                s.data = zstring(full)
        elif s.tag == b"DESC" and not seen_desc:
            seen_desc = True
            if desc is not None:
                s.data = zstring(desc)
    if not found_edid:
        rec.subs.insert(0, Sub(b"EDID", zstring(edid)))
    rec.sync()
    return rec


def _len_string(text: str) -> bytes:
    """u32 length including the terminator, then the zstring. Empty is u32 0."""
    if not text:
        return struct.pack("<I", 0)
    raw = text.encode("utf-8") + b"\x00"
    return struct.pack("<I", len(raw)) + raw


def _lvlo(level: int, form_id: int, count: int = 1, chance_none: int = 0) -> bytes:
    """Starfield LVLO is 12 bytes (FO4+ chance-none byte)."""
    return struct.pack("<HHIHBB", level, 0, form_id, count, chance_none, 0)


def pack_star_data(catalogue: str = "", tail: bytes | None = None) -> bytes:
    """BGSStarDataComponent DATA: u32 length + catalogue bytes + numeric tail."""
    name = catalogue.encode("ascii") if catalogue else b""
    return struct.pack("<I", len(name)) + name + (tail or _STDT_STAR_DATA_TAIL)


def fourcc(tag: str) -> int:
    """Little-endian 4-char property name (`WKEY`, `SDMG`, ...)."""
    raw = tag.encode("ascii")
    if len(raw) != 4:
        raise ValueError(f"fourcc must be 4 chars, got {tag!r}")
    return struct.unpack("<I", raw)[0]


def pack_xtel(
    door: int,
    pos: tuple[float, float, float] = (0.0, 0.0, 0.0),
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    *,
    flags: int = 0,
    interior: int = 0,
) -> bytes:
    """36-byte XTEL (LoadElevator_FloorDoor038)."""
    x, y, z = pos
    rx, ry, rz = rot
    return XTEL.pack(
        door=door, x=x, y=y, z=z, rx=rx, ry=ry, rz=rz, flags=flags, interior=interior
    )


def pack_xesp(parent: int, *, opposite: bool = False, pop_in: bool = False) -> bytes:
    """8-byte enable-state parent."""
    flags = 0
    if opposite:
        flags |= XESP_OPPOSITE
    if pop_in:
        flags |= XESP_POP_IN
    return XESP.pack(parent=parent, flags=flags)


def pack_xprm(
    bounds: tuple[float, float, float],
    *,
    color: tuple[float, float, float, float] = (0.0, 0.75, 1.0, 0.3),
    kind: int = XPRM_SPHERE,
) -> bytes:
    """32-byte XPRM primitive (PCM landing-zone sphere)."""
    x, y, z = bounds
    r, g, b, a = color
    return XPRM.pack(x=x, y=y, z=z, r=r, g=g, b=b, a=a, type=kind)


def pack_ctda(
    *,
    function: int,
    value: float = 1.0,
    flags: int = 0,
    param1: int = 0,
    param2: int = 0,
    param3: int = -1,
    run_on: int = 0,
    reference: int = 0,
    unk: int = 0xF944,
) -> bytes:
    """One 32-byte CTDA. `unk` 0xF944 matches vanilla ALCH/PACK conditions."""
    return CTDA.overlay(
        None,
        flags=flags,
        value=value,
        function=function,
        unk=unk,
        param1=param1,
        param2=param2,
        run_on=run_on,
        reference=reference,
        param3=param3,
    )


def pack_omod_property(
    name: str | int,
    value,
    *,
    vtype: int = OMOD_FLOAT,
    function: int = OMOD_SET,
    value2=0,
    step: float = 0.0,
) -> bytes:
    """One 24-byte OMOD/OBTS property. Measured on mod_Eon_Muzzle_None (WKEY)."""
    tag = fourcc(name) if isinstance(name, str) else int(name)
    if vtype == OMOD_FLOAT:
        v1 = struct.pack("<f", float(value))
        v2 = struct.pack("<f", float(value2)) if isinstance(value2, float) else struct.pack("<I", int(value2))
    elif vtype == OMOD_FORMID_FLOAT:
        v1 = struct.pack("<I", int(value))
        v2 = struct.pack("<f", float(value2))
    else:
        v1 = struct.pack("<I", int(value) & 0xFFFFFFFF)
        v2 = struct.pack("<I", int(value2) & 0xFFFFFFFF)
    return struct.pack("<B3xB3xI", vtype, function, tag) + v1 + v2 + struct.pack("<f", step)


def pack_omod_include(
    mod: int,
    extra: int = 0,
    optional: int = 0,
    dont_use_all: int = 0,
) -> bytes:
    """7-byte include: OMOD FormID + min-level (DATA) / attach-index (OBTS) + flags."""
    return struct.pack("<IBBB", mod, extra, optional, dont_use_all)


def pack_obts(
    *,
    includes: list | None = None,
    properties: list[bytes] | None = None,
    level_min: int = 0,
    level_max: int = 0,
    parent: int = -1,
    default: bool = True,
    keywords: list[int] | None = None,
    min_rank: int = 0,
    alt_tier: int = 0,
) -> bytes:
    """WEAP/ARMO OBTS combination. Keyword count is a u8 (measured on Eon)."""
    incs = includes or []
    props = properties or []
    kws = keywords or []
    inc_bytes = b""
    for inc in incs:
        if isinstance(inc, bytes):
            inc_bytes += inc
        elif isinstance(inc, int):
            inc_bytes += pack_omod_include(inc)
        else:
            inc_bytes += pack_omod_include(*inc)
    buf = bytearray()
    buf += struct.pack("<II", len(incs), len(props))
    buf += struct.pack("<HHhBB", level_min, level_max, parent, int(bool(default)), len(kws))
    for fid in kws:
        buf += struct.pack("<I", fid)
    buf += struct.pack("<BB", min_rank, alt_tier)
    buf += inc_bytes
    buf += b"".join(props)
    return bytes(buf)


def pack_omod_data(
    *,
    instance: str = OMOD_SPACESHIP,
    attach_point: int = 0,
    max_rank: int = 0,
    tier: int = 0,
    parent_slots: list[int] | None = None,
    include_count: int = 0,
    property_count: int = 0,
    rest: bytes = b"",
    includes: list | None = None,
    properties: list[bytes] | None = None,
) -> bytes:
    """OMOD.DATA header. Includes/properties follow the unknown u32."""
    inc_list = includes or []
    prop_list = properties or []
    inc_bytes = b""
    for inc in inc_list:
        if isinstance(inc, bytes):
            inc_bytes += inc
        elif isinstance(inc, int):
            inc_bytes += pack_omod_include(inc)
        else:
            inc_bytes += pack_omod_include(*inc)
    tail = inc_bytes + b"".join(prop_list) + rest
    n_inc = len(inc_list) if includes is not None else include_count
    n_prop = len(prop_list) if properties is not None else property_count
    if rest and properties is None and includes is None:
        n_inc = include_count
        n_prop = property_count
    slots = parent_slots or []
    name = instance.encode("ascii") + b"\x00"
    buf = bytearray()
    buf += struct.pack("<II", n_inc, n_prop)
    buf += struct.pack("<H", 0)
    buf += struct.pack("<I", len(name))
    buf += name
    buf += struct.pack("<BBI", max_rank, tier, attach_point)
    buf += struct.pack("<I", len(slots))
    for fid in slots:
        buf += struct.pack("<I", fid)
    buf += struct.pack("<I", 0)
    buf += tail
    return bytes(buf)


def pack_biome_noise(
    filename: str = "",
    *,
    freq: float = 1.0,
    terrain_freq: float = 1.0,
    noise_type: int = 0,
    seed: int = 0,
    max_height: float = 0.0,
) -> bytes:
    """PNDT body KNAM -- 29 bytes when filename is empty (_RL082OrbitalPlanetData).

    Measured on 1765 vanilla PNDT: empty file + freq 1/1 + type 0 + seed 0
    + max_h 0 is the generic Houdini globe. Unique inhabited worlds
    (Jemison, Akila, Vectera, Kreet, HuygensII, PorrimaIII) write
    filename `` NONE`` and a signed i32 seed. Venus is the only
    extreme: ``Crater1`` + 11000 m. Kreet is the only type=1.
    """
    return (
        _len_string(filename)
        + struct.pack("<dd", freq, terrain_freq)
        + struct.pack("<Bif", noise_type, seed, max_height)
    )


def unpack_biome_noise(blob: bytes) -> dict:
    """Inverse of pack_biome_noise. Raises if the blob is truncated."""
    if len(blob) < 4:
        raise ValueError("KNAM too short")
    nlen = struct.unpack_from("<I", blob, 0)[0]
    off = 4
    name = ""
    if nlen:
        if off + nlen > len(blob):
            raise ValueError("KNAM filename truncated")
        name = blob[off : off + nlen].split(b"\x00", 1)[0].decode("utf-8", "replace")
        off += nlen
    if off + 25 > len(blob):
        raise ValueError("KNAM numeric tail truncated")
    freq, terrain_freq = struct.unpack_from("<dd", blob, off)
    noise_type, seed, max_height = struct.unpack_from("<Bif", blob, off + 16)
    return {
        "filename": name,
        "freq": freq,
        "terrain_freq": terrain_freq,
        "noise_type": noise_type,
        "seed": seed,
        "max_height": max_height,
    }


# Unique-world KNAM filename (leading space). Measured on JemisonPlanetData.
NOISE_FILE_NONE = " NONE"
# Venus crater preset. Only vanilla filename besides empty / NONE.
NOISE_FILE_CRATER = "Crater1"
VENUS_TERRAIN_MAX_M = 11000.0
KREET_NOISE_TYPE = 1


def planet_height_seed(stem: str) -> int:
    """Signed i32 seed for unique Genesis height. Never 0 (generic globe)."""
    digest = hashlib.md5(f"Arc_Pndt_{stem}".encode("utf-8")).digest()[:4]
    seed = struct.unpack("<i", digest)[0]
    return seed if seed else 1


def planet_resource_seed(stem: str) -> int:
    """Signed i32 RSCS. Vanilla: 1755/1755 unique, never 0. Distinct from KNAM."""
    digest = hashlib.md5(f"Arc_RSCS_{stem}".encode("utf-8")).digest()[:4]
    seed = struct.unpack("<i", digest)[0]
    return seed if seed else 1


def planet_stem_from_edid(edid: str) -> str:
    prefix = "Arc_Pndt_"
    if edid.startswith(prefix):
        return edid[len(prefix) :]
    return edid


def planet_biome_noise(stem: str) -> dict:
    """Named PNDT KNAM kwargs for a unique-cell planet.

    Overlay BTD `GroundSpec.noise` is the landing pad sculpt. This is the
    Houdini globe: Jemison-style `` NONE``+seed, Kreet type=1 on Hollowmere,
    Venus Crater1+11000 m on Skyneedle. VeilNursery uses an extreme
    Genesis reshape (coarse biome / sharp terrain / high max_h) so the
    globe diverges from the Linnaeus donor without touching the pad BTD.
    Do not invent other filenames.
    """
    if stem == "Skyneedle":
        return {
            "noise_file": NOISE_FILE_CRATER,
            "terrain_max_height": VENUS_TERRAIN_MAX_M,
        }
    if stem == "VeilNursery":
        # Genesis proof: pad BTD stays Option A; survey/continental tiles
        # pick up this KNAM. max_h below Venus Crater1 only.
        return {
            "noise_file": NOISE_FILE_NONE,
            "terrain_seed": planet_height_seed(stem),
            "biome_freq": 0.28,
            "terrain_freq": 3.25,
            "terrain_max_height": 6200.0,
        }
    return {
        "noise_file": NOISE_FILE_NONE,
        "terrain_seed": planet_height_seed(stem),
        "noise_type": KREET_NOISE_TYPE if stem == "Hollowmere" else 0,
    }


def _leveled(
    signature: str,
    edid: str,
    form_id: int,
    *,
    entries: list[tuple[int, int]] | list[tuple[int, int, int]],
    chance_none: float = 0.0,
    flags: int = 0,
    with_bounds: bool = False,
) -> Form:
    f = Form(signature, form_id, edid=edid)
    if with_bounds:
        f.bounds()
        f.odty()
    f.f32("LVLD", chance_none)
    f.u8("LVLM", 0)
    f.u16("LVLF", flags)
    f.u8("LLCT", len(entries))
    for entry in entries:
        level, fid = entry[0], entry[1]
        count = entry[2] if len(entry) > 2 else 1
        f.add("LVLO", _lvlo(level, fid, count))
    return f


# --------------------------------------------------------------------------
# space / ships / planets
# --------------------------------------------------------------------------


def star(
    edid: str,
    form_id: int,
    *,
    name: str,
    system_id: int,
    parsecs: tuple[float, float, float],
    sun_preset: int,
    color: tuple[int, int, int, int] = (252, 252, 237, 255),
    keywords: list[int] | None = None,
    catalogue: str = "",
    binary_star: int = 0,
    time_of_day: int = 0,
    orbited: bytes | None = None,
    star_data: bytes | None = None,
    full: str = "",
) -> Record:
    """A star / star-system (STDT). Unique `system_id` is what PNDT/LCTN point at.

    Visual Houdini PCCC is not synthesized -- this matches _Test1Star/_Test2Star.
    Clone SolStar with `from_record` when you need the baked star mesh.
    """
    f = Form("STDT", form_id, edid=edid)
    f.component(
        "BGSOrbitedDataComponent_Component",
        ("DATA", orbited if orbited is not None else _STDT_ORBITED_DEFAULT),
    )
    f.component(
        "BGSStarDataComponent_Component",
        ("DATA", star_data if star_data is not None else pack_star_data(catalogue)),
    )
    if full:
        f.component("TESFullName_Component", ("FULL", zstring(full)))
    else:
        f.component("TESFullName_Component", ("FULL", zstring(name)))
    f.component("TESModel_Component", ("FLLD", struct.pack("<I", 1)))
    if keywords:
        f.keywords(*keywords)
    f.string("ANAM", name)
    f.vec3("BNAM", *parsecs)
    f.u32("DNAM", system_id)
    f.rgba("ENAM", *color)
    if binary_star:
        f.formid("SNAM", binary_star)
    f.formid("PNAM", sun_preset)
    if time_of_day:
        f.formid("HNAM", time_of_day)
    return f.build()


def planet(
    edid: str,
    form_id: int,
    *,
    name: str,
    star_system_id: int,
    planet_id: int,
    body_type: int = BODY_PLANET,
    parent_planet_id: int = 0,
    space_cell: str = "",
    unique_cell: bool = False,
    major_axis: float = 2.24e8,
    minor_axis: float = 2.24e8,
    aphelion: float = 0.0,
    eccentricity: float = 0.0,
    incline: float = 0.0,
    mean_orbit: float = 2.24e8,
    axial_tilt: float = 0.0,
    rotational_velocity: float = 0.0,
    start_angle: float = 0.0,
    perihelion_angle: float = 0.0,
    apply_velocity: int = 1,
    geostationary: int = 0,
    gravity_well: float = 0.0,
    mass: float = 5.972e24,
    radius_km: float = 6371.0,
    surface_gravity: float = 1.0,
    atmosphere: int = 0,
    atmo_density: float = 0.25,
    rayleigh: float = 0.0,
    mie: float = 0.0,
    surface_tree: int = 0,
    scan_multiplier: float = 1.0,
    temperature_c: float = 0.0,
    density: float = 1.0,
    keywords: list[int] | None = None,
    full: str = "",
    resource_seed: int | None = None,
    noise_file: str = "",
    biome_freq: float = 1.0,
    terrain_freq: float = 1.0,
    noise_type: int = 0,
    terrain_seed: int = 0,
    terrain_max_height: float = 0.0,
) -> Record:
    """A planet / moon / station / belt (PNDT). Written uncompressed.

    Surface biomes (PPBD) and Houdini PCCC are not synthesized here.
    Overlay landings patch those later. Point `surface_tree` at an
    authored SFTR (`surface_tree()`) for unique names. Body KNAM is
    Genesis biome/height noise (xEdit Biome Noise). Default empty+1/1/0
    is the generic globe; unique worlds pass `planet_biome_noise(stem)`.
    RSCS is unique per body (vanilla never 0 / never shared). HNAM survey
    CSV is omitted — do not invent spectral-class strings.
    """
    f = Form("PNDT", form_id, edid=edid)
    if keywords:
        f.component(
            "BGSKeywordForm_Component",
            ("KSIZ", struct.pack("<I", len(keywords))),
            ("KWDA", b"".join(struct.pack("<I", fid) for fid in keywords)),
        )
    if full:
        f.component("TESFullName_Component", ("FULL", zstring(full)))
    f.component("TESModel_Component", ("FLLD", struct.pack("<I", 1)))
    f.add("CNAM", b"")  # master worldspaces (empty)
    f.formid("FNAM", surface_tree)
    f.f32("GNAM", scan_multiplier)
    f.marker("BDST")
    f.string("ANAM", name)
    f.u8("CNAM", body_type)
    f.add("DNAM", _len_string(space_cell) + bytes([int(unique_cell)]))
    f.add(
        "ENAM",
        PNDT_ORBITAL.pack(
            major_axis=major_axis,
            minor_axis=minor_axis,
            aphelion=aphelion,
            eccentricity=eccentricity,
            incline=incline,
            mean_orbit=mean_orbit,
            axial_tilt=axial_tilt,
            rotational_velocity=rotational_velocity,
            start_angle=start_angle,
            perihelion_angle=perihelion_angle,
            apply_velocity=apply_velocity,
            geostationary=geostationary,
        ),
    )
    if body_type in (BODY_PLANET, BODY_MOON, BODY_STAR):
        f.add(
            "FNAM",
            PNDT_ORBITED.pack(
                gravity_well=gravity_well,
                mass=mass,
                radius_km=radius_km,
                surface_gravity=surface_gravity,
            ),
        )
    f.add(
        "GNAM",
        PNDT_GALAXY.pack(
            star_system_id=star_system_id,
            parent_planet_id=parent_planet_id,
            planet_id=planet_id,
        ),
    )
    if atmosphere:
        f.add(
            "INAM",
            PNDT_ATMO.pack(
                atmosphere=atmosphere,
                avg_density=atmo_density,
                rayleigh=rayleigh,
                mie=mie,
            ),
        )
    f.add(
        "KNAM",
        pack_biome_noise(
            noise_file,
            freq=biome_freq,
            terrain_freq=terrain_freq,
            noise_type=noise_type,
            seed=terrain_seed,
            max_height=terrain_max_height,
        ),
    )
    f.u32("NNAM", 0)
    f.marker("BDED")
    f.f32("TEMP", temperature_c)
    f.f32("DENS", density)
    f.f32("PHLA", perihelion_angle)
    if resource_seed is None:
        resource_seed = planet_resource_seed(planet_stem_from_edid(edid))
    f.i32("RSCS", int(resource_seed))
    return f.build()


def location(
    edid: str,
    form_id: int,
    *,
    full: str,
    star_id: int = 0,
    planet_id: int = 0,
    parent: int = 0,
    keywords: list[int] | None = None,
    actor_fade: float = 1.0,
    data: bytes | None = None,
) -> Record:
    """A location (LCTN). Star systems / planets use XNAM=star DNAM, YNAM=planet id."""
    f = Form("LCTN", form_id, edid=edid)
    f.string("FULL", full)
    if keywords:
        f.keywords(*keywords)
    f.add("DATA", data if data is not None else LCTN_DATA.pack(faction_rank=-1, flags=0x10))
    f.formid("PNAM", parent)
    f.f32("RNAM", 0.0)
    f.f32("ANAM", actor_fade)
    f.f32("TNAM", 0.0)
    f.i32("XNAM", star_id)
    f.i32("YNAM", planet_id)
    return f.build()


def ammo(
    edid: str,
    form_id: int,
    *,
    full: str,
    projectile: int = 0,
    value: int = 0,
    weight: float = 0.0,
    damage: float = 0.0,
    health: int = 0,
    flags: int = 0,
    desc: str = "",
    model: str = "",
    keywords: list[int] | None = None,
) -> Record:
    """Ammunition, including ship missiles / cannon cells."""
    f = Form("AMMO", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if model:
        f.model(model)
    f.string("DESC", desc)
    if keywords:
        f.keywords(*keywords)
    f.struct("DATA", AMMO_DATA, value=value, weight=weight)
    f.add("DNAM", AMMO_DNAM.overlay(None, projectile=projectile, flags=flags, damage=damage, health=health))
    return f.build()


def omod(
    edid: str,
    form_id: int,
    *,
    full: str,
    attach_point: int,
    desc: str = "",
    model: str = "",
    instance: str = OMOD_SPACESHIP,
    parent_slots: list[int] | None = None,
    target_keywords: list[int] | None = None,
    filter_keywords: list[int] | None = None,
    loose_mod: int = 0,
    priority: int = 0,
    includes: list | None = None,
    properties: list[bytes] | None = None,
) -> Record:
    """An OMOD with instance-data name. Pass 24-byte `properties` from pack_omod_property.

    Attach-point is a KYWD. Empty DATA is 51 bytes for Spaceship_InstanceData;
    a single WKEY on TESObjectWEAP_InstanceData is 79 bytes (mod_Eon_Muzzle_None).
    """
    f = Form("OMOD", form_id, edid=edid)
    f.string("FULL", full)
    f.string("DESC", desc)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    f.add(
        "DATA",
        pack_omod_data(
            instance=instance,
            attach_point=attach_point,
            parent_slots=parent_slots,
            includes=includes,
            properties=properties,
        ),
    )
    if target_keywords:
        f.add("MNAM", b"".join(struct.pack("<I", fid) for fid in target_keywords))
    if filter_keywords:
        f.add("FNAM", b"".join(struct.pack("<I", fid) for fid in filter_keywords))
    if loose_mod:
        f.formid("LNAM", loose_mod)
    if priority:
        f.u8("NAM1", priority)
    return f.build()


def ship_part(
    edid: str,
    form_id: int,
    *,
    full: str,
    attach_point: int,
    **kwargs,
) -> Record:
    """A ship-builder OMOD (`Spaceship_InstanceData`)."""
    kwargs.setdefault("instance", OMOD_SPACESHIP)
    return omod(edid, form_id, full=full, attach_point=attach_point, **kwargs)


def gun_part(
    edid: str,
    form_id: int,
    *,
    full: str,
    attach_point: int,
    **kwargs,
) -> Record:
    """A weapon OMOD (`TESObjectWEAP_InstanceData`). Pass `properties=` for WKEY/WDMG."""
    kwargs.setdefault("instance", OMOD_WEAPON)
    return omod(edid, form_id, full=full, attach_point=attach_point, **kwargs)


def armor_part(
    edid: str,
    form_id: int,
    *,
    full: str,
    attach_point: int,
    **kwargs,
) -> Record:
    """An armor OMOD (`TESObjectARMOR_InstanceData`)."""
    kwargs.setdefault("instance", OMOD_ARMOR)
    return omod(edid, form_id, full=full, attach_point=attach_point, **kwargs)


def _weapon_patch(
    rec: Record,
    *,
    keywords: list[int] | None = None,
    wam2: dict | None = None,
    waim: dict | None = None,
    wdmg: dict | None = None,
    wfir: dict | None = None,
    wflg: dict | None = None,
    wgen: dict | None = None,
    wchg: dict | None = None,
    wmel: dict | None = None,
    wrlo: dict | None = None,
    wvis: dict | None = None,
    wtrm: dict | None = None,
) -> Record:
    if keywords:
        rec.set_sub(b"KSIZ", struct.pack("<I", len(keywords)))
        rec.set_sub(b"KWDA", b"".join(struct.pack("<I", fid) for fid in keywords))
    for tag, layout, fields in (
        ("WAM2", WAM2, wam2),
        ("WAIM", WAIM, waim),
        ("WDMG", WDMG, wdmg),
        ("WFIR", WFIR, wfir),
        ("WFLG", WFLG, wflg),
        ("WGEN", WGEN, wgen),
        ("WCHG", WCHG, wchg),
        ("WMEL", WMEL, wmel),
        ("WRLO", WRLO, wrlo),
        ("WVIS", WVIS, wvis),
        ("WTRM", WTRM, wtrm),
    ):
        if fields:
            patch(rec, tag, layout, **fields)
    return rec


def pack_tpta(template: int, *, traits: int = 0) -> bytes:
    """NPC_.TPTA is 15 FormIDs (traits, stats, factions, ... combat style)."""
    ids = [traits] + [template] * 14
    return b"".join(struct.pack("<I", fid) for fid in ids)


def pack_dama(entries: list[tuple[int, int]] | list[tuple[int, int, int]]) -> bytes:
    """DAMA: (damage-type FormID, amount[, curve FormID]) per 12-byte row."""
    out = bytearray()
    for row in entries:
        dtype, amount = row[0], row[1]
        curve = row[2] if len(row) > 2 else 0
        out += struct.pack("<III", dtype, amount, curve)
    return bytes(out)


def weap(
    edid: str,
    form_id: int,
    *,
    full: str,
    desc: str = "",
    model: str = "",
    ammo: int = 0,
    projectile: int = 0,
    capacity: int = 12,
    damage: float = 10.0,
    range_min: float = 20.0,
    range_max: float = 45.0,
    keywords: list[int] | None = None,
    equip_type: int = EQUP_GUN,
    weapon_type: int = WEAPON_GUN,
    weight: float = 1.0,
    value: int = 0,
    speed: float = 1.0,
    firing_type: int = FIRE_SINGLE,
    shots_per_second: float = 5.0,
    reload_seconds: float = 1.5,
    is_secondary: int = 0,
    damage_types: list[tuple[int, int]] | None = None,
    wam2: dict | None = None,
    wdmg: dict | None = None,
    wfir: dict | None = None,
    wgen: dict | None = None,
    wflg: dict | None = None,
    wmel: dict | None = None,
    waim: dict | None = None,
    bids: int = 0,
    bamt: int = 0,
    innr: int = 0,
    object_template: list[dict] | None = None,
) -> Record:
    """A complete WEAP from named combat fields. No PTCL/REFL.

    Guns, grenades, and melee all go through this factory. Melee is
    weapon_type < WEAPON_GUN (PainBlade=1, CombatKnife=2, RescueAxe=3).
    `object_template` is a list of OBTS combinations (see pack_obts). Omit it
    for a STOP-only weapon; pass one default combo when the gun has OMODs.
    Ship guns use weapon_type=WEAPON_MOUNTED and equip_type=EQUP_SPACESHIP_WEAPON.
    """
    melee = weapon_type < WEAPON_GUN
    if melee and equip_type == EQUP_GUN:
        equip_type = EQUP_BOTH_HANDS
    ammo_fields = dict(
        ammo=ammo, capacity=capacity, projectile=projectile,
        projectiles=1, impact_sounds=1,
    )
    dmg_fields = dict(
        damage=damage, range_min=range_min, range_max=range_max,
        out_of_range_mult=0.5, crit_mult=2.0, crit_on_death_only=1,
        low_grav_scale=0.2, low_grav_range_min=1.0, low_grav_range_max=1.0,
        high_grav_scale=2.2, high_grav_range_min=1.0, high_grav_range_max=1.0,
        crit_chance_mult=1.0,
    )
    fire_fields = dict(
        firing_type=firing_type, attack_seconds=1.0,
        shots_per_second=shots_per_second, attack_anim_duration=0.2,
        trigger_threshold=0.33, second_stage=0.33, burst_delay=0.3,
    )
    gen_fields = dict(
        type=weapon_type, weight=weight, value=value, speed=speed, oxygen_cost=80.0,
    )
    aim_fields = dict(sighted_transition=0.22)
    mel_fields = dict(attack_speed=3, bash_damage=10.0, reach=1.0, stagger=1)
    if melee:
        ammo_fields.update(ammo=0, capacity=0, projectile=0)
        dmg_fields.update(
            range_min=0.0, range_max=0.0, out_of_range_mult=1.0, hit_behavior=1,
        )
        fire_fields.update(shots_per_second=0.0, attack_seconds=2.0)
        gen_fields["oxygen_cost"] = 40.0
        aim_fields["melee_aim"] = MAAM_MELEE_BASE
        mel_fields.update(bash_damage=0.0)
    if wam2:
        ammo_fields.update(wam2)
    if wdmg:
        dmg_fields.update(wdmg)
    if wfir:
        fire_fields.update(wfir)
    if wgen:
        gen_fields.update(wgen)
    if waim:
        aim_fields.update(waim)
    if wmel:
        mel_fields.update(wmel)
    flag_fields = dict(is_secondary=is_secondary)
    if wflg:
        flag_fields.update(wflg)

    f = Form("WEAP", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if equip_type:
        f.formid("ETYP", equip_type)
    if bids:
        f.formid("BIDS", bids)
    if bamt:
        f.formid("BAMT", bamt)
    if keywords:
        f.keywords(*keywords)
    f.string("DESC", desc)
    if innr:
        f.formid("INRD", innr)
    if object_template is not None:
        f.u32("OBTE", len(object_template))
        for combo in object_template:
            fields = {k: v for k, v in combo.items() if k != "name"}
            f.marker("OBTF")
            f.string("FULL", combo.get("name", ""))
            f.add("OBTS", pack_obts(**fields))
    f.marker("STOP")
    f.formid("NNAM", 0)
    f.struct("WAIM", WAIM, **aim_fields)
    f.struct("WAM2", WAM2, **ammo_fields)
    f.add("WAUD", bytes(288))
    f.add("WTUR", WTUR.pack(
        heading_min=-180.0, heading_max=180.0,
        pitch_min=-90.0, pitch_max=90.0,
        heading_speed=180.0, pitch_speed=180.0, accuracy=1.0,
    ))
    f.struct("WCHG", WCHG, crit_charge_bonus=1.0)
    f.struct("WDMG", WDMG, **dmg_fields)
    if damage_types:
        f.add("DAMA", pack_dama(damage_types))
    f.struct("WFIR", WFIR, **fire_fields)
    f.struct("WFLG", WFLG, **flag_fields)
    f.struct("WGEN", WGEN, **gen_fields)
    f.struct("WMEL", WMEL, **mel_fields)
    f.struct("QNAM", QNAM, power_damage_mult=1.0)
    f.struct("WRLO", WRLO, reload_seconds=reload_seconds, reload_speed=1.0)
    f.add("WVAR", bytes(49))
    if model:
        f.string("MOD4", model)
        f.u32("FLLD", 1)
    f.struct("WVIS", WVIS)
    f.struct("WTRM", WTRM, attack_ap=20.0, shake_intensity=0.3, shake_duration=0.5, ai_firing_arc=30.0)
    return f.build()


def weapon_from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str,
    desc: str = "",
    **fields,
) -> Record:
    """Clone any WEAP (gun, ship cannon, ...) and retune named W* fields."""
    rec = from_record(src, edid=edid, form_id=form_id, full=full, desc=desc)
    return _weapon_patch(rec, **fields)


def ship_weapon_from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str,
    desc: str = "",
    **fields,
) -> Record:
    """Same as weapon_from_record -- kept for ship-weapon call sites."""
    return weapon_from_record(src, edid=edid, form_id=form_id, full=full, desc=desc, **fields)


def npc(
    edid: str,
    form_id: int,
    *,
    race: int,
    full: str = "",
    level: int = 1,
    acbs_flags: int = 0,
    xp_offset: int = 0,
    keywords: list[int] | None = None,
    factions: list[tuple[int, int]] | None = None,
    template: int = 0,
    class_: int = 0,
    combat_style: int = 0,
    death_item: int = 0,
    voice: int = 0,
    skin: int = 0,
    inventory: list[tuple[int, int]] | None = None,
    spells: list[int] | None = None,
    packages: list[int] | None = None,
    aggression: int = 0,
    confidence: int = 3,
    energy: int = 50,
    aidt: dict | None = None,
    health: int = 0,
    action_points: int = 0,
    height: float = 1.0,
    geared_weapons: int = 1,
    essential: bool = False,
    unique: bool = False,
    respawn: bool = False,
    calc_min: int = 0,
    calc_max: int = 0,
) -> Record:
    """A complete NPC_ / creature. Appearance comes from `race` (vanilla or yours).

    Face morphs and tints are not synthesized -- those live on human donors.
    Fauna-style actors only need race + ACBS + AIDT + DNAM, which this writes.
    """
    flags = acbs_flags
    if essential:
        flags |= NPC_ESSENTIAL
    if unique:
        flags |= NPC_UNIQUE
    if respawn:
        flags |= NPC_RESPAWN
    ai = dict(
        aggression=aggression, confidence=confidence, energy=energy,
        morality=3, mood=0, assistance=1, reaction_radius=0,
    )
    if aidt:
        ai.update(aidt)

    f = Form("NPC_", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.struct(
        "ACBS",
        ACBS,
        flags=flags,
        xp_offset=xp_offset,
        level=level,
        calc_min=calc_min,
        calc_max=calc_max,
        disposition=35,
    )
    for fact, rank in factions or []:
        f.add("SNAM", struct.pack("<Ib", fact, rank))
    if death_item:
        f.formid("INAM", death_item)
    if voice:
        f.formid("VTCK", voice)
    if template:
        f.formid("TPLT", template)
        f.add("TPTA", pack_tpta(template))
    f.formid("RNAM", race)
    if skin:
        f.formid("WNAM", skin)
    if spells:
        for sid in spells:
            f.formid("SPLO", sid)
    if inventory:
        f.u32("COCT", len(inventory))
        for item, count in inventory:
            f.add("CNTO", struct.pack("<Ii", item, count))
    f.struct("AIDT", AIDT, **ai)
    for pk in packages or []:
        f.formid("PKID", pk)
    if keywords:
        f.keywords(*keywords)
    if class_:
        f.formid("CNAM", class_)
    if full:
        f.string("FULL", full)
    f.marker("DATA")
    f.struct(
        "DNAM",
        NPC_DNAM,
        health=health,
        action_points=action_points,
        geared_weapons=geared_weapons,
    )
    if combat_style:
        f.formid("ZNAM", combat_style)
    f.add("NAM5", b"\xff\x00")
    f.f32("NAM6", height)
    f.f32("NAM4", height)
    f.struct("MWGT", MWGT, thin=0.33, muscular=0.33, fat=0.33)
    f.u8("EDCT", 0)
    f.u8("STON", 0)
    f.u8("PRON", 0)
    return f.build()


def creature(
    edid: str,
    form_id: int,
    *,
    race: int,
    **kwargs,
) -> Record:
    """Fauna / alien NPC: npc() with creature defaults.

    No Simple Actor (ACBS bit 20): none of Starfield.esm's 1304 creature NPCs has it, and with it set our
    creatures never entered combat (StartCombat left IsInCombat false) and never walked (chase probe,
    2026-12-07). Pass acbs_flags=NPC_SIMPLE_ACTOR explicitly for a real simple actor.
    """
    flags = kwargs.pop("acbs_flags", 0)
    return npc(edid, form_id, race=race, acbs_flags=flags, **kwargs)


def npc_from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str | None = None,
    race: int | None = None,
    acbs: dict | None = None,
    aidt: dict | None = None,
    dnam: dict | None = None,
    keywords: list[int] | None = None,
) -> Record:
    """Clone an NPC (including face/morph art) and retune named combat fields."""
    rec = from_record(src, edid=edid, form_id=form_id, full=full)
    rec.flags &= ~FLAG_COMPRESSED
    if race is not None:
        rec.set_sub(b"RNAM", struct.pack("<I", race))
    if keywords:
        rec.set_sub(b"KSIZ", struct.pack("<I", len(keywords)))
        rec.set_sub(b"KWDA", b"".join(struct.pack("<I", fid) for fid in keywords))
    if acbs:
        patch(rec, "ACBS", ACBS, **acbs)
    if aidt:
        patch(rec, "AIDT", AIDT, **aidt)
    if dnam:
        patch(rec, "DNAM", NPC_DNAM, **dnam)
    return rec


# Hardcoded VTYP pair CK writes on Arc_Race_IronShell / Hydromeycel / SporeFlier.
RACE_VTYP_MALE = 0x0000002D
RACE_VTYP_FEMALE = 0x0000002E


def race(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    desc: str = "",
    skeleton: str,
    rig: str = "",
    anim_graph: str = "AnimTextData\\Tables\\Graphs\\Creature_Root.agx",
    animations: str = "",
    body_part_data: int = 0,
    skin: int = 0,
    keywords: list[int] | None = None,
    male_height: float = 1.0,
    female_height: float = 1.0,
    attacks: list[dict] | None = None,
    male_voice: int = RACE_VTYP_MALE,
    female_voice: int = RACE_VTYP_FEMALE,
    movement: str | None = "QuadrupedCRace",
    **dat2,
) -> Record:
    """A creature race: DAT2 + skeleton paths.

    `attacks` writes ATKD/ATKE (and optional ATKW/ATKT). Each dict may name
    ATKD fields plus `event` (ATKE), `weapon` (ATKW EQUP), `description` (ATKT).
    Morphs, sounds, and body-part art still come from `race_from_record`.

    `movement` names the vanilla race (RACE_DAT2_VANILLA) whose DAT2 is the base: race flags (Walks / Swims),
    acceleration, turn rate, size and the trailing block. Pick the one whose graph the race uses. None = the old
    all-zero DAT2, which leaves the race with no movement type: PathToReference answers "Could not build path"
    (2026-12-07, every Arc creature).
    """
    fields = dict(
        male_height=male_height,
        female_height=female_height,
        male_thin=0.33, male_muscular=0.33, male_fat=0.33,
        female_thin=0.33, female_muscular=0.33, female_fat=0.33,
    )
    if movement is None:
        fields.update(injured_health_pct=0.0, intelligence=2)
    fields.update(dat2)
    base = RACE_DAT2_VANILLA[movement] if movement else None
    f = Form("RACE", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    f.string("DESC", desc)
    if skin:
        f.formid("WNAM", skin)
    if keywords:
        f.keywords(*keywords)
    if body_part_data:
        f.formid("GNAM", body_part_data)
    f.add("DAT2", RACE_DAT2.overlay(base, **fields))
    f.marker("MNAM")
    f.string("ANAM", skeleton)
    f.u32("FLLD", 1)
    f.string("NAM5", rig or skeleton.replace(".nif", ".rig").lower())
    f.string("NAM6", anim_graph)
    if animations:
        f.string("DNAM", animations)
    f.marker("FNAM")
    f.u32("FLLD", 1)
    for mt in (b"WALK", b"RUN1", b"SNEK", b"BLDO", b"SWIM"):
        f.add("MTNM", mt)
    # CK TESFile writes this pair on every Arc race (IronShell / Hydromeycel).
    f.add("VTCK", struct.pack("<II", male_voice, female_voice))
    f.f32("PNAM", 5.0)
    f.f32("UNAM", 3.0)
    for atk in attacks or []:
        fields = dict(
            damage_mult=1.0,
            attack_chance=1.0,
            hit_cone=70.0,
            action_points_mult=2.0,
        )
        fields.update({k: v for k, v in atk.items() if k in ATKD.fields})
        f.struct("ATKD", ATKD, **fields)
        f.string("ATKE", atk.get("event", "MeleeAttack01"))
        if atk.get("weapon"):
            f.formid("ATKW", atk["weapon"])
        if atk.get("description"):
            f.string("ATKT", atk["description"])
    f.marker("NAM1")
    f.marker("MNAM")
    f.u32("INDX", 0)
    f.u32("FLLD", 1)
    f.marker("FNAM")
    f.u32("INDX", 0)
    f.u32("FLLD", 1)
    return f.build()


def race_from_record(src: Record, *, edid: str, form_id: int, full: str | None = None) -> Record:
    """Clone a RACE (attacks, morphs, sounds) under a new EditorID."""
    return from_record(src, edid=edid, form_id=form_id, full=full)


def lvln(
    edid: str,
    form_id: int,
    entries: list[tuple[int, int]] | list[tuple[int, int, int]],
    *,
    chance_none: float = 0.0,
    flags: int = LVLF_CALC_ALL_LEVELS | LVLF_CALC_EACH | LVLF_ALLOW_SHIFT_UP,
) -> Record:
    """Leveled NPC list. Entries are (level, NPC_-or-LVLN FormID[, count])."""
    rec = _leveled(
        "LVLN",
        edid,
        form_id,
        entries=entries,
        chance_none=chance_none,
        flags=flags,
        with_bounds=True,
    )
    rec.u32("FLLD", 1)
    return rec.build()


def lvli(
    edid: str,
    form_id: int,
    entries: list[tuple[int, int]] | list[tuple[int, int, int]],
    *,
    chance_none: float = 0.0,
    flags: int = LVLF_CALC_ALL_LEVELS | LVLF_CALC_EACH,
    use_all: bool = False,
) -> Record:
    """Leveled item list. Entries are (level, item-or-LVLI FormID[, count])."""
    lv_flags = flags | (LVLF_CALC_ALL if use_all else 0)
    rec = _leveled(
        "LVLI",
        edid,
        form_id,
        entries=entries,
        chance_none=chance_none,
        flags=lv_flags,
        with_bounds=True,
    )
    rec.u32("FLLD", 1)
    return rec.build()


def dmgt(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    resistance: int = 0,
    spell: int = 0,
) -> Record:
    """Damage type. `resistance` is an AVIF; `spell` is an optional SPEL."""
    f = Form("DMGT", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    f.add("DNAM", struct.pack("<II", resistance, spell))
    return f.build()


def clas(
    edid: str,
    form_id: int,
    *,
    full: str,
    desc: str = "",
    data: bytes | None = None,
) -> Record:
    """NPC class. DATA is 4 unknown bytes (Citizen / SecurityGuardClass = 00 00 fc ff)."""
    f = Form("CLAS", form_id, edid=edid)
    f.string("FULL", full)
    f.string("DESC", desc)
    f.add("DATA", data if data is not None else _CLAS_DATA)
    return f.build()


def fact(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    flags: int = 0,
    relations: list[tuple[int, int, int]] | None = None,
    faction_type: int = 0,
    arrest: bool = True,
    attack_on_sight: bool = True,
    crime: dict | None = None,
    vendor: dict | None = None,
) -> Record:
    """A faction with relations, flags, and crime values.

    `relations` are (other_FACT, modifier, reaction) where reaction is
    FACT_NEUTRAL / FACT_ENEMY / FACT_ALLY / FACT_FRIEND.
    """
    crva = dict(arrest=int(arrest), attack_on_sight=int(attack_on_sight))
    if crime:
        crva.update(crime)
    f = Form("FACT", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    for other, modifier, reaction in relations or []:
        f.add("XNAM", struct.pack("<IiI", other, modifier, reaction))
    if faction_type:
        f.formid("DNAM", faction_type)
    f.u32("DATA", flags)
    f.struct("CRVA", FACT_CRVA, **crva)
    f.add("VENV", FACT_VENV.overlay(None, **(vendor or {})))
    return f.build()


def csty(
    edid: str,
    form_id: int,
    *,
    flags: int = CSTY_DEFAULT_FLAGS,
    general: dict | None = None,
    melee: dict | None = None,
    ranged: dict | None = None,
    close: dict | None = None,
    long_range: dict | None = None,
    cover: dict | None = None,
    flight: dict | None = None,
    tunnel: dict | None = None,
) -> Record:
    """Combat style. Ground structs overlay DefaultCombatStyle; space tables copy it.

    CSSG/CSSM/CSSR/CSSA/CSSD are nested power-weighting blobs -- clone with
    `from_record` to retune ship AI, overlay `general`/`ranged` for fauna.
    """
    f = Form("CSTY", form_id, edid=edid)
    f.add("CSGD", CSGD.overlay(_CSTY_CSGD, **(general or {})))
    f.add("CSME", CSME.overlay(_CSTY_CSME, **(melee or {})))
    f.add("CSRA", CSRA.overlay(_CSTY_CSRA, **(ranged or {})))
    f.add("CSCR", CSCR.overlay(_CSTY_CSCR, **(close or {})))
    f.add("CSLR", CSLR.overlay(_CSTY_CSLR, **(long_range or {})))
    f.add("CSCV", CSCV.overlay(_CSTY_CSCV, **(cover or {})))
    f.add("CSFL", CSFL.overlay(_CSTY_CSFL, **(flight or {})))
    f.add("CSTN", CSTN.overlay(_CSTY_CSTN, **(tunnel or {})))
    f.add("CSSG", _CSTY_CSSG)
    f.add("CSSM", _CSTY_CSSM)
    f.add("CSSR", _CSTY_CSSR)
    f.add("CSSA", _CSTY_CSSA)
    f.add("CSSD", _CSTY_CSSD)
    f.u32("DATA", flags)
    f.u32("FNAM", 0)
    f.add("UNAM", bytes(68))
    return f.build()


def arma(
    edid: str,
    form_id: int,
    *,
    race: int,
    model: str = "",
    model_female: str = "",
    model_1p: str = "",
    model_1p_female: str = "",
    flags: int = 0,
    bo64: bytes | None = None,
    additional_races: list[int] | None = None,
    **dnam,
) -> Record:
    """Armor addon. Pass `model` for a biped mesh; otherwise sets ARMA_NO_MODEL.

    AVM/bone/texture swap lists are not synthesized -- clone with
    `from_record` (AA_OctopedeA_ScorpionNoTailA) for a dressed creature.
    """
    rec_flags = flags
    if not model and not model_female:
        rec_flags |= ARMA_NO_MODEL
    f = Form("ARMA", form_id, edid=edid, flags=rec_flags)
    f.add("BO64", bo64 if bo64 is not None else _ARMO_BO64_SKIN)
    f.formid("RNAM", race)
    f.struct("DNAM", ARMA_DNAM, **dnam)
    if model:
        f.string("MOD2", model)
        f.u32("FLLD", 1)
    if model_female:
        f.string("MOD3", model_female)
        f.u32("FLLD", 1)
    if model_1p:
        f.string("MOD4", model_1p)
        f.u32("FLLD", 1)
    if model_1p_female:
        f.string("MOD5", model_1p_female)
        f.u32("FLLD", 1)
    # The end every armor addon of the game has (all 1,147 in Starfield.esm, PluginForge schema/ARMA.json):
    # two more light layers, then MNAM TNAM SNAM VNAM and two BSMP, here with the values most of them hold
    # (no morph, no texture or material swap list, bone-scale sets 0 and 1). Without it the addon is cut short:
    # the SFMAG build of 2026-12-04 lost exactly these eight subrecords on 25 addons.
    f.u32("FLLD", 1)
    f.u32("FLLD", 1)
    for extra in additional_races or []:
        f.formid("MODL", extra)
    f.u32("MNAM", 0)
    f.u8("TNAM", 0)
    f.u8("SNAM", 0)
    f.u8("VNAM", 0)
    f.u32("BSMP", 0)
    f.u32("BSMP", 1)
    return f.build()


def armo(
    edid: str,
    form_id: int,
    *,
    race: int,
    full: str = "",
    desc: str = "",
    flags: int = ARMO_NON_PLAYABLE,
    addons: list[tuple[int, int]] | None = None,
    keywords: list[int] | None = None,
    value: int = 0,
    weight: float = 0.0,
    health: int = 0,
    armor_rating: int = 0,
    equip_type: int = 0,
    bo64: bytes | None = None,
) -> Record:
    """Armor / creature skin. `addons` are (index, ARMA FormID) like Skin_HopperA.

    No BFCB/REFL -- those are effect-sequence art. Clone a dressed vanilla
    skin with `from_record` when you need Houdini/condition meshes.
    """
    f = Form("ARMO", form_id, edid=edid, flags=flags)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    f.u32("FLLD", 1)
    f.u32("FLLD", 1)
    f.add("BO64", bo64 if bo64 is not None else _ARMO_BO64_SKIN)
    if equip_type:
        f.formid("ETYP", equip_type)
    f.formid("RNAM", race)
    if keywords:
        f.keywords(*keywords)
    f.string("DESC", desc)
    for index, addon in addons or []:
        f.u16("INDX", index)
        f.formid("MODL", addon)
    f.struct("DATA", ARMO_DATA, value=value, weight=weight, health=health)
    f.struct("FNAM", ARMO_FNAM, armor_rating=armor_rating)
    f.marker("STOP")
    return f.build()


def _add_effect(
    f: Form,
    effect: int,
    *,
    magnitude: float = 0.0,
    area: float = 0.0,
    duration: int = 0,
    index: int = 1,
) -> None:
    f.formid("EFID", effect)
    f.struct("EFIT", EFIT, magnitude=float(magnitude), area=float(area), duration=int(duration))
    f.u32("EFIF", 0)
    f.u32("MUID", index)


def misc(
    edid: str,
    form_id: int,
    *,
    full: str,
    value: int = 0,
    weight: float = 0.0,
    model: str = "",
    keywords: list[int] | None = None,
    flags: int = 0,
) -> Record:
    """Misc item. DATA is value + weight (Credits / Digipick). No CUSH/PUSH sounds."""
    f = Form("MISC", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if keywords:
        f.keywords(*keywords)
    f.struct("DATA", MISC_DATA, value=value, weight=weight)
    f.u32("FLAG", flags)
    return f.build()


def keym(
    edid: str,
    form_id: int,
    *,
    full: str,
    value: int = 0,
    weight: float = 0.0,
    model: str = "",
    keywords: list[int] | None = None,
    flags: int = 1,
) -> Record:
    """Key / keycard. FLAG 1 = Allow Quest Item Crafting (DR020WeaponRackKey)."""
    f = Form("KEYM", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if keywords:
        f.keywords(*keywords)
    f.struct("DATA", KEYM_DATA, value=value, weight=weight)
    f.u32("FLAG", flags)
    return f.build()


def book(
    edid: str,
    form_id: int,
    *,
    full: str,
    text: str = "",
    value: int = 0,
    weight: float = 0.0,
    model: str = "",
    keywords: list[int] | None = None,
    slate_type: int = BOOK_SLATE_TEXT,
    teaches: int = 0,
    dnam_flags: int = 0,
) -> Record:
    """Book / data slate. DNAM is 17 bytes; no BGSLodOwner REFL."""
    f = Form("BOOK", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    f.string("DESC", text)
    if keywords:
        f.keywords(*keywords)
    f.struct("DATA", MISC_DATA, value=value, weight=weight)
    f.struct("DNAM", BOOK_DNAM, flags=dnam_flags, teaches=teaches, slate_type=slate_type)
    return f.build()


def alch(
    edid: str,
    form_id: int,
    *,
    full: str,
    effect: int,
    desc: str = "",
    magnitude: float = 0.0,
    area: float = 0.0,
    duration: int = 0,
    value: int = 0,
    weight: float = 0.2,
    flags: int = ALCH_FOOD,
    model: str = "",
    keywords: list[int] | None = None,
    addiction: int = 0,
    addiction_chance: float = 0.0,
) -> Record:
    """Ingestible. ENIT is 56 bytes with a zeroed Wwise block (Food_Produce_Onion)."""
    f = Form("ALCH", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    if keywords:
        f.keywords(*keywords)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    f.string("DESC", desc)
    f.f32("DATA", weight)
    f.struct(
        "ENIT",
        ALCH_ENIT,
        value=value,
        flags=flags,
        addiction=addiction,
        addiction_chance=addiction_chance,
    )
    _add_effect(f, effect, magnitude=magnitude, area=area, duration=duration)
    return f.build()


def ench(
    edid: str,
    form_id: int,
    *,
    full: str,
    effect: int,
    magnitude: float = 0.0,
    area: float = 0.0,
    duration: int = 0,
    cost: int = 0,
    amount: int = 0,
    cast_type: int = 0,
    target: int = 0,
    ench_type: int = ENCH_TYPE_ENCHANTMENT,
    charge_time: float = 0.0,
    base: int = 0,
    worn_restrictions: int = 0,
    ench_flags: int = 0,
) -> Record:
    """Enchantment. ENIT is 27 unaligned bytes (Ench_Legendary_Armor_Incendiary)."""
    f = Form("ENCH", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.string("FULL", full)
    f.struct(
        "ENIT",
        ENCH_ENIT,
        cost=cost,
        flags=ench_flags,
        cast_type=cast_type,
        amount=amount,
        target=target,
        ench_type=ench_type,
        charge_time=charge_time,
        base=base,
        worn_restrictions=worn_restrictions,
    )
    _add_effect(f, effect, magnitude=magnitude, area=area, duration=duration)
    return f.build()


def stat(
    edid: str,
    form_id: int,
    *,
    model: str = "",
    full: str = "",
    flags: int = 0,
    max_angle: float = 1.0,
    dest_explosion: int = 0,
    dest_health: int = 50,
) -> Record:
    """Static. DNAM is two floats (DoorMarker); no marker-filter BFCB."""
    f = Form("STAT", form_id, edid=edid, flags=flags)
    f.bounds()
    f.odty()
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if full:
        f.string("FULL", full)
    f.struct("DNAM", STAT_DNAM, max_angle=max_angle, pad=1.0)
    if dest_explosion:
        _add_dest(f, dest_explosion, health=dest_health)
    return f.build()


def acti(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    keywords: list[int] | None = None,
    color: tuple[int, int, int, int] = (204, 76, 51, 0),
    fnam: int = 0,
    activate_angle: int = 0x0168,
) -> Record:
    """Activator. PNAM/FNAM/JNAM match DefaultAshPile1; no water/radio blobs."""
    f = Form("ACTI", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if keywords:
        f.keywords(*keywords)
    f.rgba("PNAM", *color)
    f.u16("FNAM", fnam)
    f.u16("JNAM", activate_angle)
    return f.build()


def cont(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    items: list[tuple[int, int]] | None = None,
    keywords: list[int] | None = None,
    flags: int = 0,
    respawns: bool = False,
) -> Record:
    """Container. DATA is a flags byte; STOP closes the object template (LootBag)."""
    data = flags | (CONT_RESPAWNS if respawns else 0)
    f = Form("CONT", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if items:
        f.u32("COCT", len(items))
        for item, count in items:
            f.add("CNTO", struct.pack("<Ii", item, count))
    f.u8("DATA", data)
    if keywords:
        f.keywords(*keywords)
    f.marker("STOP")
    return f.build()


def amdl(edid: str, form_id: int, **anam) -> Record:
    """Aim model. ANAM is 65 bytes (BaseSniperRifle_AM)."""
    fields = dict(
        cone_x=1.0, cone_y=1.0, cone_increase=0.5, cone_decrease=2.0,
        cone_delay=0.6, cone_sneak=0.8, recoil_spring=1.0, recoil_sights=1.0,
        recoil_x=0.5, recoil_y=0.5, recoil_hip=1.0, recoil_runaway=4,
        recoil_arc=1.0, recoil_arc_rotate=0.0, cone_iron_sights=0.5,
        recoil_stability=1.0,
    )
    fields.update(anam)
    f = Form("AMDL", form_id, edid=edid)
    f.add("ANAM", AMDL_ANAM.overlay(None, **fields))
    return f.build()


def ipds(edid: str, form_id: int, *pairs: tuple[int, int], parent: int = 0) -> Record:
    """Impact data set. Each pair is (MATT material, IPCT impact)."""
    f = Form("IPDS", form_id, edid=edid)
    for matt, ipct in pairs:
        f.add("PNAM", struct.pack("<II", matt, ipct))
    if parent:
        f.formid("ENAM", parent)
    return f.build()


def equp(
    edid: str,
    form_id: int,
    *,
    parents: list[int] | None = None,
    flags: int = 0,
    actor_value: int = 0,
) -> Record:
    """Equip slot. DATA flags + ANAM actor value (DefaultSlot)."""
    f = Form("EQUP", form_id, edid=edid)
    if parents:
        f.add("PNAM", b"".join(struct.pack("<I", fid) for fid in parents))
    f.u32("DATA", flags)
    f.formid("ANAM", actor_value)
    return f.build()


def ires(
    edid: str,
    form_id: int,
    *,
    full: str,
    surface_item: int = 0,
    rarity: int = IRES_COMMON,
    resource_misc: list[int] | None = None,
    keywords: list[int] | None = None,
    color: tuple[int, int, int, int] = (68, 79, 84, 0),
) -> Record:
    """Resource (IRES). Points at a MISC chunk via CNAM; no harvest CUSH sound."""
    f = Form("IRES", form_id, edid=edid)
    f.string("FULL", full)
    if keywords:
        f.keywords(*keywords)
    if surface_item:
        f.formid("FNAM", surface_item)
    f.u32("SNAM", rarity)
    for fid in resource_misc or []:
        f.formid("CNAM", fid)
    f.rgba("TINC", *color)
    return f.build()


def furn(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    bench: int = FURN_BENCH_NONE,
    keywords: list[int] | None = None,
    fnam: int = 0,
    activate_angle: int = 0x0168,
) -> Record:
    """Furniture / workbench. WBDT is the bench type; no marker XMRK/SNAM/REFL."""
    f = Form("FURN", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if keywords:
        f.keywords(*keywords)
    f.u16("FNAM", fnam)
    f.u16("JNAM", activate_angle)
    f.u16("GNAM", activate_angle)
    f.u8("WBDT", bench)
    f.marker("STOP")
    return f.build()


def _pack_events(f: Form) -> None:
    """POBA / POEA / POCA idle-on-begin/end/change (UC_Den_BastienSandboxBar)."""
    for tag in ("POBA", "POEA", "POCA"):
        f.marker(tag)
        f.formid("INAM", 0)
        f.add("PDTO", bytes(8))


def pack(
    edid: str,
    form_id: int,
    *,
    flags: int = 0,
    interrupt: int = 0,
    speed: int = PACK_SPEED_RUN,
    interrupt_flags: int = 0xFFFF,
    template: int = 0,
    location: tuple[int, int, float] | None = None,
    combat_style: int = 0,
    owner_quest: int = 0,
) -> Record:
    """AI package. No-template skeleton matches UC_Den_BastienSandboxBar.

    Pass `template` (a vanilla PACK) plus `location=(type, formid, radius)` for
    Hold-Position style packages. Procedure trees are not synthesized -- clone
    with `from_record` for Sandbox/Travel templates.
    """
    inputs = 1 if (template and location) else 0
    f = Form("PACK", form_id, edid=edid)
    f.add(
        "PKDT",
        PACK_PKDT.overlay(
            None,
            flags=flags,
            type=PACK_TYPE_PACKAGE,
            interrupt=interrupt,
            speed=speed,
            interrupt_flags=interrupt_flags,
        ),
    )
    f.add(
        "PSDT",
        PACK_PSDT.overlay(None, month=0, day_of_week=-1, date=0, hour=-1, minute=-1),
    )
    f.add(
        "PKCU",
        PACK_PKCU.overlay(
            None,
            input_count=inputs,
            template=template,
            version=1 if template else 0,
        ),
    )
    if template and location:
        loc_type, loc_id, radius = location
        f.string("ANAM", "Location")
        f.add("PLDT", PACK_PLDT.overlay(None, loc_type=loc_type, location=loc_id, radius=radius))
        f.u8("UNAM", 0)
        f.u8("XNAM", 1)
    else:
        f.u8("XNAM", 0)
    if combat_style:
        f.formid("CNAM", combat_style)
    if owner_quest:
        f.formid("QNAM", owner_quest)
    _pack_events(f)
    return f.build()


def perk(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    desc: str = "",
    category: int = 0,
    skill_group: int = 0,
    crew_req: int = 0,
    flags: int = PERK_PLAYABLE,
    record_flags: int = 0,
    icon: str = "",
    restriction: int = 0,
    ability: int = 0,
    ranks: list[dict] | None = None,
) -> Record:
    """Perk. Empty ranks match crDamage20; `ability=` writes a SPEL rank (CREW_*).

    Entry-point effects (EPFT/EPFD) are not synthesized -- clone Skill_* with
    `from_record` for those.
    """
    rows = ranks
    if rows is None:
        rows = [{"ability": ability}] if ability else [{}]
    f = Form("PERK", form_id, edid=edid, flags=record_flags)
    if full:
        f.string("FULL", full)
    f.string("DESC", desc)
    f.add("DATA", PERK_DATA.pack(category=category, skill_group=skill_group, crew_req=crew_req, flags=flags))
    if restriction:
        f.formid("TNAM", restriction)
    if icon:
        f.string("GNAM", icon)
    for i, rank in enumerate(rows):
        f.marker("PRRK")
        spell = rank.get("ability", 0)
        if spell:
            f.add("PRKE", bytes((PERK_EFFECT_ABILITY, i & 0xFF, rank.get("priority", 0) & 0xFF)))
            f.formid("DATA", spell)
            f.marker("PRKF")
        f.string("DESC", rank.get("desc", ""))
        f.u32("PRUC", rank.get("cost", 2))
        f.marker("PRRF")
    return f.build()


def bptd(
    edid: str,
    form_id: int,
    *,
    skeleton: str,
    parts: list[dict],
) -> Record:
    """Body-part data. Each part needs `node` (BPNN); BPD2 is 34 named bytes."""
    f = Form("BPTD", form_id, edid=edid)
    f.model(skeleton)
    for part in parts:
        fields = dict(damage_mult=1.0, health_pct=5, to_hit=100, debris_scale=1.0)
        fields.update({k: v for k, v in part.items() if k in BPD2.fields})
        f.string("BPTN", part.get("name", part.get("node", "")))
        f.string("BPNN", part["node"])
        f.string("BPNT", part.get("target", part["node"]))
        f.add("BPD2", BPD2.pack(**fields))
        f.string("NAM4", part.get("gore_bone", "AnimObjectA"))
        f.string("ENAM", part.get("hit_start", ""))
        f.string("FNAM", part.get("hit_end", ""))
        f.string("DNAM", part.get("twist_prefix", ""))
    return f.build()


def ipct(
    edid: str,
    form_id: int,
    *,
    duration: float = 0.25,
    orientation: int = 2,
    angle_threshold: float = 15.0,
    placement_radius: float = 16.0,
    sound_level: int = 3,
    flags: int = IPCT_NO_DECAL,
    result: int = 0,
    model: str = "",
) -> Record:
    """Impact. DATA is 24 bytes (PHYBodyBonesImpact). No IDSH Wwise block."""
    f = Form("IPCT", form_id, edid=edid)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    f.struct(
        "DATA",
        IPCT_DATA,
        duration=duration,
        orientation=orientation,
        angle_threshold=angle_threshold,
        placement_radius=placement_radius,
        sound_level=sound_level,
        flags=flags,
        result=result,
    )
    return f.build()


def idle(
    edid: str,
    form_id: int,
    *,
    graph: str,
    event: str = "",
    parent: int = 0,
    previous: int = 0,
    flags: int = 0,
    file: str = "",
    full: str = "",
) -> Record:
    """Animation (IDLE). ANAM is parent+previous FormIDs (Ship_Undocking)."""
    f = Form("IDLE", form_id, edid=edid)
    f.string("DNAM", graph)
    if event:
        f.string("ENAM", event)
    f.add("ANAM", struct.pack("<II", parent, previous))
    f.u8("FNAM", flags)
    if file:
        f.string("GNAM", file)
    if full:
        f.string("FULL", full)
    return f.build()


def idlm(
    edid: str,
    form_id: int,
    *,
    flags: int = 0,
    flavor: int = 0,
    action: int = 0,
) -> Record:
    """Idle marker. EmptyIdleMarker is OBND+ODTY+IDLF+FLLD."""
    f = Form("IDLM", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.u8("IDLF", flags)
    f.u32("FLLD", 1)
    if action:
        f.formid("RNAM", action)
    if flavor:
        f.formid("QNAM", flavor)
    return f.build()


def ligh(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    radius: float = 6.0,
    fov: float = 90.0,
    light_type: int = LIGH_OMNI,
    flags: int = 1,
    **dat2,
) -> Record:
    """Light. DAT2 overlays GenLight1; FLBD/FLGD stay measured (no Wwise)."""
    fields = dict(radius=radius, fov=fov, light_type=light_type, flags=flags)
    fields.update(dat2)
    f = Form("LIGH", form_id, edid=edid)
    f.bounds()
    f.odty()
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if full:
        f.string("FULL", full)
    f.add("DAT2", LIGH_DAT2.overlay(_LIGH_DAT2, **fields))
    f.add("FLBD", _LIGH_FLBD)
    f.add("FLRD", _LIGH_FLRD)
    f.add("FLGD", _LIGH_FLGD)
    f.add("LLLD", _LIGH_LLLD)
    f.add("FLAD", _LIGH_FLAD)
    f.add("FVLD", _LIGH_FVLD)
    return f.build()


def cell(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    flags: int | None = None,
    grid: tuple[int, int] | None = None,
    persistent: bool = False,
    lighting_template: int | None = None,
    location: int = 0,
    interior_type: int = CELL_TYPE_INTERIOR,
    gravity_scale: float = 1.0,
    image_space: int = 0,
    acoustic: int = 0,
    music: int = 0,
    water: int = 0,
    env_map: str = "",
    dirt_layer: str = "",
    inherit_biome: bool = False,
    land_flags: int = 0,
    record_flags: int = 0,
    **xcll,
) -> Record:
    """CELL. Interiors write XCLL; exteriors write XCLC. No NAVM / LAND.

    Pass `grid=(x, y)` for a worldspace exterior (PCMShipLanding01). Pass
    `persistent=True` for the unnamed world persistent cell (XCLC 0x7FFFFFFF).
    Pack-in interiors keep the measured storage-cell lighting blob; other
    interiors overlay DebugRange lighting. `dirt_layer` / `inherit_biome`
    write overlay Ext XCGD/XCIB; PCM-shaped cells omit both. DATA flag 20
    (do not apply biome LMSW) stays unset unless the caller passes it.
    """
    if persistent:
        record_flags |= FLAG_PERSISTENT
        if grid is None:
            grid = (CELL_GRID_PERSISTENT, CELL_GRID_PERSISTENT)
    if flags is None:
        flags = CELL_HAS_WATER if grid is not None else CELL_INTERIOR
    f = Form("CELL", form_id, edid=edid, flags=record_flags)
    if full:
        f.string("FULL", full)
    f.u32("DATA", flags)
    if grid is not None:
        gx, gy = grid
        f.add("XCLC", CELL_XCLC.pack(x=gx, y=gy, land_flags=land_flags))
        ltmp = 0 if lighting_template is None else lighting_template
    else:
        blob = _CELL_XCLL if interior_type == CELL_TYPE_PACKIN else _CELL_XCLL_LIT
        f.add("XCLL", CELL_XCLL.overlay(blob, gravity_scale=gravity_scale, interior_type=interior_type, **xcll))
        if lighting_template is None:
            ltmp = 0 if interior_type == CELL_TYPE_PACKIN else LGTM_DEFAULT
        else:
            ltmp = lighting_template
    f.formid("LTMP", ltmp)
    f.add("XCLW", CELL_XCLW_NONE)
    f.f32("XILS", 1.0)
    if location:
        f.formid("XLCN", location)
    if water:
        f.formid("XCWT", water)
    if acoustic:
        f.formid("XCAS", acoustic)
    if image_space:
        f.formid("XCIM", image_space)
    if music:
        f.formid("XCMO", music)
    if dirt_layer:
        f.string("XCGD", dirt_layer)
    if inherit_biome:
        f.u8("XCIB", 1)
    if env_map:
        f.string("XEMP", env_map)
    return f.build()


def wrld(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    location: int = 0,
    biome: int = 0,
    climate: int = CLMT_DEFAULT,
    water: int = WATR_CLEAR,
    music: int = 0,
    gravity: float = 1.0,
    flags: int = WRLD_SMALL,
    world_flags: int = 0,
    land_height: float = -25.0,
    water_height: float = 0.0,
    lod_water: int = WATR_CLEAR,
    lod_water_height: float = 0.0,
    parent: int = 0,
    parent_flags: int = 0,
) -> Record:
    """Worldspace. Skeleton is DefaultWorld (216 bytes); no OFST/CLSZ/MHDT.

    Pair with `pack_world` in sfplugin.py so the type-1 children GRUP follows
    this record. LAND / navmesh / procgen overlays are not synthesized.
    For ship-landing overlays prefer `landing_wrld` (PCMShipLanding01 shape).
    """
    f = Form("WRLD", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    if location:
        f.formid("XLCN", location)
    if biome:
        f.formid("BNAM", biome)
    if parent:
        f.formid("WNAM", parent)
        f.u16("PNAM", parent_flags)
    if climate:
        f.formid("CNAM", climate)
    if water:
        f.formid("NAM2", water)
    f.formid("NAM3", lod_water)
    f.f32("NAM4", lod_water_height)
    f.add("DNAM", WRLD_DNAM.pack(land_height=land_height, water_height=water_height))
    f.add("MNAM", bytes(16))
    f.add("ONAM", _WRLD_ONAM)
    f.f32("NAMA", 1.0)
    f.u8("DATA", flags)
    f.u8("FNAM", world_flags)
    f.add("NAM0", _WRLD_NAM0)
    f.add("NAM9", _WRLD_NAM9)
    if music:
        f.formid("ZNAM", music)
    f.f32("GNAM", gravity)
    f.add("XCLW", _WRLD_XCLW)
    f.add("WHGT", _WRLD_WHGT)
    f.u8("HNAM", 0)
    return f.build()


def pack_cnam_overlays(pins: list[tuple[float, float, int]]) -> bytes:
    """PNDT header CNAM: (lat radians double, lon radians double, WRLD) * N."""
    return b"".join(struct.pack("<ddI", lat, lon, wid) for lat, lon, wid in pins)


def landing_sfbk_edid(stem: str) -> str:
    return f"Arc_SFBK_{stem}Landing"


def landing_cell_edid(
    stem: str,
    grid: tuple[int, int] | None = None,
    *,
    persistent: bool = False,
) -> str:
    """Unique CELL editor ID. PCM leaves persist/neighbors unnamed; we name them."""
    if persistent:
        return f"Arc_CELL_{stem}LandingPersist"
    gx, gy = grid if grid is not None else (0, 0)
    if gx == 0 and gy == 0:
        return f"Arc_CELL_{stem}LandingExt"

    def axis(v: int) -> str:
        return f"n{abs(v)}" if v < 0 else str(v)

    return f"Arc_CELL_{stem}Landing_{axis(gx)}_{axis(gy)}"


def landing_btd_anam(stem: str) -> str:
    """ESM ANAM path (game-root relative, vanilla backslashes)."""
    return f"Data\\Terrain\\Arc_{stem}Landing.btd"


def landing_btd_donor(stem: str) -> str:
    """Pick a PCM overlay BTD so unique files are not identical copies."""
    h = 0
    for b in stem.encode("ascii", "replace"):
        h = (h * 33 + b) & 0xFFFFFFFF
    return LANDING_BTD_DONORS[h % len(LANDING_BTD_DONORS)]


def landing_ground_profile(stem: str, biom_type: int | None = None) -> str:
    """Named overlay height profile for a landing world.

    OverlayHeightModifier merges this BTD into the planet. Profiles sculpt
    the 384² LOD0 plane around the ship marker; they are not STAT pads.
    """
    return landing_ground_spec(stem, biom_type).profile


def _stem_salt(stem: str) -> int:
    h = 0
    for b in stem.encode("ascii", "replace"):
        h = (h * 33 + b) & 0xFFFFFFFF
    return h


def landing_ground_spec(stem: str, biom_type: int | None = None) -> GroundSpec:
    """Per-planet overlay sculpt + LTEX palette (vanilla pointers)."""
    by_stem_profile = {
        "VeilNursery": GROUND_BOWL,
        "Foldwake": GROUND_BOWL,
        "Hollowmere": GROUND_BOWL,
        "Fluxmere": GROUND_BOWL,
        "InversionSea": GROUND_BOWL,
        "Lospoiean": GROUND_BOWL,
        "Conflux": GROUND_BOWL,
        "Summonwake": GROUND_BOWL,
        "Watcherwake": GROUND_BOWL,
        "Fractalforest": GROUND_BOWL,
        "Pyrezero": GROUND_BOWL,
        "Cometfall": GROUND_BOWL,
        "Bladeworld": GROUND_BOWL,
        "Shattercrust": GROUND_BERM,
        "Stormspire": GROUND_BERM,
        "Forgefront": GROUND_BERM,
        "Sandsea": GROUND_BERM,
        "Ruincity": GROUND_BERM,
        "Skyneedle": GROUND_TERRACE,
        "Alkahest": GROUND_TERRACE,
        "Patchwork": GROUND_TERRACE,
        "Clockwork": GROUND_TERRACE,
        "Synthgrid": GROUND_TERRACE,
        "Skylands": GROUND_TERRACE,
        "Holowake": GROUND_TERRACE,
    }
    if stem in by_stem_profile:
        profile = by_stem_profile[stem]
    elif biom_type in (BIOME_SWAMP, BIOME_OCEAN):
        profile = GROUND_BOWL
    elif biom_type == BIOME_MOUNTAIN:
        profile = GROUND_BERM
    elif biom_type == BIOME_POLAR:
        profile = GROUND_TERRACE
    else:
        profile = GROUND_PAD
    salt = _stem_salt(stem)
    palette = LTEX_OVERLAY_DEFAULT
    if stem in (
        "VeilNursery",
        "Foldwake",
        "Hollowmere",
        "Lospoiean",
        "Conflux",
        "Summonwake",
        "Watcherwake",
        "Fractalforest",
        "Patchwork",
        "Alkahest",
    ):
        palette = LTEX_OVERLAY_SWAMP
    elif stem in (
        "Fluxmere",
        "InversionSea",
        "Convergence",
        "Skylands",
        "Stormspire",
    ):
        palette = LTEX_OVERLAY_OCEAN
    elif stem in (
        "Holowake",
        "Cometfall",
        "Bladeworld",
        "Clockwork",
        "Pyrezero",
    ):
        palette = LTEX_OVERLAY_POLAR
    elif stem in (
        "Shattercrust",
        "Forgefront",
        "Skyneedle",
        "Ruincity",
    ):
        palette = LTEX_OVERLAY_MOUNTAIN
    elif stem in ("Sandsea", "Railspan", "Synthgrid"):
        palette = LTEX_OVERLAY_DESERT
    elif biom_type == BIOME_SWAMP:
        palette = LTEX_OVERLAY_SWAMP
    elif biom_type == BIOME_OCEAN:
        palette = LTEX_OVERLAY_OCEAN
    elif biom_type == BIOME_POLAR:
        palette = LTEX_OVERLAY_POLAR
    elif biom_type == BIOME_MOUNTAIN:
        palette = LTEX_OVERLAY_MOUNTAIN
    lip = 2.1 + (salt % 18) * 0.1
    pad_r = LANDING_PAD_RADIUS + (salt % 9) - 4
    moat, water, water_form, water_mat = _overlay_water_for(profile, palette, salt)
    ambience, music = _overlay_audio_for(palette)
    climate = _overlay_climate_for(palette)
    dirt = _overlay_dirt_for(palette)
    spec = GroundSpec(
        profile=profile,
        z=LANDING_PAD_Z,
        pad_r=float(pad_r),
        lip=lip,
        rim_extra=28.0 + (salt % 12),
        berm_h=2.6 + (salt % 16) * 0.1,
        berm_inner=5.0 + (salt % 5),
        berm_outer=18.0 + (salt % 10),
        terrace_step=1.0 + (salt % 10) * 0.1,
        terrace_w=16.0 + (salt % 8),
        noise=0.0,
        salt=salt,
        palette=palette,
        moat=moat,
        water=water,
        water_form=water_form,
        water_mat=water_mat,
        ambience=ambience,
        music=music,
        climate=climate,
        dirt=dirt,
        inherit_biome=True,
    )
    by_stem_motif = {
        "VeilNursery": MOTIF_RIPPLE,
        "Foldwake": MOTIF_FISSURE,
        "Patchwork": MOTIF_ISLANDS,
        "Skyneedle": MOTIF_NEEDLES,
        "Hollowmere": MOTIF_FISSURE,
        "Fluxmere": MOTIF_RIPPLE,
        "Pyrezero": MOTIF_FISSURE,
        "Alkahest": MOTIF_FISSURE,
        "Shattercrust": MOTIF_CRATERS,
        "InversionSea": MOTIF_RIPPLE,
        "Lospoiean": MOTIF_ISLANDS,
        "Railspan": MOTIF_RAILS,
        "Stormspire": MOTIF_NEEDLES,
        "Conflux": MOTIF_RIPPLE,
        "Summonwake": MOTIF_RIBS,
        "Holowake": MOTIF_RIBS,
        "Convergence": MOTIF_RIPPLE,
        "Skylands": MOTIF_ISLANDS,
        "Cometfall": MOTIF_CRATERS,
        "Forgefront": MOTIF_CRATERS,
        "Ruincity": MOTIF_RIBS,
        "Synthgrid": MOTIF_RIBS,
        "Sandsea": MOTIF_DUNES,
        "Bladeworld": MOTIF_NEEDLES,
        "Clockwork": MOTIF_RIBS,
        "Watcherwake": MOTIF_RIPPLE,
        "Fractalforest": MOTIF_ISLANDS,
    }
    by_stem_motion = {
        "VeilNursery": MOTION_HEAVE,
        "Patchwork": MOTION_HEAVE,
        "Hollowmere": MOTION_HEAVE,
        "Fluxmere": MOTION_RIPPLE,
        "InversionSea": MOTION_RIPPLE,
        "Railspan": MOTION_RAILS,
        "Stormspire": MOTION_HEAVE,
        "Conflux": MOTION_HEAVE,
        "Sandsea": MOTION_DUNES,
        "Clockwork": MOTION_RAILS,
        "Synthgrid": MOTION_RAILS,
        "Skylands": MOTION_HEAVE,
        "Pyrezero": MOTION_HEAVE,
        "Bladeworld": MOTION_RAILS,
        "Watcherwake": MOTION_HEAVE,
        "Lospoiean": MOTION_HEAVE,
        "Ruincity": MOTION_HEAVE,
    }
    spec = GroundSpec(
        **{
            **spec.__dict__,
            "motif": by_stem_motif.get(stem, ""),
            "motion": by_stem_motion.get(stem, ""),
        }
    )
    extra = {
        "VeilNursery": GroundSpec(
            **{
                **spec.__dict__,
                "lip": 2.8,
                "pad_r": 44.0,
                "noise": 0.15,
                "rim_layer": MAT_FLOW,
                "moat": 2.6,
                "water": 3.2,
                "water_form": WATR_OVERLAY_SWAMP,
                "water_mat": JNAM_OVERLAY_SWAMP,
                "motif": MOTIF_RIPPLE,
                "motion": MOTION_HEAVE,
            }
        ),
        "Sandsea": GroundSpec(
            **{
                **spec.__dict__,
                "berm_h": 2.2,
                "noise": 0.45,
                "pad_r": 42.0,
                "pad_layer": MAT_FLAT_IN,
                "pad_blend": -1,
                "rim_layer": MAT_FLOW,
                "motif": MOTIF_DUNES,
                "motion": MOTION_DUNES,
            }
        ),
        "Pyrezero": GroundSpec(
            **{
                **spec.__dict__,
                "profile": GROUND_BOWL,
                "palette": LTEX_OVERLAY_POLAR,
                "climate": CLMT_OVERLAY_POLAR,
                "dirt": BIOM_EFSD_POLAR,
                "ambience": AMBS_OVERLAY_POLAR,
                "music": MUSC_OVERLAY_POLAR,
                "moat": 2.8,
                "water": 3.4,
                "water_form": WATR_OVERLAY_METHANE,
                "water_mat": JNAM_OVERLAY_POLAR,
                "noise": 0.28,
                "pad_layer": MAT_SOLID,
                "pad_blend": MAT_TALUS,
                "rim_layer": MAT_FLAT_OUT,
                "motif": MOTIF_FISSURE,
                "motion": MOTION_HEAVE,
            }
        ),
        "InversionSea": GroundSpec(
            **{
                **spec.__dict__,
                "lip": 1.6,
                "noise": 0.25,
                "pad_layer": MAT_FLAT_IN,
                "pad_blend": MAT_FLOW,
                "rim_layer": MAT_FLAT_OUT,
                "moat": 3.4,
                "water": 3.55,
                "water_form": WATR_OVERLAY_OCEAN,
                "water_mat": JNAM_OVERLAY_OCEAN,
                "motif": MOTIF_RIPPLE,
                "motion": MOTION_RIPPLE,
            }
        ),
        "Clockwork": GroundSpec(
            **{
                **spec.__dict__,
                "terrace_step": 1.8,
                "noise": 0.08,
                "pad_layer": MAT_FLAT_OUT,
                "pad_blend": MAT_FLAT_IN,
                "rim_layer": MAT_TALUS,
                "motif": MOTIF_RIBS,
                "motion": MOTION_RAILS,
            }
        ),
        "Stormspire": GroundSpec(
            **{
                **spec.__dict__,
                "berm_h": 5.0,
                "noise": 0.55,
                "rim_layer": MAT_FLOW,
                "motif": MOTIF_NEEDLES,
                "motion": MOTION_HEAVE,
            }
        ),
        "Shattercrust": GroundSpec(
            **{
                **spec.__dict__,
                "noise": 0.4,
                "berm_h": 3.8,
                "rim_layer": MAT_FLAT_OUT,
                "motif": MOTIF_CRATERS,
            }
        ),
        "Bladeworld": GroundSpec(
            **{
                **spec.__dict__,
                "terrace_step": 2.2,
                "noise": 0.2,
                "pad_layer": MAT_SOLID,
                "pad_blend": -1,
                "motif": MOTIF_NEEDLES,
            }
        ),
        "Railspan": GroundSpec(
            **{
                **spec.__dict__,
                "noise": 0.12,
                "pad_layer": MAT_SOLID,
                "pad_blend": MAT_TALUS,
                "rim_layer": MAT_FLAT_OUT,
                "motif": MOTIF_RAILS,
                "motion": MOTION_RAILS,
            }
        ),
        "Fluxmere": GroundSpec(
            **{
                **spec.__dict__,
                "lip": 1.8,
                "noise": 0.2,
                "pad_layer": MAT_FLOW,
                "pad_blend": MAT_FLAT_IN,
                "rim_layer": MAT_FLAT_OUT,
                "motif": MOTIF_RIPPLE,
                "motion": MOTION_RIPPLE,
            }
        ),
        "Skyneedle": GroundSpec(
            **{
                **spec.__dict__,
                "terrace_step": 2.6,
                "noise": 0.18,
                "pad_layer": MAT_SOLID,
                "rim_layer": MAT_TALUS,
                "motif": MOTIF_NEEDLES,
            }
        ),
        "Skylands": GroundSpec(
            **{
                **spec.__dict__,
                "terrace_step": 1.4,
                "noise": 0.22,
                "motif": MOTIF_ISLANDS,
                "motion": MOTION_HEAVE,
            }
        ),
        "Foldwake": GroundSpec(
            **{
                **spec.__dict__,
                "lip": 3.4,
                "noise": 0.3,
                "rim_layer": MAT_TALUS,
                "motif": MOTIF_FISSURE,
            }
        ),
    }
    from landing_landmarks import LANDMARKS

    spec = extra.get(stem, spec)
    return replace(spec, landmark=stem) if stem in LANDMARKS else spec


def _overlay_water_for(
    profile: str,
    palette: tuple[int, ...],
    salt: int,
) -> tuple[float, float, int, str]:
    """Bowl moat depth, WRLD water plane, NAM2, NAM7. Pad z stays dry.

    PCMShipLanding01 has no NAM2/NAM7 and DNAM water −200 (below the pad).
    Swamp/ocean bowls cut a ring under the pad and pin the donor WATR + mat.
    """
    if profile != GROUND_BOWL:
        return 0.0, LANDING_WATER_HEIGHT, 0, ""
    kind = biom_terrain_kind(tuple(palette[:6]))
    if kind == "ocean":
        moat = 3.1 + (salt % 8) * 0.05
        water = LANDING_PAD_Z - 0.90
        form, mat = WATR_OVERLAY_OCEAN, JNAM_OVERLAY_OCEAN
    elif kind == "swamp":
        moat = 2.4 + (salt % 10) * 0.05
        water = LANDING_PAD_Z - 1.20
        form, mat = WATR_OVERLAY_SWAMP, JNAM_OVERLAY_SWAMP
    else:
        return 0.0, LANDING_WATER_HEIGHT, 0, ""
    floor = LANDING_PAD_Z - moat
    water = min(water, LANDING_PAD_Z - 0.35)
    water = max(water, floor + 0.25)
    return moat, water, form, mat


def _overlay_audio_for(palette: tuple[int, ...]) -> tuple[int, int]:
    """WRLD WAMB/ZNAM from the same donor AMBS/MUSC as BIOM BIAS/BIMT."""
    prof = biom_terrain_profile(biom_terrain_kind(tuple(palette[:6])))
    return int(prof.get("bias") or 0), int(prof.get("bimt") or 0)


def _overlay_climate_for(palette: tuple[int, ...]) -> int:
    """WRLD CNAM from the donor BIOM ENAM CLMT. Not written on BIOM."""
    prof = biom_terrain_profile(biom_terrain_kind(tuple(palette[:6])))
    return int(prof.get("clmt") or 0)


def _overlay_dirt_for(palette: tuple[int, ...]) -> str:
    """CELL XCGD from the donor BIOM EFSD global-layer material."""
    prof = biom_terrain_profile(biom_terrain_kind(tuple(palette[:6])))
    return str(prof.get("efsd") or "")


def _bowl_radii(spec: GroundSpec) -> tuple[float, float, float]:
    """pad, moat-nadir, rim sample radii."""
    pad_r = float(spec.pad_r)
    rim_r = pad_r + float(spec.rim_extra)
    span = max(0.001, rim_r - pad_r)
    nadir = pad_r + 0.38 * span if float(spec.moat) > 0.0 else pad_r
    return pad_r, nadir, rim_r


def overlay_fnam_for_ground(
    profile: str,
    z: float = LANDING_PAD_Z,
    zmin: float = SFBK_PCM_HEIGHT[0],
    zmax: float = SFBK_PCM_HEIGHT[1],
) -> bytes:
    """SFBK FNAM is 9×u16 cell heights in ENAM space. Pad plane for flat landings."""
    if profile == GROUND_KEEP:
        return SFBK_PCM_FNAM
    h = encode_overlay_height(z, zmin, zmax)
    return struct.pack("<9H", *([h] * 9))


def overlay_fnam_from_meters(
    meters: list[list[float]],
    zmin: float = SFBK_PCM_HEIGHT[0],
    zmax: float = SFBK_PCM_HEIGHT[1],
) -> bytes:
    """Nine LOD0 cell means, same ENAM u16 as the BTD height plane."""
    vals: list[int] = []
    edge = OVERLAY_BTD_EDGE
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        acc = 0.0
        n = 0
        for ly in range(edge):
            row = meters[gy * edge + ly]
            x0 = gx * edge
            acc += sum(row[x0 : x0 + edge])
            n += edge
        vals.append(encode_overlay_height(acc / n, zmin, zmax))
    return struct.pack("<9H", *vals)


def overlay_nam4_from_meters(meters: list[list[float]]) -> bytes:
    zs = [v for row in meters for v in row]
    return struct.pack("<ff", float(min(zs)), float(max(zs)))


def overlay_ground_fields(
    spec: GroundSpec,
    zmin: float = SFBK_PCM_HEIGHT[0],
    zmax: float = SFBK_PCM_HEIGHT[1],
) -> tuple[bytes, bytes]:
    """SFBK FNAM + NAM4 matching the sculpt OverlayHeightModifier will merge."""
    meters = _sculpt_overlay_meters(spec)
    if meters is None:
        return SFBK_PCM_FNAM, bytes(8)
    return overlay_fnam_from_meters(meters, zmin, zmax), overlay_nam4_from_meters(meters)


def landing_sftr_edid(stem: str) -> str:
    return f"Arc_SFTR_{stem}Landing"


def landing_sftr_nam1(full: str) -> str:
    """CK path-like NAM1. Vanilla is `Planet\\System\\`; we stay unique."""
    return f"{full}\\ArcaneConduit\\"


def landing_sftr_donor(stem: str) -> str:
    """Pick a vanilla SFTR so unique trees are not identical FNAM/GNAM copies."""
    h = 0
    for b in stem.encode("ascii", "replace"):
        h = (h * 33 + b) & 0xFFFFFFFF
    return SFTR_LANDING_DONORS[h % len(SFTR_LANDING_DONORS)]


def landing_pccc_idx(stem: str) -> str:
    """HoudiniDataComponent.HDAComponentIdx. Vanilla is the shared `PlanetData`."""
    return f"Arc_{stem}PlanetData"


def landing_hda_path(stem: str) -> str:
    """HoudiniAssetData.HDAFilePath. Vanilla is a Bethesda BuildAgent .hda path."""
    return f"Data\\Houdini\\Arc_{stem}Landing.hda"


def landing_hda_asset(stem: str) -> str:
    """HoudiniAssetData.AssetName. Vanilla is `Sop/Genesis_Planet_Final_Output`."""
    return f"Sop/Arc_{stem}Landing"


# Houdini PresetData rock_* tuples. Jemison / Kreet / Mars measured.
# Polar is BohrVI-b (ice_03 + cratered), not Venus rock_08.
HOUDINI_ROCK_SWAMP = ("rock_04", "rock_10", "rock_03", "rock_09")
HOUDINI_ROCK_OCEAN = HOUDINI_ROCK_SWAMP
HOUDINI_ROCK_MOUNTAIN = ("rock_02", "rock_08", "rock_01", "rock_09")
HOUDINI_ROCK_POLAR = ("ice_03", "cratered_02", "ice_02", "cratered_03")
HOUDINI_ROCK_DESERT = ("rock_03", "rock_02", "rock_05", "rock_04")
# Wet pack = 243 vanilla planets (Jemison/Linnaeus/Huygens). Dry = 1449 (Mars/Kreet).
# Exact decimal strings from those blobs. Do not invent sea_level per stem.
HOUDINI_SEA_SWAMP = "0.45000000000000001"  # LinnaeusIV-b
HOUDINI_SEA_OCEAN = "0.59999999999999998"  # Jemison
HOUDINI_SEA_DRY = "0.5"
HOUDINI_OCEAN_WET = {
    "has_ocean": '"on"',
    "preset_gp_ocean": "default",
    "preset_gp_surface": "ocean_default",
    "sea_preerosion_blend": "0.02",
    "coast_depth": "0.029999999999999999",
    "coast_depth2": "0.001",
    "ocean_landmass_add": "0.20000000000000001",
    "height_smooth": "0.0050000000000000001",
    "coast_color": (
        "0.60900002717971802\t0.56466484069824219\t"
        "0.44274303317070007\t0.40000000000000002"
    ),
    "sea_level": HOUDINI_SEA_SWAMP,
}
HOUDINI_OCEAN_DRY = {
    "has_ocean": '"off"',
    "preset_gp_ocean": "None",
    "preset_gp_surface": "rock_default",
    "sea_preerosion_blend": "0.5",
    "coast_depth": "0.019999999552965164",
    "coast_depth2": "0.0070000002160668373",
    "ocean_landmass_add": "0.25",
    "height_smooth": "0.05000000074505806",
    "coast_color": (
        "0.75099998712539673\t0.72366398572921753\t"
        "0.54597699642181396\t0.5"
    ),
    "sea_level": HOUDINI_SEA_DRY,
    "ocean_multiparm_index": "0",
    "ocean_order_index": "0",
}
# Remaining compact-donor keys that vanilla packs with preset_gp_surface.
# 241 ocean_default / 485 rock_default / 67 ice_colorful. Do not copy
# use_checkpoints (varies on rock_default). Do not invent barren_* packs.
HOUDINI_SURFACE_OCEAN = {
    "terrain_erosion_type": "thermal",
    "terrain_erosion_type_secondary": "mixed",
    "global_color_hue_shift": "0",
    "global_color_saturation_shift": "0",
    "global_color_value_shift": "0",
    "resolution": "2048",
    "terrain_mask_intensity_secondary": "0.59999999999999998",
    "terrain_normal_intensity": "0.5",
    "terrain_normal_intensity_secondary": "0.59999999999999998",
    "surface_mask_A_auto_pick_texture": '"on"',
    "surface_mask_A_color_hue_shift": "0",
    "surface_mask_A_texture_pick": "blank_white",
    "surface_mask_A_tiling": "6",
    "surface_mask_single_biome_color_A": "dark",
    "surface_mask_single_biome_mask_A": "lower",
    "terrain_secondary_color": "light",
    "terrain_secondary_color_hue_shift": "-0.20000000000000001",
    "terrain_secondary_color_saturation_shift": "0.10000000000000001",
    "terrain_secondary_color_value_shift": "-0.20000000000000001",
    "terrain_secondary_mask": "lower",
    "terrain_secondary_mask_contrast": "0",
    "terrain_secondary_mask_position": "0.5",
    "terrain_secondary_use_color": '"off"',
    "terrain_secondary_use_mask": '"off"',
}
HOUDINI_SURFACE_ROCK = {
    **HOUDINI_SURFACE_OCEAN,
    "terrain_mask_intensity_secondary": "0.69999999999999996",
    "terrain_normal_intensity_secondary": "0.69999999999999996",
    "surface_mask_A_tiling": "8",
}
HOUDINI_SURFACE_ICE = {
    "terrain_erosion_type": "mixed",
    "terrain_erosion_type_secondary": "thermal",
    "global_color_hue_shift": "0.10000000000000001",
    "global_color_saturation_shift": "-0.050000000000000003",
    "global_color_value_shift": "-0.20000000000000001",
    "resolution": "512",
    "terrain_mask_intensity_secondary": "0.68600000000000005",
    "terrain_normal_intensity": "0.5",
    "terrain_normal_intensity_secondary": "0.61099999999999999",
    "surface_mask_A_auto_pick_texture": '"on"',
    "surface_mask_A_color_hue_shift": "0.12",
    "surface_mask_A_texture_pick": "blank_white",
    "surface_mask_A_tiling": "6",
    "surface_mask_single_biome_color_A": "dark",
    "surface_mask_single_biome_mask_A": "lower",
    "terrain_secondary_color": "middle",
    "terrain_secondary_color_hue_shift": "0.080000000000000002",
    "terrain_secondary_color_saturation_shift": "0.20000000000000001",
    "terrain_secondary_color_value_shift": "-0.10000000000000001",
    "terrain_secondary_mask": "upper",
    "terrain_secondary_mask_contrast": "0.10000000000000001",
    "terrain_secondary_mask_position": "0.5",
    "terrain_secondary_use_color": '"on"',
    "terrain_secondary_use_mask": '"on"',
}
HOUDINI_PRESET_MAGIC = "#PSI_PRESET"
_HOUDINI_PRESET_LINE = re.compile(
    r"^([A-Za-z0-9_]+)\t\[ 0\tlocks=0 \]\t\(\t(.*)\t\)(\s*)$",
    re.M,
)


def landing_houdini_donor(kind: str) -> str:
    """Vanilla PNDT whose PCCC bytes are the donor. Polar is BohrVI-b fat
    (431 parms, Frozen_default). Other palettes stay Linnaeus compact (78).
    """
    if kind == "polar":
        return PNDT_HOUDINI_DONOR_POLAR
    return PNDT_HOUDINI_DONOR_EDID


def landing_houdini_rocks(kind: str) -> tuple[str, str, str, str]:
    """terrain_name / secondary / surface_A / surface_B for one overlay palette."""
    table = {
        "swamp": HOUDINI_ROCK_SWAMP,
        "ocean": HOUDINI_ROCK_OCEAN,
        "mountain": HOUDINI_ROCK_MOUNTAIN,
        "polar": HOUDINI_ROCK_POLAR,
        "desert": HOUDINI_ROCK_DESERT,
    }
    return table.get(kind, HOUDINI_ROCK_DESERT)


def landing_houdini_preset(
    kind: str,
    *,
    planet_name: str,
    biome_count: int,
    stem: str = "",
) -> dict[str, str]:
    """Named PSI_PRESET opvalues that exist on LinnaeusIV-b and vary in vanilla.

    planet_name is unique per body. biomecount matches PPBD paint count.
    Wet palettes use the 243-planet ocean pack (has_ocean on, blend 0.02);
    dry palettes use the 1449-planet pack (has_ocean off, sea 0.5). Polar
    surface is BohrVI-b `ice_colorful` plus the 67-planet ice remaining
    pack (mixed erosion, res 512) plus BohrVI-b `preset_gp_biome1`
    Frozen_default (67/67 ice_colorful, 1 folder). Mountain/desert use the
    485-planet rock_default remaining pack (tiling 8). Does not invent
    biome folders on the Linnaeus compact donor. VeilNursery forces mixed
    primary erosion + stronger normals (values seen on ice/rock packs).
    """
    rocks = landing_houdini_rocks(kind)
    n = int(biome_count)
    fields: dict[str, str] = {
        "planet_name": planet_name,
        "biomecount": str(n),
        "terrain_name": rocks[0],
        "terrain_name_secondary": rocks[1],
        "terrain_name_surface_A": rocks[2],
        "terrain_name_surface_B": rocks[3],
    }
    wet = kind in ("swamp", "ocean")
    if wet:
        fields.update(HOUDINI_OCEAN_WET)
        fields.update(HOUDINI_SURFACE_OCEAN)
        fields["ocean_order_index"] = str(max(0, n - 1))
        fields["ocean_multiparm_index"] = "1" if n > 1 else "0"
        if kind == "ocean":
            fields["sea_level"] = HOUDINI_SEA_OCEAN
    else:
        fields.update(HOUDINI_OCEAN_DRY)
        if kind == "polar":
            fields["preset_gp_surface"] = "ice_colorful"
            fields.update(HOUDINI_SURFACE_ICE)
            fields["preset_gp_biome1"] = HOUDINI_BIOME_FROZEN
        else:
            fields.update(HOUDINI_SURFACE_ROCK)
    if stem == "VeilNursery":
        # Extreme-but-legal compact-donor knobs (mixed/thermal swap + normals).
        fields["terrain_erosion_type"] = "mixed"
        fields["terrain_erosion_type_secondary"] = "thermal"
        fields["terrain_normal_intensity"] = "0.85"
        fields["terrain_normal_intensity_secondary"] = "0.9"
        fields["terrain_mask_intensity_secondary"] = "0.85"
        fields["sea_level"] = "0.32"
        fields["global_color_hue_shift"] = "0.12"
        fields["global_color_saturation_shift"] = "0.08"
        fields["global_color_value_shift"] = "-0.15"
    return fields


def overlay_block(
    edid: str,
    form_id: int,
    *,
    btd_path: str,
    grid: tuple[int, int] = SFBK_PCM_GRID,
    height_range: tuple[float, float] = SFBK_PCM_HEIGHT,
    kind: str = SFBK_KIND_OVERLAY,
    fnam: bytes | None = SFBK_PCM_FNAM,
    nam4: bytes | None = None,
    nested_block: int = 0,
) -> Record:
    """Surface block (SFBK) authored from named fields — no ESM clone.

    Measured on OverlayBlockPCMShipLanding01 (3×3, ENAM −500/1000, NAM1
    OverlayBlock) and OverlayBlockPOI005GenericCave01World (no BFCB/DAT2).
    CK editor metadata (BGSBlockEditorMetaData_Component + DAT2 timestamps)
    is omitted. Unique `edid` + `btd_path` are the identity; pair with
    `ensure_landing_btd` so ANAM points at a real loose file. NAM4 is the
    sculpted height range OverlayHeightModifier uses for the block.
    """
    f = Form("SFBK", form_id, edid=edid)
    f.string("ANAM", btd_path)
    f.add("DNAM", struct.pack("<II", int(grid[0]), int(grid[1])))
    f.add("ENAM", struct.pack("<ff", float(height_range[0]), float(height_range[1])))
    if fnam:
        f.add("FNAM", fnam)
    f.u8("GNAM", 0)
    f.u16("HNAM", 0)
    f.u8("INAM", 0)
    f.u8("JNAM", 0)
    f.u8("KNAM", 0)
    f.add("WHGT", _WRLD_WHGT)
    f.string("NAM1", kind)
    f.add("NAM2", bytes(8))
    f.add("NAM3", bytes(8))
    f.add("NAM4", nam4 if nam4 is not None else bytes(8))
    f.formid("NAM5", nested_block)
    return f.build()


def surface_tree(
    edid: str,
    form_id: int,
    *,
    nam1: str,
    layers: list[tuple[bytes, bytes]],
    edge: int = SFTR_EDGE,
    cnam: int = SFTR_CNAM_PLANET,
    compress: bool = True,
) -> Record:
    """Surface tree (SFTR) authored from named fields — no ESM clone.

    Measured on LinnaeusIV-bSurfaceTree / PodiusSurfaceTree: CNAM planet=2,
    DNAM edge=256, two FNAM (u32 grid) + GNAM (u8 grid) pairs, NAM1 path,
    no CK BGSBlockEditorMetaData (BFCB/DAT2). `layers` are donor payload
    bytes (same idea as unique BTD files), not a copied SFTR record.
    """
    f = Form(
        "SFTR",
        form_id,
        edid=edid,
        flags=FLAG_COMPRESSED if compress else 0,
    )
    f.u32("CNAM", cnam)
    f.u32("DNAM", edge)
    for fnam, gnam in layers:
        f.add("FNAM", fnam)
        f.add("GNAM", gnam)
    f.string("NAM1", nam1)
    return f.build()


_sftr_donor_cache: dict[str, dict] = {}


def load_sftr_donor(master_path, edid: str) -> dict:
    """FNAM/GNAM layers + edge/CNAM from a vanilla SFTR. Not a record clone."""
    from index import load_index, read_record  # noqa: PLC0415
    from pathlib import Path  # noqa: PLC0415

    if edid in _sftr_donor_cache:
        return _sftr_donor_cache[edid]
    path = Path(master_path)
    entry = next(
        e for e in load_index(path) if e.sig == "SFTR" and e.edid == edid
    )
    rec = read_record(path, entry)
    dnam = rec.sub(b"DNAM") or b""
    cnam = rec.sub(b"CNAM") or b""
    layers: list[tuple[bytes, bytes]] = []
    pending_fnam: bytes | None = None
    for sub in rec.subs:
        if sub.tag == b"FNAM":
            pending_fnam = sub.data
        elif sub.tag == b"GNAM" and pending_fnam is not None:
            layers.append((pending_fnam, sub.data))
            pending_fnam = None
    info = {
        "edid": edid,
        "cnam": struct.unpack("<I", cnam)[0] if len(cnam) == 4 else SFTR_CNAM_PLANET,
        "edge": struct.unpack("<I", dnam)[0] if len(dnam) == 4 else SFTR_EDGE,
        "layers": layers,
    }
    _sftr_donor_cache[edid] = info
    return info


def extract_ba2_gnrl(ba2_path, inner_name: str) -> bytes:
    """Read one GNRL file from a Starfield/FO4 BA2 by name-table path."""
    import mmap
    from pathlib import Path  # noqa: PLC0415

    want = inner_name.replace("\\", "/").lower()
    path = Path(ba2_path)
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            if mm[:4] != b"BTDX":
                raise ValueError(f"{path.name} is not a BA2")
            version = struct.unpack_from("<I", mm, 4)[0]
            count = struct.unpack_from("<I", mm, 12)[0]
            name_off = struct.unpack_from("<Q", mm, 16)[0]
            hdr = 32 if version >= 2 else 24
            names: list[str] = []
            off = name_off
            for _ in range(count):
                nlen = struct.unpack_from("<H", mm, off)[0]
                off += 2
                raw = bytes(mm[off : off + nlen]).split(b"\x00", 1)[0]
                names.append(raw.decode("ascii", "replace").lower())
                off += nlen
            try:
                idx = names.index(want)
            except ValueError as exc:
                raise FileNotFoundError(f"{want} not in {path.name}") from exc
            entry = bytes(mm[hdr + idx * 36 : hdr + (idx + 1) * 36])
            _nh, _ext, _dh, _fl, offset, packed, unpacked, _al = struct.unpack(
                "<I4sIIQIII", entry
            )
            size = packed or unpacked
            blob = bytes(mm[offset : offset + size])
            if packed:
                import zlib  # noqa: PLC0415

                blob = zlib.decompress(blob)
            return blob
        finally:
            mm.close()


def overlay_btd_ltex(blob: bytes) -> tuple[int, ...]:
    ntex = struct.unpack_from("<I", blob, 40)[0]
    return tuple(
        struct.unpack_from("<I", blob, 44 + i * 4)[0] for i in range(ntex)
    )


def overlay_btd_set_ltex(blob: bytes, ids: tuple[int, ...]) -> bytes:
    """Retarget the 6 overlay LTEX FormIDs. Vanilla pointers, not clones."""
    ntex = struct.unpack_from("<I", blob, 40)[0]
    if ntex != len(ids) or ntex * 4 + 44 > len(blob):
        return blob
    out = bytearray(blob)
    for i, fid in enumerate(ids):
        struct.pack_into("<I", out, 44 + i * 4, fid & 0xFFFFFFFF)
    return bytes(out)


def encode_overlay_height(z: float, zmin: float, zmax: float) -> int:
    """Quantize meters into overlay BTD u16 using the file ENAM range."""
    span = float(zmax) - float(zmin)
    if span <= 0.0:
        return 0
    t = (float(z) - float(zmin)) / span
    return max(0, min(65535, int(round(t * 65535.0))))


def decode_overlay_height(h: int, zmin: float, zmax: float) -> float:
    return float(zmin) + (int(h) / 65535.0) * (float(zmax) - float(zmin))


def decode_overlay_mat(code: int) -> tuple[int, int, int, int, int]:
    """Five 3-bit weights for Flow, FlatOut, FlatIn, Talus, Solid."""
    c = int(code) & 0x7FFF
    return (
        c & 7,
        (c >> 3) & 7,
        (c >> 6) & 7,
        (c >> 9) & 7,
        (c >> 12) & 7,
    )


def encode_overlay_mat(weights: tuple[int, ...] | list[int]) -> int:
    """Pack five 0–7 weights. Bit 15 stays clear (donor occupancy flag)."""
    v = 0
    for i, w in enumerate(list(weights)[:5]):
        v |= (max(0, min(7, int(w))) & 7) << (3 * i)
    return v


def overlay_mat_from_layers(*header_i: int, weight: int = 7) -> int:
    """Header indices 1–5 at `weight`. 0 / negative is skipped (Base / none)."""
    ws = [0, 0, 0, 0, 0]
    for hi in header_i:
        idx = int(hi)
        if 1 <= idx <= 5:
            ws[idx - 1] = weight
    return encode_overlay_mat(ws)


def _lerp_overlay_mat(a: int, b: int, t: float) -> int:
    wa = decode_overlay_mat(a)
    wb = decode_overlay_mat(b)
    t = max(0.0, min(1.0, float(t)))
    return encode_overlay_mat(
        tuple(int(round(x + (y - x) * t)) for x, y in zip(wa, wb, strict=True))
    )


def _overlay_btd_head_len(blob: bytes) -> int:
    if blob[:4] != b"BTDB":
        raise ValueError("not BTDB")
    ntex = struct.unpack_from("<I", blob, 40)[0]
    return 44 + ntex * 4


def _overlay_btd_blocks(extra: bytes) -> tuple[bytes, list[bytes], bytes]:
    """Split overlay body into prefix, zlib payloads, trailer."""
    import zlib  # noqa: PLC0415

    blocks: list[bytes] = []
    pos = 0
    prefix_end = 0
    while pos + 2 <= len(extra):
        if extra[pos] != 0x78 or extra[pos + 1] not in (0x01, 0x9C, 0xDA):
            if not blocks:
                pos += 1
                continue
            break
        obj = zlib.decompressobj()
        try:
            dec = obj.decompress(extra[pos:])
        except zlib.error:
            if not blocks:
                pos += 1
                continue
            break
        used = len(extra) - pos - len(obj.unused_data)
        if used <= 0 or len(dec) != OVERLAY_BTD_TILE:
            if not blocks:
                pos += 1
                continue
            break
        if not blocks:
            prefix_end = pos
        blocks.append(dec)
        pos += used
    if not blocks:
        return extra, [], b""
    return extra[:prefix_end], blocks, extra[pos:]


def _overlay_tile_heights(tile: bytes) -> list[int]:
    return list(struct.unpack("<16384H", tile[:OVERLAY_BTD_HEIGHT]))


def _overlay_put_heights(tile: bytes, heights: list[int]) -> bytes:
    return struct.pack("<16384H", *heights) + tile[OVERLAY_BTD_HEIGHT:]


def _overlay_grid_from_lod0(tiles: list[bytes]) -> list[list[int]]:
    grid = [[0] * OVERLAY_BTD_RES for _ in range(OVERLAY_BTD_RES)]
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        h = _overlay_tile_heights(tiles[OVERLAY_BTD_LOD0 + ci])
        for ly in range(OVERLAY_BTD_EDGE):
            row = gy * OVERLAY_BTD_EDGE + ly
            base = ly * OVERLAY_BTD_EDGE
            for lx in range(OVERLAY_BTD_EDGE):
                grid[row][gx * OVERLAY_BTD_EDGE + lx] = h[base + lx]
    return grid


def _overlay_lod0_from_grid(grid: list[list[int]], tiles: list[bytes]) -> list[bytes]:
    out = list(tiles)
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        h: list[int] = []
        for ly in range(OVERLAY_BTD_EDGE):
            row = grid[gy * OVERLAY_BTD_EDGE + ly]
            x0 = gx * OVERLAY_BTD_EDGE
            h.extend(row[x0 : x0 + OVERLAY_BTD_EDGE])
        out[OVERLAY_BTD_LOD0 + ci] = _overlay_put_heights(
            tiles[OVERLAY_BTD_LOD0 + ci], h
        )
    return out


def _overlay_tile_mats(tile: bytes) -> list[int]:
    return list(struct.unpack("<16384H", tile[OVERLAY_BTD_HEIGHT:]))


def _overlay_put_mats(tile: bytes, mats: list[int]) -> bytes:
    return tile[:OVERLAY_BTD_HEIGHT] + struct.pack("<16384H", *mats)


def _overlay_mats_from_lod0(tiles: list[bytes]) -> list[list[int]]:
    grid = [[0] * OVERLAY_BTD_RES for _ in range(OVERLAY_BTD_RES)]
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        m = _overlay_tile_mats(tiles[OVERLAY_BTD_LOD0 + ci])
        for ly in range(OVERLAY_BTD_EDGE):
            row = gy * OVERLAY_BTD_EDGE + ly
            base = ly * OVERLAY_BTD_EDGE
            for lx in range(OVERLAY_BTD_EDGE):
                grid[row][gx * OVERLAY_BTD_EDGE + lx] = m[base + lx]
    return grid


def _overlay_lod0_from_mats(grid: list[list[int]], tiles: list[bytes]) -> list[bytes]:
    out = list(tiles)
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        m: list[int] = []
        for ly in range(OVERLAY_BTD_EDGE):
            row = grid[gy * OVERLAY_BTD_EDGE + ly]
            x0 = gx * OVERLAY_BTD_EDGE
            m.extend(row[x0 : x0 + OVERLAY_BTD_EDGE])
        out[OVERLAY_BTD_LOD0 + ci] = _overlay_put_mats(
            out[OVERLAY_BTD_LOD0 + ci], m
        )
    return out


def _overlay_box_mip(grid: list[list[int]], edge: int) -> list[int]:
    """Box-downsample 384² into an edge×edge plane packed at the 128² origin."""
    step = OVERLAY_BTD_RES // edge
    packed = [0] * (OVERLAY_BTD_EDGE * OVERLAY_BTD_EDGE)
    area = float(step * step)
    for y in range(edge):
        for x in range(edge):
            acc = 0
            y0 = y * step
            x0 = x * step
            for oy in range(step):
                row = grid[y0 + oy]
                acc += sum(row[x0 : x0 + step])
            packed[y * OVERLAY_BTD_EDGE + x] = int(round(acc / area))
    return packed


def _overlay_nearest_mip(grid: list[list[int]], edge: int) -> list[int]:
    """Nearest sample of 384² into an edge×edge plane (discrete material codes)."""
    step = OVERLAY_BTD_RES // edge
    half = step // 2
    packed = [0] * (OVERLAY_BTD_EDGE * OVERLAY_BTD_EDGE)
    for y in range(edge):
        for x in range(edge):
            packed[y * OVERLAY_BTD_EDGE + x] = grid[y * step + half][x * step + half]
    return packed


def _overlay_masked_plane(occupancy: list[int], proposed: list[int]) -> list[int]:
    return [
        0 if src == 0 else int(dst)
        for src, dst in zip(occupancy, proposed, strict=True)
    ]


def _mode_u16(vals: list[int]) -> int:
    nz = [v for v in vals if v]
    if not nz:
        return 0
    return int(Counter(nz).most_common(1)[0][0])


def _overlay_clip_mip(proposed: list[int], idx: int) -> list[int]:
    n = OVERLAY_BTD_EDGE
    if idx == 3:
        return [proposed[y * n + x] if x < 64 else 0 for y in range(n) for x in range(n)]
    if idx == 4:
        return [proposed[y * n + x] if y < 64 else 0 for y in range(n) for x in range(n)]
    return proposed


def _overlay_lod4_from_grid(
    grid_u16: list[list[int]],
    mats: list[list[int]],
) -> bytes:
    """Uncompressed LOD4: 24×24 u16 height then ltex, cell-major 8-samples."""
    step = OVERLAY_BTD_RES // OVERLAY_BTD_LOD4_STRIDE
    half = step // 2
    area = float(step * step)
    heights: list[int] = []
    layers: list[int] = []
    for y in range(OVERLAY_BTD_LOD4_STRIDE):
        y0 = y * step
        for x in range(OVERLAY_BTD_LOD4_STRIDE):
            x0 = x * step
            acc = 0
            for oy in range(step):
                acc += sum(grid_u16[y0 + oy][x0 : x0 + step])
            heights.append(int(round(acc / area)))
            layers.append(mats[y0 + half][x0 + half])
    return struct.pack(f"<{OVERLAY_BTD_LOD4_SAMPLES}H", *heights) + struct.pack(
        f"<{OVERLAY_BTD_LOD4_SAMPLES}H", *layers
    )


def _paint_pad_mats(mats: list[list[int]], spec: GroundSpec) -> list[list[int]]:
    """Stamp named layer weights onto the sculpted disk.

    Donor codes stay only where the encoded pad/rim would be zero (occupancy).
    Lip between pad_r and pad_r+6 lerps the five 3-bit channels.
    """
    pad_m = overlay_mat_from_layers(spec.pad_layer, spec.pad_blend)
    rim_m = overlay_mat_from_layers(spec.rim_layer, spec.rim_blend)
    moat_m = overlay_mat_from_layers(MAT_FLOW) if float(spec.moat) > 0.0 else 0
    if not pad_m:
        pad_vals = [
            mats[y][x]
            for y in range(OVERLAY_BTD_RES)
            for x in range(OVERLAY_BTD_RES)
            if mats[y][x]
        ]
        pad_m = _mode_u16(pad_vals)
    if not rim_m:
        rim_m = pad_m
    if not pad_m:
        return mats
    cx, cy = LANDING_PAD_SAMPLE
    pad_r, nadir, rim_r = _bowl_radii(spec)
    lip = 6.0
    out = [row[:] for row in mats]
    for y in range(OVERLAY_BTD_RES):
        dy = y - cy
        for x in range(OVERLAY_BTD_RES):
            d = math.hypot(x - cx, dy)
            if d <= pad_r:
                out[y][x] = pad_m
            elif moat_m and d < rim_r:
                if d <= nadir:
                    out[y][x] = moat_m
                else:
                    t = (d - nadir) / max(0.001, rim_r - nadir)
                    out[y][x] = _lerp_overlay_mat(moat_m, rim_m, t)
            elif d >= pad_r + lip:
                out[y][x] = rim_m
            else:
                t = (d - pad_r) / lip
                out[y][x] = _lerp_overlay_mat(pad_m, rim_m, t)
    if spec.landmark:
        _paint_landing_landmark(out, spec.landmark)
    return out


def _overlay_masked_heights(tile: bytes, proposed: list[int]) -> list[int]:
    """Keep donor 0-samples as empty LOD occupancy; stamp the rest."""
    old = _overlay_tile_heights(tile)
    return [0 if src == 0 else int(dst) for src, dst in zip(old, proposed, strict=True)]


def _overlay_cell_minmax_meters(meters: list[list[float]]) -> bytes:
    pairs: list[float] = []
    for ci in range(OVERLAY_BTD_CELLS * OVERLAY_BTD_CELLS):
        gx, gy = ci % OVERLAY_BTD_CELLS, ci // OVERLAY_BTD_CELLS
        zs: list[float] = []
        for ly in range(OVERLAY_BTD_EDGE):
            row = meters[gy * OVERLAY_BTD_EDGE + ly]
            x0 = gx * OVERLAY_BTD_EDGE
            zs.extend(row[x0 : x0 + OVERLAY_BTD_EDGE])
        pairs.extend((min(zs), max(zs)))
    return struct.pack("<18f", *pairs)


def _pack_overlay_btd(head: bytes, prefix: bytes, tiles: list[bytes]) -> bytes:
    """Recompress 15 tiles and rewrite the prefix offset table (last 120 B)."""
    import zlib  # noqa: PLC0415

    packed = [zlib.compress(t, 9) for t in tiles]
    table = bytearray()
    rel = 0
    for chunk in packed:
        table += struct.pack("<II", rel, len(chunk))
        rel += len(chunk)
    if len(prefix) < OVERLAY_BTD_OFFSET_BYTES:
        raise ValueError("overlay BTD prefix missing offset table")
    prefix = prefix[: len(prefix) - OVERLAY_BTD_OFFSET_BYTES] + bytes(table)
    return head + prefix + b"".join(packed)


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _hash_unit(x: int, y: int, salt: int) -> float:
    n = (x * 374761393 + y * 668265263 + salt * 1442695041) & 0xFFFFFFFF
    n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
    return (n / 4294967295.0) * 2.0 - 1.0


def _value_noise(x: float, y: float, salt: int) -> float:
    x0 = math.floor(x)
    y0 = math.floor(y)
    u = _smoothstep(x - x0)
    v = _smoothstep(y - y0)
    n00 = _hash_unit(int(x0), int(y0), salt)
    n10 = _hash_unit(int(x0) + 1, int(y0), salt)
    n01 = _hash_unit(int(x0), int(y0) + 1, salt)
    n11 = _hash_unit(int(x0) + 1, int(y0) + 1, salt)
    a = n00 + (n10 - n00) * u
    b = n01 + (n11 - n01) * u
    return a + (b - a) * v


def _apply_ground_motif(grid: list[list[float]], spec: GroundSpec) -> None:
    """Stamp a named 384² motif. Pad disk stays at spec.z for the kit."""
    motif = spec.motif
    if not motif:
        return
    cx, cy = LANDING_PAD_SAMPLE
    pad_r = float(spec.pad_r)
    salt = int(spec.salt)
    z = float(spec.z)
    for y in range(OVERLAY_BTD_RES):
        dy = y - cy
        for x in range(OVERLAY_BTD_RES):
            dx = x - cx
            d = math.hypot(dx, dy)
            if d <= pad_r:
                grid[y][x] = z
                continue
            wx = float(dx)
            wy = float(dy)
            add = 0.0
            if motif == MOTIF_RIPPLE:
                add = 1.15 * math.sin(d * 0.28 + (salt % 9) * 0.2)
            elif motif == MOTIF_RAILS:
                lane = math.sin(wx * 0.31 + (salt % 5) * 0.1)
                cross = math.sin(wy * 0.08) * 0.25
                add = 1.7 * lane * lane * (1.0 if lane > 0.0 else 0.35) + cross
            elif motif == MOTIF_DUNES:
                add = 1.55 * math.sin(wx * 0.11 + wy * 0.03) + 0.55 * _value_noise(
                    wx * 0.08, wy * 0.08, salt
                )
            elif motif == MOTIF_NEEDLES:
                cell = 7
                hx, hy = x // cell, y // cell
                if _hash_unit(hx, hy, salt) > 0.55:
                    px = hx * cell + cell * 0.5 - cx
                    py = hy * cell + cell * 0.5 - cy
                    spike = math.hypot(wx - px, wy - py)
                    peak = 3.8 + (_hash_unit(hx, hy, salt + 3) + 1.0) * 1.2
                    add = max(0.0, peak * (1.0 - spike / 3.2))
            elif motif == MOTIF_CRATERS:
                cell = 18
                hx, hy = x // cell, y // cell
                px = hx * cell + cell * 0.5 - cx
                py = hy * cell + cell * 0.5 - cy
                crater = math.hypot(wx - px, wy - py)
                r = 6.5 + (_hash_unit(hx, hy, salt) + 1.0) * 2.0
                if crater < r:
                    t = crater / r
                    add = -2.4 * (1.0 - t) * (1.0 - t) + 0.7 * t
            elif motif == MOTIF_RIBS:
                gear = max(abs(wx), abs(wy))
                step = 7.0 + (salt % 4)
                add = 1.1 * math.sin(gear * (math.pi / step)) + 0.35 * math.sin(
                    math.atan2(wy, wx + 0.01) * (6 + salt % 4)
                )
            elif motif == MOTIF_ISLANDS:
                n = _value_noise(wx * 0.045, wy * 0.045, salt)
                add = 2.4 * max(-0.15, n) - 0.6
            elif motif == MOTIF_FISSURE:
                ang = math.atan2(wy, wx + 0.01)
                crack = abs(math.sin(ang * (2 + salt % 3) + salt * 0.01))
                add = -2.8 * max(0.0, 0.22 - crack) * (1.0 + 0.4 * math.sin(d * 0.2))
                add += 0.45 * _value_noise(wx * 0.06, wy * 0.06, salt)
            grid[y][x] += add


@lru_cache(maxsize=8)
def _landing_landmark_relief(stem: str) -> tuple[tuple[float, ...], ...]:
    """Protect the landing kit and taper into the outer terrain blend zone."""
    from landing_landmarks import LANDMARKS

    height = LANDMARKS[stem]
    cx, cy = LANDING_PAD_SAMPLE
    last = OVERLAY_BTD_RES - 1
    result = []
    for y in range(OVERLAY_BTD_RES):
        row = []
        for x in range(OVERLAY_BTD_RES):
            dx, dy = x - cx, y - cy
            distance = math.hypot(dx, dy)
            # Usable WRLD range is -100..200, inside the 384-sample BTD.
            gx, gy = x - OVERLAY_BTD_EDGE, y - OVERLAY_BTD_EDGE
            edge = min(x, y, last - x, last - y,
                       gx - LANDING_NAM0[0], gy - LANDING_NAM0[1],
                       LANDING_NAM9[0] - gx, LANDING_NAM9[1] - gy)
            weight = _smoothstep((distance - 70) / 26) * _smoothstep(edge / 24)
            row.append(height(dx, dy) * weight if weight else 0.0)
        result.append(tuple(row))
    return tuple(result)


def _paint_landing_landmark(mats: list[list[int]], stem: str) -> list[list[int]]:
    raised = overlay_mat_from_layers(MAT_SOLID)
    cut = overlay_mat_from_layers(MAT_FLOW)
    for y, row in enumerate(_landing_landmark_relief(stem)):
        for x, relief in enumerate(row):
            if relief:
                accent = raised if relief > 0 else cut
                mats[y][x] = _lerp_overlay_mat(mats[y][x], accent, min(0.90, abs(relief) / 9))
    return mats


def _sculpt_overlay_meters(spec: GroundSpec) -> list[list[float]] | None:
    """384² height in meters. None means keep the donor plane."""
    if spec.profile == GROUND_KEEP:
        return None
    cx, cy = LANDING_PAD_SAMPLE
    pad_r = float(spec.pad_r)
    z = float(spec.z)
    grid = [[z] * OVERLAY_BTD_RES for _ in range(OVERLAY_BTD_RES)]
    bowl_pad, bowl_nadir, bowl_rim = _bowl_radii(spec)
    bowl_lip = float(spec.lip)
    bowl_moat = float(spec.moat)
    if spec.profile != GROUND_PAD:
        for y in range(OVERLAY_BTD_RES):
            dy = y - cy
            for x in range(OVERLAY_BTD_RES):
                d = math.hypot(x - cx, dy)
                if spec.profile == GROUND_BOWL:
                    if d <= bowl_pad:
                        grid[y][x] = z
                    elif d >= bowl_rim:
                        grid[y][x] = z + bowl_lip
                    elif bowl_moat > 0.0:
                        floor = z - bowl_moat
                        if d <= bowl_nadir:
                            t = _smoothstep((d - bowl_pad) / max(0.001, bowl_nadir - bowl_pad))
                            grid[y][x] = z + (floor - z) * t
                        else:
                            t = _smoothstep((d - bowl_nadir) / max(0.001, bowl_rim - bowl_nadir))
                            grid[y][x] = floor + ((z + bowl_lip) - floor) * t
                    else:
                        t = _smoothstep((d - bowl_pad) / max(0.001, bowl_rim - bowl_pad))
                        grid[y][x] = z + bowl_lip * t
                elif spec.profile == GROUND_BERM:
                    inner = pad_r + float(spec.berm_inner)
                    outer = pad_r + float(spec.berm_outer)
                    height = float(spec.berm_h)
                    if d <= pad_r or d >= outer:
                        grid[y][x] = z
                    elif d <= inner:
                        t = _smoothstep((d - pad_r) / max(0.001, inner - pad_r))
                        grid[y][x] = z + height * t
                    else:
                        t = _smoothstep((outer - d) / max(0.001, outer - inner))
                        grid[y][x] = z + height * t
                elif spec.profile == GROUND_TERRACE:
                    step = float(spec.terrace_step)
                    w = float(spec.terrace_w)
                    if d <= pad_r:
                        grid[y][x] = z
                    elif d <= pad_r + w:
                        grid[y][x] = z + step
                    elif d <= pad_r + w * 2.0:
                        grid[y][x] = z + step * 2.0
                    else:
                        grid[y][x] = z + step * 3.0
    _apply_ground_motif(grid, spec)
    if spec.landmark:
        for row, relief in zip(grid, _landing_landmark_relief(spec.landmark), strict=True):
            for x, height in enumerate(relief):
                row[x] += height
    if spec.noise:
        amp = float(spec.noise)
        salt = int(spec.salt)
        for y in range(OVERLAY_BTD_RES):
            dy = y - cy
            for x in range(OVERLAY_BTD_RES):
                if math.hypot(x - cx, dy) <= pad_r:
                    continue
                grid[y][x] += amp * _hash_unit(x, y, salt)
    return grid


def apply_overlay_ground(
    blob: bytes,
    *,
    spec: GroundSpec | None = None,
    profile: str = GROUND_PAD,
    z: float = LANDING_PAD_Z,
) -> bytes:
    """Author overlay BTD heights + pad/rim materials for OverlayMerge.

    LOD0 tiles 6–14 get the 3×3 height plane. Tiles 0–5 are Starfield LOD3/2/1
    (fo76utils loadBlock_SF): donor occupancy stays (zero height = empty) and
    occupied samples get box/nearest mips. Uncompressed LOD4 (24²) is rebuilt
    from the sculpt; quadrant ltexMap indices stay (header LTEX is retargeted).
    Materials are five 3-bit layer weights (bit 15 unused) for header slots
    Flow..Solid. Prefix min/max, LOD4, and the zlib offset table rewrite.
    """
    if spec is None:
        spec = GroundSpec(profile=profile, z=z)
    meters = _sculpt_overlay_meters(spec)
    out = blob if meters is None else _write_overlay_ground(
        blob, meters, lambda mats: _paint_pad_mats(mats, spec)
    )
    return overlay_btd_set_ltex(out, spec.palette) if spec.palette else out


def add_landing_landmark(blob: bytes, stem: str) -> tuple[bytes, bytes, bytes]:
    """Apply relief to shipped terrain while retaining existing heights and paint near the pad."""
    zmin, zmax = struct.unpack_from("<ff", blob, 8)
    head = _overlay_btd_head_len(blob)
    _, tiles, _ = _overlay_btd_blocks(blob[head:])
    if len(tiles) != OVERLAY_BTD_TILES:
        raise ValueError(f"{stem}: overlay terrain lacks the expected height tiles")
    heights = _overlay_grid_from_lod0(tiles)
    relief = _landing_landmark_relief(stem)
    meters = [[decode_overlay_height(value, zmin, zmax) + add
               for value, add in zip(row, sculpt, strict=True)]
              for row, sculpt in zip(heights, relief, strict=True)]
    out = _write_overlay_ground(blob, meters, lambda mats: _paint_landing_landmark(mats, stem))
    return out, overlay_fnam_from_meters(meters), overlay_nam4_from_meters(meters)


def _write_overlay_ground(blob, meters, paint):
    zmin, zmax = struct.unpack_from("<ff", blob, 8)
    head_len = _overlay_btd_head_len(blob)
    prefix, tiles, _trailer = _overlay_btd_blocks(blob[head_len:])
    if len(tiles) != OVERLAY_BTD_TILES:
        return blob
    grid_u16 = [
        [encode_overlay_height(v, zmin, zmax) for v in row] for row in meters
    ]
    tiles = _overlay_lod0_from_grid(grid_u16, tiles)
    for idx, edge in OVERLAY_BTD_MIPS:
        proposed = _overlay_clip_mip(_overlay_box_mip(grid_u16, edge), idx)
        tiles[idx] = _overlay_put_heights(
            tiles[idx],
            _overlay_masked_heights(tiles[idx], proposed),
        )
    mats = paint(_overlay_mats_from_lod0(tiles))
    tiles = _overlay_lod0_from_mats(mats, tiles)
    for idx, edge in OVERLAY_BTD_MIPS:
        proposed = _overlay_clip_mip(_overlay_nearest_mip(mats, edge), idx)
        tiles[idx] = _overlay_put_mats(
            tiles[idx],
            _overlay_masked_plane(_overlay_tile_heights(tiles[idx]), proposed),
        )
    if len(prefix) >= OVERLAY_BTD_ZLIB_TABLE_OFF:
        lod4 = _overlay_lod4_from_grid(grid_u16, mats)
        prefix = (
            _overlay_cell_minmax_meters(meters)
            + prefix[OVERLAY_BTD_MINMAX_LEN : OVERLAY_BTD_LOD4_OFF]
            + lod4
            + prefix[OVERLAY_BTD_ZLIB_TABLE_OFF :]
        )
    elif len(prefix) >= OVERLAY_BTD_MINMAX_LEN:
        prefix = _overlay_cell_minmax_meters(meters) + prefix[OVERLAY_BTD_MINMAX_LEN:]
    return _pack_overlay_btd(blob[:head_len], prefix, tiles)


def flatten_overlay_btd(blob: bytes, *, z: float = LANDING_PAD_Z) -> bytes:
    """Stamp a constant pad plane. Kept as the pad-profile entry point."""
    return apply_overlay_ground(blob, profile=GROUND_PAD, z=z)


def ensure_landing_btd(
    dest,
    *,
    ba2=None,
    cache=None,
    inner_name: str = SFBK_PCM_BTD_INNER,
    flatten_z: float | None = LANDING_PAD_Z,
    ground: str = GROUND_PAD,
    spec: GroundSpec | None = None,
):
    """Extract a PCM overlay BTD, copy to a unique path, sculpt height tiles.

    File copy of terrain bytes is not an ESM clone. OverlayHeightModifier
    (vtable 408973) merges this file; Apply (ID 54386) is not hooked.
    """
    dest_path = Path(dest)
    dest_path.parent.mkdir(parents=True, exist_ok=True)
    donor_stem = Path(inner_name.replace("\\", "/")).stem
    cache_path = (
        Path(cache)
        if cache
        else Path(__file__).resolve().parent / f"_donor_{donor_stem}.btd"
    )
    if not cache_path.is_file() or cache_path.stat().st_size == 0:
        if ba2 is None:
            raise FileNotFoundError(
                "need Starfield - Terrain01.ba2 (or a cached donor BTD) "
                "to write unique overlay terrain"
            )
        cache_path.write_bytes(extract_ba2_gnrl(ba2, inner_name))
    blob = cache_path.read_bytes()
    if spec is None:
        spec = GroundSpec(profile=ground, z=flatten_z if flatten_z is not None else LANDING_PAD_Z)
    if flatten_z is not None and spec.profile != GROUND_KEEP:
        blob = apply_overlay_ground(blob, spec=spec)
    elif spec.palette:
        blob = overlay_btd_set_ltex(blob, spec.palette)
    if dest_path.resolve() != cache_path.resolve():
        dest_path.write_bytes(blob)
    return dest_path


def overlay_sample_xy(x: float, y: float) -> tuple[int, int]:
    """Ext (0,0) world XY → 384² sample. Same 1:1 as LANDING_PAD_SAMPLE."""
    last = OVERLAY_BTD_RES - 1
    sx = int(round(OVERLAY_BTD_EDGE + x))
    sy = int(round(OVERLAY_BTD_EDGE + y))
    return max(0, min(last, sx)), max(0, min(last, sy))


def overlay_ground_z(spec: GroundSpec, x: float, y: float) -> float | None:
    """Sculpted overlay height under a kit REFR. None means keep donor z."""
    meters = _sculpt_overlay_meters(spec)
    if meters is None:
        return None
    sx, sy = overlay_sample_xy(x, y)
    return float(meters[sy][sx])


def ppbd_paint_id(stem: str, slot: int) -> int:
    """Unique PPBD Unknown per (stem, slot). Vanilla ids are never shared."""
    digest = hashlib.md5(f"Arc_PPBD_{stem}_{slot}".encode("utf-8")).digest()[:4]
    paint = struct.unpack("<I", digest)[0]
    return paint if paint else 1


def planet_ppbd_flora(kind: str) -> list[tuple[int, int, int]]:
    """Vanilla FLOR+MISC pointers for one overlay palette. Ocean is empty."""
    table = {
        "swamp": PPBD_FLORA_SWAMP,
        "polar": PPBD_FLORA_POLAR,
        "mountain": PPBD_FLORA_MOUNTAIN,
        "desert": PPBD_FLORA_DESERT,
        "ocean": PPBD_FLORA_OCEAN,
    }
    return list(table.get(kind, ()))


def pack_ppbd(
    biome: int,
    chance: float,
    *,
    paint_id: int = 0,
    resource_gen: int = 0,
    fauna: list[int] | None = None,
    keywords: list[int] | None = None,
    flora: list[tuple[int, int, int]] | None = None,
    unk_rows: list | None = None,
) -> bytes:
    """PNDT PPBD biome paint. Keywords stay empty unless a donor round-trips.

    Layout measured on 3192/3192 vanilla blobs: biome, chance, unknown,
    RSGD, fauna[], keywords[], flora {n, entry_size=9, n x (FLOR, MISC, u8)},
    unknown-row[]. Vanilla keywords are always count 0.
    """
    fauna_ids = [int(fid) & 0xFFFFFFFF for fid in (fauna or [])]
    kw_ids = [int(fid) & 0xFFFFFFFF for fid in (keywords or [])]
    flora_rows = list(flora or [])
    rows = list(unk_rows or [])
    buf = bytearray()
    buf += struct.pack(
        "<IfII",
        biome & 0xFFFFFFFF,
        float(chance),
        paint_id & 0xFFFFFFFF,
        resource_gen & 0xFFFFFFFF,
    )
    buf += struct.pack("<I", len(fauna_ids))
    for fid in fauna_ids:
        buf += struct.pack("<I", fid)
    buf += struct.pack("<I", len(kw_ids))
    for fid in kw_ids:
        buf += struct.pack("<I", fid)
    buf += struct.pack("<II", len(flora_rows), PPBD_FLORA_ENTRY)
    for flor, misc, freq in flora_rows:
        buf += struct.pack(
            "<IIB",
            int(flor) & 0xFFFFFFFF,
            int(misc) & 0xFFFFFFFF,
            int(freq) & 0xFF,
        )
    buf += struct.pack("<I", len(rows))
    for row in rows:
        if isinstance(row, (bytes, bytearray)):
            buf += bytes(row)[:16].ljust(16, b"\x00")
        else:
            buf += struct.pack("<4I", *[int(v) & 0xFFFFFFFF for v in row[:4]])
    return bytes(buf)


def unpack_ppbd(blob: bytes) -> dict | None:
    """Inverse of pack_ppbd. Returns None if the header is truncated."""
    if len(blob) < 16:
        return None
    biome, chance, unk, rsgd = struct.unpack_from("<IfII", blob, 0)
    pos = 16
    if pos + 4 > len(blob):
        return {
            "biome": biome,
            "chance": chance,
            "unk": unk,
            "paint_id": unk,
            "rsgd": rsgd,
            "short": True,
        }

    def take_ids() -> list[int] | None:
        nonlocal pos
        if pos + 4 > len(blob):
            return None
        n = struct.unpack_from("<I", blob, pos)[0]
        pos += 4
        if n > 4096 or pos + n * 4 > len(blob):
            return None
        ids = list(struct.unpack_from(f"<{n}I", blob, pos)) if n else []
        pos += n * 4
        return ids

    fauna = take_ids()
    keywords = take_ids()
    if fauna is None or keywords is None or pos + 8 > len(blob):
        return {
            "biome": biome,
            "chance": chance,
            "unk": unk,
            "paint_id": unk,
            "rsgd": rsgd,
            "raw": len(blob),
            "fail": "arrays",
        }
    flora_n, entry = struct.unpack_from("<II", blob, pos)
    pos += 8
    flora: list[tuple[int, int, int]] = []
    if entry != PPBD_FLORA_ENTRY or flora_n > 4096 or pos + flora_n * 9 > len(blob):
        return {
            "biome": biome,
            "chance": chance,
            "unk": unk,
            "paint_id": unk,
            "rsgd": rsgd,
            "fauna": fauna,
            "keywords": keywords,
            "flora_n": flora_n,
            "entry": entry,
            "raw": len(blob),
            "fail": "flora",
        }
    for _ in range(flora_n):
        flor, misc = struct.unpack_from("<II", blob, pos)
        freq = blob[pos + 8]
        flora.append((flor, misc, freq))
        pos += 9
    unk_n = 0
    unk_rows: list[tuple[int, int, int, int]] = []
    if pos + 4 <= len(blob):
        unk_n = struct.unpack_from("<I", blob, pos)[0]
        pos += 4
        if unk_n <= 4096 and pos + unk_n * 16 <= len(blob):
            for _ in range(unk_n):
                unk_rows.append(struct.unpack_from("<4I", blob, pos))
                pos += 16
        else:
            return {
                "biome": biome,
                "chance": chance,
                "unk": unk,
                "paint_id": unk,
                "rsgd": rsgd,
                "fauna": fauna,
                "keywords": keywords,
                "flora": flora,
                "raw": len(blob),
                "fail": "unkarr",
            }
    return {
        "biome": biome,
        "chance": chance,
        "unk": unk,
        "paint_id": unk,
        "rsgd": rsgd,
        "fauna": fauna,
        "keywords": keywords,
        "flora": flora,
        "unk_rows": unk_rows,
        "raw": len(blob),
        "left": len(blob) - pos,
        "ok": pos == len(blob),
    }


def rewrite_ppbd(donor: bytes, biome: int, chance: float) -> bytes:
    """Retarget biome FormID + chance. Preserves the rest of a parsed donor."""
    info = unpack_ppbd(donor)
    if info and info.get("ok"):
        return pack_ppbd(
            biome,
            chance,
            paint_id=int(info["unk"]),
            resource_gen=int(info["rsgd"]),
            fauna=list(info["fauna"]),
            keywords=list(info["keywords"]),
            flora=list(info["flora"]),
            unk_rows=list(info.get("unk_rows") or []),
        )
    if len(donor) < 8:
        raise ValueError(f"PPBD donor too short ({len(donor)})")
    return struct.pack("<If", biome & 0xFFFFFFFF, float(chance)) + donor[8:]


def landing_wrld(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    location: int = 0,
    surface_block: int = SFBK_PCM_LANDING,
    gravity: float = 1.0,
    land_height: float = LANDING_LAND_HEIGHT,
    water_height: float = LANDING_WATER_HEIGHT,
    min_xy: tuple[float, float] = LANDING_NAM0,
    max_xy: tuple[float, float] = LANDING_NAM9,
    lod_water: int = WATR_CLEAR,
    water: int = 0,
    water_mat: str = "",
    music: int = 0,
    ambience: int = 0,
    climate: int = 0,
    star_id: int = -1,
    planet_id: int = -1,
) -> Record:
    """Overlay landing worldspace (PCMShipLanding01 layout).

    Writes BGSWorldSpaceOverlay_Component with BNAM = surface_block. Pass a
    unique overlay_block() FormID; the PCM vanilla pointer is only a fallback.
    Pair with `pack_world`. Does not invent OFST/CLSZ/LAND — CK regenerates
    those.

    `star_id` / `planet_id` (the PNDT GNAM pair) pin the world to its planet.
    PCM's -1 / -1 marks a pad the game drops on whatever planet the ship is
    landing on; a world reached any other way (a load door) then has no planet:
    no terrain, no gravity, no sky. Fixed vanilla worlds (NewAtlantis) carry
    the pair, so a world that belongs to one planet must too.

    PCM has no NAM2/NAM7 and DNAM water −200. Wet bowls pass donor WATR +
    water .mat and a plane that sits in the moat, below pad z.
    PCM also has no ZNAM/WAMB/CNAM. Overlay cells are a unique worldspace, so
    pass donor MUSC/AMBS (same as BIOM BIMT/BIAS) and donor CLMT (BIOM ENAM
    is omitted) or omit all three.
    """
    # Record flag 0x4: on 68 of the 72 vanilla worlds a planet CNAM pins, on none of the unpinned ones.
    f = Form("WRLD", form_id, edid=edid, flags=0x4 if planet_id != -1 else 0)
    f.component(
        "BGSWorldSpaceOverlay_Component",
        ("SNAM", struct.pack("<i", star_id)),
        ("PNAM", struct.pack("<i", planet_id)),
        ("BNAM", struct.pack("<I", surface_block & 0xFFFFFFFF)),
    )
    if full:
        f.string("FULL", full)
    if location:
        f.formid("XLCN", location)
    if climate:
        f.formid("CNAM", climate)
    if water:
        f.formid("NAM2", water)
    if water_mat:
        f.string("NAM7", water_mat)
    f.formid("NAM3", lod_water)
    f.f32("NAM4", float(water_height) if water else 0.0)
    f.add("DNAM", WRLD_DNAM.pack(land_height=land_height, water_height=water_height))
    f.add("MNAM", bytes(16))
    f.add("ONAM", _WRLD_ONAM)
    f.f32("NAMA", 1.0)
    f.u8("DATA", WRLD_SMALL)
    f.u8("FNAM", 0)
    f.add("NAM0", struct.pack("<ff", min_xy[0], min_xy[1]))
    f.add("NAM9", struct.pack("<ff", max_xy[0], max_xy[1]))
    if music:
        f.formid("ZNAM", music)
    if ambience:
        f.formid("WAMB", ambience)
    f.f32("GNAM", gravity)
    f.add("XCLW", b"")
    f.add("WHGT", b"")
    f.u8("HNAM", 0)
    return f.build()


def landing_kit_refs(
    stem: str,
    next_id,
    *,
    location: int = 0,
    full: str = "",
    spec: GroundSpec | None = None,
) -> tuple[list[Record], tuple[Record, ...]]:
    """Unique-named landing pad refs from LANDING_KIT (vanilla bases, no clones).

    Map markers get XMRK/FULL/TNAM (POI) with an inline unique name. The
    landing-zone trigger gets the dumped sphere XPRM. Patrol idles get XPRD.
    XLKR/XRFG stay off — those are vanilla link graphs, not named identity.
    Kit XY stays PCM except COC/XHeading, which move onto the pad so a bowl
    does not spawn the player in the moat. Z snaps to the overlay sculpt;
    on wet bowls it is clamped to the water plane so flora are not submerged.
    """
    persist: list[Record] = []
    temp: list[Record] = []
    label = full or stem
    for suffix, base, pos, rz, persistent in LANDING_KIT:
        kw: dict = {}
        if suffix == "LandingZone":
            kw["primitive"] = LANDING_ZONE_XPRM
        elif suffix == "ShipMarker":
            kw["location_refs"] = [LCRT_SHIP_LANDING]
        elif suffix == "MapMarker":
            kw["map_full"] = f"{label} Landing"
            kw["map_type"] = MAP_TNAM_POI
            kw["map_flags"] = MAP_FNAM_VISIBLE_TRAVEL
            kw["map_radius"] = 50.0
        elif suffix.startswith("Patrol"):
            kw["patrol_idle"] = PATROL_IDLE_SECONDS
        x, y, z = pos
        if spec is not None and suffix not in LANDING_KIT_Z_KEEP:
            if suffix in LANDING_KIT_PAD:
                x, y = LANDING_KIT_PAD_XY[suffix]
                z = float(spec.z)
            else:
                gz = overlay_ground_z(spec, x, y)
                if gz is not None:
                    z = gz
                    if spec.water_form and spec.water > LANDING_WATER_HEIGHT:
                        z = max(z, spec.water + LANDING_KIT_WATER_LIP)
        rec = refr(
            f"Arc_REFR_{stem}{suffix}",
            next_id(),
            base=base,
            pos=(x, y, z),
            rot=(0.0, 0.0, rz),
            persistent=persistent,
            location=location,
            **kw,
        )
        (persist if persistent else temp).append(rec)
    return persist, tuple(temp)


def count_world_pack(
    *,
    persistent_refs: list[Record] | tuple[Record, ...],
    cells: list[tuple[Record, tuple, tuple]],
) -> int:
    """WRLD + persist CELL + Ext CELLs + all REFRs inside a pack_world bundle."""
    n = 2 + len(persistent_refs)
    for _cell, pref, tref in cells:
        n += 1 + len(pref) + len(tref)
    return n


def landing_world(
    stem: str,
    next_id,
    *,
    full: str,
    location: int = 0,
    gravity: float = 1.0,
    surface_block: int = SFBK_PCM_LANDING,
    spec: GroundSpec | None = None,
    star_id: int = -1,
    planet_id: int = -1,
) -> tuple[Record, Record, list[tuple[Record, tuple, tuple]], list[Record]]:
    """PCMShipLanding01-shaped landing: WRLD + persistent CELL + 3x3 Ext + kit.

    Returns `(world, persistent_cell, exterior_rows, persistent_refs)` where
    `exterior_rows` is `[(cell, persist_refs, temp_refs), ...]` for `pack_world`.
    Neighbor cells are named (`Arc_CELL_{stem}Landing_{x}_{y}`); Ext (0,0)
    holds the named landing kit. Persist cell is `...LandingPersist`.
    `spec.water` / `spec.water_form` / `spec.water_mat` pin the overlay
    water plane in a bowl moat; dry profiles keep PCM's −200 / no NAM2/NAM7.
    `spec.music` / `spec.ambience` pin ZNAM/WAMB; `spec.climate` pins CNAM.
    Without a spec those stay omitted like PCM. BIOM ENAM is never written.
    `spec.dirt` / `spec.inherit_biome` pin Ext-cell XCGD/XCIB; persist stays
    PCM-empty.
    """
    world = landing_wrld(
        f"Arc_WRLD_{stem}Landing",
        next_id(),
        full=full,
        location=location,
        surface_block=surface_block,
        gravity=gravity,
        water_height=spec.water if spec else LANDING_WATER_HEIGHT,
        water=spec.water_form if spec else 0,
        water_mat=spec.water_mat if spec else "",
        music=spec.music if spec else 0,
        ambience=spec.ambience if spec else 0,
        climate=spec.climate if spec else 0,
        star_id=star_id,
        planet_id=planet_id,
    )
    persist_cell = cell(
        landing_cell_edid(stem, persistent=True),
        next_id(),
        persistent=True,
        location=location,
        full=f"{full} Persistent",
    )
    persist_refs, ext_temp = landing_kit_refs(
        stem, next_id, location=location, full=full, spec=spec
    )
    exteriors: list[tuple[Record, tuple, tuple]] = []
    for gy in (1, 0, -1):
        for gx in (-1, 0, 1):
            tile = cell(
                landing_cell_edid(stem, (gx, gy)),
                next_id(),
                full=(f"{full} Landing" if gx == 0 and gy == 0 else f"{full} {gx},{gy}"),
                grid=(gx, gy),
                location=location,
                dirt_layer=spec.dirt if spec else "",
                inherit_biome=bool(spec and spec.inherit_biome),
            )
            if gx == 0 and gy == 0:
                exteriors.append((tile, (), ext_temp))
            else:
                exteriors.append((tile, (), ()))
    return world, persist_cell, exteriors, persist_refs


def apply_planet_landing(
    rec: Record,
    *,
    wrld_id: int,
    lat: float,
    lon: float,
    surface_tree: int = SFTR_LANDING_DONOR,
    ppbd_blobs: list[bytes] | None = None,
    pccc: bytes | None = None,
    model: str = HOUDINI_PLANET_NIF,
) -> None:
    """Patch a factory PNDT with CNAM overlay pin + SFTR + PPBD/PCCC.

    Mutates `rec` in place. Header CNAM (empty or multi-pin) is replaced;
    body CNAM (1-byte body type) is left alone. PCCC is wrapped in
    HoudiniDataComponent; pass `rewrite_houdini_pccc` output so CK names
    are unique (vanilla blobs all say PlanetData / Genesis_Planet_Final_Output).
    """
    overlays = pack_cnam_overlays([(lat, lon, wrld_id)])
    kept: list[Sub] = []
    scan_gnam: bytes | None = None
    i = 0
    while i < len(rec.subs):
        s = rec.subs[i]
        if s.tag == b"BDST":
            break
        if s.tag == b"CNAM" and len(s.data) != 1:
            i += 1
            continue
        if s.tag == b"PPBD":
            i += 1
            continue
        if s.tag == b"FNAM" and len(s.data) == 4:
            i += 1
            continue
        if s.tag == b"GNAM" and len(s.data) == 4:
            scan_gnam = s.data
            i += 1
            continue
        if s.tag == b"BFCB" and b"HoudiniDataComponent" in s.data:
            i += 1
            while i < len(rec.subs) and rec.subs[i].tag != b"BFCE":
                i += 1
            if i < len(rec.subs):
                i += 1  # skip BFCE
            continue
        kept.append(s)
        i += 1
    tail = rec.subs[i:]  # BDST … end

    surface: list[Sub] = []
    if pccc:
        surface.append(Sub(b"BFCB", zstring("HoudiniDataComponent")))
        surface.append(Sub(b"PCCC", pccc))
        surface.append(Sub(b"BFCE", b""))
    surface.append(Sub(b"CNAM", overlays))
    for blob in ppbd_blobs or []:
        surface.append(Sub(b"PPBD", blob))
    surface.append(Sub(b"FNAM", struct.pack("<I", surface_tree & 0xFFFFFFFF)))
    if scan_gnam is not None:
        surface.append(Sub(b"GNAM", scan_gnam))

    if model:
        rebuilt: list[Sub] = []
        k = 0
        while k < len(kept):
            s = kept[k]
            rebuilt.append(s)
            if s.tag == b"BFCB" and b"TESModel_Component" in s.data:
                # Inject MODL first inside the component (vanilla order).
                k += 1
                saw_modl = False
                body: list[Sub] = []
                while k < len(kept) and kept[k].tag != b"BFCE":
                    if kept[k].tag == b"MODL":
                        body.append(Sub(b"MODL", zstring(model)))
                        saw_modl = True
                    else:
                        body.append(kept[k])
                    k += 1
                if not saw_modl:
                    rebuilt.append(Sub(b"MODL", zstring(model)))
                rebuilt.extend(body)
                continue
            k += 1
        kept = rebuilt

    rec._subs = kept + surface + tail
    rec.sync()


def _beth_pstr(text: str) -> bytes:
    raw = text.encode("ascii", "replace") + b"\x00"
    return struct.pack("<H", len(raw)) + raw


def _beth_read_pstr(buf: bytes, pos: int) -> tuple[str, int]:
    if pos + 2 > len(buf):
        return "", pos
    n = struct.unpack_from("<H", buf, pos)[0]
    raw = buf[pos + 2 : pos + 2 + n]
    text = raw.split(b"\x00", 1)[0].decode("ascii", "replace")
    return text, pos + 2 + n


def iter_beth_chunks(blob: bytes):
    """Yield (sig, payload) from a BETH reflection blob (xEdit wbReflection)."""
    if blob[:4] != b"BETH":
        return
    pos = 16
    while pos + 8 <= len(blob):
        sig = blob[pos : pos + 4]
        size = struct.unpack_from("<I", blob, pos + 4)[0]
        yield sig, blob[pos + 8 : pos + 8 + size]
        pos += 8 + size


def pack_beth(version: int, chunk_count: int, chunks: list[tuple[bytes, bytes]]) -> bytes:
    body = b"".join(sig + struct.pack("<I", len(data)) + data for sig, data in chunks)
    return b"BETH" + struct.pack("<III", 8, version, chunk_count) + body


def unpack_houdini_preset(text: str) -> dict[str, str]:
    """Parse PSI_PRESET opvalues (`name [ 0 locks=0 ] ( value )`)."""
    return {m.group(1): m.group(2) for m in _HOUDINI_PRESET_LINE.finditer(text)}


def _houdini_preset_encode(value: object) -> str:
    text = str(value)
    if len(text) >= 2 and text[0] == '"' and text[-1] == '"':
        return text
    # Spaces need quotes (planet_name). Tabs are Houdini float rows (coast_color).
    if " " in text:
        return f'"{text}"'
    return text


def patch_houdini_preset(text: str, fields: dict[str, object]) -> str:
    """Replace existing PSI_PRESET opvalues. Does not add keys."""
    if not text.startswith(HOUDINI_PRESET_MAGIC):
        raise ValueError("Houdini PresetData is not PSI_PRESET")
    out = text
    for key, value in fields.items():
        if value is None:
            continue
        encoded = _houdini_preset_encode(value)
        hits = [m for m in _HOUDINI_PRESET_LINE.finditer(out) if m.group(1) == key]
        if not hits:
            raise ValueError(f"Houdini preset missing {key}")
        m = hits[0]
        out = (
            out[: m.start()]
            + f"{key}\t[ 0\tlocks=0 ]\t(\t{encoded}\t){m.group(3)}"
            + out[m.end() :]
        )
    return out


def _read_psi_preset(buf: bytes, pos: int) -> tuple[str | None, int]:
    """Read a u16-len PresetData string. None if it is not PSI_PRESET."""
    if pos + 2 > len(buf):
        return None, pos
    n = struct.unpack_from("<H", buf, pos)[0]
    end = pos + 2 + min(n, len(buf) - pos - 2)
    raw = buf[pos + 2 : end]
    text = raw.split(b"\x00", 1)[0].decode("utf-8", "replace")
    if not text.startswith(HOUDINI_PRESET_MAGIC):
        return None, pos
    return text, end


def parse_houdini_pccc(blob: bytes) -> dict:
    """Named Houdini identity + PSI_PRESET fields inside PCCC.

    Measured on LinnaeusIV-b / Jemison: ParametersA is empty; PresetData is
    a `#PSI_PRESET` opvalues dump. Compact Linnaeus has 78 parms.
    """
    info = {
        "component_idx": "",
        "hda_path": "",
        "asset_name": "",
        "planet_name": "",
        "biomecount": "",
        "terrain_name": "",
        "preset_gp_ocean": "",
        "preset_gp_surface": "",
        "has_ocean": "",
        "sea_level": "",
        "preset_gp_biome1": "",
    }
    if not blob or blob[:4] != b"BETH":
        return info
    lists: list[bytes] = []
    for sig, data in iter_beth_chunks(blob):
        if sig == b"OBJT" and len(data) >= 7:
            info["component_idx"], _ = _beth_read_pstr(data, 5)
        elif sig == b"LIST":
            lists.append(data)
    if lists and len(lists[0]) >= 10:
        info["hda_path"], pos = _beth_read_pstr(lists[0], 8)
        info["asset_name"], pos = _beth_read_pstr(lists[0], pos)
        text, _ = _read_psi_preset(lists[0], pos)
        if text:
            parms = unpack_houdini_preset(text)
            info["planet_name"] = parms.get("planet_name", "")
            info["biomecount"] = parms.get("biomecount", "")
            info["terrain_name"] = parms.get("terrain_name", "")
            info["preset_gp_ocean"] = parms.get("preset_gp_ocean", "")
            info["preset_gp_surface"] = parms.get("preset_gp_surface", "")
            info["has_ocean"] = parms.get("has_ocean", "")
            info["sea_level"] = parms.get("sea_level", "")
            info["preset_gp_biome1"] = parms.get("preset_gp_biome1", "")
            info["preset"] = parms
    return info


def rewrite_houdini_pccc(
    blob: bytes,
    *,
    component_idx: str,
    hda_path: str,
    asset_name: str,
    preset: dict[str, object] | None = None,
) -> bytes:
    """Retarget PCCC identity strings and named PSI_PRESET opvalues.

    OBJT is HDAVersion (u8) + HDAComponentIdx (u16-len zstring). The first LIST
    is one HoudiniAssetData: HDAFilePath, AssetName, empty ParametersA,
    then PresetData. `preset` replaces existing donor keys only.
    """
    if blob[:4] != b"BETH":
        raise ValueError("PCCC is not BETH reflection")
    version = struct.unpack_from("<I", blob, 8)[0]
    count = struct.unpack_from("<I", blob, 12)[0]
    out: list[tuple[bytes, bytes]] = []
    saw_asset = False
    for sig, data in iter_beth_chunks(blob):
        if sig == b"OBJT":
            if len(data) < 5:
                raise ValueError("PCCC OBJT too short")
            data = data[:5] + _beth_pstr(component_idx)
        elif sig == b"LIST" and not saw_asset:
            saw_asset = True
            if len(data) < 10:
                raise ValueError("PCCC LIST too short")
            _path, pos = _beth_read_pstr(data, 8)
            _name, pos = _beth_read_pstr(data, pos)
            tail = data[pos:]
            if preset:
                text, end = _read_psi_preset(data, pos)
                if text is None:
                    raise ValueError("PCCC PresetData is not PSI_PRESET")
                text = patch_houdini_preset(text, preset)
                tail = _beth_pstr(text) + data[end:]
            data = data[:8] + _beth_pstr(hda_path) + _beth_pstr(asset_name) + tail
        out.append((sig, data))
    return pack_beth(version, count, out)


def load_houdini_donor(
    master_path,
    edid: str | None = None,
) -> tuple[bytes, bytes, str]:
    """Return (pccc, ppbd_template_36, model) from a vanilla PNDT.

    Default is LinnaeusIV-b compact. Polar landings pass BohrVI-b.
    """
    from index import load_index, read_record  # noqa: PLC0415
    from pathlib import Path  # noqa: PLC0415

    want = edid or PNDT_HOUDINI_DONOR_EDID
    path = Path(master_path)
    entry = next(
        e for e in load_index(path)
        if e.sig == "PNDT" and e.edid == want
    )
    rec = read_record(path, entry)
    pccc = next(s.data for s in rec.subs if s.tag == b"PCCC")
    ppbd = next((s.data for s in rec.subs if s.tag == b"PPBD" and len(s.data) == 36), b"")
    modl = next((s.data for s in rec.subs if s.tag == b"MODL"), b"")
    model = modl.split(b"\x00", 1)[0].decode("utf-8", "replace") or HOUDINI_PLANET_NIF
    return pccc, ppbd, model


def refr(
    edid: str,
    form_id: int,
    *,
    base: int,
    pos: tuple[float, float, float] = (0.0, 0.0, 0.0),
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    scale: float | None = None,
    persistent: bool = False,
    disabled: bool = False,
    location: int = 0,
    layer: int = 0,
    count: int | None = None,
    enable_parent: int = 0,
    enable_opposite: bool = False,
    teleport: bytes | None = None,
    primitive: bytes | None = None,
    map_full: str = "",
    map_type: int | None = None,
    map_flags: int = 0,
    map_radius: float | None = None,
    patrol_idle: float | None = None,
    location_refs: list[int] | None = None,
    record_flags: int = 0,
) -> Record:
    """Placed object. NAME + 24-byte DATA (PCMShipLanding01 / STAT markers).

    Optional dumped extras: XPRM primitive, map-marker XMRK/FULL/TNAM,
    patrol XPRD/XPPA, XLRT location ref types. XLKR/XRFG link graphs stay
    unauthored.
    """
    flags = record_flags
    if persistent:
        flags |= FLAG_PERSISTENT
    if disabled:
        flags |= FLAG_DISABLED
    x, y, z = pos
    rx, ry, rz = rot
    f = Form("REFR", form_id, edid=edid, flags=flags)
    f.formid("NAME", base)
    if location_refs:
        f.add(
            "XLRT",
            b"".join(struct.pack("<I", rid & 0xFFFFFFFF) for rid in location_refs),
        )
    if location:
        f.formid("XLCN", location)
    if layer:
        f.formid("XLYR", layer)
    if count is not None:
        f.i32("XCNT", count)
    if enable_parent:
        f.add("XESP", pack_xesp(enable_parent, opposite=enable_opposite))
    if teleport:
        f.add("XTEL", teleport)
    if primitive:
        f.add("XPRM", primitive)
    if patrol_idle is not None:
        f.f32("XPRD", patrol_idle)
        f.marker("XPPA")
        f.formid("INAM", 0)
        f.add("PDTO", bytes(8))
    if map_full or map_type is not None:
        f.marker("XMRK")
        f.u32("FNAM", map_flags)
        if map_full:
            f.string("FULL", map_full)
        f.u16("TNAM", MAP_TNAM_POI if map_type is None else map_type)
        f.u16("VNAM", 0)
        f.u32("UNAM", 0)
        f.u8("VISI", 0)
        if map_radius is not None:
            f.f32("XRDS", map_radius)
    if scale is not None:
        f.f32("XSCL", scale)
    f.add("DATA", REFR_DATA.pack(x=x, y=y, z=z, rx=rx, ry=ry, rz=rz))
    return f.build()


def phzd(
    edid: str,
    form_id: int,
    *,
    base: int,
    pos: tuple[float, float, float] = (0.0, 0.0, 0.0),
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    scale: float | None = None,
    persistent: bool = True,
    disabled: bool = False,
    record_flags: int = 0,
) -> Record:
    """Placed hazard. CK/xEdit use PHZD for HAZD bases, not REFR.

    Persist location (XLCN) is a REFR field. It is not in the Starfield PHZD
    definition, so writing it makes Check for Errors report unexpected XLCN.
    """
    flags = record_flags
    if persistent:
        flags |= FLAG_PERSISTENT
    if disabled:
        flags |= FLAG_DISABLED
    x, y, z = pos
    rx, ry, rz = rot
    f = Form("PHZD", form_id, edid=edid, flags=flags)
    f.formid("NAME", base)
    if scale is not None:
        f.f32("XSCL", scale)
    f.add("DATA", REFR_DATA.pack(x=x, y=y, z=z, rx=rx, ry=ry, rz=rz))
    return f.build()


def phzd(
    edid: str,
    form_id: int,
    *,
    base: int,
    pos: tuple[float, float, float] = (0.0, 0.0, 0.0),
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    scale: float | None = None,
    persistent: bool = True,
    record_flags: int = 0,
) -> Record:
    """Placed hazard. xEdit PHZD is EDID NAME XSCL DATA — no XLCN (that is REFR)."""
    flags = record_flags
    if persistent:
        flags |= FLAG_PERSISTENT
    x, y, z = pos
    rx, ry, rz = rot
    f = Form("PHZD", form_id, edid=edid, flags=flags)
    f.formid("NAME", base)
    if scale is not None:
        f.f32("XSCL", scale)
    f.add("DATA", REFR_DATA.pack(x=x, y=y, z=z, rx=rx, ry=ry, rz=rz))
    return f.build()


def achr(
    edid: str,
    form_id: int,
    *,
    npc: int,
    pos: tuple[float, float, float] = (0.0, 0.0, 0.0),
    rot: tuple[float, float, float] = (0.0, 0.0, 0.0),
    persistent: bool = True,
    disabled: bool = False,
    location: int = 0,
    record_flags: int = 0,
) -> Record:
    """Placed actor. Same NAME+DATA shape as REFR; persistent by default."""
    flags = record_flags
    if persistent:
        flags |= FLAG_PERSISTENT
    if disabled:
        flags |= FLAG_DISABLED
    x, y, z = pos
    rx, ry, rz = rot
    f = Form("ACHR", form_id, edid=edid, flags=flags)
    f.formid("NAME", npc)
    if location:
        f.formid("XLCN", location)
    f.add("DATA", REFR_DATA.pack(x=x, y=y, z=z, rx=rx, ry=ry, rz=rz))
    return f.build()


def movt(
    edid: str,
    form_id: int,
    *,
    name: str,
    flight_angle_gain: float = 0.1,
    fast_walk: float = 1.15,
    clamp: bool = False,
    **sped,
) -> Record:
    """Movement type. SPED overlays NPC_Sneak_MT (252 bytes)."""
    f = Form("MOVT", form_id, edid=edid)
    f.string("MNAM", name)
    f.add("SPED", MOVT_SPED.overlay(_MOVT_SPED, **sped))
    f.f32("LNAM", flight_angle_gain)
    f.f32("KNAM", fast_walk)
    f.add("INTV", struct.pack("<B3x", int(clamp)))
    return f.build()


def flor(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    model: str = "",
    ingredient: int = 0,
    keywords: list[int] | None = None,
    harvest_damage: float = 0.0,
    max_harvest: float = 0.0,
    min_harvest: float = 0.0,
) -> Record:
    """Flora / harvestable. STOP-only template; no PFHS harvest Wwise."""
    f = Form("FLOR", form_id, edid=edid)
    f.bounds()
    f.odty()
    if full:
        f.string("FULL", full)
    if model:
        f.model(model)
    else:
        f.u32("FLLD", 1)
    if keywords:
        f.keywords(*keywords)
    f.rgba("PNAM", 204, 76, 51, 0)
    f.u16("FNAM", 0)
    f.u16("JNAM", 0x0168)
    if ingredient:
        f.formid("PFIG", ingredient)
    f.add("PFPC", bytes(4))
    f.marker("STOP")
    f.f32("BNAM", harvest_damage)
    f.f32("FMAH", max_harvest)
    f.f32("FMIH", min_harvest)
    return f.build()


def gbft(edid: str, form_id: int, *components: str) -> Record:
    """Generic Base Form Template -- the component list a GBFM instantiates."""
    f = Form("GBFT", form_id, edid=edid)
    for name in components:
        f.string("STRV", name)
    return f.build()


def gbfm(
    edid: str,
    form_id: int,
    *,
    template: int = GBFT_SPACESHIP,
    full: str = "",
    keywords: list[int] | None = None,
    model: str = "",
    hull: int = 0,
    ai_actor: int = 0,
    weapon_bindings: tuple[int, int, int] | None = None,
    opds: bool = False,
) -> Record:
    """A Generic Base Form (ship, hull piece, ...). No Blueprint_Component.

    A flyable ship needs the CK/blueprint BUO4 blob -- use `ship_from_record`
    on a vanilla GBFM for that. This skeleton is enough for hull pieces and
    for records you will fill in Creation Kit later.
    """
    f = Form("GBFM", form_id, edid=edid)
    f.bounds()
    f.odty()
    if opds:
        f.add("OPDS", OPDS.pack(footprint=2, scale=1.0))
    if keywords:
        f.component(
            "BGSKeywordForm_Component",
            ("KSIZ", struct.pack("<I", len(keywords))),
            ("KWDA", b"".join(struct.pack("<I", fid) for fid in keywords)),
        )
    if full:
        f.component("TESFullName_Component", ("FULL", zstring(full)))
    if model:
        f.component(
            "TESModel_Component",
            ("MODL", zstring(model)),
            ("FLLD", struct.pack("<I", 1)),
        )
    if hull:
        f.component("BGSSpaceshipHullCode_Component", ("HULL", struct.pack("<I", hull)))
    if ai_actor:
        f.component("BGSSpaceshipAIActor_Component", ("SAIA", struct.pack("<I", ai_actor)))
    if weapon_bindings:
        f.component(
            "BGSSpaceshipWeaponBindings_Component",
            ("SHWB", struct.pack("<III", *weapon_bindings)),
        )
    f.formid("ANAM", template)
    f.string("STRV", "BGSMod_Template_Component")
    f.marker("STOP")
    f.marker("STOP")
    return f.build()


def ship_from_record(
    src: Record,
    *,
    edid: str,
    form_id: int,
    full: str | None = None,
) -> Record:
    """Clone a ship GBFM, keeping blueprint / traversal / equipment components."""
    return from_record(src, edid=edid, form_id=form_id, full=full)


def lvsc(
    edid: str,
    form_id: int,
    entries: list[tuple[int, int]] | list[tuple[int, int, int]],
    *,
    chance_none: float = 0.0,
    flags: int = 0,
) -> Record:
    """Leveled space cell. Entries are (level, CELL-or-LVSC FormID[, count])."""
    return _leveled(
        "LVSC", edid, form_id, entries=entries, chance_none=chance_none, flags=flags
    ).build()


def lvlb(
    edid: str,
    form_id: int,
    entries: list[tuple[int, int]] | list[tuple[int, int, int]],
    *,
    chance_none: float = 0.0,
    flags: int = LVLF_CALC_ALL_LEVELS | LVLF_CALC_EACH | LVLF_ALLOW_SHIFT_UP | LVLF_SPACESHIP_BASE_FORMS,
) -> Record:
    """Leveled generic base form -- ship encounter lists. Flags 0x0243 match LShip_Civilian_A."""
    rec = _leveled(
        "LVLB",
        edid,
        form_id,
        entries=entries,
        chance_none=chance_none,
        flags=flags,
        with_bounds=True,
    )
    rec.u32("FLLD", 1)
    return rec.build()


def flst(edid: str, form_id: int, *form_ids: int, full: str = "") -> Record:
    """FormID list."""
    f = Form("FLST", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    for fid in form_ids:
        f.formid("LNAM", fid)
    return f.build()


def glob(edid: str, form_id: int, value: float = 0.0) -> Record:
    """Global (float)."""
    f = Form("GLOB", form_id, edid=edid)
    f.f32("FLTV", value)
    return f.build()


def biom(
    edid: str,
    form_id: int,
    *,
    full: str = "",
    biome_type: int = BIOME_DEFAULT,
    has_water: bool = False,
    water: int = 0,
    water_material: str = "",
    color: tuple[int, int, int, int] = (128, 128, 128, 255),
    surface1: tuple[int, int, int, int] | None = None,
    surface2: tuple[int, int, int, int] | None = None,
    rock_tint: tuple[int, int, int, int] | None = None,
    keywords: list[int] | None = None,
    terrain: tuple[int, ...] | None = None,
) -> Record:
    """A biome with the required scalar fields.

    `terrain` is six vanilla LTEX FormIDs in BTD header order (Base, Flow,
    FlatOut, FlatIn, Talus, Solid). Written as LNAM (mask, ltex, gcvr) using
    xEdit mask order, plus ANAM alternates, Path LNAM when the donor ships
    one, NNAM PatternStyle, EFSD, SNAM/PNAM/RNAM, NAM1 LMSW decals, FNAM
    footprint DNAM, sparse Base-rock GNAM (vanilla PKIN pointers, not the
    donor tree tables), and KNAM marker types for the landing-kit BMMOs
    (shrub/rock/tree only; no vents or pools). BIAS/BIMT are vanilla AMBS/MUSC
    pointers from the donor palettes. INAM/JNAM are donor WATR + water mats
    (mountain has neither). WNAM/YNAM/UNAM are donor block/cell/scan density.
    Ocean zeros block and scan; polar scan is 0.25. BMC1/2/3 are donor
    surface/rock tints (BGRA). Pass `surface1` / `surface2` / `rock_tint` to
    override. CNAM stays the caller survey color. Noise TX00–YX00 are vanilla
    texture paths. Climate ENAM is omitted (BGSBiome::climate offset is stale;
    do not read it at runtime). NAM0 TODD is omitted like the donors.
    """
    f = Form("BIOM", form_id, edid=edid)
    if full:
        f.string("FULL", full)
    if keywords:
        f.keywords(*keywords)
    prof = None
    if terrain:
        if len(terrain) < 6:
            raise ValueError("BIOM terrain palette needs 6 LTEX FormIDs")
        prof = biom_terrain_profile(biom_terrain_kind(tuple(terrain), biome_type))
        _write_biom_land_objects(f, prof)
    f.u8("MNAM", int(has_water))
    inam = int(water or 0)
    jnam = str(water_material or "")
    if prof:
        if not inam:
            inam = int(prof.get("inam") or 0)
        if not jnam:
            jnam = str(prof.get("jnam") or "")
    if inam:
        f.formid("INAM", inam)
    f.string("JNAM", jnam)
    wnam = ynam = unam = 1.0
    if prof:
        wnam = float(prof.get("wnam", 1.0))
        ynam = float(prof.get("ynam", 1.0))
        unam = float(prof.get("unam", 1.0))
    f.f32("WNAM", wnam)
    f.f32("YNAM", ynam)
    f.f32("UNAM", unam)
    if prof:
        bias = int(prof.get("bias") or 0)
        if bias:
            f.formid("BIAS", bias)
        bimt = int(prof.get("bimt") or 0)
        if bimt:
            f.formid("BIMT", bimt)
    f.rgba("CNAM", *color)
    donor_bmc = tuple(prof.get("bmc") or BIOM_BMC_GREY) if prof else BIOM_BMC_GREY
    bmc1, bmc2, bmc3 = donor_bmc
    f.bgra("BMC1", *(surface1 or bmc1))
    f.bgra("BMC2", *(surface2 or bmc2))
    f.bgra("BMC3", *(rock_tint or bmc3))
    f.u32("TNAM", biome_type)
    if prof:
        _write_biom_markers(f, tuple(prof.get("markers") or ()))
        gcvr = prof["gcvr"]
        anam = prof["anam"]
        noise = prof["noise"]
        nnam = int(prof["nnam"])
        if nnam:
            f.formid("NNAM", nnam)
        for mask, header_i in enumerate(BIOM_LNAM_TO_HEADER):
            f.add(
                "LNAM",
                struct.pack(
                    "<III",
                    mask,
                    terrain[header_i] & 0xFFFFFFFF,
                    int(gcvr[header_i]) & 0xFFFFFFFF,
                ),
            )
            alt = int(anam[header_i]) & 0xFFFFFFFF
            if alt:
                f.add("ANAM", struct.pack("<III", mask, alt, 0))
            tag = BIOM_NOISE_BY_MASK[mask]
            if tag in noise:
                f.string(tag, noise[tag])
        path_ltex = int(prof["path"]) & 0xFFFFFFFF
        if path_ltex:
            f.add("LNAM", struct.pack("<III", 6, path_ltex, 0))
        f.string("TX16", BIOM_TX16)
        f.add("BTPS", prof["btps"])
        f.add("BDFS", prof["bdfs"])
        efsd = str(prof["efsd"] or "")
        if efsd:
            f.string("EFSD", efsd)
        f.formid("NAM2", int(prof["nam2"]))
        f.formid("NAM3", int(prof["nam3"]))
        f.formid("NAM4", int(prof["nam4"]))
    return f.build()


def pkin(
    edid: str,
    form_id: int,
    *,
    cell: int,
    version: int = 1,
    flags: int = 0,
) -> Record:
    """Pack-in pointing at an interior CELL (ship habs, stations)."""
    f = Form("PKIN", form_id, edid=edid)
    f.bounds()
    f.odty()
    f.formid("CNAM", cell)
    f.u32("VNAM", version)
    f.u32("FNAM", flags)
    return f.build()


def sun_preset_from_record(src: Record, *, edid: str, form_id: int) -> Record:
    """SUNP is a REFL/RDIF blob -- clone only."""
    return from_record(src, edid=edid, form_id=form_id)


# --------------------------------------------------------------------------
# self-test
# --------------------------------------------------------------------------


def self_test() -> list[str]:
    fails: list[str] = []

    def expect(ok: bool, msg: str) -> None:
        if not ok:
            fails.append(msg)

    rec = kywd("ma_Test", 0x01000800, type=KYWD_MOD_ASSOCIATION)
    expect(rec.sig == "KYWD", "kywd sig")
    expect(rec.editor_id == "ma_Test", "kywd edid")
    expect(rec.sub(b"TNAM") == struct.pack("<I", 5), "kywd TNAM mod association")
    expect(rec.sub(b"FNAM") == bytes(4), "kywd FNAM zeros")
    expect(rec.form_version == HEADER_FORM_VERSION, "kywd formVersion")
    named = kywd(
        "KW_Named",
        0x0100080A,
        type=KYWD_NONE,
        notes="ck notes",
        full="Named",
    )
    expect(
        [s.tag for s in named.subs] == [b"EDID", b"CNAM", b"DNAM", b"TNAM", b"FNAM", b"FULL"],
        f"kywd CK order {[s.tag for s in named.subs]}",
    )

    av = avif("Arc_AV_Test", 0x01000801, default=0.0, type=AV_VARIABLE)
    expect(av.sub(b"NAM1") == struct.pack("<I", AV_VARIABLE), "avif type")
    expect(av.sub(b"AVFL") == struct.pack("<I", AVFL_DEFAULT_0), "avif flags")

    spit = SPIT.pack(cast_type=CAST_FIRE_FORGET, delivery=DELIVER_TOUCH)
    expect(len(spit) == 27, f"SPIT size {len(spit)}")
    expect(spit[13] == 1 and spit[14] == 1, "SPIT cast/delivery")
    back = SPIT.unpack(spit)
    expect(back["cast_type"] == 1 and back["delivery"] == 1, "SPIT round-trip")

    efit = EFIT.pack(magnitude=40.0, area=0.0, duration=0)
    mag, area, dur = struct.unpack("<ffI", efit)
    expect(mag == 40.0 and area == 0.0 and dur == 0, "EFIT 40/0/0")

    data = MGEF_DATA.pack(
        primary_av=AVIF_HEALTH,
        archetype=ARCH_VALUE_MODIFIER,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        dual_cast_scale=1.0,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_DISPEL_WITH_KEYWORDS | MGEF_NO_AREA,
        sound_level=3,
    )
    expect(len(data) == 136, f"MGEF DATA {len(data)}")
    u = MGEF_DATA.unpack(data)
    expect(u["primary_av"] == AVIF_HEALTH, "mgef Health AV")
    expect(u["archetype"] == 0, "mgef value modifier")
    expect(u["flags"] == 0x905, f"mgef flags {u['flags']:#x}")
    expect(MGEF_DATA.overlay(data) == data, "mgef overlay identity")

    gw = gwed("Arc_GWED_Test", 0x01000855)
    expect(gw.sig == "GWED", "gwed sig")
    expect(gw.editor_id == "Arc_GWED_Test", "gwed edid")
    expect(gw.sub(b"REFL") == GWED_REFL_MASSHOLD, "gwed REFL donor blob")

    sp = spel(
        "Arc_Spell_Test",
        0x01000846,
        full="Test",
        desc="from scratch",
        effect=0x0100083C,
        magnitude=20,
        keywords=[0x01000803],
    )
    tags = [s.tag for s in sp.subs]
    expect(tags[:4] == [b"EDID", b"OBND", b"ODTY", b"FULL"], f"spel prefix {tags[:4]}")
    expect(b"SPIT" in tags and b"EFID" in tags and b"KWDA" in tags, "spel has SPIT/EFID/KWDA")
    expect(tags.index(b"KSIZ") < tags.index(b"SPIT"), "spel KSIZ before SPIT")
    expect(len(sp.sub(b"SPIT") or b"") == 27, "spel SPIT 27")
    expect(struct.unpack("<I", sp.sub(b"EFID") or b"\x00" * 4)[0] == 0x0100083C, "spel EFID")

    recipe = cobj(
        "co_Test",
        0x010008FE,
        workbench=0x002CE1C0,
        created=0x010008FC,
        components=[(0x00252074, 2)],
    )
    expect(recipe.sub(b"NNAM") == struct.pack("<H", 1), "cobj count")
    expect(len(recipe.sub(b"FVPA") or b"") == 12, "cobj one component")

    q = quest("Arc_Quest_Test", 0x010008FD)
    dnam = q.sub(b"DNAM") or b""
    expect(len(dnam) == 12, "quest DNAM 12")
    expect(struct.unpack_from("<I", dnam, 0)[0] & QUEST_START_GAME_ENABLED, "quest SGE")
    expect(q.sub(b"NEXT") == b"", "quest NEXT")

    # Named patch on an existing blob preserves unknown prefix (sound refs).
    enam = bytearray(164)
    struct.pack_into("<f", enam, 104, 99.0)
    rec = new_record(b"EXPL", 1, encode_subs([Sub(b"ENAM", bytes(enam))]))
    patch(rec, "ENAM", ENAM, damage=0.0, force=0.0)
    got = ENAM.unpack(rec.sub(b"ENAM") or b"")
    expect(got["damage"] == 0.0 and got["force"] == 0.0, "enam named patch")

    st = star(
        "Arc_Star_Test",
        0x01000900,
        name="Teststar",
        system_id=90001,
        parsecs=(1.0, 2.0, 3.0),
        sun_preset=0x0013424C,
        catalogue="TST",
    )
    expect(st.sig == "STDT", "star sig")
    expect(struct.unpack("<I", st.sub(b"DNAM") or b"\x00" * 4)[0] == 90001, "star system id")
    bx, by, bz = struct.unpack("<fff", st.sub(b"BNAM") or bytes(12))
    expect((bx, by, bz) == (1.0, 2.0, 3.0), "star parsecs")
    expect(pack_star_data("TST")[:7] == struct.pack("<I", 3) + b"TST", "star catalogue SOL-style")

    pl = planet(
        "Arc_Planet_Test",
        0x01000901,
        name="Testworld",
        star_system_id=90001,
        planet_id=1,
        body_type=BODY_PLANET,
        radius_km=6000.0,
        surface_gravity=1.1,
    )
    expect(pl.sig == "PNDT", "planet sig")
    expect(b"BDST" in [s.tag for s in pl.subs] and b"BDED" in [s.tag for s in pl.subs], "planet body markers")
    body_enam = None
    body_fnam = None
    in_body = False
    for s in pl.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == b"ENAM":
            body_enam = s.data
        if in_body and s.tag == b"FNAM":
            body_fnam = s.data
    expect(body_enam is not None and len(body_enam) == 72, f"planet orbital {len(body_enam or b'')}")
    expect(body_fnam is not None and len(body_fnam) == 24, "planet orbited 24")
    expect(PNDT_ORBITED.unpack(body_fnam or b"")["radius_km"] == 6000.0, "planet radius")

    wet = planet(
        "Arc_Planet_Atmo",
        0x01000931,
        name="AtmoTest",
        star_system_id=90001,
        planet_id=2,
        atmosphere=0x0000288B,
        atmo_density=0.42,
        rayleigh=0.0035,
        mie=0.006,
        eccentricity=0.14,
        temperature_c=29.0,
        density=6.4,
    )
    inam = None
    in_body = False
    for s in wet.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == b"INAM":
            inam = s.data
    atmo = PNDT_ATMO.unpack(inam or b"")
    expect(atmo["atmosphere"] == 0x0000288B, "planet atmo pointer")
    expect(abs(atmo["avg_density"] - 0.42) < 1e-6, "planet atmo density")
    expect(abs(atmo["mie"] - 0.006) < 1e-6, "planet atmo mie")
    expect(abs(struct.unpack("<f", wet.sub(b"TEMP") or b"\x00" * 4)[0] - 29.0) < 1e-4, "planet temp")
    expect(abs(struct.unpack("<f", wet.sub(b"DENS") or b"\x00" * 4)[0] - 6.4) < 1e-4, "planet dens")

    default_knam = None
    in_body = False
    for s in pl.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == b"KNAM":
            default_knam = s.data
    expect(default_knam == pack_biome_noise(), "planet default KNAM generic globe")
    kn = unpack_biome_noise(default_knam or b"")
    expect(kn["filename"] == "" and kn["seed"] == 0 and kn["max_height"] == 0.0, "planet default unpack")
    jem = planet(
        "Arc_Planet_Unique",
        0x01000932,
        name="Unique",
        star_system_id=90001,
        planet_id=3,
        **planet_biome_noise("VeilNursery"),
    )
    jem_knam = None
    in_body = False
    for s in jem.subs:
        if s.tag == b"BDST":
            in_body = True
            continue
        if s.tag == b"BDED":
            in_body = False
            continue
        if in_body and s.tag == b"KNAM":
            jem_knam = s.data
    unique = unpack_biome_noise(jem_knam or b"")
    expect(unique["filename"] == NOISE_FILE_NONE, "unique KNAM NONE")
    expect(unique["seed"] == planet_height_seed("VeilNursery"), "unique KNAM seed")
    expect(unique["noise_type"] == 0, "veil noise type 0")
    expect(unique["freq"] == 0.28, "veil extreme biome_freq")
    expect(unique["terrain_freq"] == 3.25, "veil extreme terrain_freq")
    expect(unique["max_height"] == 6200.0, "veil extreme max_h")
    veil_rscs = struct.unpack("<i", (jem.sub(b"RSCS") or b"\x00" * 4))[0]
    expect(
        veil_rscs == planet_resource_seed(planet_stem_from_edid("Arc_Planet_Unique")),
        "test planet RSCS from edid",
    )
    expect(veil_rscs != 0, "RSCS never 0")
    expect(veil_rscs != unique["seed"], "RSCS distinct from KNAM seed")
    named_rscs = planet_resource_seed("VeilNursery")
    expect(named_rscs != planet_height_seed("VeilNursery"), "veil RSCS != height seed")
    sky = planet_biome_noise("Skyneedle")
    expect(sky["noise_file"] == NOISE_FILE_CRATER, "skyneedle crater file")
    expect(sky["terrain_max_height"] == VENUS_TERRAIN_MAX_M, "skyneedle 11000 m")
    hollow = planet_biome_noise("Hollowmere")
    expect(hollow["noise_type"] == KREET_NOISE_TYPE, "hollowmere kreet type")
    expect(hollow["noise_file"] == NOISE_FILE_NONE, "hollowmere NONE")
    comet = planet_biome_noise("Cometfall")
    expect(comet["noise_file"] == NOISE_FILE_CRATER, "cometfall crater file")
    expect(comet["terrain_max_height"] == 4200.0, "cometfall 4200 m")
    sand = planet_biome_noise("Sandsea")
    expect(sand["biome_freq"] < 0.7, "sandsea long dunes")
    expect(sand["noise_file"] == NOISE_FILE_NONE, "sandsea NONE")

    empty_ppbd = pack_ppbd(0x0002E850, 100.0, paint_id=0xEDBE42F5)
    expect(len(empty_ppbd) == 36, f"empty PPBD 36 got {len(empty_ppbd)}")
    empty_info = unpack_ppbd(empty_ppbd)
    expect(bool(empty_info and empty_info.get("ok")), "empty PPBD parse")
    expect(empty_info["fauna"] == [] and empty_info["flora"] == [], "empty PPBD arrays")
    expect(empty_info["keywords"] == [], "PPBD keywords always empty")
    expect(empty_info["paint_id"] == 0xEDBE42F5, "empty PPBD paint id")
    retarget = rewrite_ppbd(empty_ppbd, 0x01000A76, 33.0)
    retarget_info = unpack_ppbd(retarget)
    expect(retarget_info["biome"] == 0x01000A76, "rewrite PPBD biome")
    expect(abs(retarget_info["chance"] - 33.0) < 1e-4, "rewrite PPBD chance")
    expect(retarget_info["paint_id"] == 0xEDBE42F5, "rewrite keeps donor paint id")
    a = ppbd_paint_id("VeilNursery", 0)
    b = ppbd_paint_id("VeilNursery", 1)
    c = ppbd_paint_id("Foldwake", 0)
    expect(a != b and a != c and b != c, "PPBD paint ids unique per stem/slot")
    swamp_flora = planet_ppbd_flora("swamp")
    expect(swamp_flora == list(PPBD_FLORA_SWAMP), "swamp PPBD flora Huygens")
    expect(planet_ppbd_flora("ocean") == [], "ocean PPBD flora empty")
    life = pack_ppbd(
        0x01000A76,
        33.0,
        paint_id=a,
        resource_gen=RSGD_OVERLAY_SWAMP,
        fauna=[0x01000B12, 0x01000B14],
        flora=swamp_flora,
    )
    life_info = unpack_ppbd(life)
    expect(bool(life_info and life_info.get("ok")), "life PPBD parse")
    expect(life_info["flora"] == swamp_flora, "life PPBD flora round-trip")
    expect(len(life_info["fauna"]) == 2, "life PPBD fauna count")
    expect(life_info["rsgd"] == RSGD_OVERLAY_SWAMP, "life PPBD rsgd")
    expect(unpack_ppbd(pack_ppbd(
        life_info["biome"],
        life_info["chance"],
        paint_id=life_info["paint_id"],
        resource_gen=life_info["rsgd"],
        fauna=life_info["fauna"],
        flora=life_info["flora"],
    ))["ok"], "life PPBD pack round-trip")

    loc = location("Arc_Lctn_Test", 0x01000902, full="Testworld", star_id=90001, planet_id=1)
    expect(struct.unpack("<i", loc.sub(b"XNAM") or b"\x00" * 4)[0] == 90001, "lctn star id")

    shell = ammo(
        "Arc_Ammo_Ship",
        0x01000903,
        full="Test Cell",
        projectile=0x000C4927,
        value=10,
    )
    expect(len(shell.sub(b"DNAM") or b"") == 16, "ammo DNAM 16")
    expect(AMMO_DNAM.unpack(shell.sub(b"DNAM") or b"")["projectile"] == 0x000C4927, "ammo proj")

    part = ship_part(
        "Arc_OMOD_TestThruster",
        0x01000904,
        full="Test Thruster",
        attach_point=0x00001016,
    )
    odata = part.sub(b"DATA") or b""
    expect(b"Spaceship_InstanceData\x00" in odata, "omod instance name")
    expect(len(odata) == 51, f"omod empty DATA {len(odata)} (vanilla thruster is 51)")

    hull = gbfm("Arc_GBFM_Hull", 0x01000905, full="Test Hull", model="Ships\\Test.nif")
    expect(hull.sub(b"ANAM") == struct.pack("<I", GBFT_SPACESHIP), "gbfm template Spaceship")
    expect([s.tag for s in hull.subs].count(b"STOP") == 2, "gbfm STOP STOP")

    ships = lvlb("Arc_LShip_Test", 0x01000906, [(1, 0x01000905)])
    expect(struct.unpack("<H", ships.sub(b"LVLF") or b"\x00\x00")[0] & LVLF_SPACESHIP_BASE_FORMS, "lvlb ship flag")
    expect(len(ships.sub(b"LVLO") or b"") == 12, "lvlo 12")

    space = lvsc("Arc_LVSC_Test", 0x01000907, [(1, 0x00013D0A)])
    expect(space.sig == "LVSC" and space.sub(b"LLCT") == b"\x01", "lvsc one entry")

    forms = flst("Arc_FLST_Test", 0x01000908, 0x01000905, 0x01000906)
    expect(len([s for s in forms.subs if s.tag == b"LNAM"]) == 2, "flst two LNAM")

    g = glob("Arc_GLOB_Test", 0x01000909, 3.5)
    expect(struct.unpack("<f", g.sub(b"FLTV") or bytes(4))[0] == 3.5, "glob value")

    biome = biom("Arc_BIOM_Test", 0x0100090A, full="Test Biome", biome_type=BIOME_MOUNTAIN)
    expect(biome.sub(b"TNAM") == struct.pack("<I", BIOME_MOUNTAIN), "biom type")
    expect(len(biome.sub(b"WNAM") or b"") == 4, "biom density required")
    expect(not [s for s in biome.subs if s.tag == b"LNAM"], "biom no lnam by default")
    painted_biom = biom(
        "Arc_BIOM_TestTerrain",
        0x01000942,
        full="Test Terrain Biome",
        biome_type=BIOME_SWAMP,
        terrain=LTEX_OVERLAY_SWAMP,
    )
    lnams = [s.data for s in painted_biom.subs if s.tag == b"LNAM"]
    expect(len(lnams) == 7, f"biom seven LNAM {len(lnams)}")
    expect(len(lnams[0]) == 12, "biom LNAM 12")
    m0, l0, g0 = struct.unpack("<III", lnams[0])
    expect(m0 == 0 and l0 == LTEX_OVERLAY_SWAMP[0] and g0 == 0, "biom LNAM base")
    m1, l1, g1 = struct.unpack("<III", lnams[1])
    expect(m1 == 1 and l1 == LTEX_OVERLAY_SWAMP[5] and g1 == GCVR_OVERLAY_SWAMP[5], "biom LNAM solid")
    m5, l5, _g5 = struct.unpack("<III", lnams[5])
    expect(m5 == 5 and l5 == LTEX_OVERLAY_SWAMP[1], "biom LNAM flow")
    m6, l6, g6 = struct.unpack("<III", lnams[6])
    expect(m6 == 6 and l6 == LTEX_OVERLAY_PATH_SWAMP and g6 == 0, "biom LNAM path")
    anams = [s.data for s in painted_biom.subs if s.tag == b"ANAM"]
    expect(len(anams) == 5, f"biom five ANAM {len(anams)}")
    am1, al1, ag1 = struct.unpack("<III", anams[0])
    expect(am1 == 1 and al1 == ANAM_OVERLAY_SWAMP[5] and ag1 == 0, "biom ANAM solid")
    expect(painted_biom.sub(b"NNAM") == struct.pack("<I", PTST_OVERLAY_SWAMP), "biom NNAM ptst")
    expect(
        (painted_biom.sub(b"EFSD") or b"").startswith(b"materials/globallayersystem/"),
        "biom EFSD vanilla path",
    )
    expect(len(painted_biom.sub(b"BTPS") or b"") == 224, "biom BTPS 224")
    expect(len(painted_biom.sub(b"BDFS") or b"") == 44, "biom BDFS 44")
    expect(painted_biom.sub(b"BTPS")[:8] == BTPS_OVERLAY_SWAMP[:8], "biom BTPS swamp base")
    expect(painted_biom.sub(b"NAM2") == struct.pack("<I", GLOB_PCM_DENSITY_NORMAL), "biom NAM2 pcm")
    expect(
        (painted_biom.sub(b"TX16") or b"").startswith(b"Data\\Textures\\landscape\\ground\\rock"),
        "biom TX16 vanilla path",
    )
    expect((painted_biom.sub(b"UX00") or b"").startswith(b"Data\\Textures\\Shared"), "biom noise path")
    expect((painted_biom.sub(b"SNAM") or b"").startswith(b"Wetlands"), "biom SNAM wetlands")
    expect(painted_biom.sub(b"PNAM") == struct.pack("<I", FLOR_BIOME_ARCHIPELAGO), "biom PNAM flor")
    expect(painted_biom.sub(b"RNAM") == struct.pack("<I", RSGD_OVERLAY_SWAMP), "biom RNAM rsgd")
    expect(painted_biom.sub(b"BIAS") == struct.pack("<I", AMBS_OVERLAY_SWAMP), "biom BIAS wetlands")
    expect(struct.unpack("<f", painted_biom.sub(b"WNAM") or bytes(4))[0] == 1.0, "swamp WNAM")
    expect(struct.unpack("<f", painted_biom.sub(b"YNAM") or bytes(4))[0] == 1.0, "swamp YNAM")
    expect(struct.unpack("<f", painted_biom.sub(b"UNAM") or bytes(4))[0] == 1.0, "swamp UNAM")
    expect(not painted_biom.sub(b"NAM0"), "biom no NAM0 TODD")
    expect(painted_biom.sub(b"BMC1") == bytes((67, 116, 120, 255)), "swamp BMC1 donor")
    expect(painted_biom.sub(b"BMC2") == bytes((65, 98, 121, 255)), "swamp BMC2 donor")
    expect(painted_biom.sub(b"BMC3") == bytes((51, 56, 90, 255)), "swamp BMC3 donor")
    expect(painted_biom.sub(b"BIMT") == struct.pack("<I", MUSC_OVERLAY_SWAMP), "biom BIMT forest")
    expect(painted_biom.sub(b"INAM") == struct.pack("<I", WATR_OVERLAY_SWAMP), "biom INAM mud")
    expect(
        (painted_biom.sub(b"JNAM") or b"").startswith(b"materials/water/watercalmgrime"),
        "biom JNAM grime",
    )
    nam1s = [s.data for s in painted_biom.subs if s.tag == b"NAM1"]
    expect(len(nam1s) == 2, f"biom two NAM1 {len(nam1s)}")
    expect(struct.unpack("<I", nam1s[0])[0] == LMSW_OVERLAY_SWAMP[0], "biom NAM1 lmsw")
    fnams = [s.data for s in painted_biom.subs if s.tag == b"FNAM"]
    expect(len(fnams) == 4, f"biom four FNAM {len(fnams)}")
    expect((fnams[0] or b"").startswith(b"FlatInner"), "biom FNAM FlatInner")
    dnam0 = next(s.data for s in painted_biom.subs if s.tag == b"DNAM")
    expect(abs(struct.unpack("<f", dnam0[:4])[0] - 1.0) < 1e-5, "biom DNAM giant")
    gnams = [s.data for s in painted_biom.subs if s.tag == b"GNAM"]
    expect(len(gnams) == 3, f"biom three Base GNAM {len(gnams)}")
    expect(len(gnams[0]) == 84, "biom GNAM 84")
    expect(struct.unpack("<I", gnams[0][:4])[0] == PKIN_ROCKS_ROUGH_SMALL[0], "biom GNAM pkin")
    dens = struct.unpack_from("<f", gnams[0], 4 + 14 * 4)[0]
    expect(abs(dens - 0.162) < 1e-4, f"biom GNAM density {dens}")
    knams = [s.data for s in painted_biom.subs if s.tag == b"KNAM"]
    expect(len(knams) == 3, f"biom three KNAM {len(knams)}")
    expect(struct.unpack("<I", knams[0])[0] == KYWD_MARKER_SHRUB_PRIMARY, "biom KNAM shrub")
    expect(struct.unpack("<I", knams[1])[0] == KYWD_MARKER_ROCK, "biom KNAM rock")
    expect(struct.unpack("<I", knams[2])[0] == KYWD_MARKER_TREE, "biom KNAM tree")
    expect(struct.unpack("<I", (painted_biom.sub(b"KWDA") or b"")[:4])[0] == KYWD_BIOME_SHRUB_DEAD, "biom KWDA shrub dead")
    ocean_biom = biom(
        "Arc_BIOM_TestOcean",
        0x01000943,
        full="Test Ocean Biome",
        biome_type=BIOME_OCEAN,
        terrain=LTEX_OVERLAY_OCEAN,
    )
    expect(not [s for s in ocean_biom.subs if s.tag == b"ANAM"], "ocean no ANAM")
    expect(len([s for s in ocean_biom.subs if s.tag == b"LNAM"]) == 6, "ocean six LNAM")
    expect(not ocean_biom.sub(b"EFSD"), "ocean no EFSD")
    expect(not [s for s in ocean_biom.subs if s.tag == b"NAM1"], "ocean no NAM1")
    expect((ocean_biom.sub(b"SNAM") or b"").startswith(b"Ocean"), "ocean SNAM")
    expect(ocean_biom.sub(b"BIAS") == struct.pack("<I", AMBS_OVERLAY_OCEAN), "ocean BIAS")
    expect(ocean_biom.sub(b"BIMT") == struct.pack("<I", MUSC_OVERLAY_OCEAN), "ocean BIMT")
    expect(ocean_biom.sub(b"INAM") == struct.pack("<I", WATR_OVERLAY_OCEAN), "ocean INAM")
    expect(struct.unpack("<f", ocean_biom.sub(b"WNAM") or bytes(4))[0] == 0.0, "ocean WNAM 0")
    expect(struct.unpack("<f", ocean_biom.sub(b"YNAM") or bytes(4))[0] == 1.0, "ocean YNAM")
    expect(struct.unpack("<f", ocean_biom.sub(b"UNAM") or bytes(4))[0] == 0.0, "ocean UNAM 0")
    expect(len([s for s in ocean_biom.subs if s.tag == b"KNAM"]) == 1, "ocean one KNAM rock")
    polar_biom = biom(
        "Arc_BIOM_TestPolar",
        0x01000945,
        full="Test Polar Biome",
        biome_type=BIOME_POLAR,
        terrain=LTEX_OVERLAY_POLAR,
    )
    expect(
        abs(struct.unpack("<f", polar_biom.sub(b"UNAM") or bytes(4))[0] - 0.25) < 1e-6,
        "polar UNAM 0.25",
    )
    expect(struct.unpack("<f", polar_biom.sub(b"WNAM") or bytes(4))[0] == 1.0, "polar WNAM")
    expect(polar_biom.sub(b"BMC3") == bytes((255, 255, 255, 255)), "polar BMC3 white")
    expect(ocean_biom.sub(b"BMC1") == bytes((89, 80, 50, 255)), "ocean BMC1 donor")
    tinted = biom(
        "Arc_BIOM_TestTint",
        0x01000946,
        terrain=LTEX_OVERLAY_SWAMP,
        surface1=(10, 20, 30, 255),
    )
    expect(tinted.sub(b"BMC1") == bytes((30, 20, 10, 255)), "BMC override BGRA")

    wam2 = WAM2.pack(ammo=0x00018DF1, capacity=4, projectiles=1, impact_sounds=1)
    expect(len(wam2) == 23, f"WAM2 {len(wam2)}")
    expect(WAM2.unpack(wam2)["capacity"] == 4, "WAM2 cap")
    wdmg = WDMG.pack(damage=25.0, range_min=1500.0, range_max=3000.0)
    expect(len(wdmg) == 62 and WDMG.unpack(wdmg)["damage"] == 25.0, "WDMG 25")

    donor = new_record(b"WEAP", 1, encode_subs([
        Sub(b"EDID", zstring("SpaceshipCannon01")),
        Sub(b"FULL", b"\x00" * 4),
        Sub(b"WAM2", wam2),
        Sub(b"WDMG", wdmg),
    ]))
    gun = ship_weapon_from_record(
        donor, edid="Arc_Weap_Ship", form_id=0x0100090B, full="Test Gun",
        wam2={"capacity": 8}, wdmg={"damage": 40.0},
    )
    expect(gun.editor_id == "Arc_Weap_Ship", "ship weap edid")
    expect(WAM2.unpack(gun.sub(b"WAM2") or b"")["capacity"] == 8, "ship weap mag")
    expect(WDMG.unpack(gun.sub(b"WDMG") or b"")["damage"] == 40.0, "ship weap dmg")
    expect(gun.sub(b"FULL") == zstring("Test Gun"), "ship weap delocalized")

    gun2 = weap(
        "Arc_Weap_Gun",
        0x0100090C,
        full="Test Rifle",
        ammo=0x002B558A,
        projectile=0x000C4927,
        damage=18.0,
        capacity=20,
        weapon_type=WEAPON_GUN,
        firing_type=FIRE_AUTO,
        keywords=[0x01000803],
        damage_types=[(0x00208DCD, 1)],
        model="Weapons\\Test\\test.nif",
    )
    expect(gun2.sig == "WEAP", "weap sig")
    tags = [s.tag for s in gun2.subs]
    expect(b"WAM2" in tags and b"WDMG" in tags and b"WFIR" in tags and b"WGEN" in tags, "weap combat block")
    expect(len(gun2.sub(b"WAUD") or b"") == 288, "weap WAUD 288")
    expect(WGEN.unpack(gun2.sub(b"WGEN") or b"")["type"] == WEAPON_GUN, "weap type gun")
    expect(WDMG.unpack(gun2.sub(b"WDMG") or b"")["damage"] == 18.0, "weap damage")
    expect(WAM2.unpack(gun2.sub(b"WAM2") or b"")["capacity"] == 20, "weap mag")
    expect(WFIR.unpack(gun2.sub(b"WFIR") or b"")["firing_type"] == FIRE_AUTO, "weap auto")
    expect(len(gun2.sub(b"DAMA") or b"") == 12, "weap DAMA row")
    whip = weap(
        "Arc_Weap_MagitechWhip",
        0x0100092A,
        full="Segmented Whip",
        weapon_type=WEAPON_ONEHAND_SWORD,
        damage=14.0,
        speed=1.25,
        weight=1.5,
        wmel={"attack_speed": 4, "reach": 1.8, "stagger": 1, "bash_damage": 0.0},
        damage_types=[(0x00208DCD, 1)],
    )
    expect(whip.sig == "WEAP", "melee weap sig")
    expect(WGEN.unpack(whip.sub(b"WGEN") or b"")["type"] == WEAPON_ONEHAND_SWORD, "melee type sword")
    expect(abs(WMEL.unpack(whip.sub(b"WMEL") or b"")["reach"] - 1.8) < 0.01, "melee reach")
    expect(WAM2.unpack(whip.sub(b"WAM2") or b"")["capacity"] == 0, "melee has no mag")
    expect(struct.unpack("<I", whip.sub(b"ETYP") or b"\x00" * 4)[0] == EQUP_BOTH_HANDS, "melee BothHands")
    expect(len(ACBS.pack(level=4, flags=NPC_ESSENTIAL)) == 16, "ACBS 16")
    expect(len(AIDT.pack(aggression=1, confidence=3, energy=50)) == 7, "AIDT 7")

    critter = creature(
        "Arc_NPC_Critter",
        0x0100090D,
        race=0x001BB965,
        full="Test Critter",
        level=8,
        factions=[(0x002A5AF9, 0)],
        inventory=[(0x002D155C, 1)],
        unique=True,
    )
    expect(critter.sig == "NPC_", "npc sig")
    acbs = ACBS.unpack(critter.sub(b"ACBS") or b"")
    expect(acbs["level"] == 8, "npc level")
    expect(not acbs["flags"] & NPC_SIMPLE_ACTOR and acbs["flags"] & NPC_UNIQUE, "creature: unique, not simple")
    expect(struct.unpack("<I", critter.sub(b"RNAM") or b"\x00" * 4)[0] == 0x001BB965, "npc race")
    expect(len(critter.sub(b"SNAM") or b"") == 5, "npc faction 5")
    expect(critter.sub(b"NAM5") == b"\xff\x00", "npc NAM5")
    expect(len(critter.sub(b"AIDT") or b"") == 7, "npc AIDT")
    expect(critter.sub(b"DATA") == b"", "npc DATA marker")
    expect(len(pack_tpta(0x002AD4E3)) == 60, "TPTA 15 formids")

    sp = race(
        "Arc_Race_Test",
        0x0100090E,
        full="Test Species",
        skeleton="Actors\\OctopedeA\\CharacterAssets\\skeleton.nif",
        animations="Actors\\OctopedeA\\Animations",
        male_height=1.25,
        attacks=[{"event": "MeleeAttack01", "damage_mult": 1.5, "hit_cone": 70.0}],
    )
    expect(sp.sig == "RACE", "race sig")
    expect(len(sp.sub(b"DAT2") or b"") == 221, "race DAT2 221")
    expect(RACE_DAT2.unpack(sp.sub(b"DAT2") or b"")["male_height"] == 1.25, "race height")
    expect(sp.sub(b"MTNM") == b"WALK", "race WALK")
    expect(len(sp.sub(b"ATKD") or b"") == 48, "race ATKD 48")
    expect(ATKD.unpack(sp.sub(b"ATKD") or b"")["damage_mult"] == 1.5, "race attack dmg")
    expect(sp.sub(b"ATKE") == zstring("MeleeAttack01"), "race ATKE")
    expect(sp.sub(b"VTCK") == struct.pack("<II", RACE_VTYP_MALE, RACE_VTYP_FEMALE), "race VTCK")

    leveled = lvln("Arc_LChar_Test", 0x0100090F, [(1, 0x0100090D)])
    expect(leveled.sig == "LVLN" and len(leveled.sub(b"LVLO") or b"") == 12, "lvln entry")

    items = lvli("Arc_LL_Test", 0x01000910, [(1, 0x002B558A, 12)])
    expect(items.sig == "LVLI" and items.sub(b"LLCT") == b"\x01", "lvli one entry")

    dt = dmgt("Arc_dt_Test", 0x01000911, full="Test Damage", resistance=AVIF_HEALTH)
    expect(len(dt.sub(b"DNAM") or b"") == 8, "dmgt DNAM 8")
    expect(struct.unpack("<I", (dt.sub(b"DNAM") or bytes(8))[:4])[0] == AVIF_HEALTH, "dmgt resist")

    klass = clas("Arc_Class_Test", 0x01000912, full="Test Class")
    expect(klass.sub(b"DATA") == _CLAS_DATA, "clas DATA")

    fac = fact(
        "Arc_Fact_Test",
        0x01000913,
        full="Test Pack",
        flags=FACT_CAN_BE_OWNER,
        relations=[(0x0001C21C, 0, FACT_FRIEND)],
    )
    expect(len(fac.sub(b"XNAM") or b"") == 12, "fact XNAM 12")
    expect(len(fac.sub(b"CRVA") or b"") == 24, "fact CRVA 24")
    expect(struct.unpack("<I", fac.sub(b"DATA") or bytes(4))[0] == FACT_CAN_BE_OWNER, "fact owner")

    style = csty("Arc_CSTY_Test", 0x01000914, general={"offensive": 0.25})
    expect(len(style.sub(b"CSGD") or b"") == 60, "csty CSGD 60")
    expect(CSGD.unpack(style.sub(b"CSGD") or b"")["offensive"] == 0.25, "csty offensive")
    expect(len(style.sub(b"CSSG") or b"") == 120, "csty CSSG 120")
    expect(len(style.sub(b"UNAM") or b"") == 68, "csty UNAM 68")
    expect(struct.unpack("<I", style.sub(b"DATA") or bytes(4))[0] == CSTY_DEFAULT_FLAGS, "csty flags")

    addon = arma(
        "Arc_ARMA_Test",
        0x01000915,
        race=0x001BB965,
        model="Actors\\OctopedeA\\Mesh\\test.nif",
    )
    expect(addon.sig == "ARMA", "arma sig")
    expect(len(addon.sub(b"DNAM") or b"") == 13, "arma DNAM 13")
    expect(addon.flags & ARMA_NO_MODEL == 0, "arma has model")

    skin = armo(
        "Arc_ARMO_Test",
        0x01000916,
        race=0x001BB965,
        addons=[(0, 0x01000915)],
    )
    expect(skin.sig == "ARMO", "armo sig")
    expect(skin.flags & ARMO_NON_PLAYABLE, "armo non-playable")
    expect(len(skin.sub(b"DATA") or b"") == 12, "armo DATA 12")
    expect(len(skin.sub(b"FNAM") or b"") == 8, "armo FNAM 8")
    expect(skin.sub(b"STOP") == b"", "armo STOP")

    gp = gun_part("Arc_OMOD_Gun", 0x01000917, full="Test Receiver", attach_point=0x0002249C)
    expect(b"TESObjectWEAP_InstanceData\x00" in (gp.sub(b"DATA") or b""), "gun omod instance")

    expect(len(ATKD.pack(damage_mult=1.0, hit_cone=70.0, action_points_mult=2.0)) == 48, "ATKD 48")

    wkey = pack_omod_property("WKEY", 0x00374EFA, vtype=OMOD_FORMID_INT, function=OMOD_ADD)
    expect(len(wkey) == 24, "omod prop 24")
    expect(wkey[0] == 4 and wkey[4] == 2 and wkey[8:12] == b"WKEY", "omod WKEY ADD")
    gp2 = gun_part(
        "Arc_OMOD_Muzzle",
        0x01000918,
        full="Test Muzzle",
        attach_point=0x0002249C,
        properties=[wkey],
    )
    expect(len(gp2.sub(b"DATA") or b"") == 79, "gun omod DATA 79")

    empty_combo = pack_obts(parent=0, default=False, keywords=[0x0028C0C8])
    expect(len(empty_combo) == 22, "obts keyword-only 22")
    two_inc = pack_obts(
        includes=[(0x0028F44E, 0, 0, 1), (0x0028F44D, 0, 1, 1)],
        level_min=4,
        level_max=10,
        parent=12,
        default=False,
    )
    expect(len(two_inc) == 32, "obts two includes 32")

    gun3 = weap(
        "Arc_Weap_Modded",
        0x01000919,
        full="Modded Gun",
        object_template=[{"name": "Default", "includes": [0x01000917]}],
    )
    expect(gun3.sub(b"OBTE") == struct.pack("<I", 1), "weap OBTE count")
    expect(b"OBTS" in [s.tag for s in gun3.subs], "weap OBTS")

    junk = misc("Arc_Misc_Test", 0x0100091A, full="Widget", value=10, weight=0.5)
    expect(len(junk.sub(b"DATA") or b"") == 8, "misc DATA 8")
    expect(MISC_DATA.unpack(junk.sub(b"DATA") or b"")["value"] == 10, "misc value")

    potion = alch(
        "Arc_Alch_Test", 0x0100091B, full="Tea", effect=0x0100083C, value=75, flags=ALCH_FOOD,
    )
    expect(len(potion.sub(b"ENIT") or b"") == 56, "alch ENIT 56")
    expect(len(potion.sub(b"DATA") or b"") == 4, "alch weight")

    charm = ench("Arc_Ench_Test", 0x0100091C, full="Burn", effect=0x0100083C)
    expect(len(charm.sub(b"ENIT") or b"") == 27, "ench ENIT 27")
    expect(ENCH_ENIT.unpack(charm.sub(b"ENIT") or b"")["ench_type"] == ENCH_TYPE_ENCHANTMENT, "ench type 6")

    marker = stat("Arc_Stat_Test", 0x0100091D, model="marker.nif")
    expect(len(marker.sub(b"DNAM") or b"") == 8, "stat DNAM 8")

    switch = acti("Arc_Acti_Test", 0x0100091E, full="Switch", model="clutter\\switch.nif")
    expect(len(switch.sub(b"JNAM") or b"") == 2, "acti JNAM")

    box = cont("Arc_Cont_Test", 0x0100091F, full="Crate", items=[(0x0100091A, 2)], respawns=True)
    expect(box.sub(b"DATA") == b"\x02", "cont respawn")
    expect(box.sub(b"STOP") == b"", "cont STOP")

    aim = amdl("Arc_AMDL_Test", 0x01000920, cone_x=1.0, cone_y=1.0)
    expect(len(aim.sub(b"ANAM") or b"") == 65, "amdl ANAM 65")

    slate = book("Arc_Book_Test", 0x01000921, full="Log", text="hello")
    expect(len(slate.sub(b"DNAM") or b"") == 17, "book DNAM 17")

    impacts = ipds("Arc_IPDS_Test", 0x01000922, (0x000223D2, 0x000021C8))
    expect(len(impacts.sub(b"PNAM") or b"") == 8, "ipds PNAM")

    slot = equp("Arc_EQUP_Test", 0x01000923)
    expect(len(slot.sub(b"DATA") or b"") == 4, "equp DATA")

    ore = ires("Arc_IRES_Test", 0x01000924, full="Test Ore", rarity=IRES_RARE)
    expect(ore.sub(b"SNAM") == struct.pack("<I", IRES_RARE), "ires rarity")

    bench = furn("Arc_Furn_Test", 0x01000925, full="Weapons Bench", bench=FURN_BENCH_WEAPONS)
    expect(bench.sub(b"WBDT") == b"\x02", "furn weapons bench")

    expect(len(_MOVT_SPED) == 252, f"MOVT SPED blob {len(_MOVT_SPED)}")
    expect(len(_CELL_XCLL) == 108, f"CELL XCLL blob {len(_CELL_XCLL)}")
    expect(len(_LIGH_DAT2) == 76, f"LIGH DAT2 blob {len(_LIGH_DAT2)}")

    cond = pack_ctda(function=1, value=1.0, param1=0x000002D4)
    expect(len(cond) == 32, f"ctda {len(cond)}")
    expect(CTDA.unpack(cond)["unk"] == 0xF944, "ctda unk")
    expect(CTDA.unpack(cond)["param3"] == -1, "ctda param3")
    expect(CTDA.unpack(cond)["param1"] == 0x000002D4, "ctda param1")

    pkg = pack("Arc_PACK_Test", 0x01000926)
    pkdt = pkg.sub(b"PKDT") or b""
    expect(len(pkdt) == 12, "pack PKDT 12")
    expect(pkdt == bytes.fromhex("0000000012000200ffff0000"), "pack PKDT vanilla run")
    expect(PACK_PSDT.unpack(pkg.sub(b"PSDT") or b"")["hour"] == -1, "pack any hour")
    expect(pkg.sub(b"XNAM") == b"\x00", "pack no-template XNAM")
    expect([s.tag for s in pkg.subs].count(b"POBA") == 1, "pack POBA")
    expect(len(pkg.sub(b"PDTO") or b"") == 8, "pack PDTO 8")

    hold = pack(
        "Arc_PACK_Hold",
        0x01000927,
        template=0x00001234,
        location=(6, 0x00005678, 180.0),
    )
    expect(hold.sub(b"XNAM") == b"\x01", "pack hold XNAM")
    expect(hold.sub(b"ANAM") == zstring("Location"), "pack Location")
    pldt = PACK_PLDT.unpack(hold.sub(b"PLDT") or b"")
    expect(pldt["loc_type"] == 6 and pldt["radius"] == 180.0, "pack hold radius")
    expect(PACK_PKCU.unpack(hold.sub(b"PKCU") or b"")["input_count"] == 1, "pack hold inputs")

    rank = perk("Arc_Perk_Test", 0x01000928, desc="empty rank")
    expect(len(rank.sub(b"DATA") or b"") == 4, "perk DATA 4")
    expect((rank.sub(b"DATA") or b"")[3] == PERK_PLAYABLE, "perk playable")
    expect(rank.sub(b"PRUC") == struct.pack("<I", 2), "perk cost 2")
    expect(b"PRKE" not in [s.tag for s in rank.subs], "empty perk has no PRKE")

    ability = perk("Arc_Perk_Crew", 0x01000929, ability=0x01000846, flags=PERK_CREW)
    expect(ability.sub(b"PRKE") == bytes((PERK_EFFECT_ABILITY, 0, 0)), "perk ability PRKE")
    expect(ability.sub(b"DATA") == PERK_DATA.pack(flags=PERK_CREW), "perk crew DATA")
    spell_data = [s.data for s in ability.subs if s.tag == b"DATA"]
    expect(len(spell_data) == 2 and spell_data[1] == struct.pack("<I", 0x01000846), "perk SPEL DATA")

    body = bptd(
        "Arc_BPTD_Test",
        0x0100092A,
        skeleton="Actors\\Test\\skeleton.nif",
        parts=[{"node": "COM", "part_type": BPT_COM, "health_pct": 5, "to_hit": 100}],
    )
    expect(len(body.sub(b"BPD2") or b"") == 34, "bptd BPD2 34")
    expect(BPD2.unpack(body.sub(b"BPD2") or b"")["part_type"] == BPT_COM, "bptd COM")
    expect(body.sub(b"NAM4") == zstring("AnimObjectA"), "bptd NAM4")

    impact = ipct("Arc_IPCT_Test", 0x0100092B)
    expect(len(impact.sub(b"DATA") or b"") == 24, "ipct DATA 24")
    expect(IPCT_DATA.unpack(impact.sub(b"DATA") or b"")["duration"] == 0.25, "ipct duration")
    expect(IPCT_DATA.unpack(impact.sub(b"DATA") or b"")["flags"] == IPCT_NO_DECAL, "ipct no decal")

    anim = idle("Arc_IDLE_Test", 0x0100092C, graph="Actors\\Test\\Test.hkx", parent=0x10, previous=0x20)
    expect(anim.sub(b"ANAM") == struct.pack("<II", 0x10, 0x20), "idle ANAM")

    marker_idle = idlm("Arc_IDLM_Test", 0x0100092D)
    expect(marker_idle.sub(b"IDLF") == b"\x00", "idlm flags")
    expect(marker_idle.sub(b"FLLD") == struct.pack("<I", 1), "idlm FLLD")

    lamp = ligh("Arc_LIGH_Test", 0x0100092E, radius=6.0)
    expect(len(lamp.sub(b"DAT2") or b"") == 76, "ligh DAT2 76")
    expect(LIGH_DAT2.unpack(lamp.sub(b"DAT2") or b"")["radius"] == 6.0, "ligh radius")
    expect(len(lamp.sub(b"FLGD") or b"") == len(_LIGH_FLGD), "ligh FLGD")

    room = cell("Arc_CELL_Test", 0x0100092F, full="Test Cell")
    expect(room.sub(b"DATA") == struct.pack("<I", CELL_INTERIOR), "cell interior")
    expect(len(room.sub(b"XCLL") or b"") == 108, "cell XCLL 108")
    expect(room.sub(b"XCLW") == CELL_XCLW_NONE, "cell XCLW none")
    expect(room.sub(b"XILS") == struct.pack("<f", 1.0), "cell XILS")
    expect(room.sub(b"LTMP") == struct.pack("<I", LGTM_DEFAULT), "cell default LGTM")
    expect(CELL_XCLL.unpack(room.sub(b"XCLL") or b"")["interior_type"] == CELL_TYPE_INTERIOR, "cell itype 0")

    ext = cell("Arc_CELL_Ext", 0x01000932, grid=(0, 0))
    expect(ext.sub(b"DATA") == struct.pack("<I", CELL_HAS_WATER), "ext has water")
    expect(
        not (struct.unpack("<I", ext.sub(b"DATA") or bytes(4))[0] & CELL_NO_BIOME_LAYER),
        "pcm ext applies biome LMSW",
    )
    expect(ext.sub(b"XCLC") == CELL_XCLC.pack(x=0, y=0), "ext XCLC 0,0")
    expect(ext.sub(b"XCLL") is None, "ext has no XCLL")
    expect(not ext.sub(b"XCGD") and not ext.sub(b"XCIB"), "pcm ext no dirt layer")

    persist = cell("", 0x01000933, persistent=True)
    expect(persist.flags & FLAG_PERSISTENT, "world persist flag")
    px, py = struct.unpack("<ii", (persist.sub(b"XCLC") or bytes(8))[:8])
    expect(px == CELL_GRID_PERSISTENT and py == CELL_GRID_PERSISTENT, "world persist XCLC")

    marker = refr("Arc_REFR_Test", 0x01000934, base=0x00000034, pos=(1.0, 2.0, 3.0))
    expect(len(marker.sub(b"DATA") or b"") == 24, "refr DATA 24")
    expect(REFR_DATA.unpack(marker.sub(b"DATA") or b"")["z"] == 3.0, "refr z")
    expect(marker.sub(b"NAME") == struct.pack("<I", 0x34), "refr NAME")

    placed = phzd(
        "Arc_REFR_HazTest",
        0x01000935,
        base=0x010001FC,
        pos=(4.0, 5.0, 6.0),
        scale=16.0,
    )
    expect(placed.sig == "PHZD", "phzd sig")
    expect(placed.sub(b"XLCN") is None, "phzd has no XLCN")
    expect([s.tag for s in placed.subs] == [b"EDID", b"NAME", b"XSCL", b"DATA"], "phzd tags")
    expect(placed.flags & FLAG_PERSISTENT, "phzd persistent")

    door = refr(
        "Arc_REFR_Door",
        0x01000935,
        base=0x00000032,
        persistent=True,
        teleport=pack_xtel(0x01000934, pos=(10.0, 0.0, 0.0)),
    )
    expect(len(door.sub(b"XTEL") or b"") == 36, "xtel 36")
    expect(door.flags & FLAG_PERSISTENT, "door persistent")
    expect(len(pack_xesp(0x01000934, opposite=True)) == 8, "xesp 8")

    world = wrld("Arc_WRLD_Test", 0x01000936, full="Test World")
    expect(world.sub(b"DATA") == b"\x01", "wrld small")
    expect(world.sub(b"NAMA") == struct.pack("<f", 1.0), "wrld lod 1")
    expect(world.sub(b"XCLW") == _WRLD_XCLW, "wrld XCLW sentinel")
    expect(world.sub(b"CNAM") == struct.pack("<I", CLMT_DEFAULT), "wrld DefaultClimate")
    expect(WRLD_DNAM.unpack(world.sub(b"DNAM") or b"")["land_height"] == -25.0, "wrld land -25")

    from sfplugin import (  # noqa: PLC0415
        GRUP_HEADER_SIZE,
        GROUP_EXTERIOR_CELL_BLOCK,
        GROUP_INTERIOR_CELL_BLOCK,
        GROUP_WORLD_CHILDREN,
        pack_interiors,
        pack_world,
    )

    bundled = pack_world(world, persistent=persist, cells=[(ext, (), (marker,))])
    expect(bundled[:4] == b"WRLD", "pack_world starts WRLD")
    wrld_size = 24 + struct.unpack_from("<I", bundled, 4)[0]
    expect(bundled[wrld_size:wrld_size + 4] == b"GRUP", "pack_world children GRUP")
    expect(struct.unpack_from("<i", bundled, wrld_size + 12)[0] == GROUP_WORLD_CHILDREN, "world children type")
    expect(struct.unpack_from("<I", bundled, wrld_size + 8)[0] == world.form_id, "world children label")

    interiors = pack_interiors([(room, (), (marker,))])
    expect(interiors[:4] == b"GRUP", "pack_interiors GRUP")
    expect(struct.unpack_from("<i", interiors, 12)[0] == GROUP_INTERIOR_CELL_BLOCK, "interior block")
    expect(len(interiors) > GRUP_HEADER_SIZE, "interior tree nonempty")

    sneak = movt("Arc_MOVT_Test", 0x01000930, name="TestSneak", fwd_walk=1.0)
    expect(len(sneak.sub(b"SPED") or b"") == 252, "movt SPED 252")
    expect(MOVT_SPED.unpack(sneak.sub(b"SPED") or b"")["fwd_walk"] == 1.0, "movt fwd_walk")
    expect(sneak.sub(b"LNAM") == bytes.fromhex("cdcccc3d"), "movt LNAM 0.1")
    expect(sneak.sub(b"KNAM") == struct.pack("<f", 1.15), "movt KNAM 1.15")

    plant = flor("Arc_FLOR_Test", 0x01000931, full="Test Plant", ingredient=0x0100091A)
    expect(plant.sub(b"STOP") == b"", "flor STOP")
    expect(plant.sub(b"PFIG") == struct.pack("<I", 0x0100091A), "flor ingredient")
    expect(len(plant.sub(b"PFPC") or b"") == 4, "flor PFPC")

    blk = overlay_block(
        "Arc_SFBK_TestLanding",
        0x01000940,
        btd_path=r"Data\Terrain\Arc_TestLanding.btd",
    )
    expect(blk.sig == "SFBK", "sfbk sig")
    expect(blk.editor_id == "Arc_SFBK_TestLanding", "sfbk edid")
    expect(
        (blk.sub(b"ANAM") or b"").startswith(b"Data\\Terrain\\Arc_TestLanding.btd"),
        "sfbk unique ANAM",
    )
    expect(blk.sub(b"DNAM") == struct.pack("<II", 3, 3), "sfbk 3x3")
    lo, hi = struct.unpack("<ff", blk.sub(b"ENAM") or bytes(8))
    expect(lo == -500.0 and hi == 1000.0, "sfbk ENAM pcm range")
    expect((blk.sub(b"NAM1") or b"").startswith(b"OverlayBlock"), "sfbk kind")
    expect(b"BFCB" not in [s.tag for s in blk.subs], "sfbk no cloned editor meta")
    expect(blk.sub(b"NAM4") == bytes(8), "sfbk nam4 default zeros")
    fnam_s, nam4_s = overlay_ground_fields(landing_ground_spec("VeilNursery"))
    hs = struct.unpack("<9H", fnam_s)
    expect(hs[0] > hs[4], f"bowl corner FNAM {hs[0]} above center {hs[4]}")
    nlo, nhi = struct.unpack("<ff", nam4_s)
    expect(nlo < LANDING_PAD_Z, f"veil nam4 floor {nlo}")
    expect(nlo < nhi, f"nam4 sculpt range {nlo} {nhi}")
    veil_spec = landing_ground_spec("VeilNursery")
    expect(veil_spec.moat > 1.0, "veil moat")
    expect(veil_spec.water < veil_spec.z, "veil pad above water")
    expect(veil_spec.water > veil_spec.z - veil_spec.moat, "veil water in moat")
    expect(veil_spec.water_form == WATR_OVERLAY_SWAMP, "veil NAM2 mud brown")
    expect(veil_spec.water_mat == JNAM_OVERLAY_SWAMP, "veil NAM7 grime")
    expect(veil_spec.ambience == AMBS_OVERLAY_SWAMP, "veil WAMB wetlands")
    expect(veil_spec.music == MUSC_OVERLAY_SWAMP, "veil ZNAM forest")
    expect(veil_spec.climate == CLMT_OVERLAY_SWAMP, "veil CNAM Niira")
    expect(veil_spec.dirt == BIOM_EFSD_SWAMP, "veil XCGD brown dirt")
    expect(veil_spec.inherit_biome, "veil XCIB inherit")
    rail = landing_ground_spec("Railspan", BIOME_DEFAULT)
    expect(rail.moat == 0.0 and rail.water_form == 0, "rail dry pad")
    expect(rail.ambience == AMBS_OVERLAY_DESERT, "rail WAMB desert")
    expect(rail.music == MUSC_OVERLAY_DESERT, "rail ZNAM desert")
    expect(rail.climate == CLMT_OVERLAY_DESERT, "rail CNAM desert rocky")
    expect(rail.dirt == "", "rail no XCGD")
    expect(rail.inherit_biome, "rail XCIB inherit")
    ice = landing_ground_spec("Holowake")
    expect(ice.dirt == BIOM_EFSD_POLAR, "ice XCGD snow")
    ice = landing_ground_spec("Holowake")
    expect(ice.dirt == BIOM_EFSD_POLAR, "ice XCGD snow")
    peak = landing_ground_spec("Pyrezero")
    expect(peak.dirt == BIOM_EFSD_POLAR, "pyre XCGD snow")
    expect(peak.profile == GROUND_BOWL, "pyre methane bowl")
    expect(peak.water_form == WATR_OVERLAY_METHANE, "pyre methane solvent")
    expect(peak.water < peak.z, "pyre pad above methane")
    expect(peak.water > peak.z - peak.moat, "pyre methane in moat")
    expect(peak.palette[0] == LTEX_OVERLAY_POLAR[0], "pyre polar crust")
    expect(peak.motif == MOTIF_FISSURE, "pyre vent fissure")
    expect(peak.motion == MOTION_HEAVE, "pyre cryovolcano heave")
    expect(landing_ground_spec("Holowake").water_form == 0, "holo dry")
    expect(landing_ground_spec("VeilNursery").water_form == WATR_OVERLAY_SWAMP, "veil water stays")
    tide = landing_ground_spec("Fluxmere")
    expect(tide.dirt == "" and tide.inherit_biome, "ocean XCIB only")
    expect(abs(rail.water - LANDING_WATER_HEIGHT) < 1e-4, "rail water -200")
    wet_w = landing_wrld(
        "Arc_WRLD_WetLanding",
        0x01000950,
        water=WATR_OVERLAY_SWAMP,
        water_mat=JNAM_OVERLAY_SWAMP,
        water_height=3.2,
        music=MUSC_OVERLAY_SWAMP,
        ambience=AMBS_OVERLAY_SWAMP,
        climate=CLMT_OVERLAY_SWAMP,
    )
    expect(wet_w.sub(b"NAM2") == struct.pack("<I", WATR_OVERLAY_SWAMP), "wet landing NAM2")
    expect(
        (wet_w.sub(b"NAM7") or b"").startswith(b"materials/water/watercalmgrime"),
        "wet landing NAM7",
    )
    expect(wet_w.sub(b"ZNAM") == struct.pack("<I", MUSC_OVERLAY_SWAMP), "wet landing ZNAM")
    expect(wet_w.sub(b"WAMB") == struct.pack("<I", AMBS_OVERLAY_SWAMP), "wet landing WAMB")
    expect(wet_w.sub(b"CNAM") == struct.pack("<I", CLMT_OVERLAY_SWAMP), "wet landing CNAM")
    expect(
        abs(WRLD_DNAM.unpack(wet_w.sub(b"DNAM") or b"")["water_height"] - 3.2) < 1e-5,
        "wet landing DNAM water",
    )
    dry_w = landing_wrld("Arc_WRLD_DryLanding", 0x01000951)
    expect(not dry_w.sub(b"NAM2"), "pcm landing no NAM2")
    expect(not dry_w.sub(b"NAM7"), "pcm landing no NAM7")
    expect(not dry_w.sub(b"ZNAM") and not dry_w.sub(b"WAMB"), "pcm landing no ZNAM/WAMB")
    expect(not dry_w.sub(b"CNAM"), "pcm landing no CNAM")
    dirt_c = cell(
        "Arc_CELL_Dirt",
        0x01000952,
        grid=(0, 0),
        dirt_layer=BIOM_EFSD_SWAMP,
        inherit_biome=True,
    )
    expect(
        (dirt_c.sub(b"XCGD") or b"").startswith(BIOM_EFSD_SWAMP.encode()),
        "overlay ext XCGD",
    )
    expect(dirt_c.sub(b"XCIB") == b"\x01", "overlay ext XCIB")
    expect(
        not (struct.unpack("<I", dirt_c.sub(b"DATA") or bytes(4))[0] & CELL_NO_BIOME_LAYER),
        "overlay ext applies biome LMSW",
    )
    expect(
        abs(WRLD_DNAM.unpack(dry_w.sub(b"DNAM") or b"")["water_height"] - LANDING_WATER_HEIGHT)
        < 1e-4,
        "dry landing water -200",
    )
    expect(
        overlay_block(
            "Arc_SFBK_VeilFields",
            0x01000943,
            btd_path=r"Data\Terrain\Arc_VeilNurseryLanding.btd",
            fnam=fnam_s,
            nam4=nam4_s,
        ).sub(b"NAM4")
        == nam4_s,
        "sfbk nam4 from sculpt",
    )
    lo, hi = struct.unpack("<ff", overlay_block(
        "Arc_SFBK_EnamStay",
        0x01000944,
        btd_path=r"Data\Terrain\Arc_VeilNurseryLanding.btd",
        fnam=fnam_s,
        nam4=nam4_s,
    ).sub(b"ENAM") or bytes(8))
    expect(lo == -500.0 and hi == 1000.0, "sfbk ENAM stays pcm range")
    expect(landing_sfbk_edid("VeilNursery") == "Arc_SFBK_VeilNurseryLanding", "sfbk edid helper")
    expect(
        landing_btd_anam("VeilNursery") == r"Data\Terrain\Arc_VeilNurseryLanding.btd",
        "sfbk anam helper",
    )

    nids = iter(range(0x01000A00, 0x01000C00))
    persist, temp = landing_kit_refs("Test", lambda: next(nids))
    expect(len(persist) == 9, f"kit persist {len(persist)}")
    expect(len(temp) == 25, f"kit temp {len(temp)}")
    names = [r.editor_id for r in persist] + [r.editor_id for r in temp]
    expect(len(names) == len(set(names)), "kit unique names")
    expect(persist[0].editor_id == "Arc_REFR_TestShipMarker", "kit ship edid")
    expect(all("Overlay" not in n and "Packin" not in n for n in names), "kit no RE/packin")
    expect(2 + len(persist) + 9 + len(temp) == 45, "kit pack 45 per world")
    zone = next(r for r in temp if r.editor_id.endswith("LandingZone"))
    expect(len(zone.sub(b"XPRM") or b"") == 32, "zone XPRM 32")
    expect((zone.sub(b"XPRM") or b"")[-4:] == struct.pack("<I", XPRM_SPHERE), "zone sphere")
    mark = next(r for r in persist if r.editor_id.endswith("MapMarker"))
    expect((mark.sub(b"FULL") or b"").startswith(b"Test Landing"), "map unique FULL")
    expect(mark.sub(b"TNAM") == struct.pack("<H", MAP_TNAM_POI), "map TNAM POI")
    expect(b"XMRK" in [s.tag for s in mark.subs], "map XMRK")
    pat = next(r for r in persist if r.editor_id.endswith("Patrol01"))
    expect(struct.unpack("<f", pat.sub(b"XPRD") or bytes(4))[0] == 15.0, "patrol idle 15")
    expect(
        abs(REFR_DATA.unpack(persist[0].sub(b"DATA") or b"")["z"] - 4.29) < 1e-4,
        "kit ship vanilla z without spec",
    )
    coc0 = next(r for r in persist if r.editor_id.endswith("COC"))
    expect(abs(REFR_DATA.unpack(coc0.sub(b"DATA") or b"")["x"] - 4.58) < 0.02, "coc vanilla xy")
    veil_kit = landing_ground_spec("VeilNursery")
    nids_v = iter(range(0x01000D00, 0x01000F00))
    persist_v, temp_v = landing_kit_refs("VeilZ", lambda: next(nids_v), spec=veil_kit)
    ship_z = REFR_DATA.unpack(persist_v[0].sub(b"DATA") or b"")["z"]
    expect(abs(ship_z - LANDING_PAD_Z) < 0.05, f"kit ship on pad {ship_z}")
    xm = next(r for r in persist_v if r.editor_id.endswith("XMarker"))
    expect(abs(REFR_DATA.unpack(xm.sub(b"DATA") or b"")["z"] - 21.4) < 1e-4, "xmarker stays high")
    coc = next(r for r in persist_v if r.editor_id.endswith("COC"))
    cd = REFR_DATA.unpack(coc.sub(b"DATA") or b"")
    expect(abs(cd["x"] - LANDING_KIT_PAD_XY["COC"][0]) < 1e-4, "coc on pad x")
    expect(abs(cd["z"] - LANDING_PAD_Z) < 0.05, f"coc pad z {cd['z']}")
    shrub = next(r for r in temp_v if r.editor_id.endswith("Shrub01"))
    sd = REFR_DATA.unpack(shrub.sub(b"DATA") or b"")
    gz = overlay_ground_z(veil_kit, sd["x"], sd["y"])
    expect(gz is not None, "shrub sculpt")
    want_z = max(gz, veil_kit.water + LANDING_KIT_WATER_LIP)
    expect(abs(sd["z"] - want_z) < 1e-4, f"shrub z {sd['z']} want {want_z}")
    expect(sd["z"] >= veil_kit.water, "shrub not submerged")
    expect(abs(sd["z"] - 4.64) > 0.2, "shrub left vanilla z")
    expect(landing_btd_donor("VeilNursery") in LANDING_BTD_DONORS, "btd donor pcm")
    expect(len(set(LANDING_BTD_DONORS)) == 4, "four pcm btd donors")
    donor_btd = Path(__file__).resolve().parent / "_donor_pcmshiplanding01.btd"
    if donor_btd.is_file():
        raw = donor_btd.read_bytes()
        zmin, zmax = struct.unpack_from("<ff", raw, 8)
        pad_h = encode_overlay_height(4.5, zmin, zmax)
        expect(pad_h == 22042, f"encode 4.5 -> {pad_h}")
        expect(abs(decode_overlay_height(pad_h, zmin, zmax) - 4.5) < 0.03, "decode 4.5")
        expect(landing_ground_profile("VeilNursery") == GROUND_BOWL, "veil bowl")
        expect(landing_ground_profile("Pyrezero") == GROUND_BOWL, "pyre bowl")
        expect(landing_ground_profile("Clockwork") == GROUND_TERRACE, "clock terrace")
        expect(landing_ground_profile("Railspan", BIOME_DEFAULT) == GROUND_PAD, "rail pad")
        veil = landing_ground_spec("VeilNursery")
        expect(veil.palette[0] == LTEX_OVERLAY_SWAMP[0], "veil swamp ltex")
        expect(veil.lip == 2.8, "veil lip")
        expect(landing_ground_spec("Sandsea").motif == MOTIF_DUNES, "sandsea dunes")
        expect(landing_ground_spec("Sandsea").motion == MOTION_DUNES, "sandsea dune motion")
        expect(landing_ground_spec("Railspan", BIOME_DEFAULT).motif == MOTIF_RAILS, "rail rails")
        expect(landing_ground_spec("Railspan", BIOME_DEFAULT).motion == MOTION_RAILS, "rail motion")
        expect(landing_ground_spec("VeilNursery").motif == MOTIF_RIPPLE, "veil ripple motif")
        expect(landing_ground_spec("VeilNursery").motion == MOTION_HEAVE, "veil heave")
        expect(landing_ground_spec("Fluxmere").motif == MOTIF_RIPPLE, "flux ripple")
        expect(landing_ground_spec("Skyneedle").motif == MOTIF_NEEDLES, "sky needles")
        rail_grid = _sculpt_overlay_meters(landing_ground_spec("Railspan", BIOME_DEFAULT))
        expect(rail_grid is not None, "rail sculpt")
        rcx, rcy = LANDING_PAD_SAMPLE
        expect(abs(rail_grid[rcy][rcx] - LANDING_PAD_Z) < 0.05, "rail pad stays 4.5")
        far = [
            abs(rail_grid[y][x] - LANDING_PAD_Z)
            for y in range(0, OVERLAY_BTD_RES, 17)
            for x in range(0, OVERLAY_BTD_RES, 17)
        ]
        expect(max(far) > 0.4, "rail motif displaces off-pad")
        expect(landing_ground_spec("Pyrezero").palette[0] == LTEX_OVERLAY_POLAR[0], "pyre polar ltex")
        expect(overlay_mat_from_layers(MAT_TALUS) == 0xE00, "talus 0xE00")
        expect(overlay_mat_from_layers(MAT_TALUS, MAT_SOLID) == 0x7E00, "talus+solid 0x7E00")
        expect(decode_overlay_mat(0xFC0) == (0, 0, 7, 7, 0), "fc0 flat-in+talus")
        expect(encode_overlay_mat(decode_overlay_mat(0x71C0)) == 0x71C0, "mat round-trip")
        expect(overlay_mat_from_layers(MAT_TALUS, MAT_SOLID) & 0x8000 == 0, "bit15 clear")
        expect(landing_ground_spec("VeilNursery").rim_layer == MAT_FLOW, "veil rim flow")
        fnam = overlay_fnam_for_ground(GROUND_PAD, z=4.5, zmin=zmin, zmax=zmax)
        expect(fnam == struct.pack("<9H", *([pad_h] * 9)), "fnam pad plane")
        flat = flatten_overlay_btd(raw, z=4.5)
        expect(flat[:4] == b"BTDB", "flat btd magic")
        prefix, tiles, _tr = _overlay_btd_blocks(flat[_overlay_btd_head_len(flat) :])
        expect(len(tiles) == 15, f"flat tile count {len(tiles)}")
        lod0 = set(_overlay_tile_heights(tiles[OVERLAY_BTD_LOD0]))
        expect(lod0 == {pad_h}, f"lod0 pad {lod0}")
        mip0 = _overlay_tile_heights(tiles[0])
        expect(0 in mip0, "lod mip keeps holes")
        expect(set(v for v in mip0 if v) == {pad_h}, "lod mip occupied pad")
        lo, hi = struct.unpack_from("<ff", prefix, 0)
        expect(lo == 4.5 and hi == 4.5, "flat cell minmax 4.5")
        expect(len(prefix) >= OVERLAY_BTD_ZLIB_TABLE_OFF + OVERLAY_BTD_OFFSET_BYTES, "prefix lod4")
        lod4_h = struct.unpack_from(
            f"<{OVERLAY_BTD_LOD4_SAMPLES}H", prefix, OVERLAY_BTD_LOD4_OFF
        )
        expect(set(lod4_h) == {pad_h}, f"lod4 pad {set(lod4_h)}")
        lod4_m = struct.unpack_from(
            f"<{OVERLAY_BTD_LOD4_SAMPLES}H",
            prefix,
            OVERLAY_BTD_LOD4_OFF + OVERLAY_BTD_LOD4_SAMPLES * 2,
        )
        expect(0 not in lod4_m, "lod4 mats occupied")
        off0, sz0 = struct.unpack_from("<II", prefix, len(prefix) - OVERLAY_BTD_OFFSET_BYTES)
        expect(off0 == 0 and sz0 > 0, "offset table rewritten")
        bowl = apply_overlay_ground(raw, profile=GROUND_BOWL, z=4.5)
        _bp, bt, _ = _overlay_btd_blocks(bowl[_overlay_btd_head_len(bowl) :])
        grid = _overlay_grid_from_lod0(bt)
        cx, cy = LANDING_PAD_SAMPLE
        z_pad = decode_overlay_height(grid[cy][cx], zmin, zmax)
        z_rim = decode_overlay_height(grid[cy][min(OVERLAY_BTD_RES - 1, cx + 70)], zmin, zmax)
        expect(abs(z_pad - 4.5) < 0.05, f"bowl pad {z_pad}")
        expect(z_rim > z_pad + 1.0, f"bowl rim {z_rim}")
        painted = apply_overlay_ground(raw, spec=veil)
        expect(overlay_btd_ltex(painted)[:6] == LTEX_OVERLAY_SWAMP, "veil header ltex")
        _pp, pt, _ = _overlay_btd_blocks(painted[_overlay_btd_head_len(painted) :])
        pgrid = _overlay_grid_from_lod0(pt)
        z_veil_pad = decode_overlay_height(pgrid[cy][cx], zmin, zmax)
        nadir_x = min(OVERLAY_BTD_RES - 1, cx + int(round(veil.pad_r + 0.38 * veil.rim_extra)))
        z_veil_moat = decode_overlay_height(pgrid[cy][nadir_x], zmin, zmax)
        expect(abs(z_veil_pad - 4.5) < 0.05, f"veil pad {z_veil_pad}")
        expect(z_veil_moat < veil.water, f"veil moat {z_veil_moat} under {veil.water}")
        expect(z_veil_pad > veil.water, "veil pad dry")
        pmats = _overlay_mats_from_lod0(pt)
        pad_m = pmats[cy][cx]
        expect(pad_m == overlay_mat_from_layers(MAT_TALUS, MAT_SOLID), f"veil pad {pad_m:#x}")
        for dy in range(-8, 9):
            for dx in range(-8, 9):
                if math.hypot(dx, dy) > 8:
                    continue
                expect(pmats[cy + dy][cx + dx] == pad_m, "pad disk one encoding")
        rim_m = pmats[cy][min(OVERLAY_BTD_RES - 1, cx + 80)]
        expect(rim_m == overlay_mat_from_layers(MAT_FLOW), f"veil rim {rim_m:#x}")
        expect(rim_m != pad_m, f"pad/rim encodings {pad_m} {rim_m}")
        mip_m = _overlay_tile_mats(pt[0])
        expect(0 in mip_m, "mat mip keeps occupancy holes")
    ship = next(r for r in persist if r.editor_id.endswith("ShipMarker"))
    expect(ship.sub(b"XLRT") == struct.pack("<I", LCRT_SHIP_LANDING), "ship XLRT REShipLanding01")
    expect(landing_cell_edid("VeilNursery", persistent=True) == "Arc_CELL_VeilNurseryLandingPersist", "persist cell edid")
    expect(landing_cell_edid("VeilNursery", (0, 0)) == "Arc_CELL_VeilNurseryLandingExt", "ext 0,0 edid")
    expect(landing_cell_edid("VeilNursery", (-1, 1)) == "Arc_CELL_VeilNurseryLanding_n1_1", "neighbor cell edid")

    tree = surface_tree(
        "Arc_SFTR_TestLanding",
        0x01000941,
        nam1="Test Landing\\ArcaneConduit\\",
        layers=[(b"\x00" * 8, b"\x01" * 4), (b"\x02" * 8, b"\x03" * 4)],
        edge=2,
    )
    expect(tree.sig == "SFTR", "sftr sig")
    expect(tree.editor_id == "Arc_SFTR_TestLanding", "sftr edid")
    expect(tree.flags & FLAG_COMPRESSED, "sftr compressed flag")
    expect(b"BFCB" not in [s.tag for s in tree.subs], "sftr no cloned editor meta")
    expect(tree.sub(b"CNAM") == struct.pack("<I", SFTR_CNAM_PLANET), "sftr CNAM planet")
    expect(tree.sub(b"DNAM") == struct.pack("<I", 2), "sftr DNAM edge")
    expect(
        (tree.sub(b"NAM1") or b"").startswith(b"Test Landing\\ArcaneConduit\\"),
        "sftr unique NAM1",
    )
    fnams = [s.data for s in tree.subs if s.tag == b"FNAM"]
    gnams = [s.data for s in tree.subs if s.tag == b"GNAM"]
    expect(len(fnams) == 2 and len(gnams) == 2, "sftr two FNAM/GNAM pairs")
    expect(landing_sftr_edid("VeilNursery") == "Arc_SFTR_VeilNurseryLanding", "sftr edid helper")
    expect(
        landing_sftr_nam1("Veil Nursery") == "Veil Nursery\\ArcaneConduit\\",
        "sftr nam1 helper",
    )
    expect(landing_sftr_donor("VeilNursery") in SFTR_LANDING_DONORS, "sftr donor pcm")
    expect(len(set(SFTR_LANDING_DONORS)) == 4, "four sftr donors")

    objt = bytes(4) + bytes([1]) + _beth_pstr("PlanetData")
    lst = (
        struct.pack("<II", 59, 1)
        + _beth_pstr(r"E:\BuildAgent\x.hda")
        + _beth_pstr("Sop/Genesis_Planet_Final_Output")
        + b"PRESET"
    )
    empty = b"\x01\xff\xff\xff\x00\x00\x00\x00"
    donor_pccc = pack_beth(
        4, 3, [(b"OBJT", objt), (b"LIST", lst), (b"LIST", empty)]
    )
    same = rewrite_houdini_pccc(
        donor_pccc,
        component_idx="PlanetData",
        hda_path=r"E:\BuildAgent\x.hda",
        asset_name="Sop/Genesis_Planet_Final_Output",
    )
    expect(same == donor_pccc, "pccc name round-trip")
    named = rewrite_houdini_pccc(
        donor_pccc,
        component_idx=landing_pccc_idx("Test"),
        hda_path=landing_hda_path("Test"),
        asset_name=landing_hda_asset("Test"),
    )
    info = parse_houdini_pccc(named)
    expect(info["component_idx"] == "Arc_TestPlanetData", "pccc unique idx")
    expect(info["hda_path"] == r"Data\Houdini\Arc_TestLanding.hda", "pccc unique hda")
    expect(info["asset_name"] == "Sop/Arc_TestLanding", "pccc unique asset")
    expect(b"PRESET" in named, "pccc keeps donor preset")
    expect(b"Genesis_Planet_Final_Output" not in named, "pccc drops vanilla asset")

    psi = (
        f"{HOUDINI_PRESET_MAGIC}\nversion 2.0a\nopvalues\n{{\n"
        "planet_name\t[ 0\tlocks=0 ]\t(\t\"Linnaeus IV-b\"\t)\n"
        "biomecount\t[ 0\tlocks=0 ]\t(\t7\t)\n"
        "terrain_name\t[ 0\tlocks=0 ]\t(\trock_01\t)\n"
        "terrain_name_secondary\t[ 0\tlocks=0 ]\t(\trock_04\t)\n"
        "terrain_name_surface_A\t[ 0\tlocks=0 ]\t(\trock_02\t)\n"
        "terrain_name_surface_B\t[ 0\tlocks=0 ]\t(\trock_05\t)\n"
        "preset_gp_ocean\t[ 0\tlocks=0 ]\t(\tdefault\t)\n"
        "preset_gp_surface\t[ 0\tlocks=0 ]\t(\tocean_default\t)\n"
        "has_ocean\t[ 0\tlocks=0 ]\t(\t\"on\"\t)\n"
        "ocean_multiparm_index\t[ 0\tlocks=0 ]\t(\t2\t)\n"
        "ocean_order_index\t[ 0\tlocks=0 ]\t(\t6\t)\n"
        "sea_level\t[ 0\tlocks=0 ]\t(\t0.45000000000000001\t)\n"
        "coast_depth\t[ 0\tlocks=0 ]\t(\t0.029999999999999999\t)\n"
        "coast_depth2\t[ 0\tlocks=0 ]\t(\t0.001\t)\n"
        "sea_preerosion_blend\t[ 0\tlocks=0 ]\t(\t0.02\t)\n"
        "ocean_landmass_add\t[ 0\tlocks=0 ]\t(\t0.20000000000000001\t)\n"
        "height_smooth\t[ 0\tlocks=0 ]\t(\t0.0050000000000000001\t)\n"
        "coast_color\t[ 0\tlocks=0 ]\t(\t"
        "0.60900002717971802\t0.56466484069824219\t"
        "0.44274303317070007\t0.40000000000000002\t)\n"
        "terrain_erosion_type\t[ 0\tlocks=0 ]\t(\tthermal\t)\n"
        "terrain_erosion_type_secondary\t[ 0\tlocks=0 ]\t(\tmixed\t)\n"
        "global_color_hue_shift\t[ 0\tlocks=0 ]\t(\t0\t)\n"
        "global_color_saturation_shift\t[ 0\tlocks=0 ]\t(\t0\t)\n"
        "global_color_value_shift\t[ 0\tlocks=0 ]\t(\t0\t)\n"
        "resolution\t[ 0\tlocks=0 ]\t(\t2048\t)\n"
        "terrain_mask_intensity_secondary\t[ 0\tlocks=0 ]\t(\t0.59999999999999998\t)\n"
        "terrain_normal_intensity\t[ 0\tlocks=0 ]\t(\t0.5\t)\n"
        "terrain_normal_intensity_secondary\t[ 0\tlocks=0 ]\t(\t0.59999999999999998\t)\n"
        "surface_mask_A_auto_pick_texture\t[ 0\tlocks=0 ]\t(\t\"on\"\t)\n"
        "surface_mask_A_color_hue_shift\t[ 0\tlocks=0 ]\t(\t0\t)\n"
        "surface_mask_A_texture_pick\t[ 0\tlocks=0 ]\t(\tblank_white\t)\n"
        "surface_mask_A_tiling\t[ 0\tlocks=0 ]\t(\t6\t)\n"
        "surface_mask_single_biome_color_A\t[ 0\tlocks=0 ]\t(\tdark\t)\n"
        "surface_mask_single_biome_mask_A\t[ 0\tlocks=0 ]\t(\tlower\t)\n"
        "terrain_secondary_color\t[ 0\tlocks=0 ]\t(\tlight\t)\n"
        "terrain_secondary_color_hue_shift\t[ 0\tlocks=0 ]\t(\t-0.20000000000000001\t)\n"
        "terrain_secondary_color_saturation_shift\t[ 0\tlocks=0 ]\t(\t0.10000000000000001\t)\n"
        "terrain_secondary_color_value_shift\t[ 0\tlocks=0 ]\t(\t-0.20000000000000001\t)\n"
        "terrain_secondary_mask\t[ 0\tlocks=0 ]\t(\tlower\t)\n"
        "terrain_secondary_mask_contrast\t[ 0\tlocks=0 ]\t(\t0\t)\n"
        "terrain_secondary_mask_position\t[ 0\tlocks=0 ]\t(\t0.5\t)\n"
        "terrain_secondary_use_color\t[ 0\tlocks=0 ]\t(\t\"off\"\t)\n"
        "terrain_secondary_use_mask\t[ 0\tlocks=0 ]\t(\t\"off\"\t)\n"
        "}\n"
    )
    psi_lst = (
        struct.pack("<II", 59, 1)
        + _beth_pstr(r"E:\BuildAgent\x.hda")
        + _beth_pstr("Sop/Genesis_Planet_Final_Output")
        + _beth_pstr(psi)
    )
    psi_pccc = pack_beth(4, 3, [(b"OBJT", objt), (b"LIST", psi_lst), (b"LIST", empty)])
    veil_fields = landing_houdini_preset(
        "swamp", planet_name="Veil Nursery", biome_count=3, stem="VeilNursery"
    )
    expect(veil_fields["terrain_name"] == HOUDINI_ROCK_SWAMP[0], "swamp houdini rock")
    expect(veil_fields["preset_gp_ocean"] == "default", "swamp ocean default")
    expect(veil_fields["has_ocean"] == '"on"', "swamp has_ocean on")
    expect(veil_fields["ocean_order_index"] == "2", "swamp ocean order biomecount-1")
    expect(veil_fields["ocean_multiparm_index"] == "1", "swamp ocean multiparm 1")
    expect(veil_fields["sea_level"] == "0.32", "veil extreme sea_level")
    expect(veil_fields["terrain_erosion_type"] == "mixed", "veil mixed erosion")
    expect(veil_fields["terrain_normal_intensity"] == "0.85", "veil strong normals")
    swamp_default = landing_houdini_preset("swamp", planet_name="Bog", biome_count=3)
    expect(swamp_default["sea_level"] == HOUDINI_SEA_SWAMP, "swamp sea Linnaeus")
    dry = landing_houdini_preset("desert", planet_name="Sandsea", biome_count=1)
    expect(dry["preset_gp_ocean"] == "None", "desert ocean None")
    expect(dry["preset_gp_surface"] == "rock_default", "desert surface rock")
    expect(dry["has_ocean"] == '"off"', "desert has_ocean off")
    expect(dry["sea_level"] == HOUDINI_SEA_DRY, "desert sea 0.5")
    expect(dry["terrain_name"] == HOUDINI_ROCK_DESERT[0], "desert houdini rock")
    polar = landing_houdini_preset("polar", planet_name="Holowake", biome_count=1)
    expect(polar["terrain_name"] == HOUDINI_ROCK_POLAR[0], "polar ice_03")
    expect(polar["preset_gp_surface"] == "ice_colorful", "polar ice_colorful")
    expect(polar["terrain_erosion_type"] == "mixed", "polar mixed erosion")
    expect(polar["resolution"] == "512", "polar res 512")
    expect(polar["terrain_secondary_use_color"] == '"on"', "polar secondary color on")
    expect(polar["preset_gp_biome1"] == HOUDINI_BIOME_FROZEN, "polar Frozen_default folder")
    expect("preset_gp_biome1" not in veil_fields, "swamp compact has no biome folder")
    expect(landing_houdini_donor("polar") == PNDT_HOUDINI_DONOR_POLAR, "polar Bohr donor")
    expect(landing_houdini_donor("swamp") == PNDT_HOUDINI_DONOR_EDID, "swamp Linnaeus donor")
    expect(dry["surface_mask_A_tiling"] == "8", "desert rock tiling 8")
    expect(dry["terrain_mask_intensity_secondary"] == "0.69999999999999996", "desert mask 0.7")
    expect(veil_fields["surface_mask_A_tiling"] == "6", "swamp ocean tiling 6")
    tide = landing_houdini_preset("ocean", planet_name="Fluxmere", biome_count=1)
    expect(tide["sea_level"] == HOUDINI_SEA_OCEAN, "ocean sea Jemison")
    expect(tide["ocean_multiparm_index"] == "0", "one-biome ocean multiparm 0")
    expect(" " not in _houdini_preset_encode(HOUDINI_OCEAN_DRY["coast_color"]), "coast_color unquoted")
    cooked = rewrite_houdini_pccc(
        psi_pccc,
        component_idx=landing_pccc_idx("VeilNursery"),
        hda_path=landing_hda_path("VeilNursery"),
        asset_name=landing_hda_asset("VeilNursery"),
        preset=veil_fields,
    )
    cooked_info = parse_houdini_pccc(cooked)
    expect(cooked_info["planet_name"] == '"Veil Nursery"', "pccc quotes spaced name")
    expect(cooked_info["biomecount"] == "3", "pccc biomecount 3")
    expect(cooked_info["terrain_name"] == HOUDINI_ROCK_SWAMP[0], "pccc swamp rock")
    expect(cooked_info["preset_gp_surface"] == "ocean_default", "pccc swamp surface")
    expect(cooked_info["preset"]["has_ocean"] == '"on"', "pccc swamp has_ocean")
    expect(cooked_info["preset"]["ocean_order_index"] == "2", "pccc swamp order 2")
    expect(b"Linnaeus IV-b" not in cooked, "pccc drops donor planet_name")
    try:
        patch_houdini_preset(psi, {"no_such_parm": "x"})
        expect(False, "missing houdini parm should raise")
    except ValueError as err:
        expect("missing" in str(err), "missing houdini parm error")

    return fails
