"""Hydromeycel tetrastoma (Mist Crawler) — Veil Mire fog ambush fauna.

From-scratch factories only. Unique skeleton (no SwimmerA/Larva deform reuse).
Skin ARMA points at Hydromeycel_Body.nif; race ANAM/NAM6/DNAM use Hydromeycel
paths. Vanilla BPTD is a FormID pointer only.

Place one ACHR in the existing Veil Mire cell (caller appends to mire_persist).
"""
from __future__ import annotations

import struct
from typing import Callable

from sfform import (
    ARMA_IS_SKIN,
    CAST_FIRE_FORGET,
    DELIVER_AIMED,
    DELIVER_TOUCH,
    IRES_EXOTIC,
    IRES_RARE,
    IRES_UNCOMMON,
    KYWD_NONE,
    MGEF_DATA,
    NPC_PC_LEVEL_MULT,
    NPC_RESPAWN,
    SPELL_SPELL,
    achr,
    arma,
    armo,
    cobj,
    creature,
    csty,
    flst,
    ires,
    kywd,
    lvli,
    lvln,
    misc,
    race,
    spel,
)
from sfplugin import Record, Sub

HYDROMEYCEL_SCRIPT = "arc_hydromeycel"
VMAD_VERSION = 6
VMAD_OBJECT_FORMAT = 2


def _wstring(text: str) -> bytes:
    raw = text.encode("utf-8")
    return struct.pack("<H", len(raw)) + raw


def _pack_vmad(script_name: str) -> bytes:
    body = struct.pack("<hhh", VMAD_VERSION, VMAD_OBJECT_FORMAT, 1)
    body += _wstring(script_name)
    body += b"\x00"
    body += struct.pack("<H", 0)
    return body


def _attach_vmad(rec: Record, script: str) -> None:
    rec.subs.append(Sub(b"VMAD", _pack_vmad(script)))
    rec.sync()

HYDROMEYCEL_SKELETON = r"Actors\Hydromeycel\CharacterAssets\skeleton.nif"
HYDROMEYCEL_SKIN_NIF = r"Actors\Hydromeycel\Mesh\Hydromeycel_Body\Hydromeycel_Body.nif"
HYDROMEYCEL_ANIMS = r"Actors\Hydromeycel\Animations"
HYDROMEYCEL_GRAPH = r"AnimTextData\Tables\Graphs\Hydromeycel_Root.agx"
# Pointer only — hit locations, not deform bone names.
SWIMMER_A_BPTD = 0x0026AECB

# Vanilla organic chunks — fauna part variants the chemistry lab already accepts.
# No Nutrient / Gastronomic / Edible: tissues stay poisonous after death.
ORG_TOXIN_GLAND = 0x002612B5          # OrgCommonToxin_Gland
ORG_TOXIN_FLUIDS = 0x0024F5C6         # OrgCommonToxin_Fluids
ORG_HYPERCAT_GLAND = 0x0026126B       # OrgExoticHypercatalyst_Gland
ORG_ANTIMICRO_GLAND = 0x002612C9      # OrgUncommonAntimicrobial_Gland
ORG_BIOSUPP_GLAND = 0x00261271        # OrgExoticBiosuppressant_Gland
ORG_METABOLIC_GLAND = 0x002612BF      # OrgCommonMetabolicAgent_Gland
ORG_SEALANT_GLAND = 0x0026129C        # OrgCommonSealant_Gland
KW_BENCH_CHEM = 0x002B97EB            # WorkbenchChemlabKeywordNEW
KW_ICON_TOXIN = 0x00279E4C
KW_ICON_HYPER = 0x00279E4A
KW_ICON_ANTI = 0x00279E51
KW_ICON_FIBER = 0x00279E4F
KW_ICON_SEAL = 0x00279E3B
KW_ICON_META = 0x00279E4E
KW_CRAFT_ORG_UNCOMMON = 0x000424A3    # ResourceTypeCraftingOrganicUncommon
KW_CRAFT_ORG_RARE = 0x000424A2
KW_CRAFT_ORG_EXOTIC = 0x000424A1
KW_SOLID = 0x00299549                 # ResourceTypeSolid

# Distinct vanilla MGEF DNA — one family per toxin, not a generic Health DOT.
# build.py loads these as templates; hydromeycel factories + retargets delivery.
TOXIN_TEMPLATES = (
    "ModWeaponEffect_ShockCharge_SlowEffect",       # peptide gait hitch
    "DamageOxygen",                                 # peptide mist — can't breathe
    "DamageHealthPoison",                           # tissue enzyme lingering breakdown
    "ENV_DMG_Corrosive_AppliedSpell_Damage_Effect", # tissue enzyme — corrosive AV
    "StaggerEffect",                                # spicule muscle seize
    "ModLegendaryEffect_Poison_Slow",               # spicule inject hitch (not mist slow)
    "ENV_DMG_Corrosive_AppliedSpell_Soak_Effect",   # membrane irritant soak
    "DamageDamageResistEffect",                     # membrane enzyme-block / resist strip
)


def emit(
    add: Callable[[Record], Record],
    next_id: Callable[[], int],
    *,
    loc_veil: int,
    kw_system: int,
    kw_poor: int,
    kw_hybrid: int,
    make_mgef: Callable,
    tpl: dict,
) -> tuple[Record, list[Record]]:
    """Return (npc, [ACHR…]) for the caller to attach to Veil Mire persist."""
    kw_species = add(kywd(
        "KW_HydromeycelSpecies",
        next_id(),
        type=KYWD_NONE,
        full="Hydromeycel tetrastoma",
        notes="Mist Crawler species keyword (Veil Mire fog ambush fauna).",
        color=(120, 90, 40, 0),
    ))

    # Each toxin is its own effect family. Vanilla templates are DNA only —
    # shaders/sounds overlay; delivery is forced onto the spell so Self-only
    # donors still hit prey. See mist crawler.txt TOXICOLOGY.
    def toxin(template: str, edid: str, full: str, desc: str, delivery: int) -> Record:
        rec = add(make_mgef(
            tpl[template],
            edid=edid,
            form_id=next_id(),
            name=full,
            desc=desc,
        ))
        rec.set_sub(b"DATA", MGEF_DATA.overlay(rec.sub(b"DATA"), delivery=delivery))
        rec.sync()
        return rec

    mgef_mist_slow = toxin(
        "ModWeaponEffect_ShockCharge_SlowEffect",
        "Arc_MGEF_HydroMist",
        "Paralytic Peptide Hitch",
        "Airborne paralytic peptides hitch gait. Not a generic slow toxin.",
        DELIVER_AIMED,
    )
    mgef_mist_o2 = toxin(
        "DamageOxygen",
        "Arc_MGEF_HydroMistOxygen",
        "Peptide Respiratory Burn",
        "Humidity-bound peptides wreck the oxygen pool. Breathing the fog hurts.",
        DELIVER_AIMED,
    )
    mgef_tissue_poison = toxin(
        "DamageHealthPoison",
        "Arc_MGEF_HydroTissueToxin",
        "Tissue Enzyme Decay",
        "Lingering flesh-destroying enzymes. Dual-value poison decay, not contact HP.",
        DELIVER_AIMED,
    )
    mgef_tissue_corrosive = toxin(
        "ENV_DMG_Corrosive_AppliedSpell_Damage_Effect",
        "Arc_MGEF_HydroTissueCorrosive",
        "Membrane Rupture",
        "Corrosive AV — cell membranes come apart. Resisted by Corrosive protection.",
        DELIVER_AIMED,
    )
    mgef_enzyme_stagger = toxin(
        "StaggerEffect",
        "Arc_MGEF_HydroEnzyme",
        "Spicule Muscle Seize",
        "Protein-silica spicules seize muscle. Stagger archetype — not a health burst.",
        DELIVER_TOUCH,
    )
    mgef_enzyme_hitch = toxin(
        "ModLegendaryEffect_Poison_Slow",
        "Arc_MGEF_HydroEnzymeHitch",
        "Injected Precursor Hitch",
        "Enzyme precursors in the wound hitch stride. Separate DNA from peptide mist.",
        DELIVER_TOUCH,
    )
    mgef_membrane_soak = toxin(
        "ENV_DMG_Corrosive_AppliedSpell_Soak_Effect",
        "Arc_MGEF_HydroMembrane",
        "Membrane Irritant Soak",
        "Contact soak chemistry. Irritant film — not the same corrosive damage as enzymes.",
        DELIVER_TOUCH,
    )
    mgef_membrane_resist = toxin(
        "DamageDamageResistEffect",
        "Arc_MGEF_HydroMembraneBlock",
        "Enzyme-Block Resist Strip",
        "Defensive enzyme blockers strip Damage Resist. Chemical warning, not a DOT.",
        DELIVER_TOUCH,
    )
    spell_mist = add(spel(
        "Arc_Spell_HydroMist",
        next_id(),
        full="Paralytic Peptide Mist",
        desc="Peptide fog: gait hitch plus oxygen burn. Microbial aerosol, not venom.",
        effect=mgef_mist_slow.form_id,
        magnitude=30,
        duration=7,
        extra_effects=[(mgef_mist_o2.form_id, 18, 7)],
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=900.0,
        keywords=[kw_species.form_id],
    ))
    spell_tissue = add(spel(
        "Arc_Spell_HydroTissueToxin",
        next_id(),
        full="Tissue Enzyme Toxin",
        desc="Enzyme aerosol: poison decay plus corrosive membrane rupture.",
        effect=mgef_tissue_poison.form_id,
        magnitude=6,
        duration=8,
        extra_effects=[(mgef_tissue_corrosive.form_id, 4, 8)],
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_AIMED,
        range=900.0,
        keywords=[kw_species.form_id],
    ))
    spell_enzyme = add(spel(
        "Arc_Spell_HydroEnzyme",
        next_id(),
        full="Spicule Toxin Burst",
        desc="Stalk inject: muscle seize plus precursor hitch. Not a bite and not mist.",
        effect=mgef_enzyme_stagger.form_id,
        magnitude=1.0,
        duration=0,
        extra_effects=[(mgef_enzyme_hitch.form_id, 22, 4)],
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=220.0,
        keywords=[kw_species.form_id],
    ))
    spell_membrane = add(spel(
        "Arc_Spell_HydroMembrane",
        next_id(),
        full="Membrane Contact Toxin",
        desc="Touch soak plus resist strip. Enzyme blockers — flesh is not edible.",
        effect=mgef_membrane_soak.form_id,
        magnitude=8,
        duration=5,
        extra_effects=[(mgef_membrane_resist.form_id, 20, 5)],
        cost=0,
        spell_type=SPELL_SPELL,
        cast_type=CAST_FIRE_FORGET,
        delivery=DELIVER_TOUCH,
        range=200.0,
        keywords=[kw_species.form_id],
    ))

    # Harvest = chemistry / poison ingredients, not meat. Unique samples plus the
    # vanilla fauna-part organics those samples refine into. Grenades live in the
    # Mad Alchemist patch (poisons.esm), not this ESM.
    def _sample(edid: str, full: str, value: int, weight: float, rarity: int, icon: int, craft: int, color: tuple[int, int, int, int]):
        item = add(misc(
            edid,
            next_id(),
            full=full,
            value=value,
            weight=weight,
            keywords=[icon, craft, KW_SOLID],
        ))
        res = add(ires(
            edid.replace("Arc_Misc_", "Arc_IRES_"),
            next_id(),
            full=full,
            rarity=rarity,
            resource_misc=[item.form_id],
            keywords=[icon, craft],
            color=color,
        ))
        return item, res

    fiber, fiber_res = _sample(
        "Arc_Misc_HydroTendrilFiber",
        "Hydromeycel Tendril Fiber",
        value=28, weight=0.12, rarity=IRES_UNCOMMON,
        icon=KW_ICON_FIBER, craft=KW_CRAFT_ORG_UNCOMMON,
        color=(90, 70, 45, 0),
    )
    residue, residue_res = _sample(
        "Arc_Misc_HydroMistResidue",
        "Hydromeycel Mist Sac Residue",
        value=95, weight=0.15, rarity=IRES_RARE,
        icon=KW_ICON_TOXIN, craft=KW_CRAFT_ORG_RARE,
        color=(160, 150, 70, 0),
    )
    core, core_res = _sample(
        "Arc_Misc_HydroStalkCore",
        "Hydromeycel Stalk Core",
        value=120, weight=0.25, rarity=IRES_RARE,
        icon=KW_ICON_HYPER, craft=KW_CRAFT_ORG_RARE,
        color=(180, 110, 40, 0),
    )
    gland, gland_res = _sample(
        "Arc_Misc_HydroTetrastomaGland",
        "Hydromeycel Tetrastoma Gland",
        value=220, weight=0.35, rarity=IRES_EXOTIC,
        icon=KW_ICON_META, craft=KW_CRAFT_ORG_EXOTIC,
        color=(140, 90, 50, 0),
    )
    mist_loot = add(lvli(
        "Arc_LVLI_HydroMistHarvest",
        next_id(),
        [(1, residue.form_id, 1), (1, ORG_TOXIN_FLUIDS, 1)],
        chance_none=0.28,
        use_all=True,
    ))
    stalk_loot = add(lvli(
        "Arc_LVLI_HydroStalkHarvest",
        next_id(),
        [(1, core.form_id, 1), (1, ORG_HYPERCAT_GLAND, 1)],
        chance_none=0.38,
        use_all=True,
    ))
    membrane_loot = add(lvli(
        "Arc_LVLI_HydroMembraneHarvest",
        next_id(),
        [(1, ORG_ANTIMICRO_GLAND, 1), (1, ORG_BIOSUPP_GLAND, 1)],
        chance_none=0.42,
        use_all=True,
    ))
    gland_loot = add(lvli(
        "Arc_LVLI_HydroGlandHarvest",
        next_id(),
        [(1, gland.form_id, 1), (1, ORG_TOXIN_GLAND, 1), (1, ORG_METABOLIC_GLAND, 1)],
        chance_none=0.62,
        use_all=True,
    ))
    loot = add(lvli(
        "Arc_LVLI_HydromeycelLoot",
        next_id(),
        [
            (1, fiber.form_id, 1),
            (1, mist_loot.form_id, 1),
            (1, stalk_loot.form_id, 1),
            (1, membrane_loot.form_id, 1),
            (1, gland_loot.form_id, 1),
        ],
        chance_none=0.06,
        use_all=True,
    ))
    add(cobj(
        "co_Arc_Hydro_RefineResidue",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=ORG_TOXIN_FLUIDS,
        count=2,
        components=[(residue_res.form_id, 1)],
        desc="Condense peptide mist residue into usable Toxin fluids.",
    ))
    add(cobj(
        "co_Arc_Hydro_RefineGland",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=ORG_TOXIN_GLAND,
        count=1,
        components=[(gland_res.form_id, 1)],
        desc="Extract toxin-gland chemistry from a tetrastoma organ.",
    ))
    add(cobj(
        "co_Arc_Hydro_RefineCore",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=ORG_HYPERCAT_GLAND,
        count=1,
        components=[(core_res.form_id, 1)],
        desc="Refine stalk-core enzyme precursors into Hypercatalyst.",
    ))
    add(cobj(
        "co_Arc_Hydro_RefineFiber",
        next_id(),
        workbench=KW_BENCH_CHEM,
        created=ORG_SEALANT_GLAND,
        count=1,
        components=[(fiber_res.form_id, 2)],
        desc="Protein-silica tendril fiber pressed into Sealant. Not edible.",
    ))

    race_id = next_id()
    arma_rec = add(arma(
        "Arc_ARMA_HydromeycelBody",
        next_id(),
        race=race_id,
        model=HYDROMEYCEL_SKIN_NIF,
        flags=ARMA_IS_SKIN,
    ))
    skin_rec = add(armo(
        "Arc_ARMO_Skin_Hydromeycel",
        next_id(),
        race=race_id,
        full="Hydromeycel Membrane",
        addons=[(0, arma_rec.form_id)],
    ))
    race_rec = add(race(
        "Arc_Race_Hydromeycel",
        race_id,
        movement="SwimmerARace",
        full="Hydromeycel",
        desc=(
            "Faceless fungal-mat predator descended from flesh-destroying "
            "bacteria: four dorsal spicule stalks, rim tendril locomotion, "
            "poisonous peptide mist and enzyme aerosols. Microbial poison — "
            "not animal venom. Unique Hydromeycel skeleton / TRELLIS body."
        ),
        skeleton=HYDROMEYCEL_SKELETON,
        animations=HYDROMEYCEL_ANIMS,
        anim_graph=HYDROMEYCEL_GRAPH,
        skin=skin_rec.form_id,
        body_part_data=SWIMMER_A_BPTD,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        male_height=1.0,
        female_height=1.0,
        attacks=[
            {"event": "MeleeAttack_Bite01", "damage_mult": 1.25, "hit_cone": 90.0},
            {"event": "MeleeAttackPower01", "damage_mult": 1.5, "hit_cone": 70.0},
        ],
    ))

    style = add(csty(
        "Arc_CSTY_Hydromeycel",
        next_id(),
        general={"offensive": 0.95, "score_ranged": 0.4, "score_melee": 1.2},
    ))

    npc = add(creature(
        "Arc_NPC_HydromeycelMistCrawler",
        next_id(),
        race=race_rec.form_id,
        full="Mist Crawler",
        level=24,
        calc_min=16,
        calc_max=60,
        acbs_flags=NPC_PC_LEVEL_MULT | NPC_RESPAWN,
        xp_offset=160,
        health=540,
        action_points=70,
        height=1.0,
        aggression=2,
        confidence=3,
        energy=55,
        keywords=[kw_species.form_id, kw_system, kw_poor, kw_hybrid],
        combat_style=style.form_id,
        spells=[
            spell_mist.form_id,
            spell_tissue.form_id,
            spell_enzyme.form_id,
            spell_membrane.form_id,
        ],
        death_item=loot.form_id,
        respawn=True,
    ))
    _attach_vmad(npc, HYDROMEYCEL_SCRIPT)

    add(lvln(
        "Arc_LVLN_Hydromeycel",
        next_id(),
        [(1, npc.form_id, 1)],
    ))

    reserved = add(flst("Arc_FLST_XM_HydroReserved", next_id(), full="XM Hydro Slot Reserved"))
    add(flst(
        "Arc_FLST_XM_Hydromeycel",
        next_id(),
        reserved.form_id,
        kw_species.form_id,
        npc.form_id,
        full="XM Hydromeycel Mist Crawler",
    ))

    # Offset from Myconidra01 (180, -40, 0) — fog floor ambush pocket.
    placed = [
        achr(
            "Arc_ACHR_Hydromeycel01",
            next_id(),
            npc=npc.form_id,
            pos=(-120.0, 90.0, 0.0),
            persistent=True,
            location=loc_veil,
        ),
    ]
    _ = race_rec
    return npc, placed
