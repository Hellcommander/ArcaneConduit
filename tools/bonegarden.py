"""Bone-Garden Reclaimer — endemic Veil Nursery decomposer / corpse recycler.

Unique world xeno. Unique BoneGarden skeleton + BoneGarden_Body skin
(SFMAG/dist/jobs/bonegarden). HexapodA BPTD is a body-part pointer only.

Ecology: fungal mats + scavenger organisms -> semi-mobile decomposers that
claim corpses and leave crafting residue. Hydromeycel ignores them unless
disturbed. See creature drafts/veil nursery ecology.txt (Bone-Garden).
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

BONEGARDEN_SKELETON = r"Actors\BoneGarden\CharacterAssets\skeleton.nif"
BONEGARDEN_SKIN_NIF = r"Actors\BoneGarden\Mesh\BoneGarden_Body\BoneGarden_Body.nif"
BONEGARDEN_ANIMS = r"Actors\BoneGarden\Animations"
BONEGARDEN_GRAPH = r"AnimTextData\Tables\Graphs\BoneGarden_Root.agx"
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
        "KW_BoneGardenSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Bone-Garden Reclaimer",
        notes=(
            "Endemic Veil Nursery corpse recycler. Unique world xeno — "
            "Unique BoneGarden skeleton/skin (job/bonegarden)."
        ),
        color=(100, 85, 55, 0),
    ))

    mulch = add(misc(
        "Arc_Misc_BoneGardenMulch",
        next_id(),
        full="Bone-Garden Nutrient Mulch",
        value=35,
        weight=0.6,
    ))
    thorn = add(misc(
        "Arc_Misc_BoneGardenThornfruit",
        next_id(),
        full="Bone-Garden Thornfruit",
        value=50,
        weight=0.3,
    ))
    loot = add(lvli(
        "Arc_LVLI_BoneGardenLoot",
        next_id(),
        [(1, mulch.form_id, 2), (1, thorn.form_id, 1)],
        chance_none=0.2,
        use_all=True,
    ))
    add(misc(
        "Arc_Misc_BoneGardenClaimResidue",
        next_id(),
        full="Reclaimer Claim Residue",
        value=40,
        weight=0.4,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_BoneGardenBody",
        next_id(),
        race=race_id,
        model=BONEGARDEN_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_BoneGarden",
        next_id(),
        race=race_id,
        full="Bone-Garden Carapace",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_BoneGarden",
        race_id,
        movement="HexapodARace",
        full="Bone-Garden",
        desc=(
            "Endemic Veil Nursery decomposer: thorny fungal-crab that rushes "
            "corpses, consumes soft tissue, and leaves crafting residue. "
            "Nutrient recycler of the mire. Unique BoneGarden skeleton and body "
            "mesh are temporary pointers until the unique bonegarden art "
            "job ships."
        ),
        skeleton=BONEGARDEN_SKELETON,
        animations=BONEGARDEN_ANIMS,
        anim_graph=BONEGARDEN_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=0.75,
        female_height=0.75,
        attacks=[
            {"event": "MeleeAttack_Claw01", "damage_mult": 0.7, "hit_cone": 65.0},
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.6, "hit_cone": 45.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_BoneGarden",
        next_id(),
        # Idle -> Corpse detect -> Swarm -> Consume -> Scatter.
        general={"offensive": 0.4, "score_ranged": 0.05, "score_melee": 0.7},
    ))

    npc = add(creature(
        "Arc_NPC_BoneGardenReclaimer",
        next_id(),
        race=race_rec.form_id,
        full="Bone-Garden Reclaimer",
        level=12,
        calc_min=8,
        calc_max=30,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=55,
        health=220,
        action_points=45,
        height=0.75,
        aggression=1,
        confidence=2,
        energy=50,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_BoneGarden",
        next_id(),
        [(1, npc.form_id, 1), (1, npc.form_id, 2)],
    ))

    reserved = add(flst("Arc_FLST_XM_BoneGardenReserved", next_id(), full="XM BoneGarden Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_BoneGarden",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Bone-Garden Reclaimer",
    ))

    placed = [
        achr(
            "Arc_ACHR_BoneGarden01",
            next_id(),
            npc=npc.form_id,
            pos=(250.0, -60.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_BoneGarden02",
            next_id(),
            npc=npc.form_id,
            pos=(-160.0, -180.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_BoneGarden03",
            next_id(),
            npc=npc.form_id,
            pos=(100.0, 200.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
