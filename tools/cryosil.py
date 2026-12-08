"""Cryosil Prime (Arc_Pndt_Pyrezero) silicon xenofauna.

Cryogenic chemosilicon biosphere: no water, no O2, methane–ethane solvent.
Unique world xenos (not CritterRace reskins). HexapodA / FlyerA / SwimmerA
meshes are TEMPORARY deform pointers until TRELLIS jobs exist.

Ecology: vent mats (flora) → cryofoam plankton → grazers/raptors / wraiths
→ optional ceramic sentinels. Leviathan is unique, not a PPBD spawn.
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    ARCH_VALUE_MODIFIER,
    ARMA_IS_SKIN,
    AVIF_HEALTH,
    CAST_FIRE_FORGET,
    CSTY_DEFAULT_FLAGS,
    CSTY_FLANKING,
    CSTY_GROUP_COHESION,
    DELIVER_AIMED,
    DELIVER_SELF,
    DELIVER_TOUCH,
    FACT_CAN_BE_OWNER,
    FACT_NEUTRAL,
    KYWD_NONE,
    LANDING_PAD_Z,
    ALCH_FOOD,
    ALCH_MEDICINE,
    FURN_BENCH_NONE,
    MGEF_DETRIMENTAL,
    MGEF_HOSTILE,
    MGEF_NO_AREA,
    MGEF_RECOVER,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
    NPC_UNIQUE,
    SPELL_SPELL,
    achr,
    alch,
    arma,
    armo,
    cobj,
    creature,
    csty,
    fact,
    flor,
    flst,
    furn,
    hazd,
    kywd,
    lvli,
    lvln,
    misc,
    mgef,
    race,
    spel,
)
from sfplugin import Record

PLAYER_FACT = 0x0001C21C
AVIF_SPEEDMULT = 0x000002DA
KW_BENCH_INDUSTRIAL = 0x000AA209  # WorkbenchIndustrialKeyword
KW_BENCH_CHEM = 0x002B97EB  # WorkbenchChemlabKeywordNEW

HEXAPOD_SKELETON = r"Actors\HexapodA\CharacterAssets\skeleton.nif"
HEXAPOD_ANIMS = r"Actors\HexapodA\Animations"
HEXAPOD_GRAPH = r"AnimTextData\Tables\Graphs\Creature_Root.agx"
HEXAPOD_BPTD = 0x002CCAAB
CORAL_CRAB_NIF = r"Actors\HexapodA\Mesh\hexapoda_coralcrab\HexapodA_CoralCrab.nif"

FLYER_SKELETON = r"Actors\FlyerA\CharacterAssets\skeleton.nif"
FLYER_ANIMS = r"Actors\FlyerA\Animations"
FLYER_GRAPH = r"AnimTextData\Tables\Graphs\Creature_Root.agx"
FLYER_BPTD = 0x00243E10
GIANT_MOTH_NIF = r"Actors\FlyerA\Mesh\flyera_giantmoth\FlyerA_GiantMoth.nif"

SWIMMER_SKELETON = r"Actors\HexapodA\CharacterAssets\skeleton.nif"
SWIMMER_ANIMS = r"Actors\HexapodA\Animations"
SWIMMER_GRAPH = r"AnimTextData\Tables\Graphs\Creature_Root.agx"
SWIMMER_BPTD = 0x002CCAAB
SWIMMER_EEL_NIF = CORAL_CRAB_NIF

PPBD_FAUNA = (
    "Arc_NPC_CryofoamDrifter",
    "Arc_NPC_Silicaraptor",
    "Arc_NPC_AmmoniaWraith",
)
FLOR_EDID = "Arc_FLOR_SilicreteBloom"
RESIN_EDID = "Arc_Misc_SilicreteResin"


def _xm(add, next_id, *, stem: str, full: str, kw: int, npc_id: int) -> None:
    reserved = add(flst(f"Arc_FLST_XM_{stem}Reserved", next_id(), full=f"XM {full} Slot Reserved"))
    add(flst(
        f"Arc_FLST_XM_{stem}",
        next_id(),
        reserved.form_id,
        kw,
        npc_id,
        full=f"XM {full}",
    ))


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    kw_system: int,
    kw_crust: int,
    kw_silicon: int,
) -> dict[str, int]:
    """Author the Cryosil Prime bestiary. ACHRs are placed in emit_landings."""
    shared = [kw_system, kw_crust, kw_silicon]

    kw_bloom = add(kywd(
        "KW_SilicreteBloom",
        next_id(),
        type=KYWD_NONE,
        full="Silicrete Bloom",
        notes=(
            "Cryosil Prime vent lichen. Fractal ceramic mats fix silane gas "
            "into organosilicon polymers. Immobile producer. Temporary flora "
            "until a unique mat mesh ships."
        ),
        color=(48, 86, 72, 0),
    ))
    kw_foam = add(kywd(
        "KW_CryofoamDrifter",
        next_id(),
        type=KYWD_NONE,
        full="Cryofoam Drifter",
        notes="Methane-lake plankton. Porous silicate shells. FlyerA deform is temporary.",
        color=(80, 180, 200, 0),
    ))
    kw_raptor = add(kywd(
        "KW_Silicaraptor",
        next_id(),
        type=KYWD_NONE,
        full="Silicaraptor",
        notes=(
            "Ceramic arthropod pack hunter. Catalytic heat bursts. HexapodA "
            "CoralCrab deform is temporary until job/silicaraptor."
        ),
        color=(32, 48, 96, 0),
    ))
    kw_wraith = add(kywd(
        "KW_AmmoniaWraith",
        next_id(),
        type=KYWD_NONE,
        full="Ammonia Wraith",
        notes="Ambush predator in ammonia fog. Electric constriction. HexapodA deform temporary.",
        color=(140, 180, 200, 0),
    ))
    kw_levi = add(kywd(
        "KW_Cryoleviathan",
        next_id(),
        type=KYWD_NONE,
        full="Cryoleviathan",
        notes="Apex methane filter-feeder. Unique, not PPBD. HexapodA deform temporary.",
        color=(88, 72, 48, 0),
    ))
    kw_sentinel = add(kywd(
        "KW_CeramicSentinel",
        next_id(),
        type=KYWD_NONE,
        full="Ceramic Sentinel",
        notes=(
            "Optional intelligent chemosilicon. Slow lattice cognition. "
            "Neutral toward humans. Not a PPBD spawn."
        ),
        color=(160, 140, 120, 0),
    ))

    heat = add(mgef(
        "Arc_MGEF_CatalyticHeat",
        next_id(),
        full="Catalytic Heat Pulse",
        desc="Brief solvent heating. Thermal HP, not fire. Silicon hunting organ.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    hitch = add(mgef(
        "Arc_MGEF_MethaneFogHitch",
        next_id(),
        full="Methane Freezing Fog",
        desc="Cryogenic fog hitch. Movement, not freeze-to-death.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_SPEEDMULT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    shock = add(mgef(
        "Arc_MGEF_SilicateDischarge",
        next_id(),
        full="Lattice Discharge",
        desc="Charge pulse through silicate tissue. Shock DoT, not lightning weather.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    dust = add(mgef(
        "Arc_MGEF_SilicateAbrasion",
        next_id(),
        full="Silicate Dust Abrasion",
        desc="Mineral dust etches armor and skin. Slow HP, not ballistic.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))

    spell_heat = add(spel(
        "Arc_Spell_CatalyticHeat",
        next_id(),
        full="Catalytic Heat Pulse",
        desc="Raptor hunting organ. Heats a pocket of methane solvent.",
        effect=heat.form_id,
        magnitude=18,
        duration=3,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=420.0,
        keywords=[kw_raptor.form_id],
    ))
    spell_shock = add(spel(
        "Arc_Spell_SilicateDischarge",
        next_id(),
        full="Lattice Constriction",
        desc="Wraith tendrils dump charge into prey.",
        effect=shock.form_id,
        magnitude=8,
        duration=6,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=200.0,
        keywords=[kw_wraith.form_id],
    ))
    spell_fog = add(spel(
        "Arc_Spell_MethaneFog",
        next_id(),
        full="Methane Freezing Fog",
        desc="Methane-ethane fog. Gait hitch from solvent freeze, not a toxin.",
        effect=hitch.form_id,
        magnitude=22,
        duration=6,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=620.0,
        keywords=[kw_silicon],
    ))
    spell_dust = add(spel(
        "Arc_Spell_SilicateAbrasion",
        next_id(),
        full="Silicate Dust Abrasion",
        desc="Mineral dust etches armor and skin. Slow HP, not ballistic.",
        effect=dust.form_id,
        magnitude=4,
        duration=8,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=900.0,
        keywords=[kw_silicon],
    ))

    add(hazd(
        "Arc_Hazd_SilicreteBloom",
        next_id(),
        full="Silicrete Bloom Heat",
        effect=spell_heat.form_id,
        radius=180.0,
        lifetime=0.0,
        is_radius=180.0,
    ))
    add(hazd(
        "Arc_Hazd_MethaneFog",
        next_id(),
        full="Methane Freezing Fog",
        effect=spell_fog.form_id,
        radius=620.0,
        lifetime=0.0,
        is_radius=620.0,
    ))
    add(hazd(
        "Arc_Hazd_SilanePocket",
        next_id(),
        full="Silane Gas Pocket",
        effect=spell_heat.form_id,
        radius=280.0,
        lifetime=8.0,
        is_radius=280.0,
    ))
    add(hazd(
        "Arc_Hazd_CryoFissure",
        next_id(),
        full="Cryovolcanic Fissure",
        effect=spell_heat.form_id,
        radius=220.0,
        lifetime=6.0,
        is_radius=220.0,
    ))
    add(hazd(
        "Arc_Hazd_SilicateDust",
        next_id(),
        full="Silicate Dust Storm",
        effect=spell_dust.form_id,
        radius=900.0,
        lifetime=18.0,
        is_radius=900.0,
    ))

    resin = add(misc(
        RESIN_EDID, next_id(), full="Silicrete Resin", value=70, weight=0.35,
    ))
    gel = add(misc(
        "Arc_Misc_OrganosiliconGel", next_id(), full="Organosilicon Gel", value=45, weight=0.12,
    ))
    core = add(misc(
        "Arc_Misc_CatalyticCore", next_id(), full="Catalytic Core", value=120, weight=0.8,
    ))
    filament = add(misc(
        "Arc_Misc_SiliconNitrideFilament",
        next_id(),
        full="Silicon-Nitride Filament",
        value=95,
        weight=0.2,
    ))
    plate = add(misc(
        "Arc_Misc_LeviathanSilicatePlate",
        next_id(),
        full="Leviathan Silicate Plate",
        value=400,
        weight=6.0,
    ))
    shard = add(misc(
        "Arc_Misc_SentinelCeramicShard",
        next_id(),
        full="Sentinel Ceramic Shard",
        value=180,
        weight=1.5,
    ))

    add(flor(
        FLOR_EDID,
        next_id(),
        full="Silicrete Bloom",
        ingredient=resin.form_id,
        keywords=[kw_bloom.form_id, *shared],
        harvest_damage=4.0,
        max_harvest=3.0,
        min_harvest=1.0,
    ))

    foam_loot = add(lvli(
        "Arc_LVLI_CryofoamLoot",
        next_id(),
        [(1, gel.form_id, 1)],
        chance_none=0.65,
        use_all=True,
    ))
    raptor_loot = add(lvli(
        "Arc_LVLI_SilicaraptorLoot",
        next_id(),
        [(1, core.form_id, 1), (1, resin.form_id, 1)],
        chance_none=0.25,
        use_all=True,
    ))
    wraith_loot = add(lvli(
        "Arc_LVLI_AmmoniaWraithLoot",
        next_id(),
        [(1, filament.form_id, 1)],
        chance_none=0.3,
        use_all=True,
    ))
    levi_loot = add(lvli(
        "Arc_LVLI_CryoleviathanLoot",
        next_id(),
        [(1, plate.form_id, 1), (1, gel.form_id, 3)],
        chance_none=0.05,
        use_all=True,
    ))
    sent_loot = add(lvli(
        "Arc_LVLI_SentinelLoot",
        next_id(),
        [(1, shard.form_id, 1)],
        chance_none=0.4,
        use_all=True,
    ))

    def body(edid: str, nif: str, race_id: int) -> tuple[Record, Record]:
        arma_rec = add(arma(edid.replace("ARMO_Skin", "ARMA"), next_id(), race=race_id, model=nif, flags=ARMA_IS_SKIN))
        skin_rec = add(armo(
            edid,
            next_id(),
            race=race_id,
            full=edid.split("_")[-1],
            addons=[(0, arma_rec.form_id)],
        ))
        return arma_rec, skin_rec

    foam_id = next_id()
    _, foam_skin = body("Arc_ARMO_Skin_Cryofoam", GIANT_MOTH_NIF, foam_id)
    foam_race = add(race(
        "Arc_Race_Cryofoam",
        foam_id,
        full="Cryofoam Drifter",
        desc=(
            "Porous silicate plankton in methane–ethane seas. Buoyancy from "
            "trapped gas. FlyerA GiantMoth is a temporary deform pointer."
        ),
        skeleton=FLYER_SKELETON,
        animations=FLYER_ANIMS,
        anim_graph=FLYER_GRAPH,
        skin=foam_skin.form_id,
        body_part_data=FLYER_BPTD,
        keywords=[kw_foam.form_id, *shared],
        male_height=0.18,
        female_height=0.18,
        attacks=[{"event": "MeleeAttack_Bite01", "damage_mult": 0.2, "hit_cone": 40.0}],
    ))
    foam_csty = add(csty(
        "Arc_CSTY_Cryofoam",
        next_id(),
        general={"offensive": 0.15, "score_ranged": 0.0, "score_melee": 0.2},
    ))
    foam_npc = add(creature(
        "Arc_NPC_CryofoamDrifter",
        next_id(),
        race=foam_race.form_id,
        full="Cryofoam Drifter",
        level=4,
        calc_min=1,
        calc_max=12,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=12,
        health=40,
        action_points=20,
        height=0.18,
        aggression=0,
        confidence=1,
        energy=30,
        keywords=[kw_foam.form_id, *shared],
        combat_style=foam_csty.form_id,
        death_item=foam_loot.form_id,
        respawn=True,
    ))
    add(lvln("Arc_LVLN_Cryofoam", next_id(), [(1, foam_npc.form_id, 1)]))
    _xm(add, next_id, stem="Cryofoam", full="Cryofoam Drifter", kw=kw_foam.form_id, npc_id=foam_npc.form_id)

    raptor_id = next_id()
    _, raptor_skin = body("Arc_ARMO_Skin_Silicaraptor", CORAL_CRAB_NIF, raptor_id)
    raptor_race = add(race(
        "Arc_Race_Silicaraptor",
        raptor_id,
        full="Silicaraptor",
        desc=(
            "Four-limbed ceramic arthropod. Si–O–Si joints, thermal-pit sensors, "
            "catalytic heat bursts. Slow pack hunter around vent fields. "
            "HexapodA CoralCrab is a temporary deform pointer."
        ),
        skeleton=HEXAPOD_SKELETON,
        animations=HEXAPOD_ANIMS,
        anim_graph=HEXAPOD_GRAPH,
        skin=raptor_skin.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_raptor.form_id, *shared],
        male_height=1.15,
        female_height=1.15,
        attacks=[
            {"event": "MeleeAttack_Claw01", "damage_mult": 1.05, "hit_cone": 80.0},
            {"event": "MeleeAttackPower_Claw01", "damage_mult": 1.35, "hit_cone": 70.0},
        ],
    ))
    raptor_csty = add(csty(
        "Arc_CSTY_Silicaraptor",
        next_id(),
        flags=CSTY_DEFAULT_FLAGS | CSTY_FLANKING | CSTY_GROUP_COHESION,
        general={"offensive": 0.8, "score_ranged": 0.35, "score_melee": 1.1},
    ))
    raptor_npc = add(creature(
        "Arc_NPC_Silicaraptor",
        next_id(),
        race=raptor_race.form_id,
        full="Silicaraptor",
        level=22,
        calc_min=14,
        calc_max=52,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=140,
        health=640,
        action_points=55,
        height=1.15,
        aggression=2,
        confidence=3,
        energy=45,
        keywords=[kw_raptor.form_id, *shared],
        combat_style=raptor_csty.form_id,
        spells=[spell_heat.form_id],
        death_item=raptor_loot.form_id,
        respawn=True,
    ))
    add(lvln("Arc_LVLN_Silicaraptor", next_id(), [(1, raptor_npc.form_id, 1)]))
    _xm(add, next_id, stem="Silicaraptor", full="Silicaraptor", kw=kw_raptor.form_id, npc_id=raptor_npc.form_id)

    wraith_id = next_id()
    _, wraith_skin = body("Arc_ARMO_Skin_AmmoniaWraith", CORAL_CRAB_NIF, wraith_id)
    wraith_race = add(race(
        "Arc_Race_AmmoniaWraith",
        wraith_id,
        full="Ammonia Wraith",
        desc=(
            "Semi-translucent organosilicon ambusher. Ribbon limbs, electric "
            "constriction, hides in ammonia fog. HexapodA deform is temporary."
        ),
        skeleton=HEXAPOD_SKELETON,
        animations=HEXAPOD_ANIMS,
        anim_graph=HEXAPOD_GRAPH,
        skin=wraith_skin.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_wraith.form_id, *shared],
        male_height=1.25,
        female_height=1.25,
        attacks=[
            {"event": "MeleeAttack_Claw01", "damage_mult": 0.9, "hit_cone": 90.0},
            {"event": "MeleeAttackPower_Claw01", "damage_mult": 1.2, "hit_cone": 80.0},
        ],
    ))
    wraith_csty = add(csty(
        "Arc_CSTY_AmmoniaWraith",
        next_id(),
        general={"offensive": 0.9, "score_ranged": 0.15, "score_melee": 1.3},
    ))
    wraith_npc = add(creature(
        "Arc_NPC_AmmoniaWraith",
        next_id(),
        race=wraith_race.form_id,
        full="Ammonia Wraith",
        level=28,
        calc_min=18,
        calc_max=58,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=175,
        health=480,
        action_points=70,
        height=1.25,
        aggression=2,
        confidence=2,
        energy=60,
        keywords=[kw_wraith.form_id, *shared],
        combat_style=wraith_csty.form_id,
        spells=[spell_shock.form_id],
        death_item=wraith_loot.form_id,
        respawn=True,
    ))
    add(lvln("Arc_LVLN_AmmoniaWraith", next_id(), [(1, wraith_npc.form_id, 1)]))
    _xm(add, next_id, stem="AmmoniaWraith", full="Ammonia Wraith", kw=kw_wraith.form_id, npc_id=wraith_npc.form_id)

    levi_id = next_id()
    _, levi_skin = body("Arc_ARMO_Skin_Cryoleviathan", SWIMMER_EEL_NIF, levi_id)
    levi_race = add(race(
        "Arc_Race_Cryoleviathan",
        levi_id,
        full="Cryoleviathan",
        desc=(
            "Hollow lattice filter-feeder in methane seas. Infrasonic calls, "
            "HexapodA deform is a temporary pointer until a lattice-shell body exists."
        ),
        skeleton=SWIMMER_SKELETON,
        animations=SWIMMER_ANIMS,
        anim_graph=SWIMMER_GRAPH,
        skin=levi_skin.form_id,
        body_part_data=SWIMMER_BPTD,
        keywords=[kw_levi.form_id, *shared],
        male_height=3.4,
        female_height=3.4,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 1.8, "hit_cone": 110.0},
            {"event": "MeleeAttackPower01", "damage_mult": 2.2, "hit_cone": 90.0},
        ],
    ))
    levi_csty = add(csty(
        "Arc_CSTY_Cryoleviathan",
        next_id(),
        general={"offensive": 0.35, "score_ranged": 0.0, "score_melee": 1.0},
    ))
    levi_npc = add(creature(
        "Arc_NPC_Cryoleviathan",
        next_id(),
        race=levi_race.form_id,
        full="Cryoleviathan",
        level=48,
        calc_min=30,
        calc_max=80,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_UNIQUE,
        xp_offset=640,
        health=4200,
        action_points=40,
        height=3.4,
        aggression=0,
        confidence=4,
        energy=25,
        keywords=[kw_levi.form_id, *shared],
        combat_style=levi_csty.form_id,
        death_item=levi_loot.form_id,
        unique=True,
        respawn=False,
    ))
    add(lvln("Arc_LVLN_Cryoleviathan", next_id(), [(1, levi_npc.form_id, 1)]))
    _xm(add, next_id, stem="Cryoleviathan", full="Cryoleviathan", kw=kw_levi.form_id, npc_id=levi_npc.form_id)

    sent_fact = add(fact(
        "Arc_FACT_CeramicSentinels",
        next_id(),
        full="Ceramic Sentinels",
        flags=FACT_CAN_BE_OWNER,
        relations=[(PLAYER_FACT, 0, FACT_NEUTRAL)],
        arrest=False,
        attack_on_sight=False,
    ))
    sent_id = next_id()
    _, sent_skin = body("Arc_ARMO_Skin_CeramicSentinel", CORAL_CRAB_NIF, sent_id)
    sent_race = add(race(
        "Arc_Race_CeramicSentinel",
        sent_id,
        full="Ceramic Sentinel",
        desc=(
            "Tripodal ceramic intelligence. Charge-lattice nerves, thermal-"
            "pulse speech. Neutral, slow, vent-keepers. HexapodA deform is "
            "temporary until a sculpted-ceramic body exists."
        ),
        skeleton=HEXAPOD_SKELETON,
        animations=HEXAPOD_ANIMS,
        anim_graph=HEXAPOD_GRAPH,
        skin=sent_skin.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_sentinel.form_id, *shared],
        male_height=1.65,
        female_height=1.65,
        attacks=[{"event": "MeleeAttack_Claw01", "damage_mult": 0.7, "hit_cone": 60.0}],
    ))
    sent_csty = add(csty(
        "Arc_CSTY_CeramicSentinel",
        next_id(),
        general={"offensive": 0.2, "score_ranged": 0.1, "score_melee": 0.5},
    ))
    sent_npc = add(creature(
        "Arc_NPC_CeramicSentinel",
        next_id(),
        race=sent_race.form_id,
        full="Ceramic Sentinel",
        level=30,
        calc_min=20,
        calc_max=60,
        acbs_flags=NPC_PC_LEVEL_MULT,
        xp_offset=220,
        health=900,
        action_points=50,
        height=1.65,
        aggression=0,
        confidence=4,
        energy=20,
        keywords=[kw_sentinel.form_id, *shared],
        factions=[(sent_fact.form_id, 0)],
        combat_style=sent_csty.form_id,
        death_item=sent_loot.form_id,
        respawn=False,
    ))
    add(lvln("Arc_LVLN_CeramicSentinel", next_id(), [(1, sent_npc.form_id, 1)]))
    _xm(add, next_id, stem="CeramicSentinel", full="Ceramic Sentinel", kw=kw_sentinel.form_id, npc_id=sent_npc.form_id)

    # Off-world companion kit. Runtime (Cryosil.cpp) is the real survival
    # gate; these records are the items XM companions carry or the player
    # crafts. Do not --rebuild to ship them — inject adds missing EDIDs.
    kw_atmo = add(kywd(
        "KW_AtmoShield",
        next_id(),
        type=KYWD_NONE,
        full="Atmospheric Isolation",
        notes="Local reducing N2–CH4–H2 bubble. Required on oxygenated worlds.",
        color=(40, 72, 88, 0),
    ))
    kw_core = add(kywd(
        "KW_CryoCore",
        next_id(),
        type=KYWD_NONE,
        full="Cold Integrity",
        notes="Catalytic cooling. Holds −90 to −160 C. Fails above −20 C.",
        color=(160, 200, 220, 0),
    ))
    kw_hydro = add(kywd(
        "KW_HydrophobicArmor",
        next_id(),
        type=KYWD_NONE,
        full="Hydrolysis Immunity",
        notes="Ceramic-polymer plating. Blocks water vapor and liquid water.",
        color=(72, 88, 72, 0),
    ))
    kw_dampen = add(kywd(
        "KW_HeatDampener",
        next_id(),
        type=KYWD_NONE,
        full="Catalytic Heat Dampener",
        notes="Post-tame metabolic chamber stabilizer. Passive trait, not worn.",
        color=(96, 48, 32, 0),
    ))
    kw_pod = add(kywd(
        "KW_CryosilHabitat",
        next_id(),
        type=KYWD_NONE,
        full="Cryosil Habitat",
        notes="Portable methane-ammonia cryo pod. Counts as native habitat.",
        color=(48, 64, 80, 0),
    ))

    atmo_mod = add(misc(
        "Arc_Misc_AtmoShieldModule",
        next_id(),
        full="Atmosphere Shielding Module",
        value=850,
        weight=1.2,
        keywords=[kw_atmo.form_id],
    ))
    cryo_mod = add(misc(
        "Arc_Misc_CryoCoreStabilizer",
        next_id(),
        full="Cryo-Core Stabilizer",
        value=920,
        weight=1.8,
        keywords=[kw_core.form_id],
    ))
    hydro_mod = add(misc(
        "Arc_Misc_HydrophobicArmor",
        next_id(),
        full="Solvent Hydrophobic Armor",
        value=780,
        weight=2.4,
        keywords=[kw_hydro.form_id],
    ))

    siligel_fx = add(mgef(
        "Arc_MGEF_SiligelBuffer",
        next_id(),
        full="Organosilicon Buffer",
        desc="Slows oxidation. Limited O2 exposure before boarding.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_SELF,
        flags=MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    nutrient_fx = add(mgef(
        "Arc_MGEF_CryoNutrient",
        next_id(),
        full="Cryo Nutrient",
        desc="Silane and nitrogen-silicon feed. Slow off-world metabolism.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_SELF,
        flags=MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    siligel = add(alch(
        "Arc_Alch_SiligelInfusion",
        next_id(),
        full="Siligel Infusion",
        desc=(
            "Synthetic internal buffer gel. Drink or keep in the companion "
            "inventory before ships and settlements."
        ),
        effect=siligel_fx.form_id,
        magnitude=0,
        duration=180,
        value=220,
        weight=0.15,
        flags=ALCH_MEDICINE,
        keywords=[kw_silicon],
    ))
    nutrient = add(alch(
        "Arc_Alch_CryoNutrientPack",
        next_id(),
        full="Cryo-Nutrient Pack",
        desc="Silane derivatives and N–Si salts. Off-world feed, a few days.",
        effect=nutrient_fx.form_id,
        magnitude=0,
        duration=0,
        value=95,
        weight=0.25,
        flags=ALCH_FOOD,
        keywords=[kw_silicon],
    ))

    pod = add(furn(
        "Arc_Furn_CryosilHabitatPod",
        next_id(),
        full="Cryosil Habitat Pod",
        keywords=[kw_pod.form_id, kw_silicon],
        bench=FURN_BENCH_NONE,
    ))

    add(cobj(
        "co_Arc_Cryosil_AtmoShield",
        next_id(),
        workbench=KW_BENCH_INDUSTRIAL,
        created=atmo_mod.form_id,
        components=[(resin.form_id, 2), (core.form_id, 1), (filament.form_id, 1)],
        desc="Reducing-atmosphere bubble for a tamed Cryosil companion.",
    ))
    add(cobj(
        "co_Arc_Cryosil_CryoCore",
        next_id(),
        workbench=KW_BENCH_INDUSTRIAL,
        created=cryo_mod.form_id,
        components=[(core.form_id, 1), (resin.form_id, 1), (filament.form_id, 2)],
        desc="Catalytic cooler. Holds silicon tissue at cryogenic range.",
    ))
    add(cobj(
        "co_Arc_Cryosil_HydroArmor",
        next_id(),
        workbench=KW_BENCH_INDUSTRIAL,
        created=hydro_mod.form_id,
        components=[(resin.form_id, 2), (filament.form_id, 2), (gel.form_id, 1)],
        desc="Water-repellent ceramic plating for silicon biopolymers.",
    ))
    add(cobj(
        "co_Arc_Cryosil_Siligel",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=siligel.form_id,
        count=2,
        components=[(gel.form_id, 1), (resin.form_id, 1)],
        desc="Organosilicon buffer gel. Settlements and ship cabins.",
    ))
    add(cobj(
        "co_Arc_Cryosil_Nutrient",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=nutrient.form_id,
        count=3,
        components=[(gel.form_id, 1), (resin.form_id, 1)],
        desc="Off-world methane-chemistry feed packs.",
    ))
    add(cobj(
        "co_Arc_Cryosil_HabitatPod",
        next_id(),
        workbench=KW_BENCH_INDUSTRIAL,
        created=pod.form_id,
        components=[
            (plate.form_id, 1),
            (core.form_id, 1),
            (filament.form_id, 2),
            (resin.form_id, 3),
        ],
        desc="Portable cryogenic methane habitat. Outpost terrarium.",
    ))

    # Human-side isolation. Their air and temperature kill us; ours ignite
    # them. A vanilla spacesuit is not enough — Cryosil.cpp bills the player
    # on Pyrezero and dumps O2 onto nearby silicon unless this rig is carried
    # or worn (KW_CryosilIsolation on armor also counts). Mechs are a separate
    # port; this is the suit-grade kit.
    kw_iso = add(kywd(
        "KW_CryosilIsolation",
        next_id(),
        type=KYWD_NONE,
        full="Cryogenic Isolation",
        notes=(
            "Sealed O2, −150 C cryo shielding, solvent-proof seals. Human "
            "protection on reducing cryogenic worlds; stops breath-leak "
            "oxidation of nearby silicon."
        ),
        color=(24, 48, 64, 0),
    ))
    iso = add(misc(
        "Arc_Misc_CryosilIsolationRig",
        next_id(),
        full="Magitech Cryogenic Isolation Rig",
        value=2400,
        weight=8.5,
        keywords=[kw_iso.form_id],
    ))
    add(cobj(
        "co_Arc_Cryosil_IsolationRig",
        next_id(),
        workbench=KW_BENCH_INDUSTRIAL,
        created=iso.form_id,
        components=[
            (core.form_id, 1),
            (filament.form_id, 2),
            (resin.form_id, 2),
            (gel.form_id, 1),
        ],
        desc=(
            "Sealed magitech isolation. Human oxygen stays in; methane, "
            "ammonia, and silane stay out. Wear or carry on Cryosil Prime."
        ),
    ))

    return {
        "foam": foam_npc.form_id,
        "raptor": raptor_npc.form_id,
        "wraith": wraith_npc.form_id,
        "leviathan": levi_npc.form_id,
        "sentinel": sent_npc.form_id,
    }


def landing_achrs(
    next_id: Callable[[], int],
    by_edid: dict[str, Record],
    *,
    location: int,
) -> list[Record]:
    """Overlay-pad wildlife. Pad disk stays clear (kit at ~50,50)."""
    z = LANDING_PAD_Z
    placed: list[Record] = []

    def _npc(edid: str) -> int:
        rec = by_edid.get(edid)
        return rec.form_id if rec else 0

    spots = (
        ("Arc_ACHR_Cryofoam01", "Arc_NPC_CryofoamDrifter", (28.0, 62.0, z)),
        ("Arc_ACHR_Cryofoam02", "Arc_NPC_CryofoamDrifter", (18.0, 44.0, z)),
        ("Arc_ACHR_Silicaraptor01", "Arc_NPC_Silicaraptor", (72.0, 28.0, z)),
        ("Arc_ACHR_Silicaraptor02", "Arc_NPC_Silicaraptor", (80.0, 70.0, z)),
        ("Arc_ACHR_AmmoniaWraith01", "Arc_NPC_AmmoniaWraith", (22.0, 78.0, z)),
        ("Arc_ACHR_Cryoleviathan01", "Arc_NPC_Cryoleviathan", (12.0, 18.0, z - 1.2)),
        ("Arc_ACHR_CeramicSentinel01", "Arc_NPC_CeramicSentinel", (64.0, 58.0, z)),
    )
    for edid, npc_edid, pos in spots:
        nid = _npc(npc_edid)
        if not nid:
            continue
        placed.append(
            achr(edid, next_id(), npc=nid, pos=pos, persistent=True, location=location)
        )
    return placed
