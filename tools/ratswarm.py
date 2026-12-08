"""Rat Swarm spell-spawned creature race — unique skeleton, no world ACHR.

Conjuration delivery actors (`Arc_NPC_RatSwarm`) share AnimGraph walk/run/bite.
PlaceActorAtMe / Bind is deferred; this emit only authors RACE / ARMA / ARMO / NPC.
"""
from __future__ import annotations

from typing import Callable

from sfform import (
    ARMA_IS_SKIN,
    KYWD_NONE,
    arma,
    armo,
    creature,
    csty,
    kywd,
    race,
)
from sfplugin import Record

RATSWARM_SKELETON = r"Actors\RatSwarm\CharacterAssets\skeleton.nif"
RATSWARM_SKIN_NIF = r"Actors\RatSwarm\Mesh\RatSwarm_Body\RatSwarm_Body.nif"
RATSWARM_ANIMS = r"Actors\RatSwarm\Animations"
RATSWARM_GRAPH = r"AnimTextData\Tables\Graphs\RatSwarm_Root.agx"
# Pointer only — hit locations, not deform bone names.
QUADRUPED_B_BPTD = 0x002CCAA9


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    kw_system: int,
    kw_poor: int,
    kw_hybrid: int,
) -> Record:
    """Return the spell-spawn NPC. No world placement."""
    kw_species = add(kywd(
        "KW_RatSwarmSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Rat Swarm",
        notes="Spell-spawned energy-gel rat. Unique RatSwarm skeleton / AnimGraph.",
        color=(40, 140, 210, 0),
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_RatSwarmBody",
        next_id(),
        race=race_id,
        model=RATSWARM_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_RatSwarm",
        next_id(),
        race=race_id,
        full="Rat Swarm Gel",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_RatSwarm",
        race_id,
        full="Rat Swarm",
        desc=(
            "Tiny energy-gel rodent conjured as a swarm. Unique RatSwarm "
            "skeleton (spine, jaw, whip tail, four legs) — not QuadrupedB deform."
        ),
        skeleton=RATSWARM_SKELETON,
        animations=RATSWARM_ANIMS,
        anim_graph=RATSWARM_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=QUADRUPED_B_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=1.0,
        female_height=1.0,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.55, "hit_cone": 50.0},
            {"event": "MeleeAttack01", "damage_mult": 0.45, "hit_cone": 55.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_RatSwarm",
        next_id(),
        general={"offensive": 1.1, "score_ranged": 0.05, "score_melee": 1.3},
    ))

    return add(creature(
        "Arc_NPC_RatSwarm",
        next_id(),
        race=race_rec.form_id,
        full="Energy Rat",
        level=6,
        calc_min=4,
        calc_max=18,
        xp_offset=8,
        health=28,
        action_points=40,
        height=1.0,
        aggression=2,
        confidence=2,
        energy=80,
        keywords=[kw_species.form_id, kw_system],
        combat_style=style.form_id,
        respawn=False,
    ))
