"""Build ArcaneConduit.esm — the Arcane Conduit vertical slice.

Feature scope (one complete feature, fully functional):

  * Arcane Essence   -- a custom actor value plus a craftable charge item that
                        the Conduit consumes. The engine's own ammo gating means
                        casting stops at zero without needing any DLL hook.
  * Arcane Conduit   -- a craftable two-handed spell cannon cloned from the
                        Big Bang particle weapon, inheriting its mod attach
                        points for spell-hardware sockets. WEAP/OMOD stay
                        clones because APPR/OBTS/PTT2 have no factory.
  * Fireburst        -- one working spell: a particle bolt with its own
                        explosion, damage and radius.

Identity records (KYWD, AVIF, SPEL, COBJ, QUST) are authored from named
fields in sfform.py. MGEF/HAZD/EXPL/PROJ are factories with donor DATA/
DNAM/ENAM/PROD plus PTCL overlay -- not whole-record clones. EFSH, WEAP,
OMOD, and the DEST construct ACTI stay clones (no shader/attach factory).

    python build.py [--out-dir DIR]   # factory remake into the staging folder
    python build.py --dry-run

Data/ArcaneConduit.esm is the Creation Kit-maintained plugin. It gets in-place
appends (edit_plugin.py, inject_*.py), never this factory output: build.py
writes only to the staging folder (sfpaths.STAGE) and refuses to target Data.
Companion content (EchoIntercept, ShipWeaponPowers, bombs) ships as separate
small-master ESMs from XEditAssist/tools and is not merged here.

Record header/size arithmetic lives in sfplugin.py, which is grounded in
CreationKit.exe (TESFile) and TES4 of Starfield.esm / ShatteredSpace.esm:
24-byte headers, formVersion 582, MAST with no DATA, INCC present.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from conduit_omod_ids import omod_edid  # noqa: E402
from index import load_index, read_record  # noqa: E402
from sfplugin import (  # noqa: E402
    Record,
    Sub,
    build_group,
    build_tes4,
    encode_subs,
    encode_written,
    local_form_id,
    pack_interiors,
    validate_ck_load_safety,
    validate_plugin,
)
from sfform import (  # noqa: E402
    KYWD_ATTACH_POINT,
    KYWD_MOD_ASSOCIATION,
    KYWD_NONE,
    _kwda,
    avif,
    cobj,
    expl,
    gwed,
    hazd,
    kywd,
    mgef,
    proj,
    quest,
    refr,
)
from chaos_anchorage import emit as emit_anchorage  # noqa: E402
from chaos_anchorage import emit_landings as emit_anchorage_landings  # noqa: E402
from chaos_anchorage import emit_source as emit_anchorage_source  # noqa: E402
from myconidra import emit as emit_myconidra  # noqa: E402
from hydromeycel import TOXIN_TEMPLATES  # noqa: E402
from hydromeycel import emit as emit_hydromeycel  # noqa: E402
from ironshell import emit as emit_ironshell  # noqa: E402
from ratswarm import emit as emit_ratswarm  # noqa: E402
from sporeflier import emit as emit_sporeflier  # noqa: E402
from mycohydra import emit as emit_mycohydra  # noqa: E402
from burrowback import emit as emit_burrowback  # noqa: E402
from fogwisp import emit as emit_fogwisp  # noqa: E402
from bonegarden import emit as emit_bonegarden  # noqa: E402
from infinite_rift import emit as emit_infinite_rift  # noqa: E402
from magitech_melee import emit as emit_magitech_melee  # noqa: E402
from dyn_pool import emit as emit_dyn_pool  # noqa: E402
from spell_design import (  # noqa: E402
    catalog_templates,
    emit_records,
    load_catalog,
    stage_ini_block,
    validate as validate_catalog,
)

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
MASTER = DATA / "Starfield.esm"
PLUGIN_NAME = "ArcaneConduit.esm"

AUTHOR = "MadScience"
DESCRIPTION = "Arcane Conduit - a craftable magic-casting device powered by refillable Arcane Essence"

# One master (Starfield.esm). Medium Master (FD): 16-bit object IDs, start at
# 0x001 so catalog + merged companions fit (Small/FE 0xFFF overflowed at ~0x1047).
# Venworks-Core is small/FE and DSE is medium/FD overlay — neither can be a
# TES4 master of this plugin. Infinite Rift requires them in load order and
# resolves DSE forms by EditorID at runtime.
MASTERS = ["Starfield.esm"]
FIRST_LOCAL = local_form_id(len(MASTERS), 0x001, medium=True)

# ---------------------------------------------------------------------------
# Template records in Starfield.esm
# ---------------------------------------------------------------------------

T_WEAP = "BigBang"                              # 0026D963 two-handed particle cannon
T_AMMO = "AmmoParticleFuseLight"                # 002B558A
T_PROJ = "ParticleProjectilePistol"             # 000C4927
T_EXPL = "ParticleFuseLightExplosion"           # 002783C6
T_SHIP_SOLAR = "SMC_Weapon_StarbornWeapon_SolarFlareBeam01_lvl16"  # 0004B3C4
T_OMOD_RECEIVER = "mod_BigBang_Receiver_SemiAuto_Standard"  # 000965D9
T_OMOD_BARREL = "mod_BigBang_Barrel_Standard"               # 0004458A
T_OMOD_BARREL_EXTENDED = "mod_BigBang_Barrel_Extended"      # 000965DA
T_OMOD_GRIP = "mod_Bigbang_Grip_StandardStock"              # 00044585
T_OMOD_MAG = "mod_Bigbang_Mag_Standard"                     # 00044587
T_OMOD_INTERNAL = "mod_Bigbang_Internal_None"               # 00044589

# Loose-file path relative to Data\Meshes. Only written onto the WEAP/OMOD
# when the kitbashed NIF has actually been installed.
CONDUIT_MESH = "ArcaneConduit\\weap_conduit.nif"
CONDUIT_MESH_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit.nif"
CONDUIT_BARREL = "ArcaneConduit\\weap_conduit_barrel.nif"
CONDUIT_BARREL_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_barrel.nif"
CONDUIT_GRIP = "ArcaneConduit\\weap_conduit_grip.nif"
CONDUIT_GRIP_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_grip.nif"
CONDUIT_CELL = "ArcaneConduit\\weap_conduit_cell.nif"
CONDUIT_CELL_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_cell.nif"
CONDUIT_MAG = "ArcaneConduit\\weap_conduit_mag.nif"
CONDUIT_MAG_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_mag.nif"
CONDUIT_WEAVE = "ArcaneConduit\\weap_conduit_weave.nif"
CONDUIT_WEAVE_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_weave.nif"
CONDUIT_RODS = "ArcaneConduit\\weap_conduit_rods.nif"
CONDUIT_RODS_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_rods.nif"
CONDUIT_FOCUS = "ArcaneConduit\\weap_conduit_focus.nif"
CONDUIT_FOCUS_FILE = DATA / "Meshes" / "ArcaneConduit" / "weap_conduit_focus.nif"
PARTS_CATALOG = Path(__file__).resolve().parent / "conduit_parts.json"


def _load_parts_catalog() -> dict:
    if not PARTS_CATALOG.is_file():
        return {}
    return json.loads(PARTS_CATALOG.read_text(encoding="utf-8"))


def _variant_mesh(slot: str, item: dict, fallback_rel: str, fallback_file: Path) -> tuple[str, Path]:
    """Prefer a per-variant NIF when present; else share the slot's base mesh."""
    explicit = item.get("mesh")
    if explicit:
        rel = str(explicit).replace("/", "\\")
        path = DATA / "Meshes" / rel.replace("\\", "/")
        if path.is_file():
            return rel, path
    named = DATA / "Meshes" / "ArcaneConduit" / f"weap_conduit_{slot}_{item['id']}.nif"
    if named.is_file():
        return f"ArcaneConduit\\{named.name}", named
    return fallback_rel, fallback_file
FLYTRAP_MAW_MESH = "ArcaneConduit\\fx_flytrap_maw.nif"
FLYTRAP_MAW_FILE = DATA / "Meshes" / "ArcaneConduit" / "fx_flytrap_maw.nif"

# HAZD MODL wiring. Only written when the NIF is on disk so a catalog compile
# before the overnight GPU batch still produces a valid plugin.
HAZD_MESH = {
    "Arc_Hazd_Well": "fx_well.nif",
    "Arc_Hazd_Sink": "fx_grav.nif",
    "Arc_Hazd_Swirl": "fx_shear.nif",
    "Arc_Hazd_Motes": "fx_synth.nif",
    "Arc_Hazd_Flame": "fx_ember.nif",
    "Arc_Hazd_Warp": "fx_void.nif",
    "Arc_Hazd_Flail": "fx_bind.nif",
    "Arc_Hazd_Flytrap": "fx_flytrap_maw.nif",
    "Arc_Hazd_PortalRift": "fx_portal_rift.nif",
    "Arc_Hazd_PortalVoid": "fx_portal_void.nif",
    "Arc_Hazd_PortalTemporal": "fx_portal_temporal.nif",
    "Arc_Hazd_PortalPlasma": "fx_portal_plasma.nif",
    "Arc_Hazd_PortalNanite": "fx_portal_nanite.nif",
    "Arc_Hazd_HorrorMaw": "fx_horror_maw.nif",
    "Arc_Hazd_HorrorTendril": "fx_horror_tendril.nif",
    "Arc_Hazd_HorrorEye": "fx_horror_eye.nif",
    "Arc_Hazd_HorrorMass": "fx_horror_mass.nif",
    "Arc_Hazd_HorrorWeave": "fx_horror_weave.nif",
    "Arc_Hazd_HorrorWraith": "fx_horror_wraith.nif",
    "Arc_Hazd_HorrorSeed": "fx_horror_seed.nif",
    "Arc_Hazd_HorrorFlesh": "fx_horror_flesh.nif",
    "Arc_Hazd_HorrorRift": "fx_horror_rift.nif",
    "Arc_Hazd_HorrorParasite": "fx_horror_parasite.nif",
    "Arc_Hazd_AngelSeraph": "fx_angel_seraph.nif",
    "Arc_Hazd_AngelCherub": "fx_angel_cherub.nif",
    "Arc_Hazd_AngelOphanim": "fx_angel_ophanim.nif",
    "Arc_Hazd_LightningOrb": "fx_lightning_orb.nif",
    "Arc_Hazd_Meteorite": "fx_meteorite.nif",
    "Arc_Hazd_ColdSpiral": "fx_cold_spiral.nif",
    "Arc_Hazd_DimRift": "fx_dim_rift.nif",
    "Arc_Hazd_Mine": "fx_mine.nif",
    "Arc_Hazd_Turret": "fx_turret.nif",
    "Arc_Hazd_RepairSphere": "fx_repair_sphere.nif",
    "Arc_Hazd_Sphere": "fx_sphere.nif",
    "Arc_Hazd_Ally": "fx_ally.nif",
    "Arc_Hazd_Brood": "fx_brood.nif",
    "Arc_Hazd_LivingBolt": "proj_living_bolt.nif",
    "Arc_Hazd_RepairCorrupt": "fx_repair_corrupt.nif",
    "Arc_Hazd_RepairDrone": "fx_repair_drone.nif",
    "Arc_Hazd_Neutrino": "fx_neutrino.nif",
    "Arc_Hazd_Chromatic": "fx_chromatic.nif",
    "Arc_Hazd_PsiWave": "fx_psi.nif",
    "Arc_Hazd_MicroSingularity": "fx_singularity.nif",
    "Arc_Hazd_BioSpore": "fx_spore.nif",
    "Arc_Hazd_EntropyCrystal": "fx_entropy_crystal.nif",
    "Arc_Hazd_FusionEmber": "fx_fusion.nif",
    "Arc_Hazd_PhaseMist": "fx_phase_mist.nif",
    "Arc_Hazd_IonLance": "fx_ion_lance.nif",
    "Arc_Hazd_FerroShard": "fx_ferro.nif",
    "Arc_Hazd_ExoticCapsule": "fx_exotic_capsule.nif",
    "Arc_Hazd_TemporalEcho": "fx_temporal_echo.nif",
    "Arc_Hazd_Shardball": "fx_shardball.nif",
    "Arc_Hazd_VineOrb": "fx_vineorb.nif",
    "Arc_Hazd_BurgeoningGrowth": "fx_burgeoninggrowth.nif",
    "Arc_Hazd_HostOfChains": "fx_hostofchains.nif",
    "Arc_Hazd_DragonBreath": "fx_dragonbreath.nif",
    "Arc_Hazd_FlameLance": "fx_flamelance.nif",
    "Arc_Hazd_MagmaOrb": "fx_magmaorb.nif",
    # --- ELIN_HAZD_MESH_BEGIN ---
    "Arc_Hazd_ElinAnchorHarvestSluice": "fx_elin_anchor_harvest_sluice.nif",
    "Arc_Hazd_ElinAnchorMasterNode": "fx_elin_anchor_master_node.nif",
    "Arc_Hazd_ElinAnchorPortableStabilizer": "fx_elin_anchor_portable_stabilizer.nif",
    "Arc_Hazd_ElinAnchorStabilizerNode": "fx_elin_anchor_stabilizer_node.nif",
    "Arc_Hazd_ElinAnchorWardedBeacon": "fx_elin_anchor_warded_beacon.nif",
    "Arc_Hazd_ElinBardicBattleAnthem": "fx_elin_bardic_battle_anthem.nif",
    "Arc_Hazd_ElinBardicCacophony": "fx_elin_bardic_cacophony.nif",
    "Arc_Hazd_ElinBardicCleansingCarol": "fx_elin_bardic_cleansing_carol.nif",
    "Arc_Hazd_ElinBardicDreadMarch": "fx_elin_bardic_dread_march.nif",
    "Arc_Hazd_ElinBardicEchoLocation": "fx_elin_bardic_echo_location.nif",
    "Arc_Hazd_ElinBardicEnchantingSong": "fx_elin_bardic_enchanting_song.nif",
    "Arc_Hazd_ElinBardicHealingMelody": "fx_elin_bardic_healing_melody.nif",
    "Arc_Hazd_ElinBardicHeroicBallad": "fx_elin_bardic_heroic_ballad.nif",
    "Arc_Hazd_ElinBardicLullaby": "fx_elin_bardic_lullaby.nif",
    "Arc_Hazd_ElinBardicQuickstep": "fx_elin_bardic_quickstep.nif",
    "Arc_Hazd_ElinBardicRegenHymn": "fx_elin_bardic_regen_hymn.nif",
    "Arc_Hazd_ElinBardicRequiem": "fx_elin_bardic_requiem.nif",
    "Arc_Hazd_ElinBardicSonicBlast": "fx_elin_bardic_sonic_blast.nif",
    "Arc_Hazd_ElinBloodBoil": "fx_elin_blood_boil.nif",
    "Arc_Hazd_ElinBloodBolt": "fx_elin_blood_bolt.nif",
    "Arc_Hazd_ElinBloodLink": "fx_elin_blood_link.nif",
    "Arc_Hazd_ElinBloodNova": "fx_elin_blood_nova.nif",
    "Arc_Hazd_ElinBloodPuppet": "fx_elin_blood_puppet.nif",
    "Arc_Hazd_ElinBloodRage": "fx_elin_blood_rage.nif",
    "Arc_Hazd_ElinBloodSacrifice": "fx_elin_blood_sacrifice.nif",
    "Arc_Hazd_ElinBloodShield": "fx_elin_blood_shield.nif",
    "Arc_Hazd_ElinBloodThrall": "fx_elin_blood_thrall.nif",
    "Arc_Hazd_ElinBloodTransfusion": "fx_elin_blood_transfusion.nif",
    "Arc_Hazd_ElinDarkShadowStep": "fx_elin_dark_shadow_step.nif",
    "Arc_Hazd_ElinDragonAcidBreath": "fx_elin_dragon_acid_breath.nif",
    "Arc_Hazd_ElinDragonAspect": "fx_elin_dragon_aspect.nif",
    "Arc_Hazd_ElinDragonCallDrake": "fx_elin_dragon_call_drake.nif",
    "Arc_Hazd_ElinDragonFear": "fx_elin_dragon_fear.nif",
    "Arc_Hazd_ElinDragonFrostBreath": "fx_elin_dragon_frost_breath.nif",
    "Arc_Hazd_ElinDragonGoldSkin": "fx_elin_dragon_gold_skin.nif",
    "Arc_Hazd_ElinDragonHide": "fx_elin_dragon_hide.nif",
    "Arc_Hazd_ElinDragonHoardBlessing": "fx_elin_dragon_hoard_blessing.nif",
    "Arc_Hazd_ElinDragonLightningBreath": "fx_elin_dragon_lightning_breath.nif",
    "Arc_Hazd_ElinDragonPoisonBreath": "fx_elin_dragon_poison_breath.nif",
    "Arc_Hazd_ElinDragonPrismaticBreath": "fx_elin_dragon_prismatic_breath.nif",
    "Arc_Hazd_ElinDragonRoar": "fx_elin_dragon_roar.nif",
    "Arc_Hazd_ElinDragonSoul": "fx_elin_dragon_soul.nif",
    "Arc_Hazd_ElinDragonTailSwipe": "fx_elin_dragon_tail_swipe.nif",
    "Arc_Hazd_ElinDragonTreasureSense": "fx_elin_dragon_treasure_sense.nif",
    "Arc_Hazd_ElinDragonWingBuffet": "fx_elin_dragon_wing_buffet.nif",
    "Arc_Hazd_ElinDreamArchon": "fx_elin_dream_archon.nif",
    "Arc_Hazd_ElinDreamBolt": "fx_elin_dream_bolt.nif",
    "Arc_Hazd_ElinDreamGuardian": "fx_elin_dream_guardian.nif",
    "Arc_Hazd_ElinDreamIllusion": "fx_elin_dream_illusion.nif",
    "Arc_Hazd_ElinDreamLucidDreamstep": "fx_elin_dream_lucid_dreamstep.nif",
    "Arc_Hazd_ElinDreamManifest": "fx_elin_dream_manifest.nif",
    "Arc_Hazd_ElinDreamMassSlumber": "fx_elin_dream_mass_slumber.nif",
    "Arc_Hazd_ElinDreamMirror": "fx_elin_dream_mirror.nif",
    "Arc_Hazd_ElinDreamNatureDream": "fx_elin_dream_nature_dream.nif",
    "Arc_Hazd_ElinDreamNightmare": "fx_elin_dream_nightmare.nif",
    "Arc_Hazd_ElinDreamNightmareBolt": "fx_elin_dream_nightmare_bolt.nif",
    "Arc_Hazd_ElinDreamPhantasmalFire": "fx_elin_dream_phantasmal_fire.nif",
    "Arc_Hazd_ElinDreamSanctuary": "fx_elin_dream_sanctuary.nif",
    "Arc_Hazd_ElinDreamSight": "fx_elin_dream_sight.nif",
    "Arc_Hazd_ElinDreamSleep": "fx_elin_dream_sleep.nif",
    "Arc_Hazd_ElinDreamTerror": "fx_elin_dream_terror.nif",
    "Arc_Hazd_ElinDreamWalk": "fx_elin_dream_walk.nif",
    "Arc_Hazd_ElinDruidAncestralEcho": "fx_elin_druid_ancestral_echo.nif",
    "Arc_Hazd_ElinDruidAnimalKinship": "fx_elin_druid_animal_kinship.nif",
    "Arc_Hazd_ElinDruidAwakenTree": "fx_elin_druid_awaken_tree.nif",
    "Arc_Hazd_ElinDruidAwakenedTree": "fx_elin_druid_awakened_tree.nif",
    "Arc_Hazd_ElinDruidBlight": "fx_elin_druid_blight.nif",
    "Arc_Hazd_ElinDruidCallRain": "fx_elin_druid_call_rain.nif",
    "Arc_Hazd_ElinDruidCorrosiveBlight": "fx_elin_druid_corrosive_blight.nif",
    "Arc_Hazd_ElinDruidCreateWater": "fx_elin_druid_create_water.nif",
    "Arc_Hazd_ElinDruidCrystalArmor": "fx_elin_druid_crystal_armor.nif",
    "Arc_Hazd_ElinDruidCrystalGrowth": "fx_elin_druid_crystal_growth.nif",
    "Arc_Hazd_ElinDruidCrystalTapLeyLine": "fx_elin_druid_crystal_tap_ley_line.nif",
    "Arc_Hazd_ElinDruidDeadlyPoison": "fx_elin_druid_deadly_poison.nif",
    "Arc_Hazd_ElinDruidDecayZone": "fx_elin_druid_decay_zone.nif",
    "Arc_Hazd_ElinDruidDeepRoots": "fx_elin_druid_deep_roots.nif",
    "Arc_Hazd_ElinDruidDreamZone": "fx_elin_druid_dream_zone.nif",
    "Arc_Hazd_ElinDruidEarthMeld": "fx_elin_druid_earth_meld.nif",
    "Arc_Hazd_ElinDruidEarthSymbiosis": "fx_elin_druid_earth_symbiosis.nif",
    "Arc_Hazd_ElinDruidEntangle": "fx_elin_druid_entangle.nif",
    "Arc_Hazd_ElinDruidEntanglingVines": "fx_elin_druid_entangling_vines.nif",
    "Arc_Hazd_ElinDruidEternalGrove": "fx_elin_druid_eternal_grove.nif",
    "Arc_Hazd_ElinDruidEternalGroveSpell": "fx_elin_druid_eternal_grove_spell.nif",
    "Arc_Hazd_ElinDruidForestWalk": "fx_elin_druid_forest_walk.nif",
    "Arc_Hazd_ElinDruidFungalGrowth": "fx_elin_druid_fungal_growth.nif",
    "Arc_Hazd_ElinDruidFungalSpore": "fx_elin_druid_fungal_spore.nif",
    "Arc_Hazd_ElinDruidGraspingVines": "fx_elin_druid_grasping_vines.nif",
    "Arc_Hazd_ElinDruidGroveBlessing": "fx_elin_druid_grove_blessing.nif",
    "Arc_Hazd_ElinDruidGroveGuardian": "fx_elin_druid_grove_guardian.nif",
    "Arc_Hazd_ElinDruidGroveRitual": "fx_elin_druid_grove_ritual.nif",
    "Arc_Hazd_ElinDruidHealNature": "fx_elin_druid_heal_nature.nif",
    "Arc_Hazd_ElinDruidLifebloom": "fx_elin_druid_lifebloom.nif",
    "Arc_Hazd_ElinDruidMajorWildshape": "fx_elin_druid_major_wildshape.nif",
    "Arc_Hazd_ElinDruidMetalExtractMinerals": "fx_elin_druid_metal_extract_minerals.nif",
    "Arc_Hazd_ElinDruidMetalMagneticField": "fx_elin_druid_metal_magnetic_field.nif",
    "Arc_Hazd_ElinDruidMinorWildshape": "fx_elin_druid_minor_wildshape.nif",
    "Arc_Hazd_ElinDruidMutatedPoison": "fx_elin_druid_mutated_poison.nif",
    "Arc_Hazd_ElinDruidNatureCommunion": "fx_elin_druid_nature_communion.nif",
    "Arc_Hazd_ElinDruidNatureWrath": "fx_elin_druid_nature_wrath.nif",
    "Arc_Hazd_ElinDruidPackHunt": "fx_elin_druid_pack_hunt.nif",
    "Arc_Hazd_ElinDruidPlantCommune": "fx_elin_druid_plant_commune.nif",
    "Arc_Hazd_ElinDruidPlantGrowth": "fx_elin_druid_plant_growth.nif",
    "Arc_Hazd_ElinDruidPoisonCloud": "fx_elin_druid_poison_cloud.nif",
    "Arc_Hazd_ElinDruidPoisonIvy": "fx_elin_druid_poison_ivy.nif",
    "Arc_Hazd_ElinDruidPoisonMist": "fx_elin_druid_poison_mist.nif",
    "Arc_Hazd_ElinDruidPoisonTouch": "fx_elin_druid_poison_touch.nif",
    "Arc_Hazd_ElinDruidPoisonVineEntangle": "fx_elin_druid_poison_vine_entangle.nif",
    "Arc_Hazd_ElinDruidPoisonWeapon": "fx_elin_druid_poison_weapon.nif",
    "Arc_Hazd_ElinDruidPreparedRitual": "fx_elin_druid_prepared_ritual.nif",
    "Arc_Hazd_ElinDruidRegenerate": "fx_elin_druid_regenerate.nif",
    "Arc_Hazd_ElinDruidRot": "fx_elin_druid_rot.nif",
    "Arc_Hazd_ElinDruidSeasonalRite": "fx_elin_druid_seasonal_rite.nif",
    "Arc_Hazd_ElinDruidSeismicEarthquake": "fx_elin_druid_seismic_earthquake.nif",
    "Arc_Hazd_ElinDruidSeismicTremor": "fx_elin_druid_seismic_tremor.nif",
    "Arc_Hazd_ElinDruidSpiritCommunion": "fx_elin_druid_spirit_communion.nif",
    "Arc_Hazd_ElinDruidSpiritGuide": "fx_elin_druid_spirit_guide.nif",
    "Arc_Hazd_ElinDruidSpreadingRot": "fx_elin_druid_spreading_rot.nif",
    "Arc_Hazd_ElinDruidStackingVenom": "fx_elin_druid_stacking_venom.nif",
    "Arc_Hazd_ElinDruidStoneBurrow": "fx_elin_druid_stone_burrow.nif",
    "Arc_Hazd_ElinDruidStoneLowerEarth": "fx_elin_druid_stone_lower_earth.nif",
    "Arc_Hazd_ElinDruidStonePetrify": "fx_elin_druid_stone_petrify.nif",
    "Arc_Hazd_ElinDruidStonePillar": "fx_elin_druid_stone_pillar.nif",
    "Arc_Hazd_ElinDruidStoneRaiseEarth": "fx_elin_druid_stone_raise_earth.nif",
    "Arc_Hazd_ElinDruidStoneSpikes": "fx_elin_druid_stone_spikes.nif",
    "Arc_Hazd_ElinDruidStoneWall": "fx_elin_druid_stone_wall.nif",
    "Arc_Hazd_ElinDruidStranglingVines": "fx_elin_druid_strangling_vines.nif",
    "Arc_Hazd_ElinDruidSummonBear": "fx_elin_druid_summon_bear.nif",
    "Arc_Hazd_ElinDruidSummonTreant": "fx_elin_druid_summon_treant.nif",
    "Arc_Hazd_ElinDruidSummonWolf": "fx_elin_druid_summon_wolf.nif",
    "Arc_Hazd_ElinDruidSunlight": "fx_elin_druid_sunlight.nif",
    "Arc_Hazd_ElinDruidSymbioticBond": "fx_elin_druid_symbiotic_bond.nif",
    "Arc_Hazd_ElinDruidTerrainMerge": "fx_elin_druid_terrain_merge.nif",
    "Arc_Hazd_ElinDruidThornWall": "fx_elin_druid_thorn_wall.nif",
    "Arc_Hazd_ElinDruidToxicBreath": "fx_elin_druid_toxic_breath.nif",
    "Arc_Hazd_ElinDruidTreeSymbiosis": "fx_elin_druid_tree_symbiosis.nif",
    "Arc_Hazd_ElinDruidVenomStrike": "fx_elin_druid_venom_strike.nif",
    "Arc_Hazd_ElinDruidVenomousThorns": "fx_elin_druid_venomous_thorns.nif",
    "Arc_Hazd_ElinDruidVerdantGrowth": "fx_elin_druid_verdant_growth.nif",
    "Arc_Hazd_ElinDruidVineArmor": "fx_elin_druid_vine_armor.nif",
    "Arc_Hazd_ElinDruidVineBridge": "fx_elin_druid_vine_bridge.nif",
    "Arc_Hazd_ElinDruidVineGrasp": "fx_elin_druid_vine_grasp.nif",
    "Arc_Hazd_ElinDruidVineLash": "fx_elin_druid_vine_lash.nif",
    "Arc_Hazd_ElinDruidVineNet": "fx_elin_druid_vine_net.nif",
    "Arc_Hazd_ElinDruidVineNetwork": "fx_elin_druid_vine_network.nif",
    "Arc_Hazd_ElinDruidVineStorm": "fx_elin_druid_vine_storm.nif",
    "Arc_Hazd_ElinDruidVineTrap": "fx_elin_druid_vine_trap.nif",
    "Arc_Hazd_ElinDruidVineWall": "fx_elin_druid_vine_wall.nif",
    "Arc_Hazd_ElinDruidWeatherRitual": "fx_elin_druid_weather_ritual.nif",
    "Arc_Hazd_ElinDruidWeavingVines": "fx_elin_druid_weaving_vines.nif",
    "Arc_Hazd_ElinDruidWildCall": "fx_elin_druid_wild_call.nif",
    "Arc_Hazd_ElinDruidWindWalk": "fx_elin_druid_wind_walk.nif",
    "Arc_Hazd_ElinDruidWither": "fx_elin_druid_wither.nif",
    "Arc_Hazd_ElinEarthStoneShield": "fx_elin_earth_stone_shield.nif",
    "Arc_Hazd_ElinEarthTerraform": "fx_elin_earth_terraform.nif",
    "Arc_Hazd_ElinElementAbsoluteZero": "fx_elin_element_absolute_zero.nif",
    "Arc_Hazd_ElinElementBallLightning": "fx_elin_element_ball_lightning.nif",
    "Arc_Hazd_ElinElementChainLightning": "fx_elin_element_chain_lightning.nif",
    "Arc_Hazd_ElinElementFireLance": "fx_elin_element_fire_lance.nif",
    "Arc_Hazd_ElinElementFireWall": "fx_elin_element_fire_wall.nif",
    "Arc_Hazd_ElinElementFireball": "fx_elin_element_fireball.nif",
    "Arc_Hazd_ElinElementFreeze": "fx_elin_element_freeze.nif",
    "Arc_Hazd_ElinElementGlacialSpike": "fx_elin_element_glacial_spike.nif",
    "Arc_Hazd_ElinElementIceBolt": "fx_elin_element_ice_bolt.nif",
    "Arc_Hazd_ElinElementIceShield": "fx_elin_element_ice_shield.nif",
    "Arc_Hazd_ElinElementImmolate": "fx_elin_element_immolate.nif",
    "Arc_Hazd_ElinElementMagmaFlow": "fx_elin_element_magma_flow.nif",
    "Arc_Hazd_ElinElementMeteor": "fx_elin_element_meteor.nif",
    "Arc_Hazd_ElinElementMjolnir": "fx_elin_element_mjolnir.nif",
    "Arc_Hazd_ElinElementPrimalChaos": "fx_elin_element_primal_chaos.nif",
    "Arc_Hazd_ElinElementShock": "fx_elin_element_shock.nif",
    "Arc_Hazd_ElinElementSteamBurst": "fx_elin_element_steam_burst.nif",
    "Arc_Hazd_ElinElementThunderclap": "fx_elin_element_thunderclap.nif",
    "Arc_Hazd_ElinEtherAnchorBind": "fx_elin_ether_anchor_bind.nif",
    "Arc_Hazd_ElinEtherApplyMutation": "fx_elin_ether_apply_mutation.nif",
    "Arc_Hazd_ElinEtherBreezeCalm": "fx_elin_ether_breeze_calm.nif",
    "Arc_Hazd_ElinEtherCalmingBreeze": "fx_elin_ether_calming_breeze.nif",
    "Arc_Hazd_ElinEtherChannelStabilize": "fx_elin_ether_channel_stabilize.nif",
    "Arc_Hazd_ElinEtherGaleMutating": "fx_elin_ether_gale_mutating.nif",
    "Arc_Hazd_ElinEtherGust": "fx_elin_ether_gust.nif",
    "Arc_Hazd_ElinEtherGustMinor": "fx_elin_ether_gust_minor.nif",
    "Arc_Hazd_ElinEtherHarvestMajor": "fx_elin_ether_harvest_major.nif",
    "Arc_Hazd_ElinEtherHarvestMinor": "fx_elin_ether_harvest_minor.nif",
    "Arc_Hazd_ElinEtherProvokeField": "fx_elin_ether_provoke_field.nif",
    "Arc_Hazd_ElinEtherSpellseedExtract": "fx_elin_ether_spellseed_extract.nif",
    "Arc_Hazd_ElinEtherStabilizeAdvanced": "fx_elin_ether_stabilize_advanced.nif",
    "Arc_Hazd_ElinEtherStabilizeBasic": "fx_elin_ether_stabilize_basic.nif",
    "Arc_Hazd_ElinEtherStormCharged": "fx_elin_ether_storm_charged.nif",
    "Arc_Hazd_ElinFireInfernoBurst": "fx_elin_fire_inferno_burst.nif",
    "Arc_Hazd_ElinGeoscienceCoreSample": "fx_elin_geoscience_core_sample.nif",
    "Arc_Hazd_ElinGeoscienceGeodeBurst": "fx_elin_geoscience_geode_burst.nif",
    "Arc_Hazd_ElinGeoscienceResonanceScan": "fx_elin_geoscience_resonance_scan.nif",
    "Arc_Hazd_ElinGeoscienceStratumWall": "fx_elin_geoscience_stratum_wall.nif",
    "Arc_Hazd_ElinGolemConstruct": "fx_elin_golem_construct.nif",
    "Arc_Hazd_ElinGolemancyCommand": "fx_elin_golemancy_command.nif",
    "Arc_Hazd_ElinGolemancyExplosion": "fx_elin_golemancy_explosion.nif",
    "Arc_Hazd_ElinGolemancyOverdrive": "fx_elin_golemancy_overdrive.nif",
    "Arc_Hazd_ElinGolemancyReinforce": "fx_elin_golemancy_reinforce.nif",
    "Arc_Hazd_ElinGolemancyRepair": "fx_elin_golemancy_repair.nif",
    "Arc_Hazd_ElinGolemancyStoneFist": "fx_elin_golemancy_stone_fist.nif",
    "Arc_Hazd_ElinGolemancySummonClay": "fx_elin_golemancy_summon_clay.nif",
    "Arc_Hazd_ElinGolemancySummonIron": "fx_elin_golemancy_summon_iron.nif",
    "Arc_Hazd_ElinGolemancySummonStone": "fx_elin_golemancy_summon_stone.nif",
    "Arc_Hazd_ElinGolemancyTransfer": "fx_elin_golemancy_transfer.nif",
    "Arc_Hazd_ElinHybridBoneSpecterGolem": "fx_elin_hybrid_bone_specter_golem.nif",
    "Arc_Hazd_ElinHybridCrystalSkeleton": "fx_elin_hybrid_crystal_skeleton.nif",
    "Arc_Hazd_ElinHybridFrostBear": "fx_elin_hybrid_frost_bear.nif",
    "Arc_Hazd_ElinHybridIronThrall": "fx_elin_hybrid_iron_thrall.nif",
    "Arc_Hazd_ElinHybridMistyGrove": "fx_elin_hybrid_misty_grove.nif",
    "Arc_Hazd_ElinHybridRitualStorm": "fx_elin_hybrid_ritual_storm.nif",
    "Arc_Hazd_ElinHybridSolarBloom": "fx_elin_hybrid_solar_bloom.nif",
    "Arc_Hazd_ElinHybridStoneWraith": "fx_elin_hybrid_stone_wraith.nif",
    "Arc_Hazd_ElinHybridStormGrove": "fx_elin_hybrid_storm_grove.nif",
    "Arc_Hazd_ElinHybridStormWolf": "fx_elin_hybrid_storm_wolf.nif",
    "Arc_Hazd_ElinHybridTornadoGrove": "fx_elin_hybrid_tornado_grove.nif",
    "Arc_Hazd_ElinHybridVerdantRainSpell": "fx_elin_hybrid_verdant_rain_spell.nif",
    "Arc_Hazd_ElinIceFrostBarrier": "fx_elin_ice_frost_barrier.nif",
    "Arc_Hazd_ElinLightRadiantBurst": "fx_elin_light_radiant_burst.nif",
    "Arc_Hazd_ElinLightningChainBolt": "fx_elin_lightning_chain_bolt.nif",
    "Arc_Hazd_ElinManaBurst": "fx_elin_mana_burst.nif",
    "Arc_Hazd_ElinManaChannelStream": "fx_elin_mana_channel_stream.nif",
    "Arc_Hazd_ElinManaReserveWard": "fx_elin_mana_reserve_ward.nif",
    "Arc_Hazd_ElinManaSiphonBolt": "fx_elin_mana_siphon_bolt.nif",
    "Arc_Hazd_ElinNecTemplateBindWraith": "fx_elin_nec_template_bind_wraith.nif",
    "Arc_Hazd_ElinNecTemplateCorruptionTransfer": "fx_elin_nec_template_corruption_transfer.nif",
    "Arc_Hazd_ElinNecTemplateCurseDespair": "fx_elin_nec_template_curse_despair.nif",
    "Arc_Hazd_ElinNecTemplateRaiseGhoul": "fx_elin_nec_template_raise_ghoul.nif",
    "Arc_Hazd_ElinNecTemplateRitualMassRaising": "fx_elin_nec_template_ritual_mass_raising.nif",
    "Arc_Hazd_ElinNecTemplateRotCloud": "fx_elin_nec_template_rot_cloud.nif",
    "Arc_Hazd_ElinNecTemplateSoulHarvestRitual": "fx_elin_nec_template_soul_harvest_ritual.nif",
    "Arc_Hazd_ElinNecroAnimateDead": "fx_elin_necro_animate_dead.nif",
    "Arc_Hazd_ElinNecroBoneGolem": "fx_elin_necro_bone_golem.nif",
    "Arc_Hazd_ElinNecroBoneLance": "fx_elin_necro_bone_lance.nif",
    "Arc_Hazd_ElinNecroBoneStorm": "fx_elin_necro_bone_storm.nif",
    "Arc_Hazd_ElinNecroCommandUndead": "fx_elin_necro_command_undead.nif",
    "Arc_Hazd_ElinNecroCorpseExplosion": "fx_elin_necro_corpse_explosion.nif",
    "Arc_Hazd_ElinNecroDeathKnight": "fx_elin_necro_death_knight.nif",
    "Arc_Hazd_ElinNecroDeathWard": "fx_elin_necro_death_ward.nif",
    "Arc_Hazd_ElinNecroDeathsEmbrace": "fx_elin_necro_deaths_embrace.nif",
    "Arc_Hazd_ElinNecroDetectUndead": "fx_elin_necro_detect_undead.nif",
    "Arc_Hazd_ElinNecroFingerOfDeath": "fx_elin_necro_finger_of_death.nif",
    "Arc_Hazd_ElinNecroLifeTap": "fx_elin_necro_life_tap.nif",
    "Arc_Hazd_ElinNecroRaiseSkeleton": "fx_elin_necro_raise_skeleton.nif",
    "Arc_Hazd_ElinNecroSoulRend": "fx_elin_necro_soul_rend.nif",
    "Arc_Hazd_ElinNecroSoulSight": "fx_elin_necro_soul_sight.nif",
    "Arc_Hazd_ElinNecroSummonWraith": "fx_elin_necro_summon_wraith.nif",
    "Arc_Hazd_ElinNecroUndeadFortitude": "fx_elin_necro_undead_fortitude.nif",
    "Arc_Hazd_ElinNecroWither": "fx_elin_necro_wither.nif",
    "Arc_Hazd_ElinNightmareCorruptionHorror": "fx_elin_nightmare_corruption_horror.nif",
    "Arc_Hazd_ElinNightmareShadow": "fx_elin_nightmare_shadow.nif",
    "Arc_Hazd_ElinNoiseShout": "fx_elin_noise_shout.nif",
    "Arc_Hazd_ElinNoiseSilenceWard": "fx_elin_noise_silence_ward.nif",
    "Arc_Hazd_ElinNoiseSonarPulse": "fx_elin_noise_sonar_pulse.nif",
    "Arc_Hazd_ElinPactAgonizingBlast": "fx_elin_pact_agonizing_blast.nif",
    "Arc_Hazd_ElinPactBestowCurse": "fx_elin_pact_bestow_curse.nif",
    "Arc_Hazd_ElinPactDarkGift": "fx_elin_pact_dark_gift.nif",
    "Arc_Hazd_ElinPactDarkVision": "fx_elin_pact_dark_vision.nif",
    "Arc_Hazd_ElinPactDimensionDoor": "fx_elin_pact_dimension_door.nif",
    "Arc_Hazd_ElinPactEldritchBlast": "fx_elin_pact_eldritch_blast.nif",
    "Arc_Hazd_ElinPactHex": "fx_elin_pact_hex.nif",
    "Arc_Hazd_ElinPactPatronIntervention": "fx_elin_pact_patron_intervention.nif",
    "Arc_Hazd_ElinPactSummonDemon": "fx_elin_pact_summon_demon.nif",
    "Arc_Hazd_ElinPactSummonFamiliar": "fx_elin_pact_summon_familiar.nif",
    "Arc_Hazd_ElinPollutionDump": "fx_elin_pollution_dump.nif",
    "Arc_Hazd_ElinPollutionPurge": "fx_elin_pollution_purge.nif",
    "Arc_Hazd_ElinPollutionSmogCloak": "fx_elin_pollution_smog_cloak.nif",
    "Arc_Hazd_ElinRitualAdvancedStabilize": "fx_elin_ritual_advanced_stabilize.nif",
    "Arc_Hazd_ElinRitualBasicStabilize": "fx_elin_ritual_basic_stabilize.nif",
    "Arc_Hazd_ElinRitualBindSpiritToGolem": "fx_elin_ritual_bind_spirit_to_golem.nif",
    "Arc_Hazd_ElinRitualBindThrall": "fx_elin_ritual_bind_thrall.nif",
    "Arc_Hazd_ElinRitualBlessing": "fx_elin_ritual_blessing.nif",
    "Arc_Hazd_ElinRitualFieldDissipate": "fx_elin_ritual_field_dissipate.nif",
    "Arc_Hazd_ElinRitualGolemElementalInfusion": "fx_elin_ritual_golem_elemental_infusion.nif",
    "Arc_Hazd_ElinRitualGolemEnhancement": "fx_elin_ritual_golem_enhancement.nif",
    "Arc_Hazd_ElinRitualGolemMasterwork": "fx_elin_ritual_golem_masterwork.nif",
    "Arc_Hazd_ElinRitualMutationPurge": "fx_elin_ritual_mutation_purge.nif",
    "Arc_Hazd_ElinRitualNightmareSeed": "fx_elin_ritual_nightmare_seed.nif",
    "Arc_Hazd_ElinRitualQuickStabilize": "fx_elin_ritual_quick_stabilize.nif",
    "Arc_Hazd_ElinRitualSpellseedExtract": "fx_elin_ritual_spellseed_extract.nif",
    "Arc_Hazd_ElinRitualSummonBloodServant": "fx_elin_ritual_summon_blood_servant.nif",
    "Arc_Hazd_ElinRitualSummonElemental": "fx_elin_ritual_summon_elemental.nif",
    "Arc_Hazd_ElinRiverBlessing": "fx_elin_river_blessing.nif",
    "Arc_Hazd_ElinRiverBuildWeir": "fx_elin_river_build_weir.nif",
    "Arc_Hazd_ElinRiverCarveChannel": "fx_elin_river_carve_channel.nif",
    "Arc_Hazd_ElinRiverConstructLock": "fx_elin_river_construct_lock.nif",
    "Arc_Hazd_ElinRiverDivertSpring": "fx_elin_river_divert_spring.nif",
    "Arc_Hazd_ElinRiverScourBed": "fx_elin_river_scour_bed.nif",
    "Arc_Hazd_ElinRiverSiltDeposit": "fx_elin_river_silt_deposit.nif",
    "Arc_Hazd_ElinRiverWhirlpoolCall": "fx_elin_river_whirlpool_call.nif",
    "Arc_Hazd_ElinRuneActivate": "fx_elin_rune_activate.nif",
    "Arc_Hazd_ElinRuneFireBurst": "fx_elin_rune_fire_burst.nif",
    "Arc_Hazd_ElinRuneIcePrison": "fx_elin_rune_ice_prison.nif",
    "Arc_Hazd_ElinRuneInfernoCircle": "fx_elin_rune_inferno_circle.nif",
    "Arc_Hazd_ElinRuneInscribe": "fx_elin_rune_inscribe.nif",
    "Arc_Hazd_ElinRuneLightningArc": "fx_elin_rune_lightning_arc.nif",
    "Arc_Hazd_ElinRuneStormCall": "fx_elin_rune_storm_call.nif",
    "Arc_Hazd_ElinRuneTrapExplosive": "fx_elin_rune_trap_explosive.nif",
    "Arc_Hazd_ElinRuneWardElemental": "fx_elin_rune_ward_elemental.nif",
    "Arc_Hazd_ElinRuneWardProtection": "fx_elin_rune_ward_protection.nif",
    "Arc_Hazd_ElinShadowWraith": "fx_elin_shadow_wraith.nif",
    "Arc_Hazd_ElinSkeletonWarrior": "fx_elin_skeleton_warrior.nif",
    "Arc_Hazd_ElinSpectreEcho": "fx_elin_spectre_echo.nif",
    "Arc_Hazd_ElinSpectreEtherealWalk": "fx_elin_spectre_ethereal_walk.nif",
    "Arc_Hazd_ElinSpectreGhostForm": "fx_elin_spectre_ghost_form.nif",
    "Arc_Hazd_ElinSpectreHaunt": "fx_elin_spectre_haunt.nif",
    "Arc_Hazd_ElinSpectrePhaseLance": "fx_elin_spectre_phase_lance.nif",
    "Arc_Hazd_ElinSpectrePhaseShift": "fx_elin_spectre_phase_shift.nif",
    "Arc_Hazd_ElinSpectrePhaseStep": "fx_elin_spectre_phase_step.nif",
    "Arc_Hazd_ElinSpectrePossession": "fx_elin_spectre_possession.nif",
    "Arc_Hazd_ElinSpectreSpiritSight": "fx_elin_spectre_spirit_sight.nif",
    "Arc_Hazd_ElinSpellfusionMerge": "fx_elin_spellfusion_merge.nif",
    "Arc_Hazd_ElinSpellfusionOverclock": "fx_elin_spellfusion_overclock.nif",
    "Arc_Hazd_ElinSpiritAnchor": "fx_elin_spirit_anchor.nif",
    "Arc_Hazd_ElinSpiritBanish": "fx_elin_spirit_banish.nif",
    "Arc_Hazd_ElinSpiritBinding": "fx_elin_spirit_binding.nif",
    "Arc_Hazd_ElinSpiritCall": "fx_elin_spirit_call.nif",
    "Arc_Hazd_ElinSpiritChannel": "fx_elin_spirit_channel.nif",
    "Arc_Hazd_ElinSpiritCommune": "fx_elin_spirit_commune.nif",
    "Arc_Hazd_ElinSpiritPossessionAlly": "fx_elin_spirit_possession_ally.nif",
    "Arc_Hazd_ElinSpiritRend": "fx_elin_spirit_rend.nif",
    "Arc_Hazd_ElinSpiritStrike": "fx_elin_spirit_strike.nif",
    "Arc_Hazd_ElinSpiritWard": "fx_elin_spirit_ward.nif",
    "Arc_Hazd_ElinStoneGolem": "fx_elin_stone_golem.nif",
    "Arc_Hazd_ElinSummonSkeleton": "fx_elin_summon_skeleton.nif",
    "Arc_Hazd_ElinTechDeployTurret": "fx_elin_tech_deploy_turret.nif",
    "Arc_Hazd_ElinTechEmp": "fx_elin_tech_emp.nif",
    "Arc_Hazd_ElinTechFabricate": "fx_elin_tech_fabricate.nif",
    "Arc_Hazd_ElinTechForceField": "fx_elin_tech_force_field.nif",
    "Arc_Hazd_ElinTechHologram": "fx_elin_tech_hologram.nif",
    "Arc_Hazd_ElinTechLaser": "fx_elin_tech_laser.nif",
    "Arc_Hazd_ElinTechNaniteSwarm": "fx_elin_tech_nanite_swarm.nif",
    "Arc_Hazd_ElinTechOverclock": "fx_elin_tech_overclock.nif",
    "Arc_Hazd_ElinTechPlasmaBolt": "fx_elin_tech_plasma_bolt.nif",
    "Arc_Hazd_ElinTechRailgun": "fx_elin_tech_railgun.nif",
    "Arc_Hazd_ElinTechRepairBot": "fx_elin_tech_repair_bot.nif",
    "Arc_Hazd_ElinTechScanner": "fx_elin_tech_scanner.nif",
    "Arc_Hazd_ElinTechShockGrenade": "fx_elin_tech_shock_grenade.nif",
    "Arc_Hazd_ElinTechTeslaCoil": "fx_elin_tech_tesla_coil.nif",
    "Arc_Hazd_ElinTechTrap": "fx_elin_tech_trap.nif",
    "Arc_Hazd_ElinTerrainAnchor": "fx_elin_terrain_anchor.nif",
    "Arc_Hazd_ElinTerrainChannel": "fx_elin_terrain_channel.nif",
    "Arc_Hazd_ElinTerrainFill": "fx_elin_terrain_fill.nif",
    "Arc_Hazd_ElinTerrainSculpt": "fx_elin_terrain_sculpt.nif",
    "Arc_Hazd_ElinTerrainSurfaceAlter": "fx_elin_terrain_surface_alter.nif",
    "Arc_Hazd_ElinTerrainTerraformRitual": "fx_elin_terrain_terraform_ritual.nif",
    "Arc_Hazd_ElinVenusMaw": "fx_elin_venus_maw.nif",
    "Arc_Hazd_ElinVenusMawAncient": "fx_elin_venus_maw_ancient.nif",
    "Arc_Hazd_ElinVenusMawToxic": "fx_elin_venus_maw_toxic.nif",
    "Arc_Hazd_ElinVisionMark": "fx_elin_vision_mark.nif",
    "Arc_Hazd_ElinVisionReveal": "fx_elin_vision_reveal.nif",
    "Arc_Hazd_ElinVisionScry": "fx_elin_vision_scry.nif",
    "Arc_Hazd_ElinWaterTidalStep": "fx_elin_water_tidal_step.nif",
    "Arc_Hazd_ElinWeatherBlizzard": "fx_elin_weather_blizzard.nif",
    "Arc_Hazd_ElinWeatherCallRain": "fx_elin_weather_call_rain.nif",
    "Arc_Hazd_ElinWeatherCallStorm": "fx_elin_weather_call_storm.nif",
    "Arc_Hazd_ElinWeatherChainLightning": "fx_elin_weather_chain_lightning.nif",
    "Arc_Hazd_ElinWeatherFlood": "fx_elin_weather_flood.nif",
    "Arc_Hazd_ElinWeatherFogBank": "fx_elin_weather_fog_bank.nif",
    "Arc_Hazd_ElinWeatherGaleForce": "fx_elin_weather_gale_force.nif",
    "Arc_Hazd_ElinWeatherHeatwave": "fx_elin_weather_heatwave.nif",
    "Arc_Hazd_ElinWeatherIceStorm": "fx_elin_weather_ice_storm.nif",
    "Arc_Hazd_ElinWeatherLightningStrike": "fx_elin_weather_lightning_strike.nif",
    "Arc_Hazd_ElinWildformBearMajor": "fx_elin_wildform_bear_major.nif",
    "Arc_Hazd_ElinWildformBirdMinor": "fx_elin_wildform_bird_minor.nif",
    "Arc_Hazd_ElinWildformCatMinor": "fx_elin_wildform_cat_minor.nif",
    "Arc_Hazd_ElinWildformDragonPrimal": "fx_elin_wildform_dragon_primal.nif",
    "Arc_Hazd_ElinWildformElementalPrimal": "fx_elin_wildform_elemental_primal.nif",
    "Arc_Hazd_ElinWildformPhoenixPrimal": "fx_elin_wildform_phoenix_primal.nif",
    "Arc_Hazd_ElinWildformTigerMajor": "fx_elin_wildform_tiger_major.nif",
    "Arc_Hazd_ElinWildformTreantMajor": "fx_elin_wildform_treant_major.nif",
    "Arc_Hazd_ElinWildformWolfMinor": "fx_elin_wildform_wolf_minor.nif",
    "Arc_Hazd_ElinWindTempestRush": "fx_elin_wind_tempest_rush.nif",
    "Arc_Hazd_ElinWispAnchor": "fx_elin_wisp_anchor.nif",
    "Arc_Hazd_ElinWispBeacon": "fx_elin_wisp_beacon.nif",
    "Arc_Hazd_ElinWispChannelLight": "fx_elin_wisp_channel_light.nif",
    "Arc_Hazd_ElinWispEcho": "fx_elin_wisp_echo.nif",
    "Arc_Hazd_ElinWispEvolution": "fx_elin_wisp_evolution.nif",
    "Arc_Hazd_ElinWispExplosion": "fx_elin_wisp_explosion.nif",
    "Arc_Hazd_ElinWispFusion": "fx_elin_wisp_fusion.nif",
    "Arc_Hazd_ElinWispLink": "fx_elin_wisp_link.nif",
    "Arc_Hazd_ElinWispLumenGuard": "fx_elin_wisp_lumen_guard.nif",
    "Arc_Hazd_ElinWispPossession": "fx_elin_wisp_possession.nif",
    "Arc_Hazd_ElinWispRelay": "fx_elin_wisp_relay.nif",
    "Arc_Hazd_ElinWispRitualConduit": "fx_elin_wisp_ritual_conduit.nif",
    "Arc_Hazd_ElinWispScout": "fx_elin_wisp_scout.nif",
    "Arc_Hazd_ElinWispScoutElite": "fx_elin_wisp_scout_elite.nif",
    "Arc_Hazd_ElinWispShield": "fx_elin_wisp_shield.nif",
    "Arc_Hazd_ElinWispStorm": "fx_elin_wisp_storm.nif",
    "Arc_Hazd_ElinWispSummonFire": "fx_elin_wisp_summon_fire.nif",
    "Arc_Hazd_ElinWispSummonLight": "fx_elin_wisp_summon_light.nif",
    "Arc_Hazd_ElinWispSummonPrismatic": "fx_elin_wisp_summon_prismatic.nif",
    "Arc_Hazd_ElinWispSummonShadow": "fx_elin_wisp_summon_shadow.nif",
    "Arc_Hazd_ElinWispSummonStorm": "fx_elin_wisp_summon_storm.nif",
    # --- ELIN_HAZD_MESH_END ---
    # Same capacitor mesh as the flying orb — FLP release segments, no husk nif.
    "Arc_Hazd_OptFurnaceBreath": "fx_furnacebreath.nif",
    "Arc_Hazd_OptRatchet": "fx_ratchet.nif",
    "Arc_Hazd_OptGlyphLatch": "fx_glyphlatch.nif",
    "Arc_Hazd_OptWatchbeam": "fx_watchbeam.nif",
    "Arc_Hazd_OptBreachMark": "fx_breachmark.nif",
    "Arc_Hazd_OptCoverFan": "fx_coverfan.nif",
    "Arc_Hazd_OptSuppressLane": "fx_suppresslane.nif",
    "Arc_Hazd_OptUmbraPool": "fx_umbrapool.nif",
    "Arc_Hazd_OptStarNail": "proj_starnail.nif",
    "Arc_Hazd_OptEclipseShutter": "fx_eclipseshutter.nif",
    "Arc_Hazd_OptHardlightFence": "fx_hardlightfence.nif",
    "Arc_Hazd_OptMirrorShard": "proj_mirrorshard.nif",
    "Arc_Hazd_OptIonShear": "fx_ionshear.nif",
    "Arc_Hazd_OptCograil": "proj_cograil.nif",
    "Arc_Hazd_OptMainspring": "fx_mainspring.nif",
    "Arc_Hazd_OptPilotSeal": "fx_pilotseal.nif",
    "Arc_Hazd_OptSigilNest": "fx_sigilnest.nif",
    "Arc_Hazd_OptOathwire": "fx_oathwire.nif",
    "Arc_Hazd_OptKillbox": "fx_killbox.nif",
    "Arc_Hazd_OptLumenSpike": "proj_lumenspike.nif",
    "Arc_Hazd_OptShadowHinge": "fx_shadowhinge.nif",
    "Arc_Hazd_OptPrismWard": "fx_prismward.nif",
    "Arc_Hazd_OptBeaconStake": "fx_beaconstake.nif",
    "Arc_Hazd_OptPressureLid": "fx_pressurelid.nif",
    "Arc_Hazd_OptCryoTooth": "proj_cryotooth.nif",
    "Arc_Hazd_OptGravTether": "fx_gravtether.nif",
    "Arc_Hazd_OptStaticLattice": "fx_staticlattice.nif",
    "Arc_Hazd_ElectricOrb": "proj_electricorb.nif",
    "Arc_Hazd_ChargedRunes": "fx_ember.nif",
    "Arc_Hazd_Wildmagic": "fx_ember.nif",
    "Arc_Hazd_Hydra": "fx_hydra.nif",
    "Arc_Hazd_ClusterBomb": "fx_ember.nif",
    "Arc_Hazd_LobbingGrenade": "proj_lobbinggrenade.nif",
    "Arc_Hazd_RatSwarm": "fx_ratswarm.nif",
}

# Effect shaders for the Anchorchain tether. Starfield has no RFCT records at
# all, so there is no VisualEffect form to point a beam at; EFSH played on the
# hooked body is the only art hook available without authoring a mesh.
#
# Cloned rather than referenced so DNAM can be retuned without touching vanilla.
# DNAM is 97 undecoded bytes, but bytes 4-7 differ between these two exactly as
# an RGBA fill colour would (ReconTargeting is ff8040, Earthbound ffffff), so
# that is the likely place to start once someone decodes it.
T_EFSH_HOOK = "ReconTargetingFXS"               # 0029591B "you are marked"
T_EFSH_REEL = "ArtifactPower_EarthboundFXS"     # 000714CA gravity, for the pull
# Living loom MaterialID tints (PlayShader on player). Donors picked for
# distinct fill colours; DNAM colour bytes are not fully decoded yet.
T_EFSH_MAT_MIST = "ReconTargetingFXS"           # cool mark tone
T_EFSH_MAT_EMBER = "ArtifactPower_EarthboundFXS"  # warm / gravity white-hot
T_EFSH_MAT_PLASMA = "ReconTargetingFXS"
T_EFSH_MAT_FROST = "ArtifactPower_EarthboundFXS"
T_EFSH_MAT_VITAL = "TerrorMorph_MentalInfluenceSelf_FXS"
T_EFSH_MAT_METAL = "ReconTargetingFXS"
T_EFSH_MAT_VOID = "TerrorMorph_MentalInfluenceSelf_FXS"

# Emberbloom detonation visuals, in three sizes. Three *different* templates
# rather than one cloned thrice, because an explosion's apparent size is its
# model and particles -- retuning ENAM radii on one template would change the
# damage numbers and leave the visual identical.
#
# These carry no gameplay: build.py zeroes their damage and force. The plugin
# computes the real blast in engine units, so the record only has to look and
# sound right. That also sidesteps an unresolved question about ENAM radius
# units -- vanilla EXPL records cluster at two scales roughly 30-60x apart
# (fragGrenadeExplosion outer=8 against ExplosionGrenadeShell outer=256), and
# authoring a radius without knowing which is which would be guesswork.
# Field and well visuals.
#
# These are the answer to "a standing zone has no art". A HAZD is the engine's
# own persistent-zone record, and -- crucially -- twelve of the seventy-five in
# the master carry a PTCL subrecord: a ~1300-byte serialised ParticleFormComponent.
# Starfield does have a GPU particle system; it is simply not authorable, being
# opaque BETH-serialised binary with no documented layout and no exporter.
#
# It does not need to be authorable. The HAZD factory overlays DNAM, then
# copies PTCL verbatim from the donor -- vanilla records as binary DNA.
# The ones chosen here are all built on Effects\fxemptynode.nif --
# an *empty* node, no mesh at all -- which proves the visual is entirely the
# particle system and means cloning one costs no art, no NIF and no Blender.
#
# Hazards whose model is a hazardmarkers\*_icon01.nif were deliberately not
# chosen: those are editor markers on gameplay-only hazards whose art lives on
# separately placed references, so cloning one would give a zone that is still
# invisible.
T_HAZD_WELL = "GravWellHazard"                  # 0029576E pure particle, fxemptynode
T_HAZD_SINK = "PointGravHazard_LG"              # 0021C451 point gravity, larger
T_HAZD_SWIRL = "AntiGravFieldHazard"            # 0025E185 inverted field swirl
T_HAZD_MOTES = "ModWeapon_Annihilator_Hazard"   # 00336BFE fine drifting motes
T_HAZD_FLAME = "IncendiaryGrenade_Hazard"       # 0021C4F9 burning ground
T_HAZD_WARP = "PrecogHazard"                    # 00255DCC distortion shimmer
T_HAZD_FLAIL = "PointGravHazard_SM"             # 0021C454 compact graviton, fxemptynode

T_EXPL_SM = "TRP_Fire_Sm_Explosion"             # 001DC217
T_EXPL_MD = "TRP_Fire_Md_Explosion"             # 001DC218
T_EXPL_LG = "TRP_Fire_Lg_Explosion_Horizontal"  # 003033FA

# Myconidra spore / thorn visuals. Factory EXPL/HAZD plus donor PTCL overlay.
# ENV_CloudHazard_Spores_Toxic is a marker-only HAZD (no particles); drifting
# motes + noxious/gas explosions are the records that actually render.
# Damage/force/effect are zeroed so the plugin owns gameplay.
T_EXPL_THORN = "TerrormorphAcidSplashSmallExplosion"  # 0019B894 wet organic splash
T_EXPL_GAS_SM = "HarvestGasExplosionSMall"            # 00045C70 small gas puff
T_EXPL_NOXIOUS = "Creature_NoxiousCloud_Exp"          # 003FA252 lingering cloud burst
T_EFSH_HALLUC = "TerrorMorph_MentalInfluenceSelf_FXS"  # 001E0948 mental-influence ISM look

# Spell-construct DEST body. Small, no VMAD, DEST health 1, DSTD with no
# explosion FormID -- so cloning it does not inherit a vanilla blast. Guns
# and DamageObject already know how to chew DEST; leftover essence conversion
# is the plugin's job because DEST does not know the spell's bound energy.
T_ACTI_CONSTRUCT = "UC01_DestructiblePowerBox"  # 0029521D
CONSTRUCT_SCRIPT = "arc_constructbody"
DEST_HEALTH = 0          # uint32 health
CONSTRUCT_HEALTH = 400   # shared with gunfire; plugin strain uses DamageObject

# Workbench keywords (BNAM on COBJ)
KW_BENCH_WEAPON = 0x002CE1C0      # WorkbenchWeaponKeyword
KW_BENCH_INDUSTRIAL = 0x000AA209  # WorkbenchIndustrialKeyword

# Crafting components (IRES)
RES_CAELUMITE = 0x00252074   # ResInorgUniqueCaelumite  - Va'ruun mystic crystal
RES_ZEROWIRE = 0x0024576E    # ResMfg_Tier01_ZeroWire
RES_MAGNET = 0x0024578A      # ResMfg_Tier01_IsocenteredMagnet
RES_POSITRON = 0x0024577E    # ResMfg_Tier02_PositronBattery
RES_ALDUMITE = 0x00005DF5    # ResInorgUniqueAldumite
RES_RHEOSTAT = 0x00245772    # ResMfg_Tier01_TauGradeRheostat

# ---------------------------------------------------------------------------
# Binary field offsets (measured, see index.py `links` output)
# ---------------------------------------------------------------------------

WAM2_AMMO = 0       # FormID: ammo consumed
WAM2_MAGSIZE = 4    # uint32: rounds per magazine
WAM2_AMMOLIST = 8   # FormID: LVLI used to seed loot ammo
WAM2_PROJ = 12      # FormID: projectile fired

PROD_SPEED = 8      # float
PROD_RANGE = 12     # float
PROD_LIGHT = 20     # FormID
PROD_EXPLOSION = 32  # FormID

ENAM_FORCE = 100     # float
ENAM_DAMAGE = 104    # float
ENAM_INNER_R = 108   # float
ENAM_OUTER_R = 112   # float
ENAM_IS_R = 116      # float

HAZD_EFFECT = 40     # FormID: applied MGEF; zero for visual-only
HAZD_RADIUS = 52     # float
HAZD_LIFETIME = 56   # float
HAZD_IS_RADIUS = 60  # float

AMMO_DNAM_PROJ = 0   # FormID inside AMMO DNAM
AMMO_DATA_VALUE = 0  # uint32
AMMO_DATA_WEIGHT = 4  # float

# --- VMAD (Papyrus script attachment) --------------------------------------
# Layout confirmed by decoding SE_Player_Patrol02 from Starfield.esm; see
# tools/probe_vmad.py. objectFormat 2 orders an object property as
# (uint16 unused, int16 alias, uint32 formID) -- NOT formID first.
VMAD_VERSION = 6
VMAD_OBJECT_FORMAT = 2

PROP_OBJECT = 1
PROP_WSTRING = 2
PROP_INT32 = 3
PROP_FLOAT = 4
PROP_BOOL = 5

NO_ALIAS = -1  # a plain form reference rather than a quest alias

CONTROLLER_SCRIPT = "arc_conduitcontroller"


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------


def cstr(text: str) -> bytes:
    return text.encode("utf-8") + b"\x00"


def donor_zstr(rec: Record, tag: bytes) -> str:
    raw = rec.sub(tag)
    if not raw:
        return ""
    return raw.split(b"\x00")[0].decode("utf-8", "replace")


def overlay_art(dest: Record, src: Record, skip: set[bytes]) -> None:
    """Copy undecoded art/audio subs. Identity + already-authored structs stay."""
    for s in src.subs:
        if s.tag in skip:
            continue
        dest.set_sub(s.tag, s.data)
    dest.sync()


# Tags the factory already wrote (or must not inherit: CTDA/VMAD from vanilla).
_SKIP_ID = {b"EDID", b"FULL", b"DESC", b"VMAD", b"CTDA"}


def factory_expl(src: Record, edid: str, form_id: int, full: str, **enam) -> Record:
    rec = expl(
        edid,
        form_id,
        full=full,
        model=donor_zstr(src, b"MODL"),
        data=src.sub(b"ENAM"),
        **enam,
    )
    overlay_art(rec, src, _SKIP_ID | {b"ENAM", b"MODL", b"DAMA"})
    return rec


def factory_proj(src: Record, edid: str, form_id: int, full: str, **prod) -> Record:
    rec = proj(
        edid,
        form_id,
        full=full,
        model=donor_zstr(src, b"MODL"),
        data=src.sub(b"PROD"),
        nam1=donor_zstr(src, b"NAM1"),
        **prod,
    )
    overlay_art(rec, src, _SKIP_ID | {b"PROD", b"MODL", b"NAM1"})
    return rec


def factory_hazd(src: Record, edid: str, form_id: int, full: str, **dnam) -> Record:
    rec = hazd(
        edid,
        form_id,
        full=full,
        model=donor_zstr(src, b"MODL"),
        data=src.sub(b"DNAM"),
        **dnam,
    )
    overlay_art(rec, src, _SKIP_ID | {b"DNAM", b"MODL"})
    return rec


def set_form(rec: Record, tag: bytes, offset: int, form_id: int) -> None:
    """Patch a FormID at a byte offset inside a subrecord."""
    for s in rec.subs:
        if s.tag == tag:
            if len(s.data) < offset + 4:
                raise ValueError(f"{rec.editor_id}: {tag!r} too short for +{offset}")
            body = bytearray(s.data)
            struct.pack_into("<I", body, offset, form_id)
            s.data = bytes(body)
            rec.sync()
            return
    raise KeyError(f"{rec.editor_id}: no {tag!r} subrecord")


def set_float(rec: Record, tag: bytes, offset: int, value: float) -> None:
    for s in rec.subs:
        if s.tag == tag:
            body = bytearray(s.data)
            if len(body) < offset + 4:
                raise ValueError(f"{rec.editor_id}: {tag!r} too short for +{offset}")
            struct.pack_into("<f", body, offset, value)
            s.data = bytes(body)
            rec.sync()
            return
    raise KeyError(f"{rec.editor_id}: no {tag!r} subrecord")


def strip_tag(rec: Record, tag: bytes) -> None:
    """Drop a subrecord (e.g. DAMA on a visual-only explosion clone)."""
    rec.subs[:] = [s for s in rec.subs if s.tag != tag]
    rec.sync()


def set_u32(rec: Record, tag: bytes, offset: int, value: int) -> None:
    for s in rec.subs:
        if s.tag == tag:
            body = bytearray(s.data)
            struct.pack_into("<I", body, offset, value)
            s.data = bytes(body)
            rec.sync()
            return
    raise KeyError(f"{rec.editor_id}: no {tag!r} subrecord")


def replace_form(rec: Record, tag: bytes, old: int, new: int) -> int:
    """Replace every occurrence of `old` FormID inside subrecords of `tag`."""
    needle = struct.pack("<I", old)
    repl = struct.pack("<I", new)
    n = 0
    for s in rec.subs:
        if s.tag != tag:
            continue
        count = s.data.count(needle)
        if count:
            s.data = s.data.replace(needle, repl)
            n += count
    if n:
        rec.sync()
    return n


# Vanilla BigBang APPR / OMOD attach points we remap to Conduit-owned sockets.
_VANILLA_AP = {
    "receiver": 0x00024004,  # ap_gun_receiver
    "barrel": 0x0002249D,  # ap_gun_Barrel
    "grip": 0x0002249F,  # ap_gun_Grip
    "mag": 0x0005D4D7,  # ap_gun_Mag
    "internal": 0x00147AFE,  # ap_gun_InternalMod
}


def patch_omod_attach(rec: Record, new_ap: int) -> bool:
    """Rewrite the primary attach-point FormID in an OMOD DATA block."""
    data = rec.sub(b"DATA")
    if not data:
        return False
    marker = b"TESObjectWEAP_InstanceData\x00"
    idx = data.find(marker)
    if idx < 0:
        return False
    # Primary attach FormID sits a few bytes after the instance-data name.
    for off in range(idx + len(marker), min(idx + len(marker) + 16, len(data) - 3)):
        fid = struct.unpack_from("<I", data, off)[0]
        if fid in _VANILLA_AP.values() or fid == new_ap:
            rec.set_sub(b"DATA", data[:off] + struct.pack("<I", new_ap) + data[off + 4 :])
            return True
    return False


def rewrite_weap_appr(weap: Record, ap_map: dict[int, int], extra: list[int]) -> tuple[int, int]:
    """Replace APPR FormIDs per ``ap_map`` and append any missing ``extra`` sockets."""
    appr = weap.sub(b"APPR")
    if not appr:
        return 0, 0
    ids = [struct.unpack_from("<I", appr, i)[0] for i in range(0, len(appr), 4)]
    replaced = 0
    out_ids: list[int] = []
    seen: set[int] = set()
    for fid in ids:
        new = ap_map.get(fid, fid)
        if new != fid:
            replaced += 1
        if new not in seen:
            out_ids.append(new)
            seen.add(new)
    appended = 0
    for fid in extra:
        if fid not in seen:
            out_ids.append(fid)
            seen.add(fid)
            appended += 1
    weap.set_sub(b"APPR", b"".join(struct.pack("<I", fid) for fid in out_ids))
    return replaced, appended


def delocalize(rec: Record, *, full: str | None, desc: str | None) -> None:
    """Convert cloned localized string IDs into inline text.

    Starfield.esm sets the TES4 'localized' flag, so its FULL/DESC subrecords
    hold a 4-byte string-table ID. This plugin is NOT localized, so every such
    field has to become real inline UTF-8 or the game reads 4 bytes of garbage
    as the name.

    The first FULL is the record's display name; any later FULLs belong to the
    OBTE/OBTS object-template block (weapon mod variant labels) and are blanked.
    """
    seen_full = False
    for s in rec.subs:
        if s.tag == b"FULL":
            if not seen_full:
                seen_full = True
                if full is not None:
                    s.data = cstr(full)
            else:
                s.data = b"\x00"
        elif s.tag == b"DESC":
            if desc is not None:
                s.data = cstr(desc)
            else:
                s.data = b"\x00"
    rec.sync()


def clone(src: Record, *, edid: str, form_id: int) -> Record:
    """Copy a template record under a new EditorID and FormID."""
    rec = Record(
        signature=src.signature,
        form_id=form_id,
        flags=src.flags,
        version=src.version,
        payload=src.payload,
    )
    # Force a fresh subrecord list so mutations never alias the template.
    rec._subs = [Sub(s.tag, s.data) for s in src.subs]
    for s in rec.subs:
        if s.tag == b"EDID":
            s.data = cstr(edid)
            break
    rec.sync()
    return rec


def add_keyword(rec: Record, form_id: int) -> None:
    """Append a keyword to a record's KWDA array and fix up KSIZ.

    KSIZ is the element count, KWDA a packed array of FormIDs. Letting the two
    disagree makes the engine read past the array, so they are updated together.

    The SPEL template has no KWDA at all, so this also *creates* the pair when
    missing, inserted ahead of EFID so the effect block stays last.
    """
    packed = struct.pack("<I", form_id)
    kwda = rec.sub(b"KWDA")
    if kwda is None:
        idx = next((i for i, s in enumerate(rec.subs) if s.tag == b"EFID"), len(rec.subs))
        rec.subs.insert(idx, Sub(b"KSIZ", struct.pack("<I", 1)))
        rec.subs.insert(idx + 1, Sub(b"KWDA", packed))
        rec.sync()
        return
    if packed in kwda:
        return  # already present
    rec.set_sub(b"KWDA", kwda + packed)
    rec.set_sub(b"KSIZ", struct.pack("<I", (len(kwda) // 4) + 1))


def wstring(text: str) -> bytes:
    """VMAD strings are uint16 length + raw chars, with no NUL terminator."""
    raw = text.encode("utf-8")
    return struct.pack("<H", len(raw)) + raw


def build_vmad(script_name: str, props: list[tuple[str, int, object]]) -> bytes:
    """Build a single-script VMAD subrecord.

        int16 version, int16 objectFormat, int16 scriptCount
        per script   : wstring name, int8 status, int16 propertyCount
        per property : wstring name, int8 type, int8 status, <value>
    """
    body = struct.pack("<hhh", VMAD_VERSION, VMAD_OBJECT_FORMAT, 1)
    body += wstring(script_name)
    body += b"\x00"                    # status 0 == local script
    body += struct.pack("<H", len(props))
    for name, ptype, value in props:
        body += wstring(name)
        body += bytes((ptype, 1))      # status 1 == property is filled
        if ptype == PROP_OBJECT:
            body += struct.pack("<HhI", 0, NO_ALIAS, int(value))
        elif ptype == PROP_FLOAT:
            body += struct.pack("<f", float(value))
        elif ptype == PROP_INT32:
            body += struct.pack("<i", int(value))
        elif ptype == PROP_BOOL:
            body += bytes((1 if value else 0,))
        elif ptype == PROP_WSTRING:
            body += wstring(str(value))
        else:
            raise ValueError(f"unsupported VMAD property type {ptype}")
    return body


# --- spell authoring ------------------------------------------------------
# Vanilla MagicEffects are *templates only* -- binary DNA for shaders, sounds,
# and the 136-byte DATA block (named in sfform.MGEF_DATA, including archetype).
# Every effect the player sees is an Arc_MGEF_* factory with that DNA overlaid;
# every spell is an Arc_Spell_* whose EFID points at our MGEF, not a vanilla
# one. The catalog at spells/catalog.json is the source of truth.


def make_mgef(
    template: Record,
    *,
    edid: str,
    form_id: int,
    name: str,
    desc: str,
    data_fields: dict | None = None,
) -> Record:
    """Re-author a vanilla MagicEffect under an Arc_MGEF_* EditorID.

    DATA is 136 named bytes in sfform.MGEF_DATA. Hit shaders and sounds come
    from the donor as overlay, not a whole-record clone. The SPEL then points
    at *this* record, not the vanilla original.

    `data_fields` overlays named DATA bytes after the donor blob -- used to
    retune cast_type (Starborn concentration -> fire-and-forget) without
    inventing a new archetype ID.
    """
    rec = mgef(
        edid,
        form_id,
        full=name,
        desc=desc or "",
        keywords=_kwda(template),
        data=template.sub(b"DATA") or b"",
        **(data_fields or {}),
    )
    overlay_art(
        rec,
        template,
        _SKIP_ID | {b"DNAM", b"DATA", b"KSIZ", b"KWDA"},
    )
    return rec


@dataclass
class Built:
    records: dict[str, list[Record]]
    next_id: int

    def add(self, rec: Record) -> Record:
        self.records.setdefault(rec.sig, []).append(rec)
        return rec


# ---------------------------------------------------------------------------
# build
# ---------------------------------------------------------------------------


def build(dry_run: bool = False, *, out_dir: Path = sfpaths.STAGE) -> int:
    OUT = out_dir / PLUGIN_NAME
    if OUT.resolve() == (DATA / PLUGIN_NAME).resolve():
        raise SystemExit(
            f"refusing to write {OUT}: that is the CK-maintained plugin. "
            "Build into staging and use edit_plugin.py / inject_*.py for in-place changes."
        )
    cat = load_catalog()
    problems = validate_catalog(cat)
    if problems:
        print(f"!! catalog invalid ({len(problems)} problem(s)):")
        for p in problems:
            print(f"  - {p}")
        return 1

    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}

    templates: list[str] = []
    for name in (T_WEAP, T_AMMO, T_PROJ, T_EXPL, T_SHIP_SOLAR,
                 T_OMOD_RECEIVER, T_OMOD_BARREL, T_OMOD_BARREL_EXTENDED,
                 T_OMOD_GRIP, T_OMOD_MAG, T_OMOD_INTERNAL,
                 T_EFSH_HOOK, T_EFSH_REEL, T_EFSH_HALLUC,
                 T_EFSH_MAT_MIST, T_EFSH_MAT_EMBER, T_EFSH_MAT_PLASMA,
                 T_EFSH_MAT_FROST, T_EFSH_MAT_VITAL, T_EFSH_MAT_METAL, T_EFSH_MAT_VOID,
                 T_HAZD_WELL, T_HAZD_SINK, T_HAZD_SWIRL,
                 T_HAZD_MOTES, T_HAZD_FLAME, T_HAZD_WARP, T_HAZD_FLAIL,
                 T_EXPL_SM, T_EXPL_MD, T_EXPL_LG,
                 T_EXPL_THORN, T_EXPL_GAS_SM, T_EXPL_NOXIOUS,
                 T_ACTI_CONSTRUCT,
                 *catalog_templates(cat), *TOXIN_TEMPLATES):
        if name not in templates:
            templates.append(name)

    # Gravity Wielder MGEF DNA lives in SFBGS00D.esm (Gravitational legendary),
    # not Starfield.esm. The GWED data form is authored from the mapped REFL.
    dlc_00d = DATA / "SFBGS00D.esm"
    dlc_by_edid: dict[str, object] = {}
    missing = [n for n in templates if n not in by_edid]
    still_missing: list[str] = []
    if missing and dlc_00d.is_file():
        dlc_by_edid = {e.edid: e for e in load_index(dlc_00d) if e.edid}
    for name in missing:
        if name not in dlc_by_edid:
            still_missing.append(name)
    if still_missing:
        print(f"!! template records not found: {still_missing}")
        return 1

    tpl = {}
    for name in templates:
        if name in by_edid:
            tpl[name] = read_record(MASTER, by_edid[name])
        else:
            tpl[name] = read_record(dlc_00d, dlc_by_edid[name])
    for name, rec in tpl.items():
        print(f"  template {rec.sig}  {rec.form_id:08X}  {name}")

    out = Built(records={}, next_id=FIRST_LOCAL)

    def next_id() -> int:
        fid = out.next_id
        out.next_id += 1
        return fid

    # --- Arcane Essence actor value ---------------------------------------
    av = out.add(avif("Arc_AV_Essence", next_id(), full="Arcane Essence"))

    # --- Conduit rank actor value -----------------------------------------
    # Capacity is a property of the hardware, so the number that governs it
    # lives on the weapon's owner rather than being derived from anything the
    # player has practised. An actor value rather than a keyword or an OMOD
    # because it has to be readable *and* writable from anywhere -- a bench, a
    # quest reward, a console command -- without the plugin knowing which.
    #
    # Unset reads as 0, which the plugin floors to rank 1, so a save that has
    # never touched this has a working weapon at the bottom of the ladder.
    out.add(avif("Arc_AV_ConduitRank", next_id(), full="Conduit Rank"))

    # --- Conduit mod-association keyword ---------------------------------
    # Spell modules target this rather than ma_BigBang, so they appear only on
    # the Conduit. The Conduit keeps ma_BigBang too, so vanilla stocks/optics
    # still fit.
    kw_conduit = out.add(
        kywd("ma_Arc_Conduit", next_id(), type=KYWD_MOD_ASSOCIATION)
    )

    # Unique workbench attach points (APPR / OMOD DATA). Replaces BigBang
    # ap_gun_* sockets for spine/barrel/grip/mag/weave and adds a cell socket.
    def _ap(edid: str, full: str, *, color: tuple[int, int, int, int] = (255, 128, 0, 0)) -> Record:
        return out.add(
            kywd(
                edid,
                next_id(),
                type=KYWD_ATTACH_POINT,
                color=color,
                full=full,
                notes="Arcane Conduit unique attach point",
            )
        )

    ap_spine = _ap("ap_Arc_Conduit_Spine", "Conduit Spine")
    ap_barrel = _ap("ap_Arc_Conduit_Barrel", "Conduit Barrel")
    ap_grip = _ap("ap_Arc_Conduit_Grip", "Conduit Grip")
    ap_mag = _ap("ap_Arc_Conduit_Mag", "Conduit Mag")
    ap_weave = _ap("ap_Arc_Conduit_Weave", "Conduit Weave")
    ap_cell = _ap("ap_Arc_Conduit_Cell", "Conduit Cell", color=(0, 200, 255, 0))
    ap_rods = _ap("ap_Arc_Conduit_Rods", "Conduit Rods", color=(180, 80, 255, 0))
    ap_focus = _ap("ap_Arc_Conduit_Focus", "Conduit Focus", color=(80, 255, 180, 0))
    print(
        "  attach points: "
        f"Spine={ap_spine.form_id:08X} Barrel={ap_barrel.form_id:08X} "
        f"Grip={ap_grip.form_id:08X} Mag={ap_mag.form_id:08X} "
        f"Weave={ap_weave.form_id:08X} Cell={ap_cell.form_id:08X} "
        f"Rods={ap_rods.form_id:08X} Focus={ap_focus.form_id:08X}"
    )

    # Opt-in tags, behavior keywords, our MGEFs, and the full spell roster all
    # come from the catalog. Vanilla MGEFs are DNA only; EFID always points at
    # an Arc_MGEF_* factory record. Gravity Wielder also needs its GWED data
    # form; the MGEF associated field is retargeted onto that clone.
    if "wielder" in cat.get("archetypes", {}):
        gwed_rec = out.add(gwed("Arc_GWED_Masshold", next_id()))
        spec = cat["archetypes"]["wielder"]
        spec["data"] = {**(spec.get("data") or {}), "associated": gwed_rec.form_id}
        print(f"  GWED Arc_GWED_Masshold={gwed_rec.form_id:08X}")
    authored = emit_records(
        cat,
        make_mgef=make_mgef,
        add=out.add,
        next_id=next_id,
        tpl=tpl,
    )
    kw_rune = authored["kw_rune"]
    kw_element = authored["kw_element"]
    kw_modifier = authored["kw_modifier"]
    print(
        f"  discovery keywords: Arc_Rune={kw_rune.form_id:08X} "
        f"Arc_Element={kw_element.form_id:08X} Arc_Modifier={kw_modifier.form_id:08X}"
    )

    # --- Anchorchain tether shaders --------------------------------------
    # The chain has no mesh: Starfield ships no RFCT records, so there is no
    # VisualEffect form a beam could be hung on. What is available is an effect
    # shader on the hooked body, which at least makes the tether legible --
    # marked while hooked, gravity-wrenched while being reeled in.
    out.add(clone(tpl[T_EFSH_HOOK], edid="Arc_EFSH_Hooked", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_REEL], edid="Arc_EFSH_Reel", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_MIST], edid="Arc_EFSH_MatMist", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_EMBER], edid="Arc_EFSH_MatEmber", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_PLASMA], edid="Arc_EFSH_MatPlasma", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_FROST], edid="Arc_EFSH_MatFrost", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_VITAL], edid="Arc_EFSH_MatVital", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_METAL], edid="Arc_EFSH_MatMetal", form_id=next_id()))
    out.add(clone(tpl[T_EFSH_MAT_VOID], edid="Arc_EFSH_MatVoid", form_id=next_id()))

    # --- Field and well visuals ------------------------------------------
    # A zone held only in the plugin renders nothing, so each field spell names
    # one of these and the plugin places it when the zone goes down.
    #
    # Factory + PTCL overlay rather than referenced -- so the particle
    # component can be retuned later without touching vanilla -- and because a
    # vanilla hazard carries its own damage. These are art only, on the same
    # principle as the bloom explosions: the plugin ticks the payload and owns
    # every number, so a record applying its own would bill twice and do it
    # silently.
    #
    # DNAM is named in sfform.HAZD_DNAM. Residual vanilla effect on unpatched
    # DNAM is a known, logged overlap rather than an unnoticed one.
    for edid, template, name in (
        ("Arc_Hazd_Well", T_HAZD_WELL, "Gravity Sink"),
        ("Arc_Hazd_Sink", T_HAZD_SINK, "Collapse Point"),
        ("Arc_Hazd_Swirl", T_HAZD_SWIRL, "Field Vortex"),
        ("Arc_Hazd_Motes", T_HAZD_MOTES, "Drifting Motes"),
        ("Arc_Hazd_Flame", T_HAZD_FLAME, "Burning Ground"),
        ("Arc_Hazd_Warp", T_HAZD_WARP, "Distortion"),
        ("Arc_Hazd_Flail", T_HAZD_FLAIL, "Graviton Core"),
        ("Arc_Hazd_Flytrap", T_HAZD_FLAME, "Verdant Maw"),
        ("Arc_Hazd_PortalRift", T_HAZD_WELL, "Chaotic Rift"),
        ("Arc_Hazd_PortalVoid", T_HAZD_WARP, "Void Maw"),
        ("Arc_Hazd_PortalTemporal", T_HAZD_WARP, "Temporal Fracture"),
        ("Arc_Hazd_PortalPlasma", T_HAZD_FLAME, "Plasma Breach"),
        ("Arc_Hazd_PortalNanite", T_HAZD_MOTES, "Nanite Gate"),
        ("Arc_Hazd_HorrorMaw", T_HAZD_SINK, "Abyssal Maw"),
        ("Arc_Hazd_HorrorTendril", T_HAZD_FLAIL, "Tendril Stump"),
        ("Arc_Hazd_HorrorEye", T_HAZD_WARP, "Watcher's Eye"),
        ("Arc_Hazd_HorrorMass", T_HAZD_MOTES, "Crawling Mass"),
        ("Arc_Hazd_HorrorWeave", T_HAZD_FLAIL, "Blood Weave"),
        ("Arc_Hazd_HorrorWraith", T_HAZD_WARP, "Grave Echo"),
        ("Arc_Hazd_HorrorSeed", T_HAZD_SINK, "Eldritch Seed"),
        ("Arc_Hazd_HorrorFlesh", T_HAZD_FLAIL, "Flesh Chain"),
        ("Arc_Hazd_HorrorRift", T_HAZD_WARP, "Whisper Rift"),
        ("Arc_Hazd_HorrorParasite", T_HAZD_MOTES, "Parasite Bloom"),
        ("Arc_Hazd_AngelSeraph", T_HAZD_WARP, "Seraph Eye-Wheel"),
        ("Arc_Hazd_AngelCherub", T_HAZD_WELL, "Cherub Mass"),
        ("Arc_Hazd_AngelOphanim", T_HAZD_SWIRL, "Ophanim Wheels"),
        ("Arc_Hazd_LightningOrb", T_HAZD_WARP, "Ball Lightning"),
        ("Arc_Hazd_Meteorite", T_HAZD_FLAME, "Mini Meteorite"),
        ("Arc_Hazd_ColdSpiral", T_HAZD_SWIRL, "Spiral of Cold"),
        ("Arc_Hazd_DimRift", T_HAZD_WARP, "Dimensional Rift"),
        ("Arc_Hazd_Mine", T_HAZD_MOTES, "Tripcharge"),
        ("Arc_Hazd_Turret", T_HAZD_SINK, "Hardpoint"),
        ("Arc_Hazd_RepairSphere", T_HAZD_WELL, "Repair Sphere"),
        ("Arc_Hazd_RepairCorrupt", T_HAZD_WARP, "Corruption Blight"),
        ("Arc_Hazd_RepairDrone", T_HAZD_MOTES, "Repair Drone"),
        ("Arc_Hazd_Neutrino", T_HAZD_WARP, "Neutrino Burst"),
        ("Arc_Hazd_Chromatic", T_HAZD_MOTES, "Chromatic Pulse"),
        ("Arc_Hazd_PsiWave", T_HAZD_WARP, "Psi-Wave Bolt"),
        ("Arc_Hazd_MicroSingularity", T_HAZD_WELL, "Micro-Singularity"),
        ("Arc_Hazd_BioSpore", T_HAZD_MOTES, "Bio-Luminal Spore"),
        ("Arc_Hazd_EntropyCrystal", T_HAZD_SWIRL, "Entropy Crystal"),
        ("Arc_Hazd_FusionEmber", T_HAZD_FLAME, "Fusion Ember"),
        ("Arc_Hazd_PhaseMist", T_HAZD_WARP, "Phase Mist"),
        ("Arc_Hazd_IonLance", T_HAZD_MOTES, "Ion Lance"),
        ("Arc_Hazd_FerroShard", T_HAZD_SINK, "Ferro-Shard"),
        ("Arc_Hazd_ExoticCapsule", T_HAZD_WARP, "Exotic Matter Capsule"),
        ("Arc_Hazd_TemporalEcho", T_HAZD_WARP, "Temporal Echo"),
        ("Arc_Hazd_Shardball", T_HAZD_MOTES, "Crystalline Shardball"),
        ("Arc_Hazd_VineOrb", T_HAZD_MOTES, "Caustic Vine Orb"),
        ("Arc_Hazd_DragonBreath", T_HAZD_FLAME, "Dragon Breath"),
        ("Arc_Hazd_FlameLance", T_HAZD_FLAME, "Flame Lance"),
        ("Arc_Hazd_MagmaOrb", T_HAZD_FLAME, "Magma Orb"),
        # --- ELIN_HAZD_FACTORY_BEGIN ---
        ("Arc_Hazd_ElinAnchorHarvestSluice", T_HAZD_MOTES, "Ether Harvest Sluice"),
        ("Arc_Hazd_ElinAnchorMasterNode", T_HAZD_MOTES, "Master Ether Node"),
        ("Arc_Hazd_ElinAnchorPortableStabilizer", T_HAZD_MOTES, "Portable Ether Stabilizer"),
        ("Arc_Hazd_ElinAnchorStabilizerNode", T_HAZD_MOTES, "Ether Stabilizer Node"),
        ("Arc_Hazd_ElinAnchorWardedBeacon", T_HAZD_MOTES, "Warded Ether Beacon"),
        ("Arc_Hazd_ElinBardicBattleAnthem", T_HAZD_MOTES, "bardic_battle_anthem"),
        ("Arc_Hazd_ElinBardicCacophony", T_HAZD_MOTES, "bardic_cacophony"),
        ("Arc_Hazd_ElinBardicCleansingCarol", T_HAZD_MOTES, "bardic_cleansing_carol"),
        ("Arc_Hazd_ElinBardicDreadMarch", T_HAZD_MOTES, "bardic_dread_march"),
        ("Arc_Hazd_ElinBardicEchoLocation", T_HAZD_WARP, "bardic_echo_location"),
        ("Arc_Hazd_ElinBardicEnchantingSong", T_HAZD_MOTES, "bardic_enchanting_song"),
        ("Arc_Hazd_ElinBardicHealingMelody", T_HAZD_MOTES, "bardic_healing_melody"),
        ("Arc_Hazd_ElinBardicHeroicBallad", T_HAZD_MOTES, "bardic_heroic_ballad"),
        ("Arc_Hazd_ElinBardicLullaby", T_HAZD_MOTES, "bardic_lullaby"),
        ("Arc_Hazd_ElinBardicQuickstep", T_HAZD_MOTES, "bardic_quickstep"),
        ("Arc_Hazd_ElinBardicRegenHymn", T_HAZD_MOTES, "bardic_regen_hymn"),
        ("Arc_Hazd_ElinBardicRequiem", T_HAZD_MOTES, "bardic_requiem"),
        ("Arc_Hazd_ElinBardicSonicBlast", T_HAZD_WELL, "bardic_sonic_blast"),
        ("Arc_Hazd_ElinBloodBoil", T_HAZD_MOTES, "Blood Boil"),
        ("Arc_Hazd_ElinBloodBolt", T_HAZD_MOTES, "Blood Bolt"),
        ("Arc_Hazd_ElinBloodLink", T_HAZD_MOTES, "Blood Link"),
        ("Arc_Hazd_ElinBloodNova", T_HAZD_WELL, "Blood Nova"),
        ("Arc_Hazd_ElinBloodPuppet", T_HAZD_MOTES, "Blood Puppet"),
        ("Arc_Hazd_ElinBloodRage", T_HAZD_MOTES, "Blood Rage"),
        ("Arc_Hazd_ElinBloodSacrifice", T_HAZD_MOTES, "Blood Sacrifice"),
        ("Arc_Hazd_ElinBloodShield", T_HAZD_MOTES, "Blood Shield"),
        ("Arc_Hazd_ElinBloodThrall", T_HAZD_MOTES, "Blood Thrall"),
        ("Arc_Hazd_ElinBloodTransfusion", T_HAZD_MOTES, "Blood Transfusion"),
        ("Arc_Hazd_ElinDarkShadowStep", T_HAZD_MOTES, "Shadow Step"),
        ("Arc_Hazd_ElinDragonAcidBreath", T_HAZD_FLAME, "Acid Breath"),
        ("Arc_Hazd_ElinDragonAspect", T_HAZD_MOTES, "Aspect of the Dragon"),
        ("Arc_Hazd_ElinDragonCallDrake", T_HAZD_MOTES, "Call Drake"),
        ("Arc_Hazd_ElinDragonFear", T_HAZD_MOTES, "Dragon Fear"),
        ("Arc_Hazd_ElinDragonFrostBreath", T_HAZD_FLAME, "Frost Breath"),
        ("Arc_Hazd_ElinDragonGoldSkin", T_HAZD_MOTES, "Gold Skin"),
        ("Arc_Hazd_ElinDragonHide", T_HAZD_MOTES, "Dragon Hide"),
        ("Arc_Hazd_ElinDragonHoardBlessing", T_HAZD_MOTES, "Hoard Blessing"),
        ("Arc_Hazd_ElinDragonLightningBreath", T_HAZD_FLAME, "Lightning Breath"),
        ("Arc_Hazd_ElinDragonPoisonBreath", T_HAZD_FLAME, "Poison Breath"),
        ("Arc_Hazd_ElinDragonPrismaticBreath", T_HAZD_FLAME, "Prismatic Breath"),
        ("Arc_Hazd_ElinDragonRoar", T_HAZD_MOTES, "Draconic Roar"),
        ("Arc_Hazd_ElinDragonSoul", T_HAZD_MOTES, "Dragon Soul"),
        ("Arc_Hazd_ElinDragonTailSwipe", T_HAZD_MOTES, "Tail Swipe"),
        ("Arc_Hazd_ElinDragonTreasureSense", T_HAZD_MOTES, "Treasure Sense"),
        ("Arc_Hazd_ElinDragonWingBuffet", T_HAZD_MOTES, "Wing Buffet"),
        ("Arc_Hazd_ElinDreamArchon", T_HAZD_WARP, "Dream Archon"),
        ("Arc_Hazd_ElinDreamBolt", T_HAZD_WARP, "Dream Bolt Template"),
        ("Arc_Hazd_ElinDreamGuardian", T_HAZD_WARP, "Dream Guardian"),
        ("Arc_Hazd_ElinDreamIllusion", T_HAZD_WARP, "Dream Illusion"),
        ("Arc_Hazd_ElinDreamLucidDreamstep", T_HAZD_WARP, "Lucid Dreamstep"),
        ("Arc_Hazd_ElinDreamManifest", T_HAZD_WARP, "Dream Manifest"),
        ("Arc_Hazd_ElinDreamMassSlumber", T_HAZD_WARP, "Mass Slumber"),
        ("Arc_Hazd_ElinDreamMirror", T_HAZD_WARP, "Mirror Image"),
        ("Arc_Hazd_ElinDreamNatureDream", T_HAZD_MOTES, "Nature Dream"),
        ("Arc_Hazd_ElinDreamNightmare", T_HAZD_WARP, "Nightmare"),
        ("Arc_Hazd_ElinDreamNightmareBolt", T_HAZD_WARP, "Nightmare Bolt"),
        ("Arc_Hazd_ElinDreamPhantasmalFire", T_HAZD_WARP, "Phantasmal Fire"),
        ("Arc_Hazd_ElinDreamSanctuary", T_HAZD_WARP, "Dream Sanctuary"),
        ("Arc_Hazd_ElinDreamSight", T_HAZD_WARP, "Dream Sight"),
        ("Arc_Hazd_ElinDreamSleep", T_HAZD_WARP, "Dream Sleep"),
        ("Arc_Hazd_ElinDreamTerror", T_HAZD_WARP, "Dream Terror"),
        ("Arc_Hazd_ElinDreamWalk", T_HAZD_WARP, "Dream Walk"),
        ("Arc_Hazd_ElinDruidAncestralEcho", T_HAZD_WARP, "Ancestral Echo"),
        ("Arc_Hazd_ElinDruidAnimalKinship", T_HAZD_MOTES, "Animal Kinship"),
        ("Arc_Hazd_ElinDruidAwakenTree", T_HAZD_MOTES, "Awaken Tree"),
        ("Arc_Hazd_ElinDruidAwakenedTree", T_HAZD_MOTES, "Awakened Tree"),
        ("Arc_Hazd_ElinDruidBlight", T_HAZD_MOTES, "Blight"),
        ("Arc_Hazd_ElinDruidCallRain", T_HAZD_MOTES, "Call Rain"),
        ("Arc_Hazd_ElinDruidCorrosiveBlight", T_HAZD_MOTES, "Corrosive Blight"),
        ("Arc_Hazd_ElinDruidCreateWater", T_HAZD_SINK, "Create Water"),
        ("Arc_Hazd_ElinDruidCrystalArmor", T_HAZD_SINK, "Crystal Armor"),
        ("Arc_Hazd_ElinDruidCrystalGrowth", T_HAZD_MOTES, "Crystal Growth"),
        ("Arc_Hazd_ElinDruidCrystalTapLeyLine", T_HAZD_MOTES, "Tap Ley Line"),
        ("Arc_Hazd_ElinDruidDeadlyPoison", T_HAZD_MOTES, "Deadly Poison"),
        ("Arc_Hazd_ElinDruidDecayZone", T_HAZD_MOTES, "Decay Zone"),
        ("Arc_Hazd_ElinDruidDeepRoots", T_HAZD_MOTES, "Deep Roots"),
        ("Arc_Hazd_ElinDruidDreamZone", T_HAZD_WARP, "Dream Zone"),
        ("Arc_Hazd_ElinDruidEarthMeld", T_HAZD_SINK, "Earth Meld"),
        ("Arc_Hazd_ElinDruidEarthSymbiosis", T_HAZD_SINK, "Earth Symbiosis"),
        ("Arc_Hazd_ElinDruidEntangle", T_HAZD_MOTES, "Entangle"),
        ("Arc_Hazd_ElinDruidEntanglingVines", T_HAZD_MOTES, "Entangling Vines"),
        ("Arc_Hazd_ElinDruidEternalGrove", T_HAZD_MOTES, "Eternal Grove"),
        ("Arc_Hazd_ElinDruidEternalGroveSpell", T_HAZD_MOTES, "Eternal Grove"),
        ("Arc_Hazd_ElinDruidForestWalk", T_HAZD_MOTES, "Forest Walk"),
        ("Arc_Hazd_ElinDruidFungalGrowth", T_HAZD_MOTES, "Fungal Growth"),
        ("Arc_Hazd_ElinDruidFungalSpore", T_HAZD_MOTES, "Fungal Spore"),
        ("Arc_Hazd_ElinDruidGraspingVines", T_HAZD_SINK, "Grasping Vines"),
        ("Arc_Hazd_ElinDruidGroveBlessing", T_HAZD_MOTES, "Grove Blessing"),
        ("Arc_Hazd_ElinDruidGroveGuardian", T_HAZD_MOTES, "Grove Guardian"),
        ("Arc_Hazd_ElinDruidGroveRitual", T_HAZD_MOTES, "Grove Ritual"),
        ("Arc_Hazd_ElinDruidHealNature", T_HAZD_MOTES, "Nature's Healing"),
        ("Arc_Hazd_ElinDruidLifebloom", T_HAZD_MOTES, "Lifebloom"),
        ("Arc_Hazd_ElinDruidMajorWildshape", T_HAZD_MOTES, "Major Wildshape"),
        ("Arc_Hazd_ElinDruidMetalExtractMinerals", T_HAZD_SINK, "Extract Minerals"),
        ("Arc_Hazd_ElinDruidMetalMagneticField", T_HAZD_SINK, "Magnetic Field"),
        ("Arc_Hazd_ElinDruidMinorWildshape", T_HAZD_MOTES, "Minor Wildshape"),
        ("Arc_Hazd_ElinDruidMutatedPoison", T_HAZD_MOTES, "Mutated Poison"),
        ("Arc_Hazd_ElinDruidNatureCommunion", T_HAZD_MOTES, "Nature Communion"),
        ("Arc_Hazd_ElinDruidNatureWrath", T_HAZD_MOTES, "Nature's Wrath"),
        ("Arc_Hazd_ElinDruidPackHunt", T_HAZD_MOTES, "Pack Hunt"),
        ("Arc_Hazd_ElinDruidPlantCommune", T_HAZD_MOTES, "Plant Commune"),
        ("Arc_Hazd_ElinDruidPlantGrowth", T_HAZD_MOTES, "Plant Growth"),
        ("Arc_Hazd_ElinDruidPoisonCloud", T_HAZD_MOTES, "Poison Cloud"),
        ("Arc_Hazd_ElinDruidPoisonIvy", T_HAZD_MOTES, "Poison Ivy"),
        ("Arc_Hazd_ElinDruidPoisonMist", T_HAZD_MOTES, "Poison Mist"),
        ("Arc_Hazd_ElinDruidPoisonTouch", T_HAZD_MOTES, "Poison Touch"),
        ("Arc_Hazd_ElinDruidPoisonVineEntangle", T_HAZD_MOTES, "Poison Vine Entangle"),
        ("Arc_Hazd_ElinDruidPoisonWeapon", T_HAZD_MOTES, "Poison Weapon"),
        ("Arc_Hazd_ElinDruidPreparedRitual", T_HAZD_MOTES, "Prepared Ritual"),
        ("Arc_Hazd_ElinDruidRegenerate", T_HAZD_MOTES, "Regeneration"),
        ("Arc_Hazd_ElinDruidRot", T_HAZD_MOTES, "Rot"),
        ("Arc_Hazd_ElinDruidSeasonalRite", T_HAZD_MOTES, "Seasonal Rite"),
        ("Arc_Hazd_ElinDruidSeismicEarthquake", T_HAZD_SINK, "Earthquake"),
        ("Arc_Hazd_ElinDruidSeismicTremor", T_HAZD_SINK, "Tremor"),
        ("Arc_Hazd_ElinDruidSpiritCommunion", T_HAZD_MOTES, "Spirit Communion"),
        ("Arc_Hazd_ElinDruidSpiritGuide", T_HAZD_WARP, "Spirit Guide"),
        ("Arc_Hazd_ElinDruidSpreadingRot", T_HAZD_MOTES, "Spreading Rot"),
        ("Arc_Hazd_ElinDruidStackingVenom", T_HAZD_MOTES, "Stacking Venom"),
        ("Arc_Hazd_ElinDruidStoneBurrow", T_HAZD_SINK, "Burrow"),
        ("Arc_Hazd_ElinDruidStoneLowerEarth", T_HAZD_SINK, "Lower Earth"),
        ("Arc_Hazd_ElinDruidStonePetrify", T_HAZD_SINK, "Petrify"),
        ("Arc_Hazd_ElinDruidStonePillar", T_HAZD_SINK, "Stone Pillar"),
        ("Arc_Hazd_ElinDruidStoneRaiseEarth", T_HAZD_SINK, "Raise Earth"),
        ("Arc_Hazd_ElinDruidStoneSpikes", T_HAZD_SINK, "Stone Spikes"),
        ("Arc_Hazd_ElinDruidStoneWall", T_HAZD_SINK, "Stone Wall"),
        ("Arc_Hazd_ElinDruidStranglingVines", T_HAZD_MOTES, "Strangling Vines"),
        ("Arc_Hazd_ElinDruidSummonBear", T_HAZD_MOTES, "Summon Bear"),
        ("Arc_Hazd_ElinDruidSummonTreant", T_HAZD_MOTES, "Summon Treant"),
        ("Arc_Hazd_ElinDruidSummonWolf", T_HAZD_MOTES, "Summon Wolf"),
        ("Arc_Hazd_ElinDruidSunlight", T_HAZD_MOTES, "Sunlight"),
        ("Arc_Hazd_ElinDruidSymbioticBond", T_HAZD_MOTES, "Symbiotic Bond"),
        ("Arc_Hazd_ElinDruidTerrainMerge", T_HAZD_SINK, "Terrain Merge"),
        ("Arc_Hazd_ElinDruidThornWall", T_HAZD_MOTES, "Wall of Thorns"),
        ("Arc_Hazd_ElinDruidToxicBreath", T_HAZD_FLAME, "Toxic Breath"),
        ("Arc_Hazd_ElinDruidTreeSymbiosis", T_HAZD_MOTES, "Tree Symbiosis"),
        ("Arc_Hazd_ElinDruidVenomStrike", T_HAZD_MOTES, "Venom Strike"),
        ("Arc_Hazd_ElinDruidVenomousThorns", T_HAZD_MOTES, "Venomous Thorns"),
        ("Arc_Hazd_ElinDruidVerdantGrowth", T_HAZD_MOTES, "Verdant Growth"),
        ("Arc_Hazd_ElinDruidVineArmor", T_HAZD_MOTES, "Vine Armor"),
        ("Arc_Hazd_ElinDruidVineBridge", T_HAZD_MOTES, "Vine Bridge"),
        ("Arc_Hazd_ElinDruidVineGrasp", T_HAZD_MOTES, "Grasping Vines"),
        ("Arc_Hazd_ElinDruidVineLash", T_HAZD_MOTES, "Vine Lash"),
        ("Arc_Hazd_ElinDruidVineNet", T_HAZD_MOTES, "Vine Net"),
        ("Arc_Hazd_ElinDruidVineNetwork", T_HAZD_MOTES, "Vine Network"),
        ("Arc_Hazd_ElinDruidVineStorm", T_HAZD_MOTES, "Vine Storm"),
        ("Arc_Hazd_ElinDruidVineTrap", T_HAZD_WELL, "Vine Trap"),
        ("Arc_Hazd_ElinDruidVineWall", T_HAZD_MOTES, "Wall of Vines"),
        ("Arc_Hazd_ElinDruidWeatherRitual", T_HAZD_MOTES, "Weather Ritual"),
        ("Arc_Hazd_ElinDruidWeavingVines", T_HAZD_MOTES, "Weaving Vines"),
        ("Arc_Hazd_ElinDruidWildCall", T_HAZD_MOTES, "Wild Call"),
        ("Arc_Hazd_ElinDruidWindWalk", T_HAZD_MOTES, "Wind Walk"),
        ("Arc_Hazd_ElinDruidWither", T_HAZD_MOTES, "Wither"),
        ("Arc_Hazd_ElinEarthStoneShield", T_HAZD_SINK, "Stone Shield"),
        ("Arc_Hazd_ElinEarthTerraform", T_HAZD_SINK, "Terraform"),
        ("Arc_Hazd_ElinElementAbsoluteZero", T_HAZD_MOTES, "Absolute Zero"),
        ("Arc_Hazd_ElinElementBallLightning", T_HAZD_WARP, "Ball Lightning"),
        ("Arc_Hazd_ElinElementChainLightning", T_HAZD_WARP, "Chain Lightning"),
        ("Arc_Hazd_ElinElementFireLance", T_HAZD_FLAME, "Fire Lance"),
        ("Arc_Hazd_ElinElementFireWall", T_HAZD_FLAME, "Fire Wall"),
        ("Arc_Hazd_ElinElementFireball", T_HAZD_FLAME, "Fireball"),
        ("Arc_Hazd_ElinElementFreeze", T_HAZD_MOTES, "Freeze"),
        ("Arc_Hazd_ElinElementGlacialSpike", T_HAZD_WELL, "Glacial Spike"),
        ("Arc_Hazd_ElinElementIceBolt", T_HAZD_FLAME, "Ice Bolt"),
        ("Arc_Hazd_ElinElementIceShield", T_HAZD_SWIRL, "Ice Shield"),
        ("Arc_Hazd_ElinElementImmolate", T_HAZD_FLAME, "Immolate"),
        ("Arc_Hazd_ElinElementMagmaFlow", T_HAZD_SINK, "Magma Flow"),
        ("Arc_Hazd_ElinElementMeteor", T_HAZD_MOTES, "Meteor"),
        ("Arc_Hazd_ElinElementMjolnir", T_HAZD_WARP, "Mjolnir's Call"),
        ("Arc_Hazd_ElinElementPrimalChaos", T_HAZD_MOTES, "Primal Chaos"),
        ("Arc_Hazd_ElinElementShock", T_HAZD_MOTES, "Shock"),
        ("Arc_Hazd_ElinElementSteamBurst", T_HAZD_FLAME, "Steam Burst"),
        ("Arc_Hazd_ElinElementThunderclap", T_HAZD_WARP, "Thunderclap"),
        ("Arc_Hazd_ElinEtherAnchorBind", T_HAZD_MOTES, "Anchor Binding"),
        ("Arc_Hazd_ElinEtherApplyMutation", T_HAZD_MOTES, "Apply Ether Mutation"),
        ("Arc_Hazd_ElinEtherBreezeCalm", T_HAZD_MOTES, "Calm Ether Breeze"),
        ("Arc_Hazd_ElinEtherCalmingBreeze", T_HAZD_MOTES, "Calming Breeze"),
        ("Arc_Hazd_ElinEtherChannelStabilize", T_HAZD_MOTES, "Ether Stabilization Channel"),
        ("Arc_Hazd_ElinEtherGaleMutating", T_HAZD_WARP, "Mutating Ether Gale"),
        ("Arc_Hazd_ElinEtherGust", T_HAZD_MOTES, "Ether Gust"),
        ("Arc_Hazd_ElinEtherGustMinor", T_HAZD_MOTES, "Minor Ether Gust"),
        ("Arc_Hazd_ElinEtherHarvestMajor", T_HAZD_MOTES, "Major Ether Harvest"),
        ("Arc_Hazd_ElinEtherHarvestMinor", T_HAZD_MOTES, "Minor Ether Harvest"),
        ("Arc_Hazd_ElinEtherProvokeField", T_HAZD_MOTES, "Provoke Ether Field"),
        ("Arc_Hazd_ElinEtherSpellseedExtract", T_HAZD_MOTES, "SpellSeed Extraction"),
        ("Arc_Hazd_ElinEtherStabilizeAdvanced", T_HAZD_MOTES, "Advanced Ether Stabilization"),
        ("Arc_Hazd_ElinEtherStabilizeBasic", T_HAZD_MOTES, "Basic Ether Stabilization"),
        ("Arc_Hazd_ElinEtherStormCharged", T_HAZD_WARP, "Charged Ether Storm"),
        ("Arc_Hazd_ElinFireInfernoBurst", T_HAZD_FLAME, "Inferno Burst"),
        ("Arc_Hazd_ElinGeoscienceCoreSample", T_HAZD_FLAME, "Core Sample"),
        ("Arc_Hazd_ElinGeoscienceGeodeBurst", T_HAZD_SINK, "Geode Burst"),
        ("Arc_Hazd_ElinGeoscienceResonanceScan", T_HAZD_SINK, "Resonance Scan"),
        ("Arc_Hazd_ElinGeoscienceStratumWall", T_HAZD_SINK, "Stratum Wall"),
        ("Arc_Hazd_ElinGolemConstruct", T_HAZD_MOTES, "Animated Construct"),
        ("Arc_Hazd_ElinGolemancyCommand", T_HAZD_MOTES, "Direct Command"),
        ("Arc_Hazd_ElinGolemancyExplosion", T_HAZD_MOTES, "Golem Self-Destruct"),
        ("Arc_Hazd_ElinGolemancyOverdrive", T_HAZD_MOTES, "Golem Overdrive"),
        ("Arc_Hazd_ElinGolemancyReinforce", T_HAZD_MOTES, "Reinforce Golem"),
        ("Arc_Hazd_ElinGolemancyRepair", T_HAZD_MOTES, "Repair Golem"),
        ("Arc_Hazd_ElinGolemancyStoneFist", T_HAZD_SINK, "Stone Fist"),
        ("Arc_Hazd_ElinGolemancySummonClay", T_HAZD_MOTES, "Summon Clay Golem"),
        ("Arc_Hazd_ElinGolemancySummonIron", T_HAZD_MOTES, "Forge Iron Sentinel"),
        ("Arc_Hazd_ElinGolemancySummonStone", T_HAZD_SINK, "Summon Stone Warrior"),
        ("Arc_Hazd_ElinGolemancyTransfer", T_HAZD_MOTES, "Transfer Consciousness"),
        ("Arc_Hazd_ElinHybridBoneSpecterGolem", T_HAZD_WARP, "Bone Specter Golem"),
        ("Arc_Hazd_ElinHybridCrystalSkeleton", T_HAZD_WARP, "Crystal Skeleton"),
        ("Arc_Hazd_ElinHybridFrostBear", T_HAZD_SWIRL, "Frost Bear"),
        ("Arc_Hazd_ElinHybridIronThrall", T_HAZD_WARP, "Iron Thrall"),
        ("Arc_Hazd_ElinHybridMistyGrove", T_HAZD_MOTES, "Misty Grove"),
        ("Arc_Hazd_ElinHybridRitualStorm", T_HAZD_WARP, "Ritual Storm"),
        ("Arc_Hazd_ElinHybridSolarBloom", T_HAZD_MOTES, "Solar Bloom"),
        ("Arc_Hazd_ElinHybridStoneWraith", T_HAZD_WARP, "Stone Wraith"),
        ("Arc_Hazd_ElinHybridStormGrove", T_HAZD_MOTES, "Storm Grove"),
        ("Arc_Hazd_ElinHybridStormWolf", T_HAZD_WARP, "Storm Wolf"),
        ("Arc_Hazd_ElinHybridTornadoGrove", T_HAZD_MOTES, "Tornado Grove"),
        ("Arc_Hazd_ElinHybridVerdantRainSpell", T_HAZD_MOTES, "Verdant Rain"),
        ("Arc_Hazd_ElinIceFrostBarrier", T_HAZD_SWIRL, "Frost Barrier"),
        ("Arc_Hazd_ElinLightRadiantBurst", T_HAZD_WELL, "Radiant Burst"),
        ("Arc_Hazd_ElinLightningChainBolt", T_HAZD_WARP, "Chain Bolt"),
        ("Arc_Hazd_ElinManaBurst", T_HAZD_WELL, "Mana Burst"),
        ("Arc_Hazd_ElinManaChannelStream", T_HAZD_MOTES, "Mana Channel Stream"),
        ("Arc_Hazd_ElinManaReserveWard", T_HAZD_MOTES, "Mana Reserve Ward"),
        ("Arc_Hazd_ElinManaSiphonBolt", T_HAZD_MOTES, "Mana Siphon Bolt"),
        ("Arc_Hazd_ElinNecTemplateBindWraith", T_HAZD_WARP, "Bind Wraith"),
        ("Arc_Hazd_ElinNecTemplateCorruptionTransfer", T_HAZD_MOTES, "Transfer Corruption"),
        ("Arc_Hazd_ElinNecTemplateCurseDespair", T_HAZD_MOTES, "Curse of Despair"),
        ("Arc_Hazd_ElinNecTemplateRaiseGhoul", T_HAZD_MOTES, "Raise Ghoul"),
        ("Arc_Hazd_ElinNecTemplateRitualMassRaising", T_HAZD_MOTES, "Ritual of Mass Raising"),
        ("Arc_Hazd_ElinNecTemplateRotCloud", T_HAZD_MOTES, "Cloud of Rot"),
        ("Arc_Hazd_ElinNecTemplateSoulHarvestRitual", T_HAZD_MOTES, "Soul Harvest Ritual"),
        ("Arc_Hazd_ElinNecroAnimateDead", T_HAZD_MOTES, "Animate Dead"),
        ("Arc_Hazd_ElinNecroBoneGolem", T_HAZD_MOTES, "Call Bone Golem"),
        ("Arc_Hazd_ElinNecroBoneLance", T_HAZD_MOTES, "Bone Lance"),
        ("Arc_Hazd_ElinNecroBoneStorm", T_HAZD_WARP, "Bone Storm"),
        ("Arc_Hazd_ElinNecroCommandUndead", T_HAZD_MOTES, "Command Undead"),
        ("Arc_Hazd_ElinNecroCorpseExplosion", T_HAZD_MOTES, "Corpse Explosion"),
        ("Arc_Hazd_ElinNecroDeathKnight", T_HAZD_MOTES, "Summon Death Knight"),
        ("Arc_Hazd_ElinNecroDeathWard", T_HAZD_MOTES, "Death Ward"),
        ("Arc_Hazd_ElinNecroDeathsEmbrace", T_HAZD_MOTES, "Death's Embrace"),
        ("Arc_Hazd_ElinNecroDetectUndead", T_HAZD_MOTES, "Detect Undead"),
        ("Arc_Hazd_ElinNecroFingerOfDeath", T_HAZD_MOTES, "Finger of Death"),
        ("Arc_Hazd_ElinNecroLifeTap", T_HAZD_MOTES, "Life Tap"),
        ("Arc_Hazd_ElinNecroRaiseSkeleton", T_HAZD_MOTES, "Raise Skeleton"),
        ("Arc_Hazd_ElinNecroSoulRend", T_HAZD_WARP, "Soul Rend"),
        ("Arc_Hazd_ElinNecroSoulSight", T_HAZD_MOTES, "Soul Sight"),
        ("Arc_Hazd_ElinNecroSummonWraith", T_HAZD_MOTES, "Summon Wraith"),
        ("Arc_Hazd_ElinNecroUndeadFortitude", T_HAZD_MOTES, "Undead Fortitude"),
        ("Arc_Hazd_ElinNecroWither", T_HAZD_MOTES, "Wither"),
        ("Arc_Hazd_ElinNightmareCorruptionHorror", T_HAZD_MOTES, "Corruption Horror"),
        ("Arc_Hazd_ElinNightmareShadow", T_HAZD_MOTES, "Shadow Nightmare"),
        ("Arc_Hazd_ElinNoiseShout", T_HAZD_MOTES, "Shout"),
        ("Arc_Hazd_ElinNoiseSilenceWard", T_HAZD_MOTES, "Silence Ward"),
        ("Arc_Hazd_ElinNoiseSonarPulse", T_HAZD_MOTES, "Sonar Pulse"),
        ("Arc_Hazd_ElinPactAgonizingBlast", T_HAZD_WELL, "Agonizing Blast"),
        ("Arc_Hazd_ElinPactBestowCurse", T_HAZD_MOTES, "Bestow Curse"),
        ("Arc_Hazd_ElinPactDarkGift", T_HAZD_MOTES, "Dark Gift"),
        ("Arc_Hazd_ElinPactDarkVision", T_HAZD_MOTES, "Eldritch Sight"),
        ("Arc_Hazd_ElinPactDimensionDoor", T_HAZD_MOTES, "Dimension Door"),
        ("Arc_Hazd_ElinPactEldritchBlast", T_HAZD_FLAME, "Eldritch Blast"),
        ("Arc_Hazd_ElinPactHex", T_HAZD_MOTES, "Hex"),
        ("Arc_Hazd_ElinPactPatronIntervention", T_HAZD_MOTES, "Patron's Intervention"),
        ("Arc_Hazd_ElinPactSummonDemon", T_HAZD_MOTES, "Summon Lesser Demon"),
        ("Arc_Hazd_ElinPactSummonFamiliar", T_HAZD_MOTES, "Summon Familiar"),
        ("Arc_Hazd_ElinPollutionDump", T_HAZD_MOTES, "Pollution Dump"),
        ("Arc_Hazd_ElinPollutionPurge", T_HAZD_MOTES, "Pollution Purge"),
        ("Arc_Hazd_ElinPollutionSmogCloak", T_HAZD_MOTES, "Smog Cloak"),
        ("Arc_Hazd_ElinRitualAdvancedStabilize", T_HAZD_MOTES, "Advanced Ether Stabilization"),
        ("Arc_Hazd_ElinRitualBasicStabilize", T_HAZD_MOTES, "Basic Ether Stabilization"),
        ("Arc_Hazd_ElinRitualBindSpiritToGolem", T_HAZD_WARP, "Bind Spirit to Golem"),
        ("Arc_Hazd_ElinRitualBindThrall", T_HAZD_MOTES, "Bind Thrall"),
        ("Arc_Hazd_ElinRitualBlessing", T_HAZD_MOTES, "Ritual of Blessing"),
        ("Arc_Hazd_ElinRitualFieldDissipate", T_HAZD_MOTES, "Ether Field Dissipation"),
        ("Arc_Hazd_ElinRitualGolemElementalInfusion", T_HAZD_WARP, "Elemental Infusion"),
        ("Arc_Hazd_ElinRitualGolemEnhancement", T_HAZD_MOTES, "Golem Enhancement"),
        ("Arc_Hazd_ElinRitualGolemMasterwork", T_HAZD_MOTES, "Masterwork Transformation"),
        ("Arc_Hazd_ElinRitualMutationPurge", T_HAZD_MOTES, "Ether Mutation Purge"),
        ("Arc_Hazd_ElinRitualNightmareSeed", T_HAZD_MOTES, "Nightmare Seed"),
        ("Arc_Hazd_ElinRitualQuickStabilize", T_HAZD_MOTES, "Quick Ether Stabilization"),
        ("Arc_Hazd_ElinRitualSpellseedExtract", T_HAZD_MOTES, "SpellSeed Extraction Ritual"),
        ("Arc_Hazd_ElinRitualSummonBloodServant", T_HAZD_MOTES, "Summon Blood Servant"),
        ("Arc_Hazd_ElinRitualSummonElemental", T_HAZD_FLAME, "Summon Elemental"),
        ("Arc_Hazd_ElinRiverBlessing", T_HAZD_WARP, "River Blessing"),
        ("Arc_Hazd_ElinRiverBuildWeir", T_HAZD_MOTES, "Build Weir"),
        ("Arc_Hazd_ElinRiverCarveChannel", T_HAZD_SINK, "Carve Channel"),
        ("Arc_Hazd_ElinRiverConstructLock", T_HAZD_MOTES, "Construct Lock"),
        ("Arc_Hazd_ElinRiverDivertSpring", T_HAZD_MOTES, "Divert Spring"),
        ("Arc_Hazd_ElinRiverScourBed", T_HAZD_MOTES, "Scour Bed"),
        ("Arc_Hazd_ElinRiverSiltDeposit", T_HAZD_MOTES, "Silt Deposit"),
        ("Arc_Hazd_ElinRiverWhirlpoolCall", T_HAZD_MOTES, "Whirlpool Call"),
        ("Arc_Hazd_ElinRuneActivate", T_HAZD_MOTES, "Activate Runes"),
        ("Arc_Hazd_ElinRuneFireBurst", T_HAZD_FLAME, "Rune of Flames"),
        ("Arc_Hazd_ElinRuneIcePrison", T_HAZD_SWIRL, "Rune of Frost"),
        ("Arc_Hazd_ElinRuneInfernoCircle", T_HAZD_FLAME, "Inferno Circle"),
        ("Arc_Hazd_ElinRuneInscribe", T_HAZD_MOTES, "Inscribe Rune"),
        ("Arc_Hazd_ElinRuneLightningArc", T_HAZD_WARP, "Rune of Lightning"),
        ("Arc_Hazd_ElinRuneStormCall", T_HAZD_WARP, "Storm Rune Combination"),
        ("Arc_Hazd_ElinRuneTrapExplosive", T_HAZD_MOTES, "Explosive Rune Trap"),
        ("Arc_Hazd_ElinRuneWardElemental", T_HAZD_MOTES, "Elemental Ward"),
        ("Arc_Hazd_ElinRuneWardProtection", T_HAZD_MOTES, "Ward of Protection"),
        ("Arc_Hazd_ElinShadowWraith", T_HAZD_WARP, "Shadow Wraith"),
        ("Arc_Hazd_ElinSkeletonWarrior", T_HAZD_MOTES, "Skeleton Warrior"),
        ("Arc_Hazd_ElinSpectreEcho", T_HAZD_WARP, "Spectral Echo"),
        ("Arc_Hazd_ElinSpectreEtherealWalk", T_HAZD_MOTES, "Ethereal Walk"),
        ("Arc_Hazd_ElinSpectreGhostForm", T_HAZD_MOTES, "Ghost Form"),
        ("Arc_Hazd_ElinSpectreHaunt", T_HAZD_MOTES, "Haunt"),
        ("Arc_Hazd_ElinSpectrePhaseLance", T_HAZD_WARP, "Phase Lance"),
        ("Arc_Hazd_ElinSpectrePhaseShift", T_HAZD_WARP, "Phase Shift"),
        ("Arc_Hazd_ElinSpectrePhaseStep", T_HAZD_WARP, "Phase Step"),
        ("Arc_Hazd_ElinSpectrePossession", T_HAZD_MOTES, "Spectral Possession"),
        ("Arc_Hazd_ElinSpectreSpiritSight", T_HAZD_WARP, "Spirit Sight"),
        ("Arc_Hazd_ElinSpellfusionMerge", T_HAZD_WELL, "Spell Fusion Merge"),
        ("Arc_Hazd_ElinSpellfusionOverclock", T_HAZD_MOTES, "Fusion Overclock"),
        ("Arc_Hazd_ElinSpiritAnchor", T_HAZD_WARP, "Spirit Anchor"),
        ("Arc_Hazd_ElinSpiritBanish", T_HAZD_WARP, "Banish Spirit"),
        ("Arc_Hazd_ElinSpiritBinding", T_HAZD_WARP, "Spirit Binding"),
        ("Arc_Hazd_ElinSpiritCall", T_HAZD_WARP, "Spirit Call"),
        ("Arc_Hazd_ElinSpiritChannel", T_HAZD_WARP, "Spirit Channel"),
        ("Arc_Hazd_ElinSpiritCommune", T_HAZD_WARP, "Commune with Spirits"),
        ("Arc_Hazd_ElinSpiritPossessionAlly", T_HAZD_WARP, "Spirit Empowerment"),
        ("Arc_Hazd_ElinSpiritRend", T_HAZD_WARP, "Spirit Rend"),
        ("Arc_Hazd_ElinSpiritStrike", T_HAZD_WARP, "Spirit Strike"),
        ("Arc_Hazd_ElinSpiritWard", T_HAZD_WARP, "Spirit Ward"),
        ("Arc_Hazd_ElinStoneGolem", T_HAZD_SINK, "Stone Golem"),
        ("Arc_Hazd_ElinSummonSkeleton", T_HAZD_MOTES, "Summon Skeleton"),
        ("Arc_Hazd_ElinTechDeployTurret", T_HAZD_MOTES, "Deploy Turret"),
        ("Arc_Hazd_ElinTechEmp", T_HAZD_WELL, "EMP Burst"),
        ("Arc_Hazd_ElinTechFabricate", T_HAZD_MOTES, "Fabricate Device"),
        ("Arc_Hazd_ElinTechForceField", T_HAZD_MOTES, "Force Field"),
        ("Arc_Hazd_ElinTechHologram", T_HAZD_MOTES, "Holographic Decoy"),
        ("Arc_Hazd_ElinTechLaser", T_HAZD_FLAME, "Laser Beam"),
        ("Arc_Hazd_ElinTechNaniteSwarm", T_HAZD_MOTES, "Nanite Swarm"),
        ("Arc_Hazd_ElinTechOverclock", T_HAZD_MOTES, "Overclock"),
        ("Arc_Hazd_ElinTechPlasmaBolt", T_HAZD_FLAME, "Plasma Bolt"),
        ("Arc_Hazd_ElinTechRailgun", T_HAZD_FLAME, "Railgun"),
        ("Arc_Hazd_ElinTechRepairBot", T_HAZD_MOTES, "Repair Bot"),
        ("Arc_Hazd_ElinTechScanner", T_HAZD_MOTES, "Scanner Drone"),
        ("Arc_Hazd_ElinTechShockGrenade", T_HAZD_MOTES, "Shock Grenade"),
        ("Arc_Hazd_ElinTechTeslaCoil", T_HAZD_MOTES, "Tesla Coil"),
        ("Arc_Hazd_ElinTechTrap", T_HAZD_MOTES, "Deploy Trap"),
        ("Arc_Hazd_ElinTerrainAnchor", T_HAZD_SINK, "Terrain Anchor"),
        ("Arc_Hazd_ElinTerrainChannel", T_HAZD_SINK, "Terrain Channel"),
        ("Arc_Hazd_ElinTerrainFill", T_HAZD_SINK, "Terrain Fill"),
        ("Arc_Hazd_ElinTerrainSculpt", T_HAZD_SINK, "Terrain Sculpt"),
        ("Arc_Hazd_ElinTerrainSurfaceAlter", T_HAZD_SINK, "Surface Alter"),
        ("Arc_Hazd_ElinTerrainTerraformRitual", T_HAZD_SINK, "Terraform Ritual"),
        ("Arc_Hazd_ElinVenusMaw", T_HAZD_MOTES, "Venus Maw"),
        ("Arc_Hazd_ElinVenusMawAncient", T_HAZD_MOTES, "Ancient Venus Maw"),
        ("Arc_Hazd_ElinVenusMawToxic", T_HAZD_MOTES, "Toxic Venus Maw"),
        ("Arc_Hazd_ElinVisionMark", T_HAZD_MOTES, "Mark Target"),
        ("Arc_Hazd_ElinVisionReveal", T_HAZD_MOTES, "Reveal Field"),
        ("Arc_Hazd_ElinVisionScry", T_HAZD_MOTES, "Scry"),
        ("Arc_Hazd_ElinWaterTidalStep", T_HAZD_MOTES, "Tidal Step"),
        ("Arc_Hazd_ElinWeatherBlizzard", T_HAZD_MOTES, "Blizzard"),
        ("Arc_Hazd_ElinWeatherCallRain", T_HAZD_MOTES, "Call Rain"),
        ("Arc_Hazd_ElinWeatherCallStorm", T_HAZD_WARP, "Call Storm"),
        ("Arc_Hazd_ElinWeatherChainLightning", T_HAZD_WARP, "Chain Lightning"),
        ("Arc_Hazd_ElinWeatherFlood", T_HAZD_MOTES, "Flash Flood"),
        ("Arc_Hazd_ElinWeatherFogBank", T_HAZD_MOTES, "Summon Fog"),
        ("Arc_Hazd_ElinWeatherGaleForce", T_HAZD_MOTES, "Gale Force"),
        ("Arc_Hazd_ElinWeatherHeatwave", T_HAZD_MOTES, "Heat Wave"),
        ("Arc_Hazd_ElinWeatherIceStorm", T_HAZD_WARP, "Ice Storm"),
        ("Arc_Hazd_ElinWeatherLightningStrike", T_HAZD_WARP, "Lightning Strike"),
        ("Arc_Hazd_ElinWildformBearMajor", T_HAZD_MOTES, "Bear Form"),
        ("Arc_Hazd_ElinWildformBirdMinor", T_HAZD_MOTES, "Bird Form"),
        ("Arc_Hazd_ElinWildformCatMinor", T_HAZD_MOTES, "Cat Form"),
        ("Arc_Hazd_ElinWildformDragonPrimal", T_HAZD_FLAME, "Dragon Form"),
        ("Arc_Hazd_ElinWildformElementalPrimal", T_HAZD_MOTES, "Elemental Form"),
        ("Arc_Hazd_ElinWildformPhoenixPrimal", T_HAZD_FLAME, "Phoenix Form"),
        ("Arc_Hazd_ElinWildformTigerMajor", T_HAZD_MOTES, "Tiger Form"),
        ("Arc_Hazd_ElinWildformTreantMajor", T_HAZD_MOTES, "Treant Form"),
        ("Arc_Hazd_ElinWildformWolfMinor", T_HAZD_MOTES, "Wolf Form"),
        ("Arc_Hazd_ElinWindTempestRush", T_HAZD_MOTES, "Tempest Rush"),
        ("Arc_Hazd_ElinWispAnchor", T_HAZD_MOTES, "Wisp Anchor"),
        ("Arc_Hazd_ElinWispBeacon", T_HAZD_MOTES, "Wisp Beacon"),
        ("Arc_Hazd_ElinWispChannelLight", T_HAZD_MOTES, "Channel Light"),
        ("Arc_Hazd_ElinWispEcho", T_HAZD_WARP, "Echo Wisp"),
        ("Arc_Hazd_ElinWispEvolution", T_HAZD_MOTES, "Wisp Evolution"),
        ("Arc_Hazd_ElinWispExplosion", T_HAZD_MOTES, "Wisp Explosion"),
        ("Arc_Hazd_ElinWispFusion", T_HAZD_MOTES, "Wisp Fusion"),
        ("Arc_Hazd_ElinWispLink", T_HAZD_MOTES, "Wisp Link"),
        ("Arc_Hazd_ElinWispLumenGuard", T_HAZD_MOTES, "Lumen Guard"),
        ("Arc_Hazd_ElinWispPossession", T_HAZD_MOTES, "Wisp Possession"),
        ("Arc_Hazd_ElinWispRelay", T_HAZD_MOTES, "Wisp Relay"),
        ("Arc_Hazd_ElinWispRitualConduit", T_HAZD_MOTES, "Ritual Conduit"),
        ("Arc_Hazd_ElinWispScout", T_HAZD_MOTES, "Wisp Scout"),
        ("Arc_Hazd_ElinWispScoutElite", T_HAZD_WARP, "Elite Wisp Scout"),
        ("Arc_Hazd_ElinWispShield", T_HAZD_MOTES, "Wisp Shield"),
        ("Arc_Hazd_ElinWispStorm", T_HAZD_WARP, "Wisp Storm"),
        ("Arc_Hazd_ElinWispSummonFire", T_HAZD_FLAME, "Summon Fire Wisp"),
        ("Arc_Hazd_ElinWispSummonLight", T_HAZD_MOTES, "Summon Light Wisp"),
        ("Arc_Hazd_ElinWispSummonPrismatic", T_HAZD_MOTES, "Summon Prismatic Wisp"),
        ("Arc_Hazd_ElinWispSummonShadow", T_HAZD_MOTES, "Summon Shadow Wisp"),
        ("Arc_Hazd_ElinWispSummonStorm", T_HAZD_WARP, "Summon Storm Wisp"),
        # --- ELIN_HAZD_FACTORY_END ---
        ("Arc_Hazd_OptFurnaceBreath", T_HAZD_WARP, "Furnace Breath"),
        ("Arc_Hazd_OptRatchet", T_HAZD_WARP, "Ratchet Bind"),
        ("Arc_Hazd_OptGlyphLatch", T_HAZD_WARP, "Glyph Latch"),
        ("Arc_Hazd_OptWatchbeam", T_HAZD_WARP, "Watchbeam"),
        ("Arc_Hazd_OptBreachMark", T_HAZD_WARP, "Breach Mark"),
        ("Arc_Hazd_OptCoverFan", T_HAZD_WARP, "Cover Fan"),
        ("Arc_Hazd_OptSuppressLane", T_HAZD_WARP, "Suppress Lane"),
        ("Arc_Hazd_OptUmbraPool", T_HAZD_WELL, "Umbra Pool"),
        ("Arc_Hazd_OptStarNail", T_HAZD_FLAME, "Star Nail"),
        ("Arc_Hazd_OptEclipseShutter", T_HAZD_WARP, "Eclipse Shutter"),
        ("Arc_Hazd_OptHardlightFence", T_HAZD_WARP, "Hardlight Fence"),
        ("Arc_Hazd_OptMirrorShard", T_HAZD_FLAME, "Mirror Shard"),
        ("Arc_Hazd_OptIonShear", T_HAZD_WARP, "Ion Shear"),
        ("Arc_Hazd_OptCograil", T_HAZD_FLAME, "Cograil"),
        ("Arc_Hazd_OptMainspring", T_HAZD_WARP, "Mainspring Trap"),
        ("Arc_Hazd_OptPilotSeal", T_HAZD_WARP, "Pilot Seal"),
        ("Arc_Hazd_OptSigilNest", T_HAZD_WARP, "Sigil Nest"),
        ("Arc_Hazd_OptOathwire", T_HAZD_WARP, "Oathwire"),
        ("Arc_Hazd_OptKillbox", T_HAZD_WARP, "Killbox"),
        ("Arc_Hazd_OptLumenSpike", T_HAZD_FLAME, "Lumen Spike"),
        ("Arc_Hazd_OptShadowHinge", T_HAZD_WARP, "Shadow Hinge"),
        ("Arc_Hazd_OptPrismWard", T_HAZD_WARP, "Prism Ward"),
        ("Arc_Hazd_OptBeaconStake", T_HAZD_WARP, "Beacon Stake"),
        ("Arc_Hazd_OptPressureLid", T_HAZD_WARP, "Pressure Lid"),
        ("Arc_Hazd_OptCryoTooth", T_HAZD_FLAME, "Cryo Tooth"),
        ("Arc_Hazd_OptGravTether", T_HAZD_WARP, "Grav Tether"),
        ("Arc_Hazd_OptStaticLattice", T_HAZD_WARP, "Static Lattice"),
        ("Arc_Hazd_ElectricOrb", T_HAZD_MOTES, "Electric Orb"),
        ("Arc_Hazd_MiniTwister", T_HAZD_WARP, "Mini Twister"),
        ("Arc_Hazd_WaterSplash", T_HAZD_MOTES, "Water Splash"),
        ("Arc_Hazd_WaterBolt", T_HAZD_MOTES, "Water Bolt"),
        ("Arc_Hazd_WaterJet", T_HAZD_MOTES, "Water Jet"),
        ("Arc_Hazd_SplashStep", T_HAZD_MOTES, "Splash Step"),
        ("Arc_Hazd_GeyserBurst", T_HAZD_WELL, "Geyser Burst"),
        ("Arc_Hazd_Undertow", T_HAZD_SINK, "Undertow"),
        ("Arc_Hazd_WaterVortex", T_HAZD_SWIRL, "Water Vortex"),
        ("Arc_Hazd_WhirlpoolBlast", T_HAZD_SWIRL, "Whirlpool Blast"),
        ("Arc_Hazd_TidalWave", T_HAZD_WELL, "Tidal Wave"),
        ("Arc_Hazd_Deluge", T_HAZD_WELL, "Deluge"),
        ("Arc_Hazd_Mistform", T_HAZD_MOTES, "Mistform"),
        ("Arc_Hazd_BrineSkin", T_HAZD_MOTES, "Brine Skin"),
        ("Arc_Hazd_Riptide", T_HAZD_MOTES, "Riptide"),
        ("Arc_Hazd_SummonWaterElemental", T_HAZD_MOTES, "Summon Water Elemental"),
        ("Arc_Hazd_FlashFreeze", T_HAZD_WARP, "Flash Freeze"),
        ("Arc_Hazd_IceLance", T_HAZD_WARP, "Ice Lance"),
        ("Arc_Hazd_FogBank", T_HAZD_MOTES, "Fog Bank"),
		("Arc_Hazd_SteamBurst", T_HAZD_WARP, "Steam Burst"),
        ("Arc_Hazd_Waterfall", T_HAZD_WELL, "Waterfall"),
        ("Arc_Hazd_Icefall", T_HAZD_WARP, "Icefall"),
        ("Arc_Hazd_BurgeoningGrowth", T_HAZD_MOTES, "Burgeoning Growth"),
        ("Arc_Hazd_HostOfChains", T_HAZD_MOTES, "Host of Chains"),
        ("Arc_Hazd_ChargedRunes", T_HAZD_MOTES, "Charged Runes"),
        ("Arc_Hazd_Wildmagic", T_HAZD_WARP, "Wildmagic"),
        ("Arc_Hazd_Hydra", T_HAZD_MOTES, "Hydra"),
        ("Arc_Hazd_Sphere", T_HAZD_MOTES, "Demolition Sphere"),
        ("Arc_Hazd_Ally", T_HAZD_MOTES, "Ship Companion"),
        ("Arc_Hazd_Brood", T_HAZD_MOTES, "Ship Brood"),
        ("Arc_Hazd_LivingBolt", T_HAZD_MOTES, "Living Bolt"),
        ("Arc_Hazd_ClusterBomb", T_HAZD_MOTES, "Cluster Bomb"),
        ("Arc_Hazd_LobbingGrenade", T_HAZD_MOTES, "Lobbing Spell Grenade"),
        ("Arc_Hazd_RatSwarm", T_HAZD_MOTES, "Rat Swarm"),
    ):
        rec = out.add(factory_hazd(tpl[template], edid, next_id(), name))
        mesh = HAZD_MESH.get(edid)
        if mesh:
            mesh_path = DATA / "Meshes" / "ArcaneConduit" / mesh
            if mesh_path.is_file():
                rec.set_sub(b"MODL", cstr(f"ArcaneConduit\\{mesh}"))
                print(f"  wired ArcaneConduit\\{mesh} -> HAZD {edid}")
        if edid in ("Arc_Hazd_Sphere", "Arc_Hazd_Ally", "Arc_Hazd_Brood"):
            set_float(rec, b"DNAM", 56, 3600.0)
            set_u32(rec, b"DNAM", 40, 0)
        if edid == "Arc_Hazd_LivingBolt":
            set_float(rec, b"DNAM", 56, 4.0)
            set_u32(rec, b"DNAM", 40, 0)

    # --- Emberbloom detonation visuals -----------------------------------
    # Audiovisual only. The plugin measures the blast and applies the damage
    # and knockback itself, so leaving any on the record would bill twice --
    # and silently, because the engine would apply it with no log.
    for edid, template in (
        ("Arc_Expl_Bloom_Sm", T_EXPL_SM),
        ("Arc_Expl_Bloom_Md", T_EXPL_MD),
        ("Arc_Expl_Bloom_Lg", T_EXPL_LG),
    ):
        out.add(factory_expl(
            tpl[template], edid, next_id(), "", damage=0.0, force=0.0,
        ))

    # --- Fireburst explosion ---------------------------------------------
    fireburst_expl = out.add(factory_expl(
        tpl[T_EXPL],
        "Arc_Expl_Fireburst",
        next_id(),
        "Fireburst",
        damage=45.0,
        force=120.0,
        inner_radius=90.0,
        outer_radius=240.0,
        is_radius=240.0,
    ))

    # --- Fireburst projectile --------------------------------------------
    fireburst_proj = out.add(factory_proj(
        tpl[T_PROJ],
        "Arc_Proj_Fireburst",
        next_id(),
        "Fireburst",
        explosion=fireburst_expl.form_id,
        speed=2600.0,
        range=4000.0,
    ))

    # --- Arcane Conduit weapon -------------------------------------------
    cell_ammo = tpl[T_AMMO]
    weap = out.add(clone(tpl[T_WEAP], edid="Arc_Weap_Conduit", form_id=next_id()))
    delocalize(
        weap,
        full="Arcane Conduit",
        desc=(
            "An arcane-science spell loom: Spell Loom Spine, Aether Grip, and "
            "crystal Conduit Barrel. It projects condensed spell-energy rather "
            "than ballistic ammo. Built at a weapon workbench from exotic "
            "materials. Firing spends Arcane Essence from the internal "
            "reservoir and a fuse cell only occasionally; load standard "
            "Particle Fuse Light cells. Accepts conduit modifications at a "
            "weapon workbench."
        ),
    )
    set_form(weap, b"WAM2", WAM2_AMMO, cell_ammo.form_id)
    set_form(weap, b"WAM2", WAM2_PROJ, fireburst_proj.form_id)
    ap_replaced, ap_appended = rewrite_weap_appr(
        weap,
        {
            _VANILLA_AP["receiver"]: ap_spine.form_id,
            _VANILLA_AP["barrel"]: ap_barrel.form_id,
            _VANILLA_AP["grip"]: ap_grip.form_id,
            _VANILLA_AP["mag"]: ap_mag.form_id,
            _VANILLA_AP["internal"]: ap_weave.form_id,
        },
        extra=[ap_cell.form_id, ap_rods.form_id, ap_focus.form_id],
    )
    print(
        f"  APPR rewired: {ap_replaced} replaced, {ap_appended} appended "
        f"(Cell/Rods/Focus); Laser/Muzzle/Scope/Legendary left vanilla"
    )
    set_form(weap, b"WAM2", WAM2_AMMOLIST, 0)  # no levelled-loot ammo list
    set_u32(weap, b"WAM2", WAM2_MAGSIZE, 8)
    add_keyword(weap, kw_conduit.form_id)

    # --- Starborn Solar Lance (ship GBFM) --------------------------------
    # Cloned from the vanilla Guardian Solar Flare beam so it keeps ship-builder
    # attach data. Star Power drain + Arc_Spell_Solarlance live in ShipWeaponPowers.
    solar_lance = out.add(clone(
        tpl[T_SHIP_SOLAR],
        edid="Arc_GBFM_SolarLance",
        form_id=next_id(),
    ))
    delocalize(
        solar_lance,
        full="Solar Lance",
        desc=(
            "A Starborn secondary mount. The beam is the engine's Solar Flare; "
            "the pilot's Star Power pays for the Conduit overlay. Not Essence, "
            "not ship reactor."
        ),
    )

    # --- Controller quest (hosts the Papyrus reservoir script) -------------
    qust = out.add(
        quest(
            "Arc_Quest_Controller",
            next_id(),
            vmad=build_vmad(
                CONTROLLER_SCRIPT,
                [
                    ("EssenceAV", PROP_OBJECT, av.form_id),
                    ("EssenceCharge", PROP_OBJECT, cell_ammo.form_id),
                    ("ConduitWeapon", PROP_OBJECT, weap.form_id),
                    ("MaxEssence", PROP_FLOAT, 100.0),
                    ("RegenPerTick", PROP_FLOAT, 4.0),
                    ("TickInterval", PROP_FLOAT, 5.0),
                    ("EssencePerCharge", PROP_FLOAT, 10.0),
                    ("CastStrain", PROP_FLOAT, 6.0),
                    ("RefillUpTo", PROP_INT32, 0),
                    ("VerboseLogging", PROP_BOOL, False),
                ],
            ),
        )
    )

    # --- Crafting recipes -------------------------------------------------
    out.add(
        cobj(
            "co_Arc_Weap_Conduit",
            next_id(),
            workbench=KW_BENCH_WEAPON,
            created=weap.form_id,
            count=1,
            components=[
                (RES_CAELUMITE, 2),
                (RES_ALDUMITE, 2),
                (RES_ZEROWIRE, 3),
                (RES_MAGNET, 2),
                (RES_POSITRON, 1),
            ],
        )
    )

    magitech_melee = emit_magitech_melee(
        out.add,
        next_id,
        workbench=KW_BENCH_WEAPON,
        res_wire=RES_ZEROWIRE,
        res_magnet=RES_MAGNET,
        res_heavy=RES_ALDUMITE,
    )
    print(
        f"  Magi-Tech melee  {len(magitech_melee)} WEAPs from sfform.weap "
        f"(whip/flail/nunchaku/rope/chain — not clones, not SPELs)"
    )

    # --- DEST construct body ----------------------------------------------
    # Appended last so every earlier FormID stays put. DEST health is raised
    # so a construct survives more than one bullet; VMAD is ours so OnDestroyed
    # can convert leftover essence. The DSTD explosion FormID is already zero
    # on the template, which is why this box was chosen over a fire extinguisher.
    construct = out.add(
        clone(tpl[T_ACTI_CONSTRUCT], edid="Arc_ACTI_Construct", form_id=next_id())
    )
    set_u32(construct, b"DEST", DEST_HEALTH, CONSTRUCT_HEALTH)
    construct.set_sub(b"VMAD", build_vmad(CONSTRUCT_SCRIPT, []))

    # Unique Conduit kitbash. Connect points live on our NIFs (C-Spine /
    # P-Barrel / P-Grip / P-Cell / P-Mag), not on a BigBang dummy.
    # OMOD EditorIDs match conduit_omod_ids / export_partmods.py [PartMods].
    parts_cat = _load_parts_catalog()
    spine_variants = list(parts_cat.get("spine") or [])
    default_spine_id = "weave_bay"
    if spine_variants:
        default_spine_id = next(
            (
                s["id"]
                for s in spine_variants
                if s.get("default_obts") or s.get("id") == "weave_bay"
            ),
            spine_variants[0]["id"],
        )

    def _wire_piece_omod(
        *,
        mesh_rel: str,
        mesh_file: Path,
        template: str,
        edid: str,
        full: str,
        desc: str,
        attach: Record,
        swap_obts: bool = True,
        also_swap: list | None = None,
        set_weap_modl: bool = False,
    ) -> Record | None:
        if not mesh_file.is_file():
            print(f"  no {mesh_file.name} yet; skip {edid}")
            return None
        rec = out.add(clone(tpl[template], edid=edid, form_id=next_id()))
        delocalize(rec, full=full, desc=desc)
        rec.set_sub(b"MODL", cstr(mesh_rel))
        rec.set_sub(b"MNAM", struct.pack("<I", kw_conduit.form_id))
        if not patch_omod_attach(rec, attach.form_id):
            print(f"  !! could not patch attach on {edid}")
        swapped = 0
        if swap_obts:
            swapped = replace_form(weap, b"OBTS", tpl[template].form_id, rec.form_id)
            for extra in also_swap or []:
                swapped += replace_form(weap, b"OBTS", tpl[extra].form_id, rec.form_id)
        if set_weap_modl:
            weap.set_sub(b"MODL", cstr(mesh_rel))
            weap.set_sub(b"MOD4", cstr(mesh_rel))
        # Weapon-bench recipe so catalog variants are installable, not just
        # named overlays for Parts::Adapt when already seated in OBTS.
        out.add(
            cobj(
                f"co_{edid}",
                next_id(),
                workbench=KW_BENCH_WEAPON,
                created=rec.form_id,
                count=1,
                components=[(RES_ZEROWIRE, 1), (RES_CAELUMITE, 1)],
                desc=desc,
            )
        )
        print(
            f"  wired {mesh_rel} -> OMOD {rec.form_id:08X} {edid} "
            f"({swapped} OBTS swap(s); {attach.editor_id})"
        )
        return rec

    def _desc_for(item: dict, fallback: str) -> str:
        mutates = item.get("mutates") or ""
        cost = item.get("cost") or ""
        visual = item.get("visual") or ""
        bits = [b for b in (visual, mutates, f"Cost: {cost}" if cost else "") if b]
        return " ".join(bits) or fallback

    def _wire_catalog_slot(
        *,
        kind: str,
        catalog_key: str,
        mesh_rel: str,
        mesh_file: Path,
        template: str,
        attach: Record,
        stock_id: str | None,
        stock_name: str,
        stock_desc: str,
        swap_obts_stock: bool,
        also_swap: list | None = None,
        set_weap_modl_stock: bool = False,
        extras: list[dict] | None = None,
    ) -> None:
        """Emit stock OMOD (if needed) + one OMOD per catalog variant."""
        items = list(parts_cat.get(catalog_key) or [])
        if extras:
            items = extras + items
        seen: set[str] = set()
        # Synthetic stock row when catalog has no "standard" (barrel/grip).
        if stock_id is not None and not any(i.get("id") == stock_id for i in items):
            items.insert(
                0,
                {"id": stock_id, "name": stock_name, "mutates": stock_desc, "cost": ""},
            )
        if not mesh_file.is_file():
            print(f"  no {mesh_file.name} yet; leaving {kind} art")
            return
        for item in items:
            vid = item.get("id")
            if not vid or vid in seen or item.get("unequipped"):
                continue
            seen.add(vid)
            edid = omod_edid(kind, vid, default_spine=default_spine_id)
            slot_for_mesh = {
                "spine": "spine",
                "barrel": "barrel",
                "grip": "grip",
                "mag": "mag",
                "weave": "weave",
                "cell": "cell",
                "rods": "rods",
                "focus": "focus",
            }[kind]
            v_rel, v_file = _variant_mesh(slot_for_mesh, item, mesh_rel, mesh_file)
            is_stock = stock_id is not None and vid == stock_id
            _wire_piece_omod(
                mesh_rel=v_rel,
                mesh_file=v_file,
                template=template,
                edid=edid,
                full=(item.get("name") or stock_name) if is_stock else (item.get("name") or edid),
                desc=_desc_for(item, stock_desc),
                attach=attach,
                swap_obts=bool(swap_obts_stock and is_stock),
                also_swap=also_swap if is_stock else None,
                set_weap_modl=bool(set_weap_modl_stock and is_stock),
            )

    # Spine (receiver) — Arc_OMOD_Receiver stock + Arc_OMOD_Spine_* variants
    _wire_catalog_slot(
        kind="spine",
        catalog_key="spine",
        mesh_rel=CONDUIT_MESH,
        mesh_file=CONDUIT_MESH_FILE,
        template=T_OMOD_RECEIVER,
        attach=ap_spine,
        stock_id=default_spine_id,
        stock_name="Conduit Loom Spine",
        stock_desc="Hex lattice loom spine / weave bay chassis.",
        swap_obts_stock=True,
        set_weap_modl_stock=True,
    )
    # Barrel — Arc_OMOD_Barrel stock + Arc_OMOD_Barrel_* catalog
    _wire_catalog_slot(
        kind="barrel",
        catalog_key="barrels",
        mesh_rel=CONDUIT_BARREL,
        mesh_file=CONDUIT_BARREL_FILE,
        template=T_OMOD_BARREL,
        attach=ap_barrel,
        stock_id="standard",
        stock_name="Crystal Channel (stock)",
        stock_desc=(
            "Hollow spellglass Conduit Barrel — spell-matter reactor "
            "channel with guide rails and expansion rings. Not a ballistic barrel."
        ),
        swap_obts_stock=True,
        also_swap=[T_OMOD_BARREL_EXTENDED],
    )
    # Grip — Arc_OMOD_Grip stock + catalog variants
    _wire_catalog_slot(
        kind="grip",
        catalog_key="grip",
        mesh_rel=CONDUIT_GRIP,
        mesh_file=CONDUIT_GRIP_FILE,
        template=T_OMOD_GRIP,
        attach=ap_grip,
        stock_id="standard",
        stock_name="Aether Grip",
        stock_desc=(
            "Pointing-finger Magi-Tech trigger lever + fire-plate pad. "
            "Equinox-style rear fire hand for the Conduit loom."
        ),
        swap_obts_stock=True,
    )
    # Mag
    _wire_catalog_slot(
        kind="mag",
        catalog_key="mag",
        mesh_rel=CONDUIT_MAG,
        mesh_file=CONDUIT_MAG_FILE,
        template=T_OMOD_MAG,
        attach=ap_mag,
        stock_id="standard",
        stock_name="Caster Mag Cassette",
        stock_desc="Stacked condensed-arcane spell wafers. Forward support handguard with the energy cell.",
        swap_obts_stock=True,
    )
    # Weave plates (Mk + corruption) — shared mesh, distinct EditorIDs for PartMods
    _wire_catalog_slot(
        kind="weave",
        catalog_key="weave",
        mesh_rel=CONDUIT_WEAVE,
        mesh_file=CONDUIT_WEAVE_FILE,
        template=T_OMOD_INTERNAL,
        attach=ap_weave,
        stock_id="mk1_plate",
        stock_name="Mk I Weave Plate",
        stock_desc="Swappable internal spell-grid plate on ap_Arc_Conduit_Weave.",
        swap_obts_stock=True,
    )
    # Energy cell — not in default OBTS
    _wire_catalog_slot(
        kind="cell",
        catalog_key="energy_cell",
        mesh_rel=CONDUIT_CELL,
        mesh_file=CONDUIT_CELL_FILE,
        template=T_OMOD_MAG,
        attach=ap_cell,
        stock_id="core_cell",
        stock_name="Core Cell",
        stock_desc=(
            "Fat crystal power cell (essence, not ammo). Uses ap_Arc_Conduit_Cell; "
            "not in default OBTS yet — equip at the workbench."
        ),
        swap_obts_stock=False,
    )
    # Rods — bench / workbench only
    _wire_catalog_slot(
        kind="rods",
        catalog_key="rods",
        mesh_rel=CONDUIT_RODS,
        mesh_file=CONDUIT_RODS_FILE,
        template=T_OMOD_INTERNAL,
        attach=ap_rods,
        stock_id=None,
        stock_name="Conduit Rods",
        stock_desc="Conduit rod turbine variant. Not in default OBTS.",
        swap_obts_stock=False,
    )
    # Focus caps — muzzle hardware; EditorIDs Arc_OMOD_Focus_*
    _wire_catalog_slot(
        kind="focus",
        catalog_key="focus",
        mesh_rel=CONDUIT_FOCUS,
        mesh_file=CONDUIT_FOCUS_FILE,
        template=T_OMOD_INTERNAL,
        attach=ap_focus,
        stock_id=None,
        stock_name="Conduit Focus Cap",
        stock_desc=(
            "Field-suspended muzzle cap on P-Focus / C-Focus. Gun hardware "
            "only — bore throttle, byproduct vent/recycle, cast-tell damp."
        ),
        swap_obts_stock=False,
    )

    # --- Chaos Anchorage (appended last so earlier FormIDs stay put) ------
    def _formid(sig: str, edid: str) -> int:
        for rec in out.records.get(sig, []):
            if rec.editor_id == edid:
                return rec.form_id
        return 0

    warp_hazd = _formid("HAZD", "Arc_Hazd_Warp")
    rift_hazd = _formid("HAZD", "Arc_Hazd_DimRift")
    sink_hazd = _formid("HAZD", "Arc_Hazd_Sink")
    well_hazd = _formid("HAZD", "Arc_Hazd_Well")
    if not warp_hazd and not rift_hazd:
        print("  !! no Arc_Hazd_Warp / Arc_Hazd_DimRift — edge curtain REFRs skipped")
    space_cell, persist_refs, temp_refs = emit_anchorage(
        out.add,
        next_id,
        warp_hazard=warp_hazd,
        rift_hazard=rift_hazd,
        sink_hazard=sink_hazd,
        well_hazard=well_hazd,
    )
    print(
        f"  Chaos Anchorage cell {space_cell.form_id:08X}  "
        f"{len(persist_refs)} persistent REFRs  "
        f"({sum(1 for r in persist_refs if r.editor_id.startswith('Arc_REFR_EdgeWarp_'))} edge HAZDs, "
        f"{sum(1 for r in persist_refs if r.editor_id.startswith('Arc_REFR_Tooth_'))} teeth)"
    )
    veil = next((r for r in out.records.get("PNDT", []) if r.editor_id == "Arc_Pndt_VeilNursery"), None)
    if veil:
        print(
            f"  Veil Nursery {veil.form_id:08X}  "
            f"nutrient-poor / fungal-hybrid / dense atmo / elliptical seasons"
        )

    def _visual_expl(template: str, edid: str, full: str) -> Record:
        return out.add(factory_expl(
            tpl[template], edid, next_id(), full, damage=0.0, force=0.0,
        ))

    def _spore_hazd(edid: str, full: str, radius: float, lifetime: float) -> Record:
        return out.add(factory_hazd(
            tpl[T_HAZD_MOTES],
            edid,
            next_id(),
            full,
            effect=0,
            radius=radius,
            lifetime=lifetime,
            is_radius=radius,
        ))

    thorn_xpl = _visual_expl(T_EXPL_THORN, "Arc_Expl_ThornImpact", "Thorn Impact")
    _visual_expl(T_EXPL_GAS_SM, "Arc_Expl_SporeBurstDefensive", "Spore Burst")
    _visual_expl(T_EXPL_NOXIOUS, "Arc_Expl_SporeBurst", "Spore Cloud")
    _spore_hazd("Arc_Hazd_SporeBreath", "Spore Breath", 80.0, 3.0)
    _spore_hazd("Arc_Hazd_SporeCloud", "Spore Cloud", 300.0, 12.0)
    halluc = out.add(clone(tpl[T_EFSH_HALLUC], edid="Arc_EFSH_SporeHalluc", form_id=next_id()))
    delocalize(halluc, full="Spore Hallucination", desc=None)

    def _mist_hazd(edid: str, full: str, radius: float, lifetime: float) -> Record:
        return out.add(factory_hazd(
            tpl[T_HAZD_WARP],
            edid,
            next_id(),
            full,
            effect=0,
            radius=radius,
            lifetime=lifetime,
            is_radius=radius,
        ))

    hydro_puff = _mist_hazd("Arc_Hazd_HydroMist", "Paralytic Mist", 220.0, 5.0)
    hydro_pool = _mist_hazd("Arc_Hazd_HydroMistPool", "Mist Pool", 380.0, 14.0)
    hydro_grenade = _mist_hazd("Arc_Hazd_HydroMistGrenade", "Paralytic Mist Grenade", 280.0, 10.0)
    hydro_burst = _visual_expl(T_EXPL_GAS_SM, "Arc_Expl_HydroMistBurst", "Mist Burst")
    print(
        f"  Myconidra VFX  thorn={thorn_xpl.form_id:08X}  "
        f"halluc={halluc.form_id:08X}"
    )
    print(
        f"  Hydromeycel VFX  mist={hydro_puff.form_id:08X}  "
        f"pool={hydro_pool.form_id:08X}  grenade={hydro_grenade.form_id:08X}  "
        f"burst={hydro_burst.form_id:08X}"
    )

    mire_cell, mire_persist, mire_temp, descent = emit_myconidra(
        out.add,
        next_id,
        loc_system=_formid("LCTN", "Arc_Lctn_ChaosAnchorage"),
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
        thorn_impact=thorn_xpl.form_id,
    )
    hydro_npc, hydro_achrs = emit_hydromeycel(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
        make_mgef=make_mgef,
        tpl=tpl,
    )
    emit_ratswarm(
        out.add,
        next_id,
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    # Clouds apply their own toxin family — oxygen in the fog, enzyme decay in the pool.
    o2_mgef = _formid("MGEF", "Arc_MGEF_HydroMistOxygen")
    tissue_mgef = _formid("MGEF", "Arc_MGEF_HydroTissueToxin")
    if o2_mgef:
        set_form(hydro_puff, b"DNAM", HAZD_EFFECT, o2_mgef)
        set_form(hydro_grenade, b"DNAM", HAZD_EFFECT, o2_mgef)
    if tissue_mgef:
        set_form(hydro_pool, b"DNAM", HAZD_EFFECT, tissue_mgef)
    mire_persist.extend(hydro_achrs)
    iron_npc, iron_achrs = emit_ironshell(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(iron_achrs)
    flier_npc, flier_achrs = emit_sporeflier(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(flier_achrs)
    myco_npc, myco_achrs = emit_mycohydra(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(myco_achrs)
    burrow_npc, burrow_achrs = emit_burrowback(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(burrow_achrs)
    fog_npc, fog_achrs = emit_fogwisp(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(fog_achrs)
    bone_npc, bone_achrs = emit_bonegarden(
        out.add,
        next_id,
        loc_veil=_formid("LCTN", "Arc_Lctn_VeilNursery"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        kw_poor=_formid("KYWD", "KW_VeilNutrientPoor"),
        kw_hybrid=_formid("KYWD", "KW_VeilHybridKingdoms"),
    )
    mire_persist.extend(bone_achrs)

    persist_refs.append(
        refr(
            "Arc_REFR_VeilDescent",
            next_id(),
            base=descent.form_id,
            pos=(120.0, 80.0, 40.0),
            persistent=True,
            location=_formid("LCTN", "Arc_Lctn_ChaosAnchorage"),
        )
    )

    # Infinite Rift - drifting spine in Anchorage + floor pocket interior.
    # Venworks-Core (light) + DSE (medium overlay) are load-order requirements,
    # resolved by EditorID at runtime - not TES4 masters (overlays cannot master).
    rift_cell, rift_persist, rift_temp, rift_spine = emit_infinite_rift(
        out.add,
        next_id,
        loc_system=_formid("LCTN", "Arc_Lctn_ChaosAnchorage"),
        kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
        star_id=91001,
        npc_wisp=_formid("NPC_", "Arc_NPC_FogWispSporeling"),
        npc_shard=_formid("NPC_", "Arc_NPC_IronShellGrazer"),
        npc_riftling=_formid("NPC_", "Arc_NPC_MycohydraStrider"),
        npc_leviathan=_formid("NPC_", "Arc_NPC_MyconidraPredatrix"),
        hazd_mist=_formid("HAZD", "Arc_Hazd_PhaseMist"),
        hazd_crush=_formid("HAZD", "Arc_Hazd_DimRift"),
        hazd_teeth=_formid("HAZD", "Arc_Hazd_Well"),
    )
    persist_refs.append(
        refr(
            "Arc_REFR_RiftSpine",
            next_id(),
            base=rift_spine.form_id,
            pos=(980.0, 0.0, 640.0),
            persistent=True,
            location=_formid("LCTN", "Arc_Lctn_ChaosAnchorage"),
        )
    )
    print(
        f"  Infinite Rift cell {rift_cell.form_id:08X}  "
        f"{len(rift_persist)} persistent  spine={rift_spine.form_id:08X}"
    )

    source_items = [
        r.form_id
        for r in out.records.get("MISC", [])
        if r.editor_id.startswith("Arc_Misc_")
    ]
    source_npcs = [
        r.form_id
        for r in out.records.get("NPC_", [])
        if r.editor_id.startswith("Arc_NPC_")
    ]
    persist_refs.extend(
        emit_anchorage_source(
            out.add,
            next_id,
            loc_system=_formid("LCTN", "Arc_Lctn_ChaosAnchorage"),
            kw_system=_formid("KYWD", "KW_ChaosAnchorage"),
            source_items=source_items,
            source_npcs=source_npcs,
        )
    )
    print(
        f"  Veil Mire cell {mire_cell.form_id:08X}  "
        f"{len(mire_persist)} persistent "
        f"(Myconidra + Hydromeycel {hydro_npc.form_id:08X} + "
        f"IronShell {iron_npc.form_id:08X} + "
        f"SporeFlier {flier_npc.form_id:08X} + "
        f"Mycohydra {myco_npc.form_id:08X} + "
        f"Burrowback {burrow_npc.form_id:08X} + "
        f"FogWisp {fog_npc.form_id:08X} + "
        f"BoneGarden {bone_npc.form_id:08X})"
    )
    print(
        f"  Anchorage source catalog  {len(source_items)} items  "
        f"{len(source_npcs)} NPCs  + Foldwake / Choir / bazaar / Magi-Tech worlds"
    )

    landing_bundles, landing_record_n = emit_anchorage_landings(
        next_id,
        records=out.records,
        master=MASTER,
        write_assets=not dry_run,
        assets_dir=out_dir,
    )
    sfbk_n = len(out.records.get("SFBK") or [])
    sftr_n = len(out.records.get("SFTR") or [])
    print(
        f"  Landing overlays  {len(landing_bundles)} WRLDs  "
        f"{sfbk_n} unique SFBK/BTD  {sftr_n} unique SFTR  "
        f"{landing_record_n} packed records  "
        f"(named overlay_block + surface_tree + landing kit, no RE pack-ins)"
    )

    # Identity keywords appended last so earlier FormIDs stay put.
    kw_shark = out.add(kywd(
        "KW_BiometalShark",
        next_id(),
        type=KYWD_NONE,
        full="Biometal Shark",
        notes="Transcendence Space Shark living hull (Scout → Hunter → Apex).",
        color=(40, 180, 200, 0),
    ))
    kw_void_shark = out.add(kywd(
        "KW_BiometalVoidShark",
        next_id(),
        type=KYWD_NONE,
        full="Biometal Void Shark",
        notes="Transcendence Void Shark living hull (Wraith → Hunter → Oracle).",
        color=(48, 72, 196, 0),
    ))
    kw_void_squid = out.add(kywd(
        "KW_BiometalVoidSquid",
        next_id(),
        type=KYWD_NONE,
        full="Biometal Void Squid",
        notes="SFSE Void Squid creature/mount. Tentacle slots are data, not Havok bodies.",
        color=(168, 48, 210, 0),
    ))
    print(
        f"  identity KYWD  shark={kw_shark.form_id:08X}  "
        f"voidShark={kw_void_shark.form_id:08X}  "
        f"voidSquid={kw_void_squid.form_id:08X}"
    )

    # Dummy REFR pool last so earlier FormIDs stay put. BindByIndex walks
    # Arc_REFR_DynPool_00 .. 63; base is Arc_ACTI_Construct so DEST borrow
    # keeps the construct mesh (a vanilla XMarker would be invisible).
    pool_cell, pool_refs = emit_dyn_pool(next_id, base=construct.form_id)
    print(
        f"  dummy pool cell {pool_cell.form_id:08X}  "
        f"{len(pool_refs)} persistent REFRs "
        f"({pool_refs[0].editor_id} .. {pool_refs[-1].editor_id})"
    )

    flat = sum(len(v) for v in out.records.values())
    interior_n = (
        4
        + len(persist_refs)
        + len(temp_refs)
        + len(mire_persist)
        + len(mire_temp)
        + len(rift_persist)
        + len(rift_temp)
        + len(pool_refs)
    )
    total = flat + interior_n + landing_record_n
    print(f"\nbuilt {total} records:")
    for sig in sorted(out.records):
        for r in out.records[sig]:
            print(f"  {sig}  {r.form_id:08X}  {r.editor_id}")
    print(f"  CELL  {space_cell.form_id:08X}  {space_cell.editor_id}")
    for r in persist_refs + temp_refs:
        print(f"  {r.sig}  {r.form_id:08X}  {r.editor_id}")
    print(f"  CELL  {mire_cell.form_id:08X}  {mire_cell.editor_id}")
    for r in mire_persist + mire_temp:
        print(f"  {r.sig}  {r.form_id:08X}  {r.editor_id}")
    print(f"  CELL  {rift_cell.form_id:08X}  {rift_cell.editor_id}")
    for r in rift_persist + rift_temp:
        print(f"  {r.sig}  {r.form_id:08X}  {r.editor_id}")
    print(f"  CELL  {pool_cell.form_id:08X}  {pool_cell.editor_id}")
    for r in pool_refs:
        print(f"  {r.sig}  {r.form_id:08X}  {r.editor_id}")
    print(f"  WRLD  {len(landing_bundles)} landing overlays (packed)")

    if dry_run:
        print("\n--dry-run: nothing written")
        return 0

    # Top-level group order is not load-bearing for the engine, so this is
    # chosen for legibility: MGEF before SPEL so a reader meets the effect
    # before the spell that points at it, and EFSH before EXPL because that is
    # where Starfield.esm puts it.
    order = ["KYWD", "AVIF", "GWED", "MGEF", "SPEL", "QUST", "AMMO", "WEAP", "OMOD", "PROJ",
             "EFSH", "EXPL", "HAZD", "COBJ", "ACTI", "STAT", "GBFM", "STDT", "PNDT", "LCTN",
             "SFBK", "SFTR"]
    skip_flat = {"CELL", "REFR", "ACHR", "WRLD"}
    body = b""
    for sig in order:
        recs = out.records.get(sig)
        if recs:
            body += build_group(
                sig.encode("latin1"), b"".join(encode_written(r) for r in recs)
            )
    for sig in out.records:
        if sig not in order and sig not in skip_flat:
            body += build_group(
                sig.encode("latin1"),
                b"".join(encode_written(r) for r in out.records[sig]),
            )
    if landing_bundles:
        body += build_group(b"WRLD", b"".join(landing_bundles))
    body += build_group(
        b"CELL",
        pack_interiors(
            [
                (space_cell, persist_refs, temp_refs),
                (mire_cell, mire_persist, mire_temp),
                (rift_cell, rift_persist, rift_temp),
                (pool_cell, pool_refs, []),
            ]
        ),
    )

    tes4 = build_tes4(
        masters=MASTERS,
        record_count=total + 1,  # +1 for TES4 itself, matching vanilla convention
        next_object_id=out.next_id,
        author=AUTHOR,
        description=DESCRIPTION,
        is_esm=True,
        medium=True,
        interior_cell_count=4,
    )
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_bytes(tes4 + body)
    from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
    _pforge_finish(OUT)
    print(f"\nwrote {OUT}  ({OUT.stat().st_size:,} bytes)")

    problems = validate_plugin(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    print(f"validation OK  {summary}")

    # Structural walk cannot see Layout-prefix-only blobs that CK still reads
    # past (PROD muzzle-flash trailer). Fail the build on those crash classes.
    ck_problems = validate_ck_load_safety(OUT)
    ck_summary = (
        ck_problems.pop(0) if ck_problems and ck_problems[0].startswith("[") else ""
    )
    if ck_problems:
        print(f"CK-LOAD SAFETY FAILED {ck_summary}")
        for p in ck_problems:
            print(f"  - {p}")
        return 1
    print(f"ck-load safety OK  {ck_summary}")

    fragment = stage_ini_block(cat, out_dir)
    print(f"staged [Spells] catalog block -> {fragment}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--out-dir", type=Path, default=sfpaths.STAGE,
                    help="staging Data folder (default: sfpaths.STAGE); Data itself is refused")
    args = ap.parse_args()
    return build(dry_run=args.dry_run, out_dir=args.out_dir)


if __name__ == "__main__":
    sys.exit(main())
