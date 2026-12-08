"""Burrowback Ironfeeder — endemic Veil Nursery large herbivore / prey.

Unique world xeno. Unique Burrowback skeleton + Burrowback_Body skin
(SFMAG/dist/jobs/burrowback). QuadrupedB BPTD is a body-part pointer only.

Ecology: metal-rich soil + scarcity -> iron-absorbing dorsal plates; fungal
symbiotes digest minerals. Tanky prey that draws predator FEED pressure.
See creature drafts/veil nursery ecology.txt (Burrowback / Root-Burrow).
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    ARMA_IS_SKIN,
    KYWD_NONE,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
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
    race,
)
from sfplugin import Record

BURROWBACK_SKELETON = r"Actors\Burrowback\CharacterAssets\skeleton.nif"
BURROWBACK_SKIN_NIF = r"Actors\Burrowback\Mesh\Burrowback_Body\Burrowback_Body.nif"
BURROWBACK_ANIMS = r"Actors\Burrowback\Animations"
BURROWBACK_GRAPH = r"AnimTextData\Tables\Graphs\Burrowback_Root.agx"
QUADRUPED_BPTD = 0x002CCAA9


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
        "KW_BurrowbackSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Burrowback Ironfeeder",
        notes=(
            "Endemic Veil Nursery large iron-plated herbivore. Unique world "
            "xeno — unique Burrowback skeleton/skin (job/burrowback)."
        ),
        color=(70, 65, 55, 0),
    ))
    kw_prey = add(kywd(
        "KW_VeilLargePrey",
        next_id(),
        type=KYWD_NONE,
        full="Veil Large Prey",
        notes="Large herbivore preferred by mist crawlers and apex feeders.",
        color=(80, 60, 40, 0),
    ))

    plate = add(misc(
        "Arc_Misc_BurrowbackPlate",
        next_id(),
        full="Burrowback Iron Plate",
        value=90,
        weight=3.5,
    ))
    ore = add(misc(
        "Arc_Misc_BurrowbackOreGut",
        next_id(),
        full="Ironfeeder Ore Gut",
        value=55,
        weight=1.8,
    ))
    loot = add(lvli(
        "Arc_LVLI_BurrowbackLoot",
        next_id(),
        [(1, plate.form_id, 1), (1, ore.form_id, 1)],
        chance_none=0.15,
        use_all=True,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_BurrowbackBody",
        next_id(),
        race=race_id,
        model=BURROWBACK_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_Burrowback",
        next_id(),
        race=race_id,
        full="Burrowback Ironback",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_Burrowback",
        race_id,
        full="Burrowback",
        desc=(
            "Endemic Veil Nursery megafauna grazer: iron-absorbing dorsal "
            "plates and fungal mineral digesters. High physical resistance, "
            "weak to energy. Trails swamp paths and draws predators. "
            "Unique Burrowback skeleton and ironback body mesh."
        ),
        skeleton=BURROWBACK_SKELETON,
        animations=BURROWBACK_ANIMS,
        anim_graph=BURROWBACK_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=QUADRUPED_BPTD,
        keywords=[kw_species.form_id, kw_prey.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=1.85,
        female_height=1.85,
        attacks=[
            {"event": "MeleeAttack_Stomp01", "damage_mult": 1.4, "hit_cone": 90.0},
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.8, "hit_cone": 50.0},
            {"event": "MeleeAttackPower_Stomp01", "damage_mult": 1.8, "hit_cone": 100.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_Burrowback",
        next_id(),
        # Graze -> Flee -> Defensive stomp.
        general={"offensive": 0.35, "score_ranged": 0.05, "score_melee": 0.9},
    ))

    npc = add(creature(
        "Arc_NPC_BurrowbackIronfeeder",
        next_id(),
        race=race_rec.form_id,
        full="Burrowback Ironfeeder",
        level=28,
        calc_min=18,
        calc_max=55,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=160,
        health=1400,
        action_points=35,
        height=1.85,
        aggression=0,
        confidence=2,
        energy=35,
        keywords=[kw_species.form_id, kw_prey.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_Burrowback",
        next_id(),
        [(1, npc.form_id, 1)],
    ))

    reserved = add(flst("Arc_FLST_XM_BurrowbackReserved", next_id(), full="XM Burrowback Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_Burrowback",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Burrowback Ironfeeder",
    ))

    placed = [
        achr(
            "Arc_ACHR_Burrowback01",
            next_id(),
            npc=npc.form_id,
            pos=(-280.0, 60.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_Burrowback02",
            next_id(),
            npc=npc.form_id,
            pos=(50.0, -280.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
