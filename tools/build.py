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
    # --- FLUX_HAZD_MESH_BEGIN ---
    "Arc_Hazd_FluxAnchorHarvestSluice": "fx_flux_anchor_harvest_sluice.nif",
    "Arc_Hazd_FluxAnchorMasterNode": "fx_flux_anchor_master_node.nif",
    "Arc_Hazd_FluxAnchorPortableStabilizer": "fx_flux_anchor_portable_stabilizer.nif",
    "Arc_Hazd_FluxAnchorStabilizerNode": "fx_flux_anchor_stabilizer_node.nif",
    "Arc_Hazd_FluxAnchorWardedBeacon": "fx_flux_anchor_warded_beacon.nif",
    "Arc_Hazd_FluxBardicBattleAnthem": "fx_flux_bardic_battle_anthem.nif",
    "Arc_Hazd_FluxBardicCacophony": "fx_flux_bardic_cacophony.nif",
    "Arc_Hazd_FluxBardicCleansingCarol": "fx_flux_bardic_cleansing_carol.nif",
    "Arc_Hazd_FluxBardicDreadMarch": "fx_flux_bardic_dread_march.nif",
    "Arc_Hazd_FluxBardicEchoLocation": "fx_flux_bardic_echo_location.nif",
    "Arc_Hazd_FluxBardicEnchantingSong": "fx_flux_bardic_enchanting_song.nif",
    "Arc_Hazd_FluxBardicHealingMelody": "fx_flux_bardic_healing_melody.nif",
    "Arc_Hazd_FluxBardicHeroicBallad": "fx_flux_bardic_heroic_ballad.nif",
    "Arc_Hazd_FluxBardicLullaby": "fx_flux_bardic_lullaby.nif",
    "Arc_Hazd_FluxBardicQuickstep": "fx_flux_bardic_quickstep.nif",
    "Arc_Hazd_FluxBardicRegenHymn": "fx_flux_bardic_regen_hymn.nif",
    "Arc_Hazd_FluxBardicRequiem": "fx_flux_bardic_requiem.nif",
    "Arc_Hazd_FluxBardicSonicBlast": "fx_flux_bardic_sonic_blast.nif",
    "Arc_Hazd_FluxBloodBoil": "fx_flux_blood_boil.nif",
    "Arc_Hazd_FluxBloodBolt": "fx_flux_blood_bolt.nif",
    "Arc_Hazd_FluxBloodLink": "fx_flux_blood_link.nif",
    "Arc_Hazd_FluxBloodNova": "fx_flux_blood_nova.nif",
    "Arc_Hazd_FluxBloodPuppet": "fx_flux_blood_puppet.nif",
    "Arc_Hazd_FluxBloodRage": "fx_flux_blood_rage.nif",
    "Arc_Hazd_FluxBloodSacrifice": "fx_flux_blood_sacrifice.nif",
    "Arc_Hazd_FluxBloodShield": "fx_flux_blood_shield.nif",
    "Arc_Hazd_FluxBloodThrall": "fx_flux_blood_thrall.nif",
    "Arc_Hazd_FluxBloodTransfusion": "fx_flux_blood_transfusion.nif",
    "Arc_Hazd_FluxDarkShadowStep": "fx_flux_dark_shadow_step.nif",
    "Arc_Hazd_FluxDragonAcidBreath": "fx_flux_dragon_acid_breath.nif",
    "Arc_Hazd_FluxDragonAspect": "fx_flux_dragon_aspect.nif",
    "Arc_Hazd_FluxDragonCallDrake": "fx_flux_dragon_call_drake.nif",
    "Arc_Hazd_FluxDragonFear": "fx_flux_dragon_fear.nif",
    "Arc_Hazd_FluxDragonFrostBreath": "fx_flux_dragon_frost_breath.nif",
    "Arc_Hazd_FluxDragonGoldSkin": "fx_flux_dragon_gold_skin.nif",
    "Arc_Hazd_FluxDragonHide": "fx_flux_dragon_hide.nif",
    "Arc_Hazd_FluxDragonHoardBlessing": "fx_flux_dragon_hoard_blessing.nif",
    "Arc_Hazd_FluxDragonLightningBreath": "fx_flux_dragon_lightning_breath.nif",
    "Arc_Hazd_FluxDragonPoisonBreath": "fx_flux_dragon_poison_breath.nif",
    "Arc_Hazd_FluxDragonPrismaticBreath": "fx_flux_dragon_prismatic_breath.nif",
    "Arc_Hazd_FluxDragonRoar": "fx_flux_dragon_roar.nif",
    "Arc_Hazd_FluxDragonSoul": "fx_flux_dragon_soul.nif",
    "Arc_Hazd_FluxDragonTailSwipe": "fx_flux_dragon_tail_swipe.nif",
    "Arc_Hazd_FluxDragonTreasureSense": "fx_flux_dragon_treasure_sense.nif",
    "Arc_Hazd_FluxDragonWingBuffet": "fx_flux_dragon_wing_buffet.nif",
    "Arc_Hazd_FluxDreamArchon": "fx_flux_dream_archon.nif",
    "Arc_Hazd_FluxDreamBolt": "fx_flux_dream_bolt.nif",
    "Arc_Hazd_FluxDreamGuardian": "fx_flux_dream_guardian.nif",
    "Arc_Hazd_FluxDreamIllusion": "fx_flux_dream_illusion.nif",
    "Arc_Hazd_FluxDreamLucidDreamstep": "fx_flux_dream_lucid_dreamstep.nif",
    "Arc_Hazd_FluxDreamManifest": "fx_flux_dream_manifest.nif",
    "Arc_Hazd_FluxDreamMassSlumber": "fx_flux_dream_mass_slumber.nif",
    "Arc_Hazd_FluxDreamMirror": "fx_flux_dream_mirror.nif",
    "Arc_Hazd_FluxDreamNatureDream": "fx_flux_dream_nature_dream.nif",
    "Arc_Hazd_FluxDreamNightmare": "fx_flux_dream_nightmare.nif",
    "Arc_Hazd_FluxDreamNightmareBolt": "fx_flux_dream_nightmare_bolt.nif",
    "Arc_Hazd_FluxDreamPhantasmalFire": "fx_flux_dream_phantasmal_fire.nif",
    "Arc_Hazd_FluxDreamSanctuary": "fx_flux_dream_sanctuary.nif",
    "Arc_Hazd_FluxDreamSight": "fx_flux_dream_sight.nif",
    "Arc_Hazd_FluxDreamSleep": "fx_flux_dream_sleep.nif",
    "Arc_Hazd_FluxDreamTerror": "fx_flux_dream_terror.nif",
    "Arc_Hazd_FluxDreamWalk": "fx_flux_dream_walk.nif",
    "Arc_Hazd_FluxDruidAncestralEcho": "fx_flux_druid_ancestral_echo.nif",
    "Arc_Hazd_FluxDruidAnimalKinship": "fx_flux_druid_animal_kinship.nif",
    "Arc_Hazd_FluxDruidAwakenTree": "fx_flux_druid_awaken_tree.nif",
    "Arc_Hazd_FluxDruidAwakenedTree": "fx_flux_druid_awakened_tree.nif",
    "Arc_Hazd_FluxDruidBlight": "fx_flux_druid_blight.nif",
    "Arc_Hazd_FluxDruidCallRain": "fx_flux_druid_call_rain.nif",
    "Arc_Hazd_FluxDruidCorrosiveBlight": "fx_flux_druid_corrosive_blight.nif",
    "Arc_Hazd_FluxDruidCreateWater": "fx_flux_druid_create_water.nif",
    "Arc_Hazd_FluxDruidCrystalArmor": "fx_flux_druid_crystal_armor.nif",
    "Arc_Hazd_FluxDruidCrystalGrowth": "fx_flux_druid_crystal_growth.nif",
    "Arc_Hazd_FluxDruidCrystalTapLeyLine": "fx_flux_druid_crystal_tap_ley_line.nif",
    "Arc_Hazd_FluxDruidDeadlyPoison": "fx_flux_druid_deadly_poison.nif",
    "Arc_Hazd_FluxDruidDecayZone": "fx_flux_druid_decay_zone.nif",
    "Arc_Hazd_FluxDruidDeepRoots": "fx_flux_druid_deep_roots.nif",
    "Arc_Hazd_FluxDruidDreamZone": "fx_flux_druid_dream_zone.nif",
    "Arc_Hazd_FluxDruidEarthMeld": "fx_flux_druid_earth_meld.nif",
    "Arc_Hazd_FluxDruidEarthSymbiosis": "fx_flux_druid_earth_symbiosis.nif",
    "Arc_Hazd_FluxDruidEntangle": "fx_flux_druid_entangle.nif",
    "Arc_Hazd_FluxDruidEntanglingVines": "fx_flux_druid_entangling_vines.nif",
    "Arc_Hazd_FluxDruidEternalGrove": "fx_flux_druid_eternal_grove.nif",
    "Arc_Hazd_FluxDruidEternalGroveSpell": "fx_flux_druid_eternal_grove_spell.nif",
    "Arc_Hazd_FluxDruidForestWalk": "fx_flux_druid_forest_walk.nif",
    "Arc_Hazd_FluxDruidFungalGrowth": "fx_flux_druid_fungal_growth.nif",
    "Arc_Hazd_FluxDruidFungalSpore": "fx_flux_druid_fungal_spore.nif",
    "Arc_Hazd_FluxDruidGraspingVines": "fx_flux_druid_grasping_vines.nif",
    "Arc_Hazd_FluxDruidGroveBlessing": "fx_flux_druid_grove_blessing.nif",
    "Arc_Hazd_FluxDruidGroveGuardian": "fx_flux_druid_grove_guardian.nif",
    "Arc_Hazd_FluxDruidGroveRitual": "fx_flux_druid_grove_ritual.nif",
    "Arc_Hazd_FluxDruidHealNature": "fx_flux_druid_heal_nature.nif",
    "Arc_Hazd_FluxDruidLifebloom": "fx_flux_druid_lifebloom.nif",
    "Arc_Hazd_FluxDruidMajorWildshape": "fx_flux_druid_major_wildshape.nif",
    "Arc_Hazd_FluxDruidMetalExtractMinerals": "fx_flux_druid_metal_extract_minerals.nif",
    "Arc_Hazd_FluxDruidMetalMagneticField": "fx_flux_druid_metal_magnetic_field.nif",
    "Arc_Hazd_FluxDruidMinorWildshape": "fx_flux_druid_minor_wildshape.nif",
    "Arc_Hazd_FluxDruidMutatedPoison": "fx_flux_druid_mutated_poison.nif",
    "Arc_Hazd_FluxDruidNatureCommunion": "fx_flux_druid_nature_communion.nif",
    "Arc_Hazd_FluxDruidNatureWrath": "fx_flux_druid_nature_wrath.nif",
    "Arc_Hazd_FluxDruidPackHunt": "fx_flux_druid_pack_hunt.nif",
    "Arc_Hazd_FluxDruidPlantCommune": "fx_flux_druid_plant_commune.nif",
    "Arc_Hazd_FluxDruidPlantGrowth": "fx_flux_druid_plant_growth.nif",
    "Arc_Hazd_FluxDruidPoisonCloud": "fx_flux_druid_poison_cloud.nif",
    "Arc_Hazd_FluxDruidPoisonIvy": "fx_flux_druid_poison_ivy.nif",
    "Arc_Hazd_FluxDruidPoisonMist": "fx_flux_druid_poison_mist.nif",
    "Arc_Hazd_FluxDruidPoisonTouch": "fx_flux_druid_poison_touch.nif",
    "Arc_Hazd_FluxDruidPoisonVineEntangle": "fx_flux_druid_poison_vine_entangle.nif",
    "Arc_Hazd_FluxDruidPoisonWeapon": "fx_flux_druid_poison_weapon.nif",
    "Arc_Hazd_FluxDruidPreparedRitual": "fx_flux_druid_prepared_ritual.nif",
    "Arc_Hazd_FluxDruidRegenerate": "fx_flux_druid_regenerate.nif",
    "Arc_Hazd_FluxDruidRot": "fx_flux_druid_rot.nif",
    "Arc_Hazd_FluxDruidSeasonalRite": "fx_flux_druid_seasonal_rite.nif",
    "Arc_Hazd_FluxDruidSeismicEarthquake": "fx_flux_druid_seismic_earthquake.nif",
    "Arc_Hazd_FluxDruidSeismicTremor": "fx_flux_druid_seismic_tremor.nif",
    "Arc_Hazd_FluxDruidSpiritCommunion": "fx_flux_druid_spirit_communion.nif",
    "Arc_Hazd_FluxDruidSpiritGuide": "fx_flux_druid_spirit_guide.nif",
    "Arc_Hazd_FluxDruidSpreadingRot": "fx_flux_druid_spreading_rot.nif",
    "Arc_Hazd_FluxDruidStackingVenom": "fx_flux_druid_stacking_venom.nif",
    "Arc_Hazd_FluxDruidStoneBurrow": "fx_flux_druid_stone_burrow.nif",
    "Arc_Hazd_FluxDruidStoneLowerEarth": "fx_flux_druid_stone_lower_earth.nif",
    "Arc_Hazd_FluxDruidStonePetrify": "fx_flux_druid_stone_petrify.nif",
    "Arc_Hazd_FluxDruidStonePillar": "fx_flux_druid_stone_pillar.nif",
    "Arc_Hazd_FluxDruidStoneRaiseEarth": "fx_flux_druid_stone_raise_earth.nif",
    "Arc_Hazd_FluxDruidStoneSpikes": "fx_flux_druid_stone_spikes.nif",
    "Arc_Hazd_FluxDruidStoneWall": "fx_flux_druid_stone_wall.nif",
    "Arc_Hazd_FluxDruidStranglingVines": "fx_flux_druid_strangling_vines.nif",
    "Arc_Hazd_FluxDruidSummonBear": "fx_flux_druid_summon_bear.nif",
    "Arc_Hazd_FluxDruidSummonTreant": "fx_flux_druid_summon_treant.nif",
    "Arc_Hazd_FluxDruidSummonWolf": "fx_flux_druid_summon_wolf.nif",
    "Arc_Hazd_FluxDruidSunlight": "fx_flux_druid_sunlight.nif",
    "Arc_Hazd_FluxDruidSymbioticBond": "fx_flux_druid_symbiotic_bond.nif",
    "Arc_Hazd_FluxDruidTerrainMerge": "fx_flux_druid_terrain_merge.nif",
    "Arc_Hazd_FluxDruidThornWall": "fx_flux_druid_thorn_wall.nif",
    "Arc_Hazd_FluxDruidToxicBreath": "fx_flux_druid_toxic_breath.nif",
    "Arc_Hazd_FluxDruidTreeSymbiosis": "fx_flux_druid_tree_symbiosis.nif",
    "Arc_Hazd_FluxDruidVenomStrike": "fx_flux_druid_venom_strike.nif",
    "Arc_Hazd_FluxDruidVenomousThorns": "fx_flux_druid_venomous_thorns.nif",
    "Arc_Hazd_FluxDruidVerdantGrowth": "fx_flux_druid_verdant_growth.nif",
    "Arc_Hazd_FluxDruidVineArmor": "fx_flux_druid_vine_armor.nif",
    "Arc_Hazd_FluxDruidVineBridge": "fx_flux_druid_vine_bridge.nif",
    "Arc_Hazd_FluxDruidVineGrasp": "fx_flux_druid_vine_grasp.nif",
    "Arc_Hazd_FluxDruidVineLash": "fx_flux_druid_vine_lash.nif",
    "Arc_Hazd_FluxDruidVineNet": "fx_flux_druid_vine_net.nif",
    "Arc_Hazd_FluxDruidVineNetwork": "fx_flux_druid_vine_network.nif",
    "Arc_Hazd_FluxDruidVineStorm": "fx_flux_druid_vine_storm.nif",
    "Arc_Hazd_FluxDruidVineTrap": "fx_flux_druid_vine_trap.nif",
    "Arc_Hazd_FluxDruidVineWall": "fx_flux_druid_vine_wall.nif",
    "Arc_Hazd_FluxDruidWeatherRitual": "fx_flux_druid_weather_ritual.nif",
    "Arc_Hazd_FluxDruidWeavingVines": "fx_flux_druid_weaving_vines.nif",
    "Arc_Hazd_FluxDruidWildCall": "fx_flux_druid_wild_call.nif",
    "Arc_Hazd_FluxDruidWindWalk": "fx_flux_druid_wind_walk.nif",
    "Arc_Hazd_FluxDruidWither": "fx_flux_druid_wither.nif",
    "Arc_Hazd_FluxEarthStoneShield": "fx_flux_earth_stone_shield.nif",
    "Arc_Hazd_FluxEarthTerraform": "fx_flux_earth_terraform.nif",
    "Arc_Hazd_FluxElementAbsoluteZero": "fx_flux_element_absolute_zero.nif",
    "Arc_Hazd_FluxElementBallLightning": "fx_flux_element_ball_lightning.nif",
    "Arc_Hazd_FluxElementChainLightning": "fx_flux_element_chain_lightning.nif",
    "Arc_Hazd_FluxElementFireLance": "fx_flux_element_fire_lance.nif",
    "Arc_Hazd_FluxElementFireWall": "fx_flux_element_fire_wall.nif",
    "Arc_Hazd_FluxElementFireball": "fx_flux_element_fireball.nif",
    "Arc_Hazd_FluxElementFreeze": "fx_flux_element_freeze.nif",
    "Arc_Hazd_FluxElementGlacialSpike": "fx_flux_element_glacial_spike.nif",
    "Arc_Hazd_FluxElementIceBolt": "fx_flux_element_ice_bolt.nif",
    "Arc_Hazd_FluxElementIceShield": "fx_flux_element_ice_shield.nif",
    "Arc_Hazd_FluxElementImmolate": "fx_flux_element_immolate.nif",
    "Arc_Hazd_FluxElementMagmaFlow": "fx_flux_element_magma_flow.nif",
    "Arc_Hazd_FluxElementMeteor": "fx_flux_element_meteor.nif",
    "Arc_Hazd_FluxElementMjolnir": "fx_flux_element_mjolnir.nif",
    "Arc_Hazd_FluxElementPrimalChaos": "fx_flux_element_primal_chaos.nif",
    "Arc_Hazd_FluxElementShock": "fx_flux_element_shock.nif",
    "Arc_Hazd_FluxElementSteamBurst": "fx_flux_element_steam_burst.nif",
    "Arc_Hazd_FluxElementThunderclap": "fx_flux_element_thunderclap.nif",
    "Arc_Hazd_FluxEtherAnchorBind": "fx_flux_ether_anchor_bind.nif",
    "Arc_Hazd_FluxEtherApplyMutation": "fx_flux_ether_apply_mutation.nif",
    "Arc_Hazd_FluxEtherBreezeCalm": "fx_flux_ether_breeze_calm.nif",
    "Arc_Hazd_FluxEtherCalmingBreeze": "fx_flux_ether_calming_breeze.nif",
    "Arc_Hazd_FluxEtherChannelStabilize": "fx_flux_ether_channel_stabilize.nif",
    "Arc_Hazd_FluxEtherGaleMutating": "fx_flux_ether_gale_mutating.nif",
    "Arc_Hazd_FluxEtherGust": "fx_flux_ether_gust.nif",
    "Arc_Hazd_FluxEtherGustMinor": "fx_flux_ether_gust_minor.nif",
    "Arc_Hazd_FluxEtherHarvestMajor": "fx_flux_ether_harvest_major.nif",
    "Arc_Hazd_FluxEtherHarvestMinor": "fx_flux_ether_harvest_minor.nif",
    "Arc_Hazd_FluxEtherProvokeField": "fx_flux_ether_provoke_field.nif",
    "Arc_Hazd_FluxEtherSpellseedExtract": "fx_flux_ether_spellseed_extract.nif",
    "Arc_Hazd_FluxEtherStabilizeAdvanced": "fx_flux_ether_stabilize_advanced.nif",
    "Arc_Hazd_FluxEtherStabilizeBasic": "fx_flux_ether_stabilize_basic.nif",
    "Arc_Hazd_FluxEtherStormCharged": "fx_flux_ether_storm_charged.nif",
    "Arc_Hazd_FluxFireInfernoBurst": "fx_flux_fire_inferno_burst.nif",
    "Arc_Hazd_FluxGeoscienceCoreSample": "fx_flux_geoscience_core_sample.nif",
    "Arc_Hazd_FluxGeoscienceGeodeBurst": "fx_flux_geoscience_geode_burst.nif",
    "Arc_Hazd_FluxGeoscienceResonanceScan": "fx_flux_geoscience_resonance_scan.nif",
    "Arc_Hazd_FluxGeoscienceStratumWall": "fx_flux_geoscience_stratum_wall.nif",
    "Arc_Hazd_FluxGolemConstruct": "fx_flux_golem_construct.nif",
    "Arc_Hazd_FluxGolemancyCommand": "fx_flux_golemancy_command.nif",
    "Arc_Hazd_FluxGolemancyExplosion": "fx_flux_golemancy_explosion.nif",
    "Arc_Hazd_FluxGolemancyOverdrive": "fx_flux_golemancy_overdrive.nif",
    "Arc_Hazd_FluxGolemancyReinforce": "fx_flux_golemancy_reinforce.nif",
    "Arc_Hazd_FluxGolemancyRepair": "fx_flux_golemancy_repair.nif",
    "Arc_Hazd_FluxGolemancyStoneFist": "fx_flux_golemancy_stone_fist.nif",
    "Arc_Hazd_FluxGolemancySummonClay": "fx_flux_golemancy_summon_clay.nif",
    "Arc_Hazd_FluxGolemancySummonIron": "fx_flux_golemancy_summon_iron.nif",
    "Arc_Hazd_FluxGolemancySummonStone": "fx_flux_golemancy_summon_stone.nif",
    "Arc_Hazd_FluxGolemancyTransfer": "fx_flux_golemancy_transfer.nif",
    "Arc_Hazd_FluxHybridBoneSpecterGolem": "fx_flux_hybrid_bone_specter_golem.nif",
    "Arc_Hazd_FluxHybridCrystalSkeleton": "fx_flux_hybrid_crystal_skeleton.nif",
    "Arc_Hazd_FluxHybridFrostBear": "fx_flux_hybrid_frost_bear.nif",
    "Arc_Hazd_FluxHybridIronThrall": "fx_flux_hybrid_iron_thrall.nif",
    "Arc_Hazd_FluxHybridMistyGrove": "fx_flux_hybrid_misty_grove.nif",
    "Arc_Hazd_FluxHybridRitualStorm": "fx_flux_hybrid_ritual_storm.nif",
    "Arc_Hazd_FluxHybridSolarBloom": "fx_flux_hybrid_solar_bloom.nif",
    "Arc_Hazd_FluxHybridStoneWraith": "fx_flux_hybrid_stone_wraith.nif",
    "Arc_Hazd_FluxHybridStormGrove": "fx_flux_hybrid_storm_grove.nif",
    "Arc_Hazd_FluxHybridStormWolf": "fx_flux_hybrid_storm_wolf.nif",
    "Arc_Hazd_FluxHybridTornadoGrove": "fx_flux_hybrid_tornado_grove.nif",
    "Arc_Hazd_FluxHybridVerdantRainSpell": "fx_flux_hybrid_verdant_rain_spell.nif",
    "Arc_Hazd_FluxIceFrostBarrier": "fx_flux_ice_frost_barrier.nif",
    "Arc_Hazd_FluxLightRadiantBurst": "fx_flux_light_radiant_burst.nif",
    "Arc_Hazd_FluxLightningChainBolt": "fx_flux_lightning_chain_bolt.nif",
    "Arc_Hazd_FluxManaBurst": "fx_flux_mana_burst.nif",
    "Arc_Hazd_FluxManaChannelStream": "fx_flux_mana_channel_stream.nif",
    "Arc_Hazd_FluxManaReserveWard": "fx_flux_mana_reserve_ward.nif",
    "Arc_Hazd_FluxManaSiphonBolt": "fx_flux_mana_siphon_bolt.nif",
    "Arc_Hazd_FluxNecTemplateBindWraith": "fx_flux_nec_template_bind_wraith.nif",
    "Arc_Hazd_FluxNecTemplateCorruptionTransfer": "fx_flux_nec_template_corruption_transfer.nif",
    "Arc_Hazd_FluxNecTemplateCurseDespair": "fx_flux_nec_template_curse_despair.nif",
    "Arc_Hazd_FluxNecTemplateRaiseGhoul": "fx_flux_nec_template_raise_ghoul.nif",
    "Arc_Hazd_FluxNecTemplateRitualMassRaising": "fx_flux_nec_template_ritual_mass_raising.nif",
    "Arc_Hazd_FluxNecTemplateRotCloud": "fx_flux_nec_template_rot_cloud.nif",
    "Arc_Hazd_FluxNecTemplateSoulHarvestRitual": "fx_flux_nec_template_soul_harvest_ritual.nif",
    "Arc_Hazd_FluxNecroAnimateDead": "fx_flux_necro_animate_dead.nif",
    "Arc_Hazd_FluxNecroBoneGolem": "fx_flux_necro_bone_golem.nif",
    "Arc_Hazd_FluxNecroBoneLance": "fx_flux_necro_bone_lance.nif",
    "Arc_Hazd_FluxNecroBoneStorm": "fx_flux_necro_bone_storm.nif",
    "Arc_Hazd_FluxNecroCommandUndead": "fx_flux_necro_command_undead.nif",
    "Arc_Hazd_FluxNecroCorpseExplosion": "fx_flux_necro_corpse_explosion.nif",
    "Arc_Hazd_FluxNecroDeathKnight": "fx_flux_necro_death_knight.nif",
    "Arc_Hazd_FluxNecroDeathWard": "fx_flux_necro_death_ward.nif",
    "Arc_Hazd_FluxNecroDeathsEmbrace": "fx_flux_necro_deaths_embrace.nif",
    "Arc_Hazd_FluxNecroDetectUndead": "fx_flux_necro_detect_undead.nif",
    "Arc_Hazd_FluxNecroFingerOfDeath": "fx_flux_necro_finger_of_death.nif",
    "Arc_Hazd_FluxNecroLifeTap": "fx_flux_necro_life_tap.nif",
    "Arc_Hazd_FluxNecroRaiseSkeleton": "fx_flux_necro_raise_skeleton.nif",
    "Arc_Hazd_FluxNecroSoulRend": "fx_flux_necro_soul_rend.nif",
    "Arc_Hazd_FluxNecroSoulSight": "fx_flux_necro_soul_sight.nif",
    "Arc_Hazd_FluxNecroSummonWraith": "fx_flux_necro_summon_wraith.nif",
    "Arc_Hazd_FluxNecroUndeadFortitude": "fx_flux_necro_undead_fortitude.nif",
    "Arc_Hazd_FluxNecroWither": "fx_flux_necro_wither.nif",
    "Arc_Hazd_FluxNightmareCorruptionHorror": "fx_flux_nightmare_corruption_horror.nif",
    "Arc_Hazd_FluxNightmareShadow": "fx_flux_nightmare_shadow.nif",
    "Arc_Hazd_FluxNoiseShout": "fx_flux_noise_shout.nif",
    "Arc_Hazd_FluxNoiseSilenceWard": "fx_flux_noise_silence_ward.nif",
    "Arc_Hazd_FluxNoiseSonarPulse": "fx_flux_noise_sonar_pulse.nif",
    "Arc_Hazd_FluxPactAgonizingBlast": "fx_flux_pact_agonizing_blast.nif",
    "Arc_Hazd_FluxPactBestowCurse": "fx_flux_pact_bestow_curse.nif",
    "Arc_Hazd_FluxPactDarkGift": "fx_flux_pact_dark_gift.nif",
    "Arc_Hazd_FluxPactDarkVision": "fx_flux_pact_dark_vision.nif",
    "Arc_Hazd_FluxPactDimensionDoor": "fx_flux_pact_dimension_door.nif",
    "Arc_Hazd_FluxPactEldritchBlast": "fx_flux_pact_eldritch_blast.nif",
    "Arc_Hazd_FluxPactHex": "fx_flux_pact_hex.nif",
    "Arc_Hazd_FluxPactPatronIntervention": "fx_flux_pact_patron_intervention.nif",
    "Arc_Hazd_FluxPactSummonDemon": "fx_flux_pact_summon_demon.nif",
    "Arc_Hazd_FluxPactSummonFamiliar": "fx_flux_pact_summon_familiar.nif",
    "Arc_Hazd_FluxPollutionDump": "fx_flux_pollution_dump.nif",
    "Arc_Hazd_FluxPollutionPurge": "fx_flux_pollution_purge.nif",
    "Arc_Hazd_FluxPollutionSmogCloak": "fx_flux_pollution_smog_cloak.nif",
    "Arc_Hazd_FluxRitualAdvancedStabilize": "fx_flux_ritual_advanced_stabilize.nif",
    "Arc_Hazd_FluxRitualBasicStabilize": "fx_flux_ritual_basic_stabilize.nif",
    "Arc_Hazd_FluxRitualBindSpiritToGolem": "fx_flux_ritual_bind_spirit_to_golem.nif",
    "Arc_Hazd_FluxRitualBindThrall": "fx_flux_ritual_bind_thrall.nif",
    "Arc_Hazd_FluxRitualBlessing": "fx_flux_ritual_blessing.nif",
    "Arc_Hazd_FluxRitualFieldDissipate": "fx_flux_ritual_field_dissipate.nif",
    "Arc_Hazd_FluxRitualGolemElementalInfusion": "fx_flux_ritual_golem_elemental_infusion.nif",
    "Arc_Hazd_FluxRitualGolemEnhancement": "fx_flux_ritual_golem_enhancement.nif",
    "Arc_Hazd_FluxRitualGolemMasterwork": "fx_flux_ritual_golem_masterwork.nif",
    "Arc_Hazd_FluxRitualMutationPurge": "fx_flux_ritual_mutation_purge.nif",
    "Arc_Hazd_FluxRitualNightmareSeed": "fx_flux_ritual_nightmare_seed.nif",
    "Arc_Hazd_FluxRitualQuickStabilize": "fx_flux_ritual_quick_stabilize.nif",
    "Arc_Hazd_FluxRitualSpellseedExtract": "fx_flux_ritual_spellseed_extract.nif",
    "Arc_Hazd_FluxRitualSummonBloodServant": "fx_flux_ritual_summon_blood_servant.nif",
    "Arc_Hazd_FluxRitualSummonElemental": "fx_flux_ritual_summon_elemental.nif",
    "Arc_Hazd_FluxRiverBlessing": "fx_flux_river_blessing.nif",
    "Arc_Hazd_FluxRiverBuildWeir": "fx_flux_river_build_weir.nif",
    "Arc_Hazd_FluxRiverCarveChannel": "fx_flux_river_carve_channel.nif",
    "Arc_Hazd_FluxRiverConstructLock": "fx_flux_river_construct_lock.nif",
    "Arc_Hazd_FluxRiverDivertSpring": "fx_flux_river_divert_spring.nif",
    "Arc_Hazd_FluxRiverScourBed": "fx_flux_river_scour_bed.nif",
    "Arc_Hazd_FluxRiverSiltDeposit": "fx_flux_river_silt_deposit.nif",
    "Arc_Hazd_FluxRiverWhirlpoolCall": "fx_flux_river_whirlpool_call.nif",
    "Arc_Hazd_FluxRuneActivate": "fx_flux_rune_activate.nif",
    "Arc_Hazd_FluxRuneFireBurst": "fx_flux_rune_fire_burst.nif",
    "Arc_Hazd_FluxRuneIcePrison": "fx_flux_rune_ice_prison.nif",
    "Arc_Hazd_FluxRuneInfernoCircle": "fx_flux_rune_inferno_circle.nif",
    "Arc_Hazd_FluxRuneInscribe": "fx_flux_rune_inscribe.nif",
    "Arc_Hazd_FluxRuneLightningArc": "fx_flux_rune_lightning_arc.nif",
    "Arc_Hazd_FluxRuneStormCall": "fx_flux_rune_storm_call.nif",
    "Arc_Hazd_FluxRuneTrapExplosive": "fx_flux_rune_trap_explosive.nif",
    "Arc_Hazd_FluxRuneWardElemental": "fx_flux_rune_ward_elemental.nif",
    "Arc_Hazd_FluxRuneWardProtection": "fx_flux_rune_ward_protection.nif",
    "Arc_Hazd_FluxShadowWraith": "fx_flux_shadow_wraith.nif",
    "Arc_Hazd_FluxSkeletonWarrior": "fx_flux_skeleton_warrior.nif",
    "Arc_Hazd_FluxSpectreEcho": "fx_flux_spectre_echo.nif",
    "Arc_Hazd_FluxSpectreEtherealWalk": "fx_flux_spectre_ethereal_walk.nif",
    "Arc_Hazd_FluxSpectreGhostForm": "fx_flux_spectre_ghost_form.nif",
    "Arc_Hazd_FluxSpectreHaunt": "fx_flux_spectre_haunt.nif",
    "Arc_Hazd_FluxSpectrePhaseLance": "fx_flux_spectre_phase_lance.nif",
    "Arc_Hazd_FluxSpectrePhaseShift": "fx_flux_spectre_phase_shift.nif",
    "Arc_Hazd_FluxSpectrePhaseStep": "fx_flux_spectre_phase_step.nif",
    "Arc_Hazd_FluxSpectrePossession": "fx_flux_spectre_possession.nif",
    "Arc_Hazd_FluxSpectreSpiritSight": "fx_flux_spectre_spirit_sight.nif",
    "Arc_Hazd_FluxSpellfusionMerge": "fx_flux_spellfusion_merge.nif",
    "Arc_Hazd_FluxSpellfusionOverclock": "fx_flux_spellfusion_overclock.nif",
    "Arc_Hazd_FluxSpiritAnchor": "fx_flux_spirit_anchor.nif",
    "Arc_Hazd_FluxSpiritBanish": "fx_flux_spirit_banish.nif",
    "Arc_Hazd_FluxSpiritBinding": "fx_flux_spirit_binding.nif",
    "Arc_Hazd_FluxSpiritCall": "fx_flux_spirit_call.nif",
    "Arc_Hazd_FluxSpiritChannel": "fx_flux_spirit_channel.nif",
    "Arc_Hazd_FluxSpiritCommune": "fx_flux_spirit_commune.nif",
    "Arc_Hazd_FluxSpiritPossessionAlly": "fx_flux_spirit_possession_ally.nif",
    "Arc_Hazd_FluxSpiritRend": "fx_flux_spirit_rend.nif",
    "Arc_Hazd_FluxSpiritStrike": "fx_flux_spirit_strike.nif",
    "Arc_Hazd_FluxSpiritWard": "fx_flux_spirit_ward.nif",
    "Arc_Hazd_FluxStoneGolem": "fx_flux_stone_golem.nif",
    "Arc_Hazd_FluxSummonSkeleton": "fx_flux_summon_skeleton.nif",
    "Arc_Hazd_FluxTechDeployTurret": "fx_flux_tech_deploy_turret.nif",
    "Arc_Hazd_FluxTechEmp": "fx_flux_tech_emp.nif",
    "Arc_Hazd_FluxTechFabricate": "fx_flux_tech_fabricate.nif",
    "Arc_Hazd_FluxTechForceField": "fx_flux_tech_force_field.nif",
    "Arc_Hazd_FluxTechHologram": "fx_flux_tech_hologram.nif",
    "Arc_Hazd_FluxTechLaser": "fx_flux_tech_laser.nif",
    "Arc_Hazd_FluxTechNaniteSwarm": "fx_flux_tech_nanite_swarm.nif",
    "Arc_Hazd_FluxTechOverclock": "fx_flux_tech_overclock.nif",
    "Arc_Hazd_FluxTechPlasmaBolt": "fx_flux_tech_plasma_bolt.nif",
    "Arc_Hazd_FluxTechRailgun": "fx_flux_tech_railgun.nif",
    "Arc_Hazd_FluxTechRepairBot": "fx_flux_tech_repair_bot.nif",
    "Arc_Hazd_FluxTechScanner": "fx_flux_tech_scanner.nif",
    "Arc_Hazd_FluxTechShockGrenade": "fx_flux_tech_shock_grenade.nif",
    "Arc_Hazd_FluxTechTeslaCoil": "fx_flux_tech_tesla_coil.nif",
    "Arc_Hazd_FluxTechTrap": "fx_flux_tech_trap.nif",
    "Arc_Hazd_FluxTerrainAnchor": "fx_flux_terrain_anchor.nif",
    "Arc_Hazd_FluxTerrainChannel": "fx_flux_terrain_channel.nif",
    "Arc_Hazd_FluxTerrainFill": "fx_flux_terrain_fill.nif",
    "Arc_Hazd_FluxTerrainSculpt": "fx_flux_terrain_sculpt.nif",
    "Arc_Hazd_FluxTerrainSurfaceAlter": "fx_flux_terrain_surface_alter.nif",
    "Arc_Hazd_FluxTerrainTerraformRitual": "fx_flux_terrain_terraform_ritual.nif",
    "Arc_Hazd_FluxVenusMaw": "fx_flux_venus_maw.nif",
    "Arc_Hazd_FluxVenusMawAncient": "fx_flux_venus_maw_ancient.nif",
    "Arc_Hazd_FluxVenusMawToxic": "fx_flux_venus_maw_toxic.nif",
    "Arc_Hazd_FluxVisionMark": "fx_flux_vision_mark.nif",
    "Arc_Hazd_FluxVisionReveal": "fx_flux_vision_reveal.nif",
    "Arc_Hazd_FluxVisionScry": "fx_flux_vision_scry.nif",
    "Arc_Hazd_FluxWaterTidalStep": "fx_flux_water_tidal_step.nif",
    "Arc_Hazd_FluxWeatherBlizzard": "fx_flux_weather_blizzard.nif",
    "Arc_Hazd_FluxWeatherCallRain": "fx_flux_weather_call_rain.nif",
    "Arc_Hazd_FluxWeatherCallStorm": "fx_flux_weather_call_storm.nif",
    "Arc_Hazd_FluxWeatherChainLightning": "fx_flux_weather_chain_lightning.nif",
    "Arc_Hazd_FluxWeatherFlood": "fx_flux_weather_flood.nif",
    "Arc_Hazd_FluxWeatherFogBank": "fx_flux_weather_fog_bank.nif",
    "Arc_Hazd_FluxWeatherGaleForce": "fx_flux_weather_gale_force.nif",
    "Arc_Hazd_FluxWeatherHeatwave": "fx_flux_weather_heatwave.nif",
    "Arc_Hazd_FluxWeatherIceStorm": "fx_flux_weather_ice_storm.nif",
    "Arc_Hazd_FluxWeatherLightningStrike": "fx_flux_weather_lightning_strike.nif",
    "Arc_Hazd_FluxWildformBearMajor": "fx_flux_wildform_bear_major.nif",
    "Arc_Hazd_FluxWildformBirdMinor": "fx_flux_wildform_bird_minor.nif",
    "Arc_Hazd_FluxWildformCatMinor": "fx_flux_wildform_cat_minor.nif",
    "Arc_Hazd_FluxWildformDragonPrimal": "fx_flux_wildform_dragon_primal.nif",
    "Arc_Hazd_FluxWildformElementalPrimal": "fx_flux_wildform_elemental_primal.nif",
    "Arc_Hazd_FluxWildformPhoenixPrimal": "fx_flux_wildform_phoenix_primal.nif",
    "Arc_Hazd_FluxWildformTigerMajor": "fx_flux_wildform_tiger_major.nif",
    "Arc_Hazd_FluxWildformTreantMajor": "fx_flux_wildform_treant_major.nif",
    "Arc_Hazd_FluxWildformWolfMinor": "fx_flux_wildform_wolf_minor.nif",
    "Arc_Hazd_FluxWindTempestRush": "fx_flux_wind_tempest_rush.nif",
    "Arc_Hazd_FluxWispAnchor": "fx_flux_wisp_anchor.nif",
    "Arc_Hazd_FluxWispBeacon": "fx_flux_wisp_beacon.nif",
    "Arc_Hazd_FluxWispChannelLight": "fx_flux_wisp_channel_light.nif",
    "Arc_Hazd_FluxWispEcho": "fx_flux_wisp_echo.nif",
    "Arc_Hazd_FluxWispEvolution": "fx_flux_wisp_evolution.nif",
    "Arc_Hazd_FluxWispExplosion": "fx_flux_wisp_explosion.nif",
    "Arc_Hazd_FluxWispFusion": "fx_flux_wisp_fusion.nif",
    "Arc_Hazd_FluxWispLink": "fx_flux_wisp_link.nif",
    "Arc_Hazd_FluxWispLumenGuard": "fx_flux_wisp_lumen_guard.nif",
    "Arc_Hazd_FluxWispPossession": "fx_flux_wisp_possession.nif",
    "Arc_Hazd_FluxWispRelay": "fx_flux_wisp_relay.nif",
    "Arc_Hazd_FluxWispRitualConduit": "fx_flux_wisp_ritual_conduit.nif",
    "Arc_Hazd_FluxWispScout": "fx_flux_wisp_scout.nif",
    "Arc_Hazd_FluxWispScoutElite": "fx_flux_wisp_scout_elite.nif",
    "Arc_Hazd_FluxWispShield": "fx_flux_wisp_shield.nif",
    "Arc_Hazd_FluxWispStorm": "fx_flux_wisp_storm.nif",
    "Arc_Hazd_FluxWispSummonFire": "fx_flux_wisp_summon_fire.nif",
    "Arc_Hazd_FluxWispSummonLight": "fx_flux_wisp_summon_light.nif",
    "Arc_Hazd_FluxWispSummonPrismatic": "fx_flux_wisp_summon_prismatic.nif",
    "Arc_Hazd_FluxWispSummonShadow": "fx_flux_wisp_summon_shadow.nif",
    "Arc_Hazd_FluxWispSummonStorm": "fx_flux_wisp_summon_storm.nif",
    # --- FLUX_HAZD_MESH_END ---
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
        # --- FLUX_HAZD_FACTORY_BEGIN ---
        ("Arc_Hazd_FluxAnchorHarvestSluice", T_HAZD_MOTES, "Ether Harvest Sluice"),
        ("Arc_Hazd_FluxAnchorMasterNode", T_HAZD_MOTES, "Master Ether Node"),
        ("Arc_Hazd_FluxAnchorPortableStabilizer", T_HAZD_MOTES, "Portable Ether Stabilizer"),
        ("Arc_Hazd_FluxAnchorStabilizerNode", T_HAZD_MOTES, "Ether Stabilizer Node"),
        ("Arc_Hazd_FluxAnchorWardedBeacon", T_HAZD_MOTES, "Warded Ether Beacon"),
        ("Arc_Hazd_FluxBardicBattleAnthem", T_HAZD_MOTES, "bardic_battle_anthem"),
        ("Arc_Hazd_FluxBardicCacophony", T_HAZD_MOTES, "bardic_cacophony"),
        ("Arc_Hazd_FluxBardicCleansingCarol", T_HAZD_MOTES, "bardic_cleansing_carol"),
        ("Arc_Hazd_FluxBardicDreadMarch", T_HAZD_MOTES, "bardic_dread_march"),
        ("Arc_Hazd_FluxBardicEchoLocation", T_HAZD_WARP, "bardic_echo_location"),
        ("Arc_Hazd_FluxBardicEnchantingSong", T_HAZD_MOTES, "bardic_enchanting_song"),
        ("Arc_Hazd_FluxBardicHealingMelody", T_HAZD_MOTES, "bardic_healing_melody"),
        ("Arc_Hazd_FluxBardicHeroicBallad", T_HAZD_MOTES, "bardic_heroic_ballad"),
        ("Arc_Hazd_FluxBardicLullaby", T_HAZD_MOTES, "bardic_lullaby"),
        ("Arc_Hazd_FluxBardicQuickstep", T_HAZD_MOTES, "bardic_quickstep"),
        ("Arc_Hazd_FluxBardicRegenHymn", T_HAZD_MOTES, "bardic_regen_hymn"),
        ("Arc_Hazd_FluxBardicRequiem", T_HAZD_MOTES, "bardic_requiem"),
        ("Arc_Hazd_FluxBardicSonicBlast", T_HAZD_WELL, "bardic_sonic_blast"),
        ("Arc_Hazd_FluxBloodBoil", T_HAZD_MOTES, "Blood Boil"),
        ("Arc_Hazd_FluxBloodBolt", T_HAZD_MOTES, "Blood Bolt"),
        ("Arc_Hazd_FluxBloodLink", T_HAZD_MOTES, "Blood Link"),
        ("Arc_Hazd_FluxBloodNova", T_HAZD_WELL, "Blood Nova"),
        ("Arc_Hazd_FluxBloodPuppet", T_HAZD_MOTES, "Blood Puppet"),
        ("Arc_Hazd_FluxBloodRage", T_HAZD_MOTES, "Blood Rage"),
        ("Arc_Hazd_FluxBloodSacrifice", T_HAZD_MOTES, "Blood Sacrifice"),
        ("Arc_Hazd_FluxBloodShield", T_HAZD_MOTES, "Blood Shield"),
        ("Arc_Hazd_FluxBloodThrall", T_HAZD_MOTES, "Blood Thrall"),
        ("Arc_Hazd_FluxBloodTransfusion", T_HAZD_MOTES, "Blood Transfusion"),
        ("Arc_Hazd_FluxDarkShadowStep", T_HAZD_MOTES, "Shadow Step"),
        ("Arc_Hazd_FluxDragonAcidBreath", T_HAZD_FLAME, "Acid Breath"),
        ("Arc_Hazd_FluxDragonAspect", T_HAZD_MOTES, "Aspect of the Dragon"),
        ("Arc_Hazd_FluxDragonCallDrake", T_HAZD_MOTES, "Call Drake"),
        ("Arc_Hazd_FluxDragonFear", T_HAZD_MOTES, "Dragon Fear"),
        ("Arc_Hazd_FluxDragonFrostBreath", T_HAZD_FLAME, "Frost Breath"),
        ("Arc_Hazd_FluxDragonGoldSkin", T_HAZD_MOTES, "Gold Skin"),
        ("Arc_Hazd_FluxDragonHide", T_HAZD_MOTES, "Dragon Hide"),
        ("Arc_Hazd_FluxDragonHoardBlessing", T_HAZD_MOTES, "Hoard Blessing"),
        ("Arc_Hazd_FluxDragonLightningBreath", T_HAZD_FLAME, "Lightning Breath"),
        ("Arc_Hazd_FluxDragonPoisonBreath", T_HAZD_FLAME, "Poison Breath"),
        ("Arc_Hazd_FluxDragonPrismaticBreath", T_HAZD_FLAME, "Prismatic Breath"),
        ("Arc_Hazd_FluxDragonRoar", T_HAZD_MOTES, "Draconic Roar"),
        ("Arc_Hazd_FluxDragonSoul", T_HAZD_MOTES, "Dragon Soul"),
        ("Arc_Hazd_FluxDragonTailSwipe", T_HAZD_MOTES, "Tail Swipe"),
        ("Arc_Hazd_FluxDragonTreasureSense", T_HAZD_MOTES, "Treasure Sense"),
        ("Arc_Hazd_FluxDragonWingBuffet", T_HAZD_MOTES, "Wing Buffet"),
        ("Arc_Hazd_FluxDreamArchon", T_HAZD_WARP, "Dream Archon"),
        ("Arc_Hazd_FluxDreamBolt", T_HAZD_WARP, "Dream Bolt Template"),
        ("Arc_Hazd_FluxDreamGuardian", T_HAZD_WARP, "Dream Guardian"),
        ("Arc_Hazd_FluxDreamIllusion", T_HAZD_WARP, "Dream Illusion"),
        ("Arc_Hazd_FluxDreamLucidDreamstep", T_HAZD_WARP, "Lucid Dreamstep"),
        ("Arc_Hazd_FluxDreamManifest", T_HAZD_WARP, "Dream Manifest"),
        ("Arc_Hazd_FluxDreamMassSlumber", T_HAZD_WARP, "Mass Slumber"),
        ("Arc_Hazd_FluxDreamMirror", T_HAZD_WARP, "Mirror Image"),
        ("Arc_Hazd_FluxDreamNatureDream", T_HAZD_MOTES, "Nature Dream"),
        ("Arc_Hazd_FluxDreamNightmare", T_HAZD_WARP, "Nightmare"),
        ("Arc_Hazd_FluxDreamNightmareBolt", T_HAZD_WARP, "Nightmare Bolt"),
        ("Arc_Hazd_FluxDreamPhantasmalFire", T_HAZD_WARP, "Phantasmal Fire"),
        ("Arc_Hazd_FluxDreamSanctuary", T_HAZD_WARP, "Dream Sanctuary"),
        ("Arc_Hazd_FluxDreamSight", T_HAZD_WARP, "Dream Sight"),
        ("Arc_Hazd_FluxDreamSleep", T_HAZD_WARP, "Dream Sleep"),
        ("Arc_Hazd_FluxDreamTerror", T_HAZD_WARP, "Dream Terror"),
        ("Arc_Hazd_FluxDreamWalk", T_HAZD_WARP, "Dream Walk"),
        ("Arc_Hazd_FluxDruidAncestralEcho", T_HAZD_WARP, "Ancestral Echo"),
        ("Arc_Hazd_FluxDruidAnimalKinship", T_HAZD_MOTES, "Animal Kinship"),
        ("Arc_Hazd_FluxDruidAwakenTree", T_HAZD_MOTES, "Awaken Tree"),
        ("Arc_Hazd_FluxDruidAwakenedTree", T_HAZD_MOTES, "Awakened Tree"),
        ("Arc_Hazd_FluxDruidBlight", T_HAZD_MOTES, "Blight"),
        ("Arc_Hazd_FluxDruidCallRain", T_HAZD_MOTES, "Call Rain"),
        ("Arc_Hazd_FluxDruidCorrosiveBlight", T_HAZD_MOTES, "Corrosive Blight"),
        ("Arc_Hazd_FluxDruidCreateWater", T_HAZD_SINK, "Create Water"),
        ("Arc_Hazd_FluxDruidCrystalArmor", T_HAZD_SINK, "Crystal Armor"),
        ("Arc_Hazd_FluxDruidCrystalGrowth", T_HAZD_MOTES, "Crystal Growth"),
        ("Arc_Hazd_FluxDruidCrystalTapLeyLine", T_HAZD_MOTES, "Tap Ley Line"),
        ("Arc_Hazd_FluxDruidDeadlyPoison", T_HAZD_MOTES, "Deadly Poison"),
        ("Arc_Hazd_FluxDruidDecayZone", T_HAZD_MOTES, "Decay Zone"),
        ("Arc_Hazd_FluxDruidDeepRoots", T_HAZD_MOTES, "Deep Roots"),
        ("Arc_Hazd_FluxDruidDreamZone", T_HAZD_WARP, "Dream Zone"),
        ("Arc_Hazd_FluxDruidEarthMeld", T_HAZD_SINK, "Earth Meld"),
        ("Arc_Hazd_FluxDruidEarthSymbiosis", T_HAZD_SINK, "Earth Symbiosis"),
        ("Arc_Hazd_FluxDruidEntangle", T_HAZD_MOTES, "Entangle"),
        ("Arc_Hazd_FluxDruidEntanglingVines", T_HAZD_MOTES, "Entangling Vines"),
        ("Arc_Hazd_FluxDruidEternalGrove", T_HAZD_MOTES, "Eternal Grove"),
        ("Arc_Hazd_FluxDruidEternalGroveSpell", T_HAZD_MOTES, "Eternal Grove"),
        ("Arc_Hazd_FluxDruidForestWalk", T_HAZD_MOTES, "Forest Walk"),
        ("Arc_Hazd_FluxDruidFungalGrowth", T_HAZD_MOTES, "Fungal Growth"),
        ("Arc_Hazd_FluxDruidFungalSpore", T_HAZD_MOTES, "Fungal Spore"),
        ("Arc_Hazd_FluxDruidGraspingVines", T_HAZD_SINK, "Grasping Vines"),
        ("Arc_Hazd_FluxDruidGroveBlessing", T_HAZD_MOTES, "Grove Blessing"),
        ("Arc_Hazd_FluxDruidGroveGuardian", T_HAZD_MOTES, "Grove Guardian"),
        ("Arc_Hazd_FluxDruidGroveRitual", T_HAZD_MOTES, "Grove Ritual"),
        ("Arc_Hazd_FluxDruidHealNature", T_HAZD_MOTES, "Nature's Healing"),
        ("Arc_Hazd_FluxDruidLifebloom", T_HAZD_MOTES, "Lifebloom"),
        ("Arc_Hazd_FluxDruidMajorWildshape", T_HAZD_MOTES, "Major Wildshape"),
        ("Arc_Hazd_FluxDruidMetalExtractMinerals", T_HAZD_SINK, "Extract Minerals"),
        ("Arc_Hazd_FluxDruidMetalMagneticField", T_HAZD_SINK, "Magnetic Field"),
        ("Arc_Hazd_FluxDruidMinorWildshape", T_HAZD_MOTES, "Minor Wildshape"),
        ("Arc_Hazd_FluxDruidMutatedPoison", T_HAZD_MOTES, "Mutated Poison"),
        ("Arc_Hazd_FluxDruidNatureCommunion", T_HAZD_MOTES, "Nature Communion"),
        ("Arc_Hazd_FluxDruidNatureWrath", T_HAZD_MOTES, "Nature's Wrath"),
        ("Arc_Hazd_FluxDruidPackHunt", T_HAZD_MOTES, "Pack Hunt"),
        ("Arc_Hazd_FluxDruidPlantCommune", T_HAZD_MOTES, "Plant Commune"),
        ("Arc_Hazd_FluxDruidPlantGrowth", T_HAZD_MOTES, "Plant Growth"),
        ("Arc_Hazd_FluxDruidPoisonCloud", T_HAZD_MOTES, "Poison Cloud"),
        ("Arc_Hazd_FluxDruidPoisonIvy", T_HAZD_MOTES, "Poison Ivy"),
        ("Arc_Hazd_FluxDruidPoisonMist", T_HAZD_MOTES, "Poison Mist"),
        ("Arc_Hazd_FluxDruidPoisonTouch", T_HAZD_MOTES, "Poison Touch"),
        ("Arc_Hazd_FluxDruidPoisonVineEntangle", T_HAZD_MOTES, "Poison Vine Entangle"),
        ("Arc_Hazd_FluxDruidPoisonWeapon", T_HAZD_MOTES, "Poison Weapon"),
        ("Arc_Hazd_FluxDruidPreparedRitual", T_HAZD_MOTES, "Prepared Ritual"),
        ("Arc_Hazd_FluxDruidRegenerate", T_HAZD_MOTES, "Regeneration"),
        ("Arc_Hazd_FluxDruidRot", T_HAZD_MOTES, "Rot"),
        ("Arc_Hazd_FluxDruidSeasonalRite", T_HAZD_MOTES, "Seasonal Rite"),
        ("Arc_Hazd_FluxDruidSeismicEarthquake", T_HAZD_SINK, "Earthquake"),
        ("Arc_Hazd_FluxDruidSeismicTremor", T_HAZD_SINK, "Tremor"),
        ("Arc_Hazd_FluxDruidSpiritCommunion", T_HAZD_MOTES, "Spirit Communion"),
        ("Arc_Hazd_FluxDruidSpiritGuide", T_HAZD_WARP, "Spirit Guide"),
        ("Arc_Hazd_FluxDruidSpreadingRot", T_HAZD_MOTES, "Spreading Rot"),
        ("Arc_Hazd_FluxDruidStackingVenom", T_HAZD_MOTES, "Stacking Venom"),
        ("Arc_Hazd_FluxDruidStoneBurrow", T_HAZD_SINK, "Burrow"),
        ("Arc_Hazd_FluxDruidStoneLowerEarth", T_HAZD_SINK, "Lower Earth"),
        ("Arc_Hazd_FluxDruidStonePetrify", T_HAZD_SINK, "Petrify"),
        ("Arc_Hazd_FluxDruidStonePillar", T_HAZD_SINK, "Stone Pillar"),
        ("Arc_Hazd_FluxDruidStoneRaiseEarth", T_HAZD_SINK, "Raise Earth"),
        ("Arc_Hazd_FluxDruidStoneSpikes", T_HAZD_SINK, "Stone Spikes"),
        ("Arc_Hazd_FluxDruidStoneWall", T_HAZD_SINK, "Stone Wall"),
        ("Arc_Hazd_FluxDruidStranglingVines", T_HAZD_MOTES, "Strangling Vines"),
        ("Arc_Hazd_FluxDruidSummonBear", T_HAZD_MOTES, "Summon Bear"),
        ("Arc_Hazd_FluxDruidSummonTreant", T_HAZD_MOTES, "Summon Treant"),
        ("Arc_Hazd_FluxDruidSummonWolf", T_HAZD_MOTES, "Summon Wolf"),
        ("Arc_Hazd_FluxDruidSunlight", T_HAZD_MOTES, "Sunlight"),
        ("Arc_Hazd_FluxDruidSymbioticBond", T_HAZD_MOTES, "Symbiotic Bond"),
        ("Arc_Hazd_FluxDruidTerrainMerge", T_HAZD_SINK, "Terrain Merge"),
        ("Arc_Hazd_FluxDruidThornWall", T_HAZD_MOTES, "Wall of Thorns"),
        ("Arc_Hazd_FluxDruidToxicBreath", T_HAZD_FLAME, "Toxic Breath"),
        ("Arc_Hazd_FluxDruidTreeSymbiosis", T_HAZD_MOTES, "Tree Symbiosis"),
        ("Arc_Hazd_FluxDruidVenomStrike", T_HAZD_MOTES, "Venom Strike"),
        ("Arc_Hazd_FluxDruidVenomousThorns", T_HAZD_MOTES, "Venomous Thorns"),
        ("Arc_Hazd_FluxDruidVerdantGrowth", T_HAZD_MOTES, "Verdant Growth"),
        ("Arc_Hazd_FluxDruidVineArmor", T_HAZD_MOTES, "Vine Armor"),
        ("Arc_Hazd_FluxDruidVineBridge", T_HAZD_MOTES, "Vine Bridge"),
        ("Arc_Hazd_FluxDruidVineGrasp", T_HAZD_MOTES, "Grasping Vines"),
        ("Arc_Hazd_FluxDruidVineLash", T_HAZD_MOTES, "Vine Lash"),
        ("Arc_Hazd_FluxDruidVineNet", T_HAZD_MOTES, "Vine Net"),
        ("Arc_Hazd_FluxDruidVineNetwork", T_HAZD_MOTES, "Vine Network"),
        ("Arc_Hazd_FluxDruidVineStorm", T_HAZD_MOTES, "Vine Storm"),
        ("Arc_Hazd_FluxDruidVineTrap", T_HAZD_WELL, "Vine Trap"),
        ("Arc_Hazd_FluxDruidVineWall", T_HAZD_MOTES, "Wall of Vines"),
        ("Arc_Hazd_FluxDruidWeatherRitual", T_HAZD_MOTES, "Weather Ritual"),
        ("Arc_Hazd_FluxDruidWeavingVines", T_HAZD_MOTES, "Weaving Vines"),
        ("Arc_Hazd_FluxDruidWildCall", T_HAZD_MOTES, "Wild Call"),
        ("Arc_Hazd_FluxDruidWindWalk", T_HAZD_MOTES, "Wind Walk"),
        ("Arc_Hazd_FluxDruidWither", T_HAZD_MOTES, "Wither"),
        ("Arc_Hazd_FluxEarthStoneShield", T_HAZD_SINK, "Stone Shield"),
        ("Arc_Hazd_FluxEarthTerraform", T_HAZD_SINK, "Terraform"),
        ("Arc_Hazd_FluxElementAbsoluteZero", T_HAZD_MOTES, "Absolute Zero"),
        ("Arc_Hazd_FluxElementBallLightning", T_HAZD_WARP, "Ball Lightning"),
        ("Arc_Hazd_FluxElementChainLightning", T_HAZD_WARP, "Chain Lightning"),
        ("Arc_Hazd_FluxElementFireLance", T_HAZD_FLAME, "Fire Lance"),
        ("Arc_Hazd_FluxElementFireWall", T_HAZD_FLAME, "Fire Wall"),
        ("Arc_Hazd_FluxElementFireball", T_HAZD_FLAME, "Fireball"),
        ("Arc_Hazd_FluxElementFreeze", T_HAZD_MOTES, "Freeze"),
        ("Arc_Hazd_FluxElementGlacialSpike", T_HAZD_WELL, "Glacial Spike"),
        ("Arc_Hazd_FluxElementIceBolt", T_HAZD_FLAME, "Ice Bolt"),
        ("Arc_Hazd_FluxElementIceShield", T_HAZD_SWIRL, "Ice Shield"),
        ("Arc_Hazd_FluxElementImmolate", T_HAZD_FLAME, "Immolate"),
        ("Arc_Hazd_FluxElementMagmaFlow", T_HAZD_SINK, "Magma Flow"),
        ("Arc_Hazd_FluxElementMeteor", T_HAZD_MOTES, "Meteor"),
        ("Arc_Hazd_FluxElementMjolnir", T_HAZD_WARP, "Mjolnir's Call"),
        ("Arc_Hazd_FluxElementPrimalChaos", T_HAZD_MOTES, "Primal Chaos"),
        ("Arc_Hazd_FluxElementShock", T_HAZD_MOTES, "Shock"),
        ("Arc_Hazd_FluxElementSteamBurst", T_HAZD_FLAME, "Steam Burst"),
        ("Arc_Hazd_FluxElementThunderclap", T_HAZD_WARP, "Thunderclap"),
        ("Arc_Hazd_FluxEtherAnchorBind", T_HAZD_MOTES, "Anchor Binding"),
        ("Arc_Hazd_FluxEtherApplyMutation", T_HAZD_MOTES, "Apply Ether Mutation"),
        ("Arc_Hazd_FluxEtherBreezeCalm", T_HAZD_MOTES, "Calm Ether Breeze"),
        ("Arc_Hazd_FluxEtherCalmingBreeze", T_HAZD_MOTES, "Calming Breeze"),
        ("Arc_Hazd_FluxEtherChannelStabilize", T_HAZD_MOTES, "Ether Stabilization Channel"),
        ("Arc_Hazd_FluxEtherGaleMutating", T_HAZD_WARP, "Mutating Ether Gale"),
        ("Arc_Hazd_FluxEtherGust", T_HAZD_MOTES, "Ether Gust"),
        ("Arc_Hazd_FluxEtherGustMinor", T_HAZD_MOTES, "Minor Ether Gust"),
        ("Arc_Hazd_FluxEtherHarvestMajor", T_HAZD_MOTES, "Major Ether Harvest"),
        ("Arc_Hazd_FluxEtherHarvestMinor", T_HAZD_MOTES, "Minor Ether Harvest"),
        ("Arc_Hazd_FluxEtherProvokeField", T_HAZD_MOTES, "Provoke Ether Field"),
        ("Arc_Hazd_FluxEtherSpellseedExtract", T_HAZD_MOTES, "SpellSeed Extraction"),
        ("Arc_Hazd_FluxEtherStabilizeAdvanced", T_HAZD_MOTES, "Advanced Ether Stabilization"),
        ("Arc_Hazd_FluxEtherStabilizeBasic", T_HAZD_MOTES, "Basic Ether Stabilization"),
        ("Arc_Hazd_FluxEtherStormCharged", T_HAZD_WARP, "Charged Ether Storm"),
        ("Arc_Hazd_FluxFireInfernoBurst", T_HAZD_FLAME, "Inferno Burst"),
        ("Arc_Hazd_FluxGeoscienceCoreSample", T_HAZD_FLAME, "Core Sample"),
        ("Arc_Hazd_FluxGeoscienceGeodeBurst", T_HAZD_SINK, "Geode Burst"),
        ("Arc_Hazd_FluxGeoscienceResonanceScan", T_HAZD_SINK, "Resonance Scan"),
        ("Arc_Hazd_FluxGeoscienceStratumWall", T_HAZD_SINK, "Stratum Wall"),
        ("Arc_Hazd_FluxGolemConstruct", T_HAZD_MOTES, "Animated Construct"),
        ("Arc_Hazd_FluxGolemancyCommand", T_HAZD_MOTES, "Direct Command"),
        ("Arc_Hazd_FluxGolemancyExplosion", T_HAZD_MOTES, "Golem Self-Destruct"),
        ("Arc_Hazd_FluxGolemancyOverdrive", T_HAZD_MOTES, "Golem Overdrive"),
        ("Arc_Hazd_FluxGolemancyReinforce", T_HAZD_MOTES, "Reinforce Golem"),
        ("Arc_Hazd_FluxGolemancyRepair", T_HAZD_MOTES, "Repair Golem"),
        ("Arc_Hazd_FluxGolemancyStoneFist", T_HAZD_SINK, "Stone Fist"),
        ("Arc_Hazd_FluxGolemancySummonClay", T_HAZD_MOTES, "Summon Clay Golem"),
        ("Arc_Hazd_FluxGolemancySummonIron", T_HAZD_MOTES, "Forge Iron Sentinel"),
        ("Arc_Hazd_FluxGolemancySummonStone", T_HAZD_SINK, "Summon Stone Warrior"),
        ("Arc_Hazd_FluxGolemancyTransfer", T_HAZD_MOTES, "Transfer Consciousness"),
        ("Arc_Hazd_FluxHybridBoneSpecterGolem", T_HAZD_WARP, "Bone Specter Golem"),
        ("Arc_Hazd_FluxHybridCrystalSkeleton", T_HAZD_WARP, "Crystal Skeleton"),
        ("Arc_Hazd_FluxHybridFrostBear", T_HAZD_SWIRL, "Frost Bear"),
        ("Arc_Hazd_FluxHybridIronThrall", T_HAZD_WARP, "Iron Thrall"),
        ("Arc_Hazd_FluxHybridMistyGrove", T_HAZD_MOTES, "Misty Grove"),
        ("Arc_Hazd_FluxHybridRitualStorm", T_HAZD_WARP, "Ritual Storm"),
        ("Arc_Hazd_FluxHybridSolarBloom", T_HAZD_MOTES, "Solar Bloom"),
        ("Arc_Hazd_FluxHybridStoneWraith", T_HAZD_WARP, "Stone Wraith"),
        ("Arc_Hazd_FluxHybridStormGrove", T_HAZD_MOTES, "Storm Grove"),
        ("Arc_Hazd_FluxHybridStormWolf", T_HAZD_WARP, "Storm Wolf"),
        ("Arc_Hazd_FluxHybridTornadoGrove", T_HAZD_MOTES, "Tornado Grove"),
        ("Arc_Hazd_FluxHybridVerdantRainSpell", T_HAZD_MOTES, "Verdant Rain"),
        ("Arc_Hazd_FluxIceFrostBarrier", T_HAZD_SWIRL, "Frost Barrier"),
        ("Arc_Hazd_FluxLightRadiantBurst", T_HAZD_WELL, "Radiant Burst"),
        ("Arc_Hazd_FluxLightningChainBolt", T_HAZD_WARP, "Chain Bolt"),
        ("Arc_Hazd_FluxManaBurst", T_HAZD_WELL, "Mana Burst"),
        ("Arc_Hazd_FluxManaChannelStream", T_HAZD_MOTES, "Mana Channel Stream"),
        ("Arc_Hazd_FluxManaReserveWard", T_HAZD_MOTES, "Mana Reserve Ward"),
        ("Arc_Hazd_FluxManaSiphonBolt", T_HAZD_MOTES, "Mana Siphon Bolt"),
        ("Arc_Hazd_FluxNecTemplateBindWraith", T_HAZD_WARP, "Bind Wraith"),
        ("Arc_Hazd_FluxNecTemplateCorruptionTransfer", T_HAZD_MOTES, "Transfer Corruption"),
        ("Arc_Hazd_FluxNecTemplateCurseDespair", T_HAZD_MOTES, "Curse of Despair"),
        ("Arc_Hazd_FluxNecTemplateRaiseGhoul", T_HAZD_MOTES, "Raise Ghoul"),
        ("Arc_Hazd_FluxNecTemplateRitualMassRaising", T_HAZD_MOTES, "Ritual of Mass Raising"),
        ("Arc_Hazd_FluxNecTemplateRotCloud", T_HAZD_MOTES, "Cloud of Rot"),
        ("Arc_Hazd_FluxNecTemplateSoulHarvestRitual", T_HAZD_MOTES, "Soul Harvest Ritual"),
        ("Arc_Hazd_FluxNecroAnimateDead", T_HAZD_MOTES, "Animate Dead"),
        ("Arc_Hazd_FluxNecroBoneGolem", T_HAZD_MOTES, "Call Bone Golem"),
        ("Arc_Hazd_FluxNecroBoneLance", T_HAZD_MOTES, "Bone Lance"),
        ("Arc_Hazd_FluxNecroBoneStorm", T_HAZD_WARP, "Bone Storm"),
        ("Arc_Hazd_FluxNecroCommandUndead", T_HAZD_MOTES, "Command Undead"),
        ("Arc_Hazd_FluxNecroCorpseExplosion", T_HAZD_MOTES, "Corpse Explosion"),
        ("Arc_Hazd_FluxNecroDeathKnight", T_HAZD_MOTES, "Summon Death Knight"),
        ("Arc_Hazd_FluxNecroDeathWard", T_HAZD_MOTES, "Death Ward"),
        ("Arc_Hazd_FluxNecroDeathsEmbrace", T_HAZD_MOTES, "Death's Embrace"),
        ("Arc_Hazd_FluxNecroDetectUndead", T_HAZD_MOTES, "Detect Undead"),
        ("Arc_Hazd_FluxNecroFingerOfDeath", T_HAZD_MOTES, "Finger of Death"),
        ("Arc_Hazd_FluxNecroLifeTap", T_HAZD_MOTES, "Life Tap"),
        ("Arc_Hazd_FluxNecroRaiseSkeleton", T_HAZD_MOTES, "Raise Skeleton"),
        ("Arc_Hazd_FluxNecroSoulRend", T_HAZD_WARP, "Soul Rend"),
        ("Arc_Hazd_FluxNecroSoulSight", T_HAZD_MOTES, "Soul Sight"),
        ("Arc_Hazd_FluxNecroSummonWraith", T_HAZD_MOTES, "Summon Wraith"),
        ("Arc_Hazd_FluxNecroUndeadFortitude", T_HAZD_MOTES, "Undead Fortitude"),
        ("Arc_Hazd_FluxNecroWither", T_HAZD_MOTES, "Wither"),
        ("Arc_Hazd_FluxNightmareCorruptionHorror", T_HAZD_MOTES, "Corruption Horror"),
        ("Arc_Hazd_FluxNightmareShadow", T_HAZD_MOTES, "Shadow Nightmare"),
        ("Arc_Hazd_FluxNoiseShout", T_HAZD_MOTES, "Shout"),
        ("Arc_Hazd_FluxNoiseSilenceWard", T_HAZD_MOTES, "Silence Ward"),
        ("Arc_Hazd_FluxNoiseSonarPulse", T_HAZD_MOTES, "Sonar Pulse"),
        ("Arc_Hazd_FluxPactAgonizingBlast", T_HAZD_WELL, "Agonizing Blast"),
        ("Arc_Hazd_FluxPactBestowCurse", T_HAZD_MOTES, "Bestow Curse"),
        ("Arc_Hazd_FluxPactDarkGift", T_HAZD_MOTES, "Dark Gift"),
        ("Arc_Hazd_FluxPactDarkVision", T_HAZD_MOTES, "Eldritch Sight"),
        ("Arc_Hazd_FluxPactDimensionDoor", T_HAZD_MOTES, "Dimension Door"),
        ("Arc_Hazd_FluxPactEldritchBlast", T_HAZD_FLAME, "Eldritch Blast"),
        ("Arc_Hazd_FluxPactHex", T_HAZD_MOTES, "Hex"),
        ("Arc_Hazd_FluxPactPatronIntervention", T_HAZD_MOTES, "Patron's Intervention"),
        ("Arc_Hazd_FluxPactSummonDemon", T_HAZD_MOTES, "Summon Lesser Demon"),
        ("Arc_Hazd_FluxPactSummonFamiliar", T_HAZD_MOTES, "Summon Familiar"),
        ("Arc_Hazd_FluxPollutionDump", T_HAZD_MOTES, "Pollution Dump"),
        ("Arc_Hazd_FluxPollutionPurge", T_HAZD_MOTES, "Pollution Purge"),
        ("Arc_Hazd_FluxPollutionSmogCloak", T_HAZD_MOTES, "Smog Cloak"),
        ("Arc_Hazd_FluxRitualAdvancedStabilize", T_HAZD_MOTES, "Advanced Ether Stabilization"),
        ("Arc_Hazd_FluxRitualBasicStabilize", T_HAZD_MOTES, "Basic Ether Stabilization"),
        ("Arc_Hazd_FluxRitualBindSpiritToGolem", T_HAZD_WARP, "Bind Spirit to Golem"),
        ("Arc_Hazd_FluxRitualBindThrall", T_HAZD_MOTES, "Bind Thrall"),
        ("Arc_Hazd_FluxRitualBlessing", T_HAZD_MOTES, "Ritual of Blessing"),
        ("Arc_Hazd_FluxRitualFieldDissipate", T_HAZD_MOTES, "Ether Field Dissipation"),
        ("Arc_Hazd_FluxRitualGolemElementalInfusion", T_HAZD_WARP, "Elemental Infusion"),
        ("Arc_Hazd_FluxRitualGolemEnhancement", T_HAZD_MOTES, "Golem Enhancement"),
        ("Arc_Hazd_FluxRitualGolemMasterwork", T_HAZD_MOTES, "Masterwork Transformation"),
        ("Arc_Hazd_FluxRitualMutationPurge", T_HAZD_MOTES, "Ether Mutation Purge"),
        ("Arc_Hazd_FluxRitualNightmareSeed", T_HAZD_MOTES, "Nightmare Seed"),
        ("Arc_Hazd_FluxRitualQuickStabilize", T_HAZD_MOTES, "Quick Ether Stabilization"),
        ("Arc_Hazd_FluxRitualSpellseedExtract", T_HAZD_MOTES, "SpellSeed Extraction Ritual"),
        ("Arc_Hazd_FluxRitualSummonBloodServant", T_HAZD_MOTES, "Summon Blood Servant"),
        ("Arc_Hazd_FluxRitualSummonElemental", T_HAZD_FLAME, "Summon Elemental"),
        ("Arc_Hazd_FluxRiverBlessing", T_HAZD_WARP, "River Blessing"),
        ("Arc_Hazd_FluxRiverBuildWeir", T_HAZD_MOTES, "Build Weir"),
        ("Arc_Hazd_FluxRiverCarveChannel", T_HAZD_SINK, "Carve Channel"),
        ("Arc_Hazd_FluxRiverConstructLock", T_HAZD_MOTES, "Construct Lock"),
        ("Arc_Hazd_FluxRiverDivertSpring", T_HAZD_MOTES, "Divert Spring"),
        ("Arc_Hazd_FluxRiverScourBed", T_HAZD_MOTES, "Scour Bed"),
        ("Arc_Hazd_FluxRiverSiltDeposit", T_HAZD_MOTES, "Silt Deposit"),
        ("Arc_Hazd_FluxRiverWhirlpoolCall", T_HAZD_MOTES, "Whirlpool Call"),
        ("Arc_Hazd_FluxRuneActivate", T_HAZD_MOTES, "Activate Runes"),
        ("Arc_Hazd_FluxRuneFireBurst", T_HAZD_FLAME, "Rune of Flames"),
        ("Arc_Hazd_FluxRuneIcePrison", T_HAZD_SWIRL, "Rune of Frost"),
        ("Arc_Hazd_FluxRuneInfernoCircle", T_HAZD_FLAME, "Inferno Circle"),
        ("Arc_Hazd_FluxRuneInscribe", T_HAZD_MOTES, "Inscribe Rune"),
        ("Arc_Hazd_FluxRuneLightningArc", T_HAZD_WARP, "Rune of Lightning"),
        ("Arc_Hazd_FluxRuneStormCall", T_HAZD_WARP, "Storm Rune Combination"),
        ("Arc_Hazd_FluxRuneTrapExplosive", T_HAZD_MOTES, "Explosive Rune Trap"),
        ("Arc_Hazd_FluxRuneWardElemental", T_HAZD_MOTES, "Elemental Ward"),
        ("Arc_Hazd_FluxRuneWardProtection", T_HAZD_MOTES, "Ward of Protection"),
        ("Arc_Hazd_FluxShadowWraith", T_HAZD_WARP, "Shadow Wraith"),
        ("Arc_Hazd_FluxSkeletonWarrior", T_HAZD_MOTES, "Skeleton Warrior"),
        ("Arc_Hazd_FluxSpectreEcho", T_HAZD_WARP, "Spectral Echo"),
        ("Arc_Hazd_FluxSpectreEtherealWalk", T_HAZD_MOTES, "Ethereal Walk"),
        ("Arc_Hazd_FluxSpectreGhostForm", T_HAZD_MOTES, "Ghost Form"),
        ("Arc_Hazd_FluxSpectreHaunt", T_HAZD_MOTES, "Haunt"),
        ("Arc_Hazd_FluxSpectrePhaseLance", T_HAZD_WARP, "Phase Lance"),
        ("Arc_Hazd_FluxSpectrePhaseShift", T_HAZD_WARP, "Phase Shift"),
        ("Arc_Hazd_FluxSpectrePhaseStep", T_HAZD_WARP, "Phase Step"),
        ("Arc_Hazd_FluxSpectrePossession", T_HAZD_MOTES, "Spectral Possession"),
        ("Arc_Hazd_FluxSpectreSpiritSight", T_HAZD_WARP, "Spirit Sight"),
        ("Arc_Hazd_FluxSpellfusionMerge", T_HAZD_WELL, "Spell Fusion Merge"),
        ("Arc_Hazd_FluxSpellfusionOverclock", T_HAZD_MOTES, "Fusion Overclock"),
        ("Arc_Hazd_FluxSpiritAnchor", T_HAZD_WARP, "Spirit Anchor"),
        ("Arc_Hazd_FluxSpiritBanish", T_HAZD_WARP, "Banish Spirit"),
        ("Arc_Hazd_FluxSpiritBinding", T_HAZD_WARP, "Spirit Binding"),
        ("Arc_Hazd_FluxSpiritCall", T_HAZD_WARP, "Spirit Call"),
        ("Arc_Hazd_FluxSpiritChannel", T_HAZD_WARP, "Spirit Channel"),
        ("Arc_Hazd_FluxSpiritCommune", T_HAZD_WARP, "Commune with Spirits"),
        ("Arc_Hazd_FluxSpiritPossessionAlly", T_HAZD_WARP, "Spirit Empowerment"),
        ("Arc_Hazd_FluxSpiritRend", T_HAZD_WARP, "Spirit Rend"),
        ("Arc_Hazd_FluxSpiritStrike", T_HAZD_WARP, "Spirit Strike"),
        ("Arc_Hazd_FluxSpiritWard", T_HAZD_WARP, "Spirit Ward"),
        ("Arc_Hazd_FluxStoneGolem", T_HAZD_SINK, "Stone Golem"),
        ("Arc_Hazd_FluxSummonSkeleton", T_HAZD_MOTES, "Summon Skeleton"),
        ("Arc_Hazd_FluxTechDeployTurret", T_HAZD_MOTES, "Deploy Turret"),
        ("Arc_Hazd_FluxTechEmp", T_HAZD_WELL, "EMP Burst"),
        ("Arc_Hazd_FluxTechFabricate", T_HAZD_MOTES, "Fabricate Device"),
        ("Arc_Hazd_FluxTechForceField", T_HAZD_MOTES, "Force Field"),
        ("Arc_Hazd_FluxTechHologram", T_HAZD_MOTES, "Holographic Decoy"),
        ("Arc_Hazd_FluxTechLaser", T_HAZD_FLAME, "Laser Beam"),
        ("Arc_Hazd_FluxTechNaniteSwarm", T_HAZD_MOTES, "Nanite Swarm"),
        ("Arc_Hazd_FluxTechOverclock", T_HAZD_MOTES, "Overclock"),
        ("Arc_Hazd_FluxTechPlasmaBolt", T_HAZD_FLAME, "Plasma Bolt"),
        ("Arc_Hazd_FluxTechRailgun", T_HAZD_FLAME, "Railgun"),
        ("Arc_Hazd_FluxTechRepairBot", T_HAZD_MOTES, "Repair Bot"),
        ("Arc_Hazd_FluxTechScanner", T_HAZD_MOTES, "Scanner Drone"),
        ("Arc_Hazd_FluxTechShockGrenade", T_HAZD_MOTES, "Shock Grenade"),
        ("Arc_Hazd_FluxTechTeslaCoil", T_HAZD_MOTES, "Tesla Coil"),
        ("Arc_Hazd_FluxTechTrap", T_HAZD_MOTES, "Deploy Trap"),
        ("Arc_Hazd_FluxTerrainAnchor", T_HAZD_SINK, "Terrain Anchor"),
        ("Arc_Hazd_FluxTerrainChannel", T_HAZD_SINK, "Terrain Channel"),
        ("Arc_Hazd_FluxTerrainFill", T_HAZD_SINK, "Terrain Fill"),
        ("Arc_Hazd_FluxTerrainSculpt", T_HAZD_SINK, "Terrain Sculpt"),
        ("Arc_Hazd_FluxTerrainSurfaceAlter", T_HAZD_SINK, "Surface Alter"),
        ("Arc_Hazd_FluxTerrainTerraformRitual", T_HAZD_SINK, "Terraform Ritual"),
        ("Arc_Hazd_FluxVenusMaw", T_HAZD_MOTES, "Venus Maw"),
        ("Arc_Hazd_FluxVenusMawAncient", T_HAZD_MOTES, "Ancient Venus Maw"),
        ("Arc_Hazd_FluxVenusMawToxic", T_HAZD_MOTES, "Toxic Venus Maw"),
        ("Arc_Hazd_FluxVisionMark", T_HAZD_MOTES, "Mark Target"),
        ("Arc_Hazd_FluxVisionReveal", T_HAZD_MOTES, "Reveal Field"),
        ("Arc_Hazd_FluxVisionScry", T_HAZD_MOTES, "Scry"),
        ("Arc_Hazd_FluxWaterTidalStep", T_HAZD_MOTES, "Tidal Step"),
        ("Arc_Hazd_FluxWeatherBlizzard", T_HAZD_MOTES, "Blizzard"),
        ("Arc_Hazd_FluxWeatherCallRain", T_HAZD_MOTES, "Call Rain"),
        ("Arc_Hazd_FluxWeatherCallStorm", T_HAZD_WARP, "Call Storm"),
        ("Arc_Hazd_FluxWeatherChainLightning", T_HAZD_WARP, "Chain Lightning"),
        ("Arc_Hazd_FluxWeatherFlood", T_HAZD_MOTES, "Flash Flood"),
        ("Arc_Hazd_FluxWeatherFogBank", T_HAZD_MOTES, "Summon Fog"),
        ("Arc_Hazd_FluxWeatherGaleForce", T_HAZD_MOTES, "Gale Force"),
        ("Arc_Hazd_FluxWeatherHeatwave", T_HAZD_MOTES, "Heat Wave"),
        ("Arc_Hazd_FluxWeatherIceStorm", T_HAZD_WARP, "Ice Storm"),
        ("Arc_Hazd_FluxWeatherLightningStrike", T_HAZD_WARP, "Lightning Strike"),
        ("Arc_Hazd_FluxWildformBearMajor", T_HAZD_MOTES, "Bear Form"),
        ("Arc_Hazd_FluxWildformBirdMinor", T_HAZD_MOTES, "Bird Form"),
        ("Arc_Hazd_FluxWildformCatMinor", T_HAZD_MOTES, "Cat Form"),
        ("Arc_Hazd_FluxWildformDragonPrimal", T_HAZD_FLAME, "Dragon Form"),
        ("Arc_Hazd_FluxWildformElementalPrimal", T_HAZD_MOTES, "Elemental Form"),
        ("Arc_Hazd_FluxWildformPhoenixPrimal", T_HAZD_FLAME, "Phoenix Form"),
        ("Arc_Hazd_FluxWildformTigerMajor", T_HAZD_MOTES, "Tiger Form"),
        ("Arc_Hazd_FluxWildformTreantMajor", T_HAZD_MOTES, "Treant Form"),
        ("Arc_Hazd_FluxWildformWolfMinor", T_HAZD_MOTES, "Wolf Form"),
        ("Arc_Hazd_FluxWindTempestRush", T_HAZD_MOTES, "Tempest Rush"),
        ("Arc_Hazd_FluxWispAnchor", T_HAZD_MOTES, "Wisp Anchor"),
        ("Arc_Hazd_FluxWispBeacon", T_HAZD_MOTES, "Wisp Beacon"),
        ("Arc_Hazd_FluxWispChannelLight", T_HAZD_MOTES, "Channel Light"),
        ("Arc_Hazd_FluxWispEcho", T_HAZD_WARP, "Echo Wisp"),
        ("Arc_Hazd_FluxWispEvolution", T_HAZD_MOTES, "Wisp Evolution"),
        ("Arc_Hazd_FluxWispExplosion", T_HAZD_MOTES, "Wisp Explosion"),
        ("Arc_Hazd_FluxWispFusion", T_HAZD_MOTES, "Wisp Fusion"),
        ("Arc_Hazd_FluxWispLink", T_HAZD_MOTES, "Wisp Link"),
        ("Arc_Hazd_FluxWispLumenGuard", T_HAZD_MOTES, "Lumen Guard"),
        ("Arc_Hazd_FluxWispPossession", T_HAZD_MOTES, "Wisp Possession"),
        ("Arc_Hazd_FluxWispRelay", T_HAZD_MOTES, "Wisp Relay"),
        ("Arc_Hazd_FluxWispRitualConduit", T_HAZD_MOTES, "Ritual Conduit"),
        ("Arc_Hazd_FluxWispScout", T_HAZD_MOTES, "Wisp Scout"),
        ("Arc_Hazd_FluxWispScoutElite", T_HAZD_WARP, "Elite Wisp Scout"),
        ("Arc_Hazd_FluxWispShield", T_HAZD_MOTES, "Wisp Shield"),
        ("Arc_Hazd_FluxWispStorm", T_HAZD_WARP, "Wisp Storm"),
        ("Arc_Hazd_FluxWispSummonFire", T_HAZD_FLAME, "Summon Fire Wisp"),
        ("Arc_Hazd_FluxWispSummonLight", T_HAZD_MOTES, "Summon Light Wisp"),
        ("Arc_Hazd_FluxWispSummonPrismatic", T_HAZD_MOTES, "Summon Prismatic Wisp"),
        ("Arc_Hazd_FluxWispSummonShadow", T_HAZD_MOTES, "Summon Shadow Wisp"),
        ("Arc_Hazd_FluxWispSummonStorm", T_HAZD_WARP, "Summon Storm Wisp"),
        # --- FLUX_HAZD_FACTORY_END ---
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
