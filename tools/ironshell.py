"""Iron-Shell Grazer Crab — endemic Veil Nursery mid-tier herbivore.

Unique world xeno (not a remapped CritterRace). HexapodA skeleton / CoralCrab
mesh are TEMPORARY deform pointers until SFMAG/dist/jobs/ironshell TRELLIS art.

Ecology: fungal-chitin + mineral absorption; armored grazer that forces
Myconidra thorns to escalate. See creature drafts/veil nursery ecology.txt §4.
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    ARMA_IS_SKIN,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
    KYWD_NONE,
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

# Temporary HexapodA pointers only — not a vanilla CritterRace reskin.
HEXAPOD_SKELETON = r"Actors\HexapodA\CharacterAssets\skeleton.nif"
HEXAPOD_ANIMS = r"Actors\HexapodA\Animations"
HEXAPOD_GRAPH = r"AnimTextData\Tables\Graphs\Creature_Root.agx"
HEXAPOD_BPTD = 0x002CCAAB  # HexapodABodyPartData — pointer only
# Temp skin until unique iron-chitin TRELLIS body.
CORAL_CRAB_NIF = r"Actors\HexapodA\Mesh\hexapoda_coralcrab\HexapodA_CoralCrab.nif"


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
        "KW_IronShellSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Iron-Shell Grazer",
        notes=(
            "Endemic Veil Nursery armored grazer. Fungal chitin + iron crust. "
            "Unique world xeno — HexapodA deform is temporary until job/ironshell."
        ),
        color=(90, 70, 50, 0),
    ))

    plate = add(misc(
        "Arc_Misc_IronShellPlate",
        next_id(),
        full="Iron-Shell Plate",
        value=55,
        weight=1.2,
    ))
    chitin = add(misc(
        "Arc_Misc_IronShellChitin",
        next_id(),
        full="Ferric Fungal Chitin",
        value=30,
        weight=0.4,
    ))
    loot = add(lvli(
        "Arc_LVLI_IronShellLoot",
        next_id(),
        [(1, plate.form_id, 1), (1, chitin.form_id, 2)],
        chance_none=0.2,
        use_all=True,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_IronShellBody",
        next_id(),
        race=race_id,
        model=CORAL_CRAB_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_IronShell",
        next_id(),
        race=race_id,
        full="Iron-Shell Carapace",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_IronShell",
        race_id,
        full="Iron-Shell",
        desc=(
            "Endemic Veil Nursery grazer: six-legged fungal-chitin body whose "
            "shell pulls iron from nutrient-poor crust. Mid-tier herbivore/"
            "scavenger — thorn predators struggle to pierce it. HexapodA "
            "skeleton and CoralCrab mesh are temporary pointers until the "
            "unique ironshell art job ships."
        ),
        skeleton=HEXAPOD_SKELETON,
        animations=HEXAPOD_ANIMS,
        anim_graph=HEXAPOD_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=HEXAPOD_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=1.05,
        female_height=1.05,
        attacks=[
            {"event": "MeleeAttack_Claw01", "damage_mult": 0.85, "hit_cone": 80.0},
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.7, "hit_cone": 60.0},
            {"event": "MeleeAttackPower_Claw01", "damage_mult": 1.1, "hit_cone": 70.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_IronShell",
        next_id(),
        # Armored grazer: holds ground, low chase.
        general={"offensive": 0.55, "score_ranged": 0.1, "score_melee": 1.0},
    ))

    npc = add(creature(
        "Arc_NPC_IronShellGrazer",
        next_id(),
        race=race_rec.form_id,
        full="Iron-Shell Grazer",
        level=18,
        calc_min=12,
        calc_max=45,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=95,
        health=720,
        action_points=40,
        height=1.05,
        aggression=1,
        confidence=3,
        energy=40,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_IronShell",
        next_id(),
        [(1, npc.form_id, 1)],
    ))

    reserved = add(flst("Arc_FLST_XM_IronShellReserved", next_id(), full="XM IronShell Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_IronShell",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Iron-Shell Grazer",
    ))

    # Graze pockets away from Myconidra (180,-40) and Hydromeycel (-120,90).
    placed = [
        achr(
            "Arc_ACHR_IronShell01",
            next_id(),
            npc=npc.form_id,
            pos=(40.0, -160.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_IronShell02",
            next_id(),
            npc=npc.form_id,
            pos=(-200.0, -80.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
