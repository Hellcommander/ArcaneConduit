"""Myconidra Predatrix — Veil Nursery apex hybrid.

From-scratch factories only. Race uses a custom Myconidra skeleton + skinned
TRELLIS body ARMA/ARMO (SwimmerA eel deform tree + tendril/maw bones), with
vanilla SwimmerA body-part data. Clips live under Actors\\Myconidra\\Animations
(retargeted SwimmerA set) and NAM6 Myconidra_Root.agx.

Returns the Veil Mire interior pack plus the descent activator to place in
Chaos Anchorage's space cell.
"""
from __future__ import annotations

import struct
from typing import Callable

from sfform import (
    ARCH_VALUE_MODIFIER,
    ARMA_IS_SKIN,
    AV_VARIABLE,
    AVFL_DEFAULT_0,
    AVIF_HEALTH,
    CAST_FIRE_FORGET,
    KYWD_NONE,
    CELL_TYPE_INTERIOR,
    DELIVER_AIMED,
    DELIVER_TOUCH,
    MGEF_DETRIMENTAL,
    MGEF_HOSTILE,
    MGEF_NO_AREA,
    MGEF_NO_DURATION,
    MGEF_RECOVER,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
    SPELL_SPELL,
    acti,
    arma,
    armo,
    avif,
    book,
    cell,
    creature,
    csty,
    flst,
    glob,
    kywd,
    lvli,
    lvln,
    mgef,
    misc,
    proj,
    race,
    spel,
    stat,
    achr,
    refr,
)
from sfplugin import Record, Sub
import myconidra_thorn as thorn_flight
from sfform import ensure_prod_ck_trailer

# Vanilla pointers (Starfield.esm). Not cloned.
# Body plan v2: hematophytic xeno-serpent on SwimmerA eel spine
# (see art/myconidra/DESIGN_XENO_SERPENT.md). Custom skeleton is a superset
# of the SwimmerA stub (COM/bumpers/controller) plus eel deform + tendrils.
MYCONIDRA_SKELETON = r"Actors\Myconidra\CharacterAssets\skeleton.nif"
MYCONIDRA_SKIN_NIF = r"Actors\Myconidra\Mesh\Myconidra_Serpent\Myconidra_Serpent.nif"
MYCONIDRA_ANIMS = r"Actors\Myconidra\Animations"
MYCONIDRA_GRAPH = r"AnimTextData\Tables\Graphs\Myconidra_Root.agx"
SWIMMER_A_BPTD = 0x0026AECB  # SwimmerABodyPartData
AVIF_SPEEDMULT = 0x000002DA

MIRE_CELL_EDID = "Arc_CELL_VeilMire"

VMAD_VERSION = 6
VMAD_OBJECT_FORMAT = 2
PROP_INT32 = 3


def _wstring(text: str) -> bytes:
    raw = text.encode("utf-8")
    return struct.pack("<H", len(raw)) + raw


def _pack_vmad(script_name: str, props: list[tuple[str, int, object]] | None = None) -> bytes:
    props = props or []
    body = struct.pack("<hhh", VMAD_VERSION, VMAD_OBJECT_FORMAT, 1)
    body += _wstring(script_name)
    body += b"\x00"
    body += struct.pack("<H", len(props))
    for name, ptype, value in props:
        body += _wstring(name)
        body += bytes((ptype, 1))
        if ptype == PROP_INT32:
            body += struct.pack("<i", int(value))
        else:
            raise ValueError(f"unsupported VMAD property {ptype}")
    return body


def _attach_vmad(rec: Record, script: str, props: list[tuple[str, int, object]] | None = None) -> None:
    rec.subs.append(Sub(b"VMAD", _pack_vmad(script, props)))
    rec.sync()


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    loc_system: int,
    loc_veil: int,
    kw_system: int,
    kw_poor: int,
    kw_hybrid: int,
    thorn_impact: int = 0,
) -> tuple[Record, list[Record], list[Record], Record]:
    kw_species = add(kywd(
        "KW_MyconidraSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Myconidra Predatrix",
        notes="Unique species keyword for Xeno Master custom-creature FormList slot 1.",
        color=(0, 180, 140, 0),
    ))
    kw_humid = add(kywd(
        "KW_VeilHighHumidity",
        next_id(),
        type=KYWD_NONE,
        full="High Humidity",
        notes="Veil Mire air. Myconidra regenerates while the player is in this cell.",
        color=(40, 120, 90, 0),
    ))

    hunger = add(avif(
        "Arc_AV_MyconidraHunger",
        next_id(),
        full="Myconidra Hunger",
        default=1.0,
        flags=AVFL_DEFAULT_0,
        type=AV_VARIABLE,
        minimum=0.0,
        maximum=2.0,
    ))
    add(glob("Arc_GLOB_MyconidraFeedTimer", next_id(), 7200.0))
    add(glob("Arc_GLOB_MyconidraConsecFeeds", next_id(), 0.0))

    # Reserve race FormID so ARMA/ARMO RNAM can point at it before the RACE row.
    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_MyconidraSerpent",
        next_id(),
        race=race_id,
        model=MYCONIDRA_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_Myconidra",
        next_id(),
        race=race_id,
        full="Myconidra Skin",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_Myconidra",
        race_id,
        movement="SwimmerARace",
        full="Myconidra",
        desc=(
            "Hematophytic xeno-serpent: vine tendrils drain blood, then the petal "
            "maw consumes prey. Custom Myconidra skeleton and skinned TRELLIS body; "
            "own animation folder retargeted from SwimmerA plus Creature_Root graph."
        ),
        skeleton=MYCONIDRA_SKELETON,
        animations=MYCONIDRA_ANIMS,
        anim_graph=MYCONIDRA_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=SWIMMER_A_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        # DAT2 height is a scale multiplier (SwimmerARace = 1.0), not meters.
        # Mesh is authored in game units (1 BU = 1 m); keep scale at 1.0.
        male_height=1.0,
        female_height=1.0,
        # ATKE must match Creature_Melee TagName. SwimmerA clips are
        # meleeattack01/02/power01; alias-attacks copies Bite/Claw AFX tags.
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 1.45, "hit_cone": 80.0},
            {"event": "MeleeAttack_Claw01", "damage_mult": 1.15, "hit_cone": 70.0},
            {"event": "MeleeAttackPower01", "damage_mult": 1.6, "hit_cone": 60.0},
        ],
    ))

    thorn_proj = add(proj(
        "Arc_Proj_MyconidraThorn",
        next_id(),
        full="Spore Thorn",
        model=thorn_flight.MODEL,
        flags=0x820E,  # Preserve the CK thorn flags, including impact explosion.

        data=thorn_flight.missile(ensure_prod_ck_trailer(None)),
        gravity=0.3,
        impact_force=8.0,
        cone_spread=7.5,
        explosion=thorn_impact,
    ))

    mgef_impact = add(mgef(
        "Arc_MGEF_ThornImpact",
        next_id(),
        full="Thorn Impact",
        desc="Mineralized spore-thorn. Poison on contact.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        projectile=thorn_proj.form_id,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_DURATION | MGEF_NO_AREA,
        dual_cast_scale=1.0,
        spellmaking_area=60.0,
    ))
    mgef_bleed = add(mgef(
        "Arc_MGEF_ThornBleed",
        next_id(),
        full="Thorn Bleed",
        desc="Crystallized filament tears. Stacks as a DoT.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_AREA,
        dual_cast_scale=1.0,
        taper_duration=8.0,
    ))
    mgef_slow = add(mgef(
        "Arc_MGEF_ThornSlow",
        next_id(),
        full="Thorn Slow",
        desc="Neurochemical hitch in the stride.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_SPEEDMULT,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_RECOVER | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    mgef_bite = add(mgef(
        "Arc_MGEF_MawBite",
        next_id(),
        full="Maw Bite",
        desc="Four-petal maw. Physical crush plus enzyme.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_DURATION | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))
    mgef_enzyme = add(mgef(
        "Arc_MGEF_MawEnzyme",
        next_id(),
        full="Maw Enzyme",
        desc="Tongue-tendril digestive injection.",
        archetype=ARCH_VALUE_MODIFIER,
        primary_av=AVIF_HEALTH,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        flags=MGEF_HOSTILE | MGEF_DETRIMENTAL | MGEF_NO_DURATION | MGEF_NO_AREA,
        dual_cast_scale=1.0,
    ))

    spell_thorn = add(spel(
        "Arc_Spell_ThornVolley",
        next_id(),
        full="Thorn Volley",
        desc="Three spore-thorns. Poison, bleed, slow.",
        effect=mgef_impact.form_id,
        magnitude=18,
        area=60,
        duration=0,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=1800.0,
        keywords=[kw_species.form_id],
    ))
    add(spel(
        "Arc_Spell_ThornBleed",
        next_id(),
        full="Thorn Bleed",
        desc="Bleed that rides the thorn.",
        effect=mgef_bleed.form_id,
        magnitude=5,
        duration=8,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=1800.0,
        keywords=[kw_species.form_id],
    ))
    add(spel(
        "Arc_Spell_ThornSlow",
        next_id(),
        full="Thorn Slow",
        desc="Movement hitch from a thorn hit.",
        effect=mgef_slow.form_id,
        magnitude=20,
        duration=4,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=1800.0,
        keywords=[kw_species.form_id],
    ))
    spell_bite = add(spel(
        "Arc_Spell_MawBite",
        next_id(),
        full="Maw Bite",
        desc="Radial petals fold back. Physical crush.",
        effect=mgef_bite.form_id,
        magnitude=45,
        duration=0,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=200.0,
        keywords=[kw_species.form_id],
    ))
    spell_enzyme = add(spel(
        "Arc_Spell_MawEnzyme",
        next_id(),
        full="Maw Enzyme",
        desc="Tongue-tendril poison with the bite.",
        effect=mgef_enzyme.form_id,
        magnitude=20,
        duration=0,
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=200.0,
        keywords=[kw_species.form_id],
    ))

    cap = add(misc("Arc_Misc_MyconidraCap", next_id(), full="Myconidra Cap Fragment", value=85, weight=0.4))
    sac = add(misc("Arc_Misc_ThornSac", next_id(), full="Thorn Sac Gland", value=140, weight=0.2))
    spore = add(misc("Arc_Misc_SporeCluster", next_id(), full="Spore Cluster", value=35, weight=0.1))
    loot = add(lvli(
        "Arc_LVLI_MyconidraLoot",
        next_id(),
        [(1, cap.form_id, 1), (1, cap.form_id, 1), (1, sac.form_id, 1), (1, spore.form_id, 2)],
        chance_none=0.15,
        use_all=True,
    ))

    style = add(csty(
        "Arc_CSTY_Myconidra",
        next_id(),
        general={"offensive": 1.15, "score_ranged": 1.25, "score_melee": 0.9},
    ))

    npc = add(creature(
        "Arc_NPC_MyconidraPredatrix",
        next_id(),
        race=race_rec.form_id,
        full="Myconidra Predatrix",
        level=28,
        calc_min=20,
        calc_max=80,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=185,
        health=620,
        action_points=80,
        height=1.0,
        aggression=2,
        confidence=4,
        energy=80,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        spells=[spell_thorn.form_id, spell_bite.form_id, spell_enzyme.form_id],
        combat_style=style.form_id,
        death_item=loot.form_id,
        respawn=True,
    ))
    _attach_vmad(npc, "arc_myconidra")

    juvenile = add(creature(
        "Arc_NPC_MyconidraJuvenile",
        next_id(),
        race=race_rec.form_id,
        full="Myconidra Juvenile",
        level=12,
        calc_min=8,
        calc_max=25,
        acbs_flags=NPC_PC_LEVEL_MULT,
        xp_offset=70,
        health=372,
        action_points=50,
        # Design: juvenile ~60% of adult scale.
        height=0.6,
        aggression=1,
        confidence=3,
        energy=60,
        keywords=[kw_species.form_id, kw_system, kw_poor],
        spells=[spell_bite.form_id],
        combat_style=style.form_id,
        death_item=loot.form_id,
    ))
    _attach_vmad(juvenile, "arc_myconidra")

    add(lvln(
        "Arc_LVLN_Myconidra",
        next_id(),
        [(1, npc.form_id, 1), (20, juvenile.form_id, 1)],
    ))

    reserved = add(flst("Arc_FLST_XM_SlotReserved", next_id(), full="XM Slot 0 Reserved"))
    add(flst(
        "Arc_FLST_XM_Myconidra",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Myconidra Predatrix",
    ))

    add(glob("Arc_GLOB_RyujinThornStage", next_id(), 0.0))
    # 0 idle / 1 offered / 2 delivered to Ryujin / 3 purged uplink (kept glands)

    payout = add(misc(
        "Arc_Misc_RyujinPayout",
        next_id(),
        full="Ryujin Encrypted Credit Transfer",
        value=2800,
        weight=0.05,
    ))

    contract = add(book(
        "Arc_Book_RyujinThornContract",
        next_id(),
        full="Ryujin Industries — Specimen Acquisition Brief",
        text=(
            "INTERNAL // RYUJIN INDUSTRIES — OPERATIVE CHANNEL\n"
            "Classification: Restricted  |  Thread: Thorn Patent\n\n"
            "Operative,\n\n"
            "A hematophytic xeno-serpent (field alias: Thornmaw / Veilcrawler) "
            "has been confirmed in the Veil Nursery mire. Harvest live "
            "Thorn Sac Glands from tip-sacs. Do not freeze. Do not irradiate.\n\n"
            "Delivery: use the drop uplink node co-located with the UC survey "
            "slate. Three intact glands authorize a credit transfer and close "
            "the patent thread.\n\n"
            "Alternate: purge this uplink and keep the tissue. Ryujin will "
            "mark the thread cold. Your conscience is not a company asset.\n\n"
            "— Handler Node 7A / Neon"
        ),
        value=0,
        weight=0.05,
    ))

    uplink_tx = add(acti(
        "Arc_ACTI_RyujinTransmit",
        next_id(),
        full="Ryujin Drop Uplink — Transmit",
        color=(180, 40, 60, 0),
    ))
    _attach_vmad(uplink_tx, "arc_ryujinthorn", [("Mode", PROP_INT32, 0)])
    uplink_purge = add(acti(
        "Arc_ACTI_RyujinPurge",
        next_id(),
        full="Ryujin Drop Uplink — Purge",
        color=(60, 60, 80, 0),
    ))
    _attach_vmad(uplink_purge, "arc_ryujinthorn", [("Mode", PROP_INT32, 1)])

    log = add(book(
        "Arc_Book_MyconidraFieldLog",
        next_id(),
        full="UC Xenobiological Survey — Voss-7 Fragment",
        text=(
            "Specimen Designation: MYC-7 (informal: Subject Thornmaw).\n\n"
            "Preliminary mycelial signal analysis confirms electrochemical "
            "gradient communication between individuals within approximately "
            "600 meters. Whether this constitutes a true hive-mind or merely "
            "a shared chemical alarm system remains under investigation.\n\n"
            "Field Unit 7 — Day 3. We lost Harkins at 0340. The creature made "
            "no sound we could detect before it struck. The cap-light went out "
            "completely — zero luminescence — and then it was just... there. "
            "Rangers are now calling it the Veilcrawler.\n\n"
            "The Veil Nursery's soil has almost no nitrogen or phosphorus. "
            "Iron sits in the crust. This colony learned to drink it from blood.\n\n"
            "— Dr. Avra Solenne, UC Xenobiology Division"
        ),
        value=12,
        weight=0.1,
    ))

    egg = add(acti(
        "Arc_ACTI_MyconidraEgg",
        next_id(),
        full="Myconidra Egg Sac",
        color=(40, 160, 90, 0),
    ))
    _attach_vmad(egg, "arc_myconidraegg")

    descent = add(acti(
        "Arc_ACTI_VeilDescent",
        next_id(),
        full="Veil Nursery Descent",
        color=(40, 86, 58, 0),
    ))
    _attach_vmad(descent, "arc_veildescent", [("Mode", PROP_INT32, 0)])
    ret = add(acti(
        "Arc_ACTI_VeilReturn",
        next_id(),
        full="Rift Lane — Nursery Landing",
        color=(180, 40, 220, 0),
    ))
    _attach_vmad(ret, "arc_veildescent", [("Mode", PROP_INT32, 1)])
    cave = add(acti(
        "Arc_ACTI_VeilCaveMouth",
        next_id(),
        full="Mire Cave Mouth",
        color=(40, 120, 70, 0),
    ))
    _attach_vmad(cave, "arc_veildescent", [("Mode", PROP_INT32, 2)])

    marker_stat = add(stat("Arc_Stat_MireNode", next_id(), full="Mire Node"))

    mire = cell(
        MIRE_CELL_EDID,
        next_id(),
        full="Veil Mire",
        interior_type=CELL_TYPE_INTERIOR,
        location=loc_veil,
        gravity_scale=0.78,
    )

    persist = [
        refr(
            "Arc_REFR_MireWarp",
            next_id(),
            base=marker_stat.form_id,
            pos=(0.0, 0.0, 128.0),
            persistent=True,
            location=loc_veil,
        ),
        achr(
            "Arc_ACHR_Myconidra01",
            next_id(),
            npc=npc.form_id,
            pos=(180.0, -40.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_MyconidraEgg",
            next_id(),
            base=egg.form_id,
            pos=(320.0, 80.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_MyconidraLog",
            next_id(),
            base=log.form_id,
            pos=(40.0, 60.0, 16.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_RyujinContract",
            next_id(),
            base=contract.form_id,
            pos=(48.0, 52.0, 16.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_RyujinTransmit",
            next_id(),
            base=uplink_tx.form_id,
            pos=(56.0, 44.0, 8.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_RyujinPurge",
            next_id(),
            base=uplink_purge.form_id,
            pos=(64.0, 44.0, 8.0),
            persistent=True,
            location=loc_veil,
        ),
        refr(
            "Arc_REFR_VeilReturn",
            next_id(),
            base=ret.form_id,
            pos=(0.0, -80.0, 8.0),
            persistent=True,
            location=loc_veil,
        ),
    ]

    # Silence unused (hunger AV / humid KW / payout form are EditorID-resolved).
    _ = (hunger, kw_humid, loc_system, spell_thorn, payout)
    return mire, persist, [], descent
