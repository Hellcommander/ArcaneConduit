"""Thorn-Winged Spore Flier — endemic Veil Nursery pollinator / scavenger.

Unique world xeno. FlyerA skeleton + GiantMoth mesh are TEMPORARY deform
pointers until SFMAG/dist/jobs/sporeflier TRELLIS art.

Ecology: plant-frond / insect hybrid; spore sacs; feeds on nectar, blood
droplets, fungal secretions. See creature drafts/veil nursery ecology.txt §3.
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

# Temporary FlyerA pointers — not a vanilla Seabat/Moth reskin of identity.
FLYER_SKELETON = r"Actors\FlyerA\CharacterAssets\skeleton.nif"
FLYER_ANIMS = r"Actors\FlyerA\Animations"
FLYER_GRAPH = r"AnimTextData\Tables\Graphs\Creature_Root.agx"
FLYER_BPTD = 0x00243E10  # FlyerABodyPartData — pointer only
# Temp skin (spore-sac silhouette) until unique leaf-wing TRELLIS body.
GIANT_MOTH_NIF = r"Actors\FlyerA\Mesh\flyera_giantmoth\FlyerA_GiantMoth.nif"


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
        "KW_SporeFlierSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Thorn-Winged Spore Flier",
        notes=(
            "Endemic Veil Nursery pollinator/scavenger. Leaf-membrane wings + "
            "spore sacs. Unique world xeno — FlyerA deform temporary until "
            "job/sporeflier."
        ),
        color=(140, 160, 70, 0),
    ))

    mgef_spore = add(mgef(
        "Arc_MGEF_SporeInject",
        next_id(),
        full="Spore Inject",
        desc="Spores hitch a wound. Mild stagger of gait — not a flashbang.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_SPEEDMULT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    spell_spore = add(spel(
        "Arc_Spell_SporeInject",
        next_id(),
        full="Spore Inject",
        desc="Injects spores into open wounds left by predators.",
        effect=mgef_spore.form_id,
        magnitude=12,
        duration=4,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=180.0,
        keywords=[kw_species.form_id],
    ))

    sac = add(misc(
        "Arc_Misc_SporeFlierSac",
        next_id(),
        full="Spore Flier Sac",
        value=40,
        weight=0.15,
    ))
    wing = add(misc(
        "Arc_Misc_SporeFlierMembrane",
        next_id(),
        full="Leaf-Wing Membrane",
        value=25,
        weight=0.1,
    ))
    loot = add(lvli(
        "Arc_LVLI_SporeFlierLoot",
        next_id(),
        [(1, sac.form_id, 1), (1, wing.form_id, 1)],
        chance_none=0.25,
        use_all=True,
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_SporeFlierBody",
        next_id(),
        race=race_id,
        model=GIANT_MOTH_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_SporeFlier",
        next_id(),
        race=race_id,
        full="Spore Flier Membrane",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_SporeFlier",
        race_id,
        full="Spore Flier",
        desc=(
            "Endemic Veil Nursery pollinator: four translucent leaf-membrane "
            "wings, body packed with spore sacs. Feeds on nectar, blood "
            "droplets, and fungal secretions; injects spores into predator "
            "wounds. FlyerA skeleton and GiantMoth mesh are temporary "
            "pointers until the unique sporeflier art job ships."
        ),
        skeleton=FLYER_SKELETON,
        animations=FLYER_ANIMS,
        anim_graph=FLYER_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=FLYER_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=0.55,
        female_height=0.55,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 0.55, "hit_cone": 50.0},
            {"event": "MeleeAttack_Claw01", "damage_mult": 0.65, "hit_cone": 60.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_SporeFlier",
        next_id(),
        # Swarm scavenger: opportunistic, not a tank.
        general={"offensive": 0.7, "score_ranged": 0.2, "score_melee": 0.85},
    ))

    npc = add(creature(
        "Arc_NPC_SporeFlier",
        next_id(),
        race=race_rec.form_id,
        full="Thorn-Winged Spore Flier",
        level=10,
        calc_min=6,
        calc_max=28,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=45,
        health=160,
        action_points=55,
        height=0.55,
        aggression=1,
        confidence=2,
        energy=70,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        spells=[spell_spore.form_id],
        death_item=loot.form_id,
        respawn=True,
    ))

    add(lvln(
        "Arc_LVLN_SporeFlier",
        next_id(),
        [(1, npc.form_id, 1), (1, npc.form_id, 2)],
    ))

    reserved = add(flst("Arc_FLST_XM_SporeFlierReserved", next_id(), full="XM SporeFlier Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_SporeFlier",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Thorn-Winged Spore Flier",
    ))

    # Swarm pockets above the mat — clear of crab/hydro/myconidra dens.
    placed = [
        achr(
            "Arc_ACHR_SporeFlier01",
            next_id(),
            npc=npc.form_id,
            pos=(90.0, 140.0, 8.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_SporeFlier02",
            next_id(),
            npc=npc.form_id,
            pos=(-60.0, -200.0, 6.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_SporeFlier03",
            next_id(),
            npc=npc.form_id,
            pos=(220.0, 20.0, 10.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
