"""Fog-Wisp Sporeling — endemic Veil Nursery ambient hazard / swarm floater.

Unique world xeno. Unique FogWisp skeleton + FogWisp_Body skin
(SFMAG/dist/jobs/fogwisp). FlyerA BPTD is a body-part pointer only.

Ecology: semi-mobile jellyfish-like spore floaters that ride chemical
gradients and Hydromeycel mist. Weak alone; dangerous in groups.
See creature drafts/veil nursery ecology.txt (Fog-Wisp).
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    ARCH_VALUE_MODIFIER,
    ARMA_IS_SKIN,
    CAST_FIRE_FORGET,
    DELIVER_TOUCH,
    KYWD_NONE,
    MGEF_DETRIMENTAL,
    MGEF_HOSTILE,
    MGEF_NO_AREA,
    MGEF_RECOVER,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
    SPELL_SPELL,
    achr,
    arma,
    armo,
    creature,
    csty,
    flst,
    kywd,
    lvli,
    lvln,
    misc,
    mgef,
    race,
    spel,
)
from sfplugin import Record

AVIF_SPEEDMULT = 0x000002DA

FOGWISP_SKELETON = r"Actors\FogWisp\CharacterAssets\skeleton.nif"
FOGWISP_SKIN_NIF = r"Actors\FogWisp\Mesh\FogWisp_Body\FogWisp_Body.nif"
FOGWISP_ANIMS = r"Actors\FogWisp\Animations"
FOGWISP_GRAPH = r"AnimTextData\Tables\Graphs\FogWisp_Root.agx"
FLYER_BPTD = 0x00243E10


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    loc_veil: int,
    kw_system: int,
    kw_poor: int,
    kw_hybrid: int,
) -> tuple[Record, list[Record]]:
    """Return (npc, [ACHR…]) for the caller to attach to Veil Mire persist."""
    kw_species = add(kywd(
        "KW_FogWispSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Fog-Wisp Sporeling",
        notes=(
            "Endemic Veil Nursery ambient spore floater. Attracted to "
            "Hydromeycel mist. Unique FogWisp skeleton/skin (job/fogwisp)."
        ),
        color=(160, 180, 140, 0),
    ))

    mgef_burst = add(mgef(
        "Arc_MGEF_SporeCloudBurst",
        next_id(),
        full="Spore Cloud Burst",
        desc="Confusing spore puff. Mild gait stagger in a tight pocket.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_SPEEDMULT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    spell_burst = add(spel(
        "Arc_Spell_SporeCloudBurst",
        next_id(),
        full="Spore Cloud Burst",
        desc="Sporeling panic burst — small confusion pocket.",
        effect=mgef_burst.form_id,
        magnitude=15,
        duration=5,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=160.0,
        keywords=[kw_species.form_id],
    ))

    filament = add(misc(
        "Arc_Misc_FogWispFilament",
        next_id(),
        full="Fog-Wisp Filament",
        value=22,
        weight=0.05,
    ))
    spore = add(misc(
        "Arc_Misc_FogWispSpore",
        next_id(),
        full="Fog-Wisp Spore Cluster",
        value=30,
        weight=0.08,
    ))
    loot = add(lvli(
        "Arc_LVLI_FogWispLoot",
        next_id(),
        [(1, filament.form_id, 2), (1, spore.form_id, 1)],
        chance_none=0.3,
        use_all=True,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_FogWispBody",
        next_id(),
        race=race_id,
        model=FOGWISP_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_FogWisp",
        next_id(),
        race=race_id,
        full="Fog-Wisp Membrane",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_FogWisp",
        race_id,
        movement="SwimmerARace",
        full="Fog-Wisp",
        desc=(
            "Endemic Veil Nursery ambient hazard: jellyfish-like spore "
            "floaters that drift on chemical gradients and congregate in "
            "Hydromeycel mist. Individually frail; dangerous in swarms. "
            "Unique FogWisp skeleton and body mesh. Was temporary until "
            "the unique fogwisp art job ships."
        ),
        skeleton=FOGWISP_SKELETON,
        animations=FOGWISP_ANIMS,
        anim_graph=FOGWISP_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=FLYER_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=0.4,
        female_height=0.4,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.35, "hit_cone": 40.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_FogWisp",
        next_id(),
        # Wander -> Follow gradient -> Burst -> Flee.
        general={"offensive": 0.55, "score_ranged": 0.1, "score_melee": 0.5},
    ))

    npc = add(creature(
        "Arc_NPC_FogWispSporeling",
        next_id(),
        race=race_rec.form_id,
        full="Fog-Wisp Sporeling",
        level=6,
        calc_min=3,
        calc_max=18,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=25,
        health=70,
        action_points=40,
        height=0.4,
        aggression=1,
        confidence=1,
        energy=60,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        spells=[spell_burst.form_id],
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_FogWisp",
        next_id(),
        [(1, npc.form_id, 2), (1, npc.form_id, 3)],
    ))

    reserved = add(flst("Arc_FLST_XM_FogWispReserved", next_id(), full="XM FogWisp Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_FogWisp",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Fog-Wisp Sporeling",
    ))

    placed = [
        achr(
            "Arc_ACHR_FogWisp01",
            next_id(),
            npc=npc.form_id,
            pos=(-100.0, 110.0, 12.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_FogWisp02",
            next_id(),
            npc=npc.form_id,
            pos=(-140.0, 70.0, 10.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_FogWisp03",
            next_id(),
            npc=npc.form_id,
            pos=(-80.0, 50.0, 14.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_FogWisp04",
            next_id(),
            npc=npc.form_id,
            pos=(0.0, 160.0, 9.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
