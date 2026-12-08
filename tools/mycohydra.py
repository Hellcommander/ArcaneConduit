"""Mycohydra Strider — endemic Veil Nursery mid-tier mobile predator.

Unique world xeno. Unique Mycohydra skeleton + Mycohydra_Body skin
(SFMAG/dist/jobs/mycohydra). HexapodA BPTD is a body-part pointer only.

Ecology: fungal-mat lineage with multi-node senses; chemical-flicker tendrils
disrupt aim / scanners. Avoids Hydromeycel mist. See
creature drafts/veil nursery ecology.txt (Mycohydra).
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

MYCOHYDRA_SKELETON = r"Actors\Mycohydra\CharacterAssets\skeleton.nif"
MYCOHYDRA_SKIN_NIF = r"Actors\Mycohydra\Mesh\Mycohydra_Body\Mycohydra_Body.nif"
MYCOHYDRA_ANIMS = r"Actors\Mycohydra\Animations"
MYCOHYDRA_GRAPH = r"AnimTextData\Tables\Graphs\Mycohydra_Root.agx"
# BPTD pointer only — unique deform bones are Mycohydra.
HEXAPOD_BPTD = 0x002CCAAB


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
        "KW_MycohydraSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Mycohydra Strider",
        notes=(
            "Endemic Veil Nursery mid-tier predator. Chemical-flicker tendrils. "
            "Unique Mycohydra skeleton/skin (job/mycohydra)."
        ),
        color=(110, 90, 40, 0),
    ))

    mgef_flicker = add(mgef(
        "Arc_MGEF_ChemicalFlicker",
        next_id(),
        full="Chemical Flicker",
        desc="Tendril chem pulse. Gait sway and scanner noise — not a flashbang.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_SPEEDMULT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    spell_flicker = add(spel(
        "Arc_Spell_ChemicalFlicker",
        next_id(),
        full="Chemical Flicker",
        desc="Short-range sensory disruption from Mycohydra tendrils.",
        effect=mgef_flicker.form_id,
        magnitude=18,
        duration=3,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=220.0,
        keywords=[kw_species.form_id],
    ))

    fiber = add(misc(
        "Arc_Misc_MycohydraTendril",
        next_id(),
        full="Mycohydra Tendril Fiber",
        value=48,
        weight=0.25,
    ))
    node = add(misc(
        "Arc_Misc_MycohydraSenseNode",
        next_id(),
        full="Mycohydra Sense Node",
        value=65,
        weight=0.2,
    ))
    loot = add(lvli(
        "Arc_LVLI_MycohydraLoot",
        next_id(),
        [(1, fiber.form_id, 1), (1, node.form_id, 1)],
        chance_none=0.22,
        use_all=True,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_MycohydraBody",
        next_id(),
        race=race_id,
        model=MYCOHYDRA_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_Mycohydra",
        next_id(),
        race=race_id,
        full="Mycohydra Hide",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_Mycohydra",
        race_id,
        movement="HexapodARace",
        full="Mycohydra",
        desc=(
            "Endemic Veil Nursery mid-tier predator: hexapod fungal-mat walker "
            "with chemical-flicker tendrils that scramble aim and scanners. "
            "Harasses prey, then retreats. Avoids Hydromeycel mist. Unique "
            "Mycohydra skeleton and body mesh."
        ),
        skeleton=MYCOHYDRA_SKELETON,
        animations=MYCOHYDRA_ANIMS,
        anim_graph=MYCOHYDRA_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=1.15,
        female_height=1.15,
        attacks=[
            {"event": "MeleeAttack_Claw01", "damage_mult": 1.05, "hit_cone": 75.0},
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.9, "hit_cone": 55.0},
            {"event": "MeleeAttackPower_Claw01", "damage_mult": 1.35, "hit_cone": 70.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_Mycohydra",
        next_id(),
        # Patrol -> Flicker -> Charge -> Retreat harasser.
        general={"offensive": 0.85, "score_ranged": 0.15, "score_melee": 1.05},
    ))

    npc = add(creature(
        "Arc_NPC_MycohydraStrider",
        next_id(),
        race=race_rec.form_id,
        full="Mycohydra Strider",
        level=22,
        calc_min=14,
        calc_max=48,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=110,
        health=480,
        action_points=70,
        height=1.15,
        aggression=2,
        confidence=3,
        energy=75,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        spells=[spell_flicker.form_id],
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_Mycohydra",
        next_id(),
        [(1, npc.form_id, 1)],
    ))

    reserved = add(flst("Arc_FLST_XM_MycohydraReserved", next_id(), full="XM Mycohydra Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_Mycohydra",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Mycohydra Strider",
    ))

    placed = [
        achr(
            "Arc_ACHR_Mycohydra01",
            next_id(),
            npc=npc.form_id,
            pos=(-40.0, 40.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_Mycohydra02",
            next_id(),
            npc=npc.form_id,
            pos=(160.0, -120.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
