"""Inject Magi-Tech mechs and leftover items into the live CK plugin.

Does not --rebuild. New EditorIDs only. Segmented mechs are single-body
ship-deployable constructs (NPC + GBFM hull + deploy core) — not SPELs,
not per-segment Havok. Whip/flail/casters/launcher tiers already exist.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, inject_factory_records, resolve_plugin  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402
from sfform import (  # noqa: E402
    ACBS,
    AMMO_DATA,
    AMMO_DNAM,
    KYWD_NONE,
    NPC_RESPAWN,
    NPC_UNIQUE,
    _kwda,
    cobj,
    flst,
    from_record,
    kywd,
    lvli,
    lvln,
    misc,
    npc_from_record,
    patch,
)

# Magi-Tech specialized grenades / stones / reagents that are not already WEAPs.
GRENADES = [
    ("Arc_Ammo_MagitechGrenadeFire", "Incendiary Grenade",
     "Pre-mixed fire shell for the alchemical launcher. Ember bloom on burst.",
     400, "fire"),
    ("Arc_Ammo_MagitechGrenadeFrost", "Frost Grenade",
     "Pre-mixed frost shell. Slush slow on burst.",
     400, "frost"),
    ("Arc_Ammo_MagitechGrenadeAcid", "Corrosive Grenade",
     "Pre-mixed acid shell. Caustic field on burst.",
     450, "acid"),
    ("Arc_Ammo_MagitechGrenadeStorm", "Storm Grenade",
     "Pre-mixed storm shell. Plasma chain on burst.",
     600, "storm"),
    ("Arc_Ammo_MagitechGrenadeShadow", "Shadow Grenade",
     "Pre-mixed shadow shell. Tar phase on burst.",
     1000, "shadow"),
]

REAGENTS = [
    ("Arc_Misc_MagitechReagentVial", "Empty Reagent Vial", 25, 0.05,
     "Empty vial. Fill it with a Magi-Tech reagent before socketing."),
    ("Arc_Misc_MagitechReagentFireEssence", "Fire Essence Vial", 200, 0.2,
     "Glowing ember liquid. Fire reagent for launcher sockets."),
    ("Arc_Misc_MagitechReagentIceCrystal", "Ice Crystal Vial", 200, 0.2,
     "Frozen reagent. Frost for launcher sockets."),
    ("Arc_Misc_MagitechReagentOilPowder", "Oil Powder Pouch", 100, 0.15,
     "Oily powder. Fire-leaning reagent for launcher sockets."),
    ("Arc_Misc_MagitechReagentPoisonCloud", "Poison Gas Canister", 250, 0.25,
     "Caustic reagent. Acid for launcher sockets."),
    ("Arc_Misc_MagitechReagentCatalyst", "Catalyst Powder Satchel", 150, 0.15,
     "Accelerant crystals. Storm-leaning reagent for launcher sockets."),
]

STONES = [
    ("Arc_Misc_MagitechStoneCoreCommon", "Arcane Core (Common)", 50, 0.1,
     "Simple translucent core. Empty socket stone, not consumed."),
    ("Arc_Misc_MagitechStoneCoreRefined", "Refined Core (Rare)", 200, 0.12,
     "Refined socket stone. Empty reagent, not consumed."),
    ("Arc_Misc_MagitechStoneCoreArcane", "Arcane Core (Epic)", 500, 0.15,
     "Epic socket stone. Empty reagent, not consumed."),
    ("Arc_Misc_MagitechStoneCoreApex", "Apex Core (Legendary)", 1000, 0.2,
     "Legendary socket stone. Empty reagent, not consumed."),
    ("Arc_Misc_MagitechStoneFire", "Fire Spellstone", 300, 0.15,
     "Fire-infused spellstone. Sockets on Magi-Tech casters; not consumed."),
    ("Arc_Misc_MagitechStoneIce", "Frost Spellstone", 300, 0.15,
     "Frost-infused spellstone. Sockets on Magi-Tech casters; not consumed."),
    ("Arc_Misc_MagitechStoneLightning", "Storm Spellstone", 300, 0.15,
     "Storm-infused spellstone. Sockets on Magi-Tech casters; not consumed."),
    ("Arc_Misc_MagitechStoneNature", "Nature Spellstone", 300, 0.15,
     "Nature-infused spellstone. Heal-leaning caster socket; not consumed."),
    ("Arc_Misc_MagitechStoneArcane", "Arcane Spellstone", 600, 0.18,
     "Arcane-infused spellstone. Caster socket; not consumed."),
    ("Arc_Misc_MagitechStoneVoid", "Void Spellstone", 600, 0.18,
     "Void-infused spellstone. Shadow-leaning caster socket; not consumed."),
    ("Arc_Misc_MagitechStoneCosmic", "Cosmic Spellstone", 1200, 0.22,
     "Cosmic-infused spellstone. Caster socket; not consumed."),
    ("Arc_Misc_MagitechStoneTemporal", "Temporal Spellstone", 1200, 0.22,
     "Temporal-infused spellstone. Caster socket; not consumed."),
]

MINION_CORES = [
    ("Arc_Misc_MagitechCoreEssence", "Essence Crystal", 100, 0.1,
     "Minion essence feed. Magi-Tech construct fuel."),
    ("Arc_Misc_MagitechCoreElemental", "Elemental Shard", 150, 0.12,
     "Elemental minion enhancement shard."),
    ("Arc_Misc_MagitechCoreBerserker", "Berserker Core", 250, 0.2,
     "Volatile core. Grants berserker fury to compatible constructs."),
    ("Arc_Misc_MagitechCoreEvolution", "Evolution Catalyst", 500, 0.25,
     "Rare catalyst that evolves a Magi-Tech minion loadout."),
]

MATERIALS = [
    ("Arc_Misc_MagitechMatFireEssence", "Fire Essence", 25, 0.05),
    ("Arc_Misc_MagitechMatIceEssence", "Ice Essence", 25, 0.05),
    ("Arc_Misc_MagitechMatFrostEssence", "Frost Essence", 40, 0.05),
    ("Arc_Misc_MagitechMatLightningEssence", "Lightning Essence", 28, 0.05),
    ("Arc_Misc_MagitechMatLifeEssence", "Life Essence", 40, 0.05),
    ("Arc_Misc_MagitechMatOceanEssence", "Ocean Essence", 40, 0.05),
    ("Arc_Misc_MagitechMatSolarEssence", "Solar Essence", 40, 0.05),
    ("Arc_Misc_MagitechMatAirWisp", "Air Wisp", 40, 0.04),
    ("Arc_Misc_MagitechMatShadowWisp", "Shadow Wisp", 40, 0.04),
    ("Arc_Misc_MagitechMatChaosCrystal", "Chaos Crystal", 40, 0.08),
    ("Arc_Misc_MagitechMatFocusCrystal", "Focus Crystal", 40, 0.08),
    ("Arc_Misc_MagitechMatManaCrystal", "Mana Crystal", 45, 0.08),
    ("Arc_Misc_MagitechMatPrismaticCrystal", "Prismatic Crystal", 40, 0.08),
    ("Arc_Misc_MagitechMatResonanceCrystal", "Resonance Crystal", 40, 0.08),
    ("Arc_Misc_MagitechMatVoidCrystal", "Void Crystal", 40, 0.08),
    ("Arc_Misc_MagitechMatEarthCore", "Earth Core", 40, 0.2),
    ("Arc_Misc_MagitechMatExplosiveCore", "Explosive Core", 85, 0.25),
    ("Arc_Misc_MagitechMatElementalFocus", "Elemental Focus", 40, 0.1),
    ("Arc_Misc_MagitechMatManaConductor", "Mana Conductor", 40, 0.1),
    ("Arc_Misc_MagitechMatResonanceTuner", "Resonance Tuner", 40, 0.1),
    ("Arc_Misc_MagitechMatStabilityCatalyst", "Stability Catalyst", 40, 0.08),
    ("Arc_Misc_MagitechMatStormCatalyst", "Storm Catalyst", 40, 0.08),
    ("Arc_Misc_MagitechMatLightPrism", "Light Prism", 40, 0.06),
    ("Arc_Misc_MagitechMatWaterPearl", "Water Pearl", 40, 0.06),
    ("Arc_Misc_MagitechMatMountainStone", "Mountain Stone", 40, 0.3),
    ("Arc_Misc_MagitechMatNatureSeed", "Nature Seed", 40, 0.04),
    ("Arc_Misc_MagitechMatPhoenixFeather", "Phoenix Feather", 40, 0.03),
    ("Arc_Misc_MagitechMatSalamanderScale", "Salamander Scale", 40, 0.08),
    ("Arc_Misc_MagitechMatDimensionalKey", "Dimensional Key", 600, 0.15),
    ("Arc_Misc_MagitechMatStellarFragment", "Stellar Fragment", 800, 0.2),
    ("Arc_Misc_MagitechMatVoidEssence", "Void Essence", 1000, 0.12),
]

# donor: hydromeycel (snake/hover) or ironshell (crawler/walker).
MECHS = [
    {
        "key": "SerpentCoil",
        "full": "Serpent-Class Coil Mech",
        "desc": "Hover-snake Magi-Tech construct. Single body; visual segments later.",
        "donor": "hydromeycel",
        "level": 22,
        "health": 480,
        "unique": False,
        "value": 4200,
    },
    {
        "key": "CentipedeAssault",
        "full": "Centipede-Class Assault Mech",
        "desc": "Ground-crawler Magi-Tech construct. Single body; visual segments later.",
        "donor": "ironshell",
        "level": 26,
        "health": 720,
        "unique": False,
        "value": 5400,
    },
    {
        "key": "ModularWalker",
        "full": "Modular Walker Mech",
        "desc": "Bipedal stacked AT-mech. Single body; ship-deployable hull piece.",
        "donor": "ironshell",
        "level": 28,
        "health": 800,
        "unique": False,
        "value": 6200,
    },
    {
        "key": "TrainSiege",
        "full": "Train-Class Siege Mech",
        "desc": "Rail-crawler siege platform. Single body; not per-car Havok.",
        "donor": "ironshell",
        "level": 32,
        "health": 1100,
        "unique": False,
        "value": 8800,
    },
    {
        "key": "AetherWarden",
        "full": "Aether Warden",
        "desc": "Support mech. Shield projection and tether anchors.",
        "donor": "hydromeycel",
        "level": 30,
        "health": 640,
        "unique": True,
        "value": 9600,
    },
    {
        "key": "FluxStrider",
        "full": "Flux Strider",
        "desc": "Hit-and-run skirmisher mech. Blade dash and burst overdrive.",
        "donor": "hydromeycel",
        "level": 28,
        "health": 420,
        "unique": True,
        "value": 8400,
    },
    {
        "key": "IronBloom",
        "full": "Iron Bloom",
        "desc": "Heavy sustain mech. Healing auras and petal projectiles.",
        "donor": "ironshell",
        "level": 34,
        "health": 980,
        "unique": True,
        "value": 11200,
    },
    {
        "key": "NullHarrier",
        "full": "Null Harrier",
        "desc": "Disruption mech. Teleportation and EMP.",
        "donor": "hydromeycel",
        "level": 33,
        "health": 500,
        "unique": True,
        "value": 10800,
    },
    {
        "key": "Shardwright",
        "full": "Shardwright",
        "desc": "Adaptive offense mech. Sheds and reabsorbs shards.",
        "donor": "ironshell",
        "level": 31,
        "health": 700,
        "unique": True,
        "value": 10200,
    },
    {
        "key": "HelixBastion",
        "full": "Helix Bastion",
        "desc": "Mobile artillery platform with a spiral turret array.",
        "donor": "ironshell",
        "level": 36,
        "health": 1250,
        "unique": True,
        "value": 14000,
    },
]


def _fvpa_rows(raw: bytes) -> list[tuple[int, int]]:
    rows = []
    for i in range(0, len(raw), 12):
        fid, qty, _extra = struct.unpack_from("<III", raw, i)
        rows.append((fid, qty))
    return rows


def main() -> int:
    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    print(f"EDIDs {len(live)} next_obj {doc.next_object_id():#x}", flush=True)

    needed = (
        "Arc_Ammo_MagitechShell",
        "Arc_Proj_MagitechShell",
        "co_Arc_Weap_MagitechLauncher",
        "Arc_NPC_HydromeycelMistCrawler",
        "Arc_NPC_IronShellGrazer",
        "Arc_GBFM_HatchlingHull",
    )
    missing_src = [e for e in needed if e not in live]
    if missing_src:
        print(f"missing source {missing_src}", flush=True)
        return 1

    ammo_src = live["Arc_Ammo_MagitechShell"]
    proj_id = live["Arc_Proj_MagitechShell"].form_id
    cobj_src = live["co_Arc_Weap_MagitechLauncher"]
    workbench = struct.unpack("<I", cobj_src.sub(b"BNAM") or b"\x00" * 4)[0]
    recipe = _fvpa_rows(cobj_src.sub(b"FVPA") or b"")
    cheap = recipe[:2] if len(recipe) >= 2 else recipe
    hydro = live["Arc_NPC_HydromeycelMistCrawler"]
    iron = live["Arc_NPC_IronShellGrazer"]
    hull_src = live["Arc_GBFM_HatchlingHull"]
    donors = {"hydromeycel": hydro, "ironshell": iron}

    n = [0x01019000]
    recs: list = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    def recipe_cobj(edid: str, created_id: int, desc: str, parts: list[tuple[int, int]]):
        return add(
            cobj(
                edid,
                next_id(),
                workbench=workbench,
                created=created_id,
                components=parts or None,
                desc=desc,
            )
        )

    kw_mech = add(kywd(
        "KW_MagitechMech",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Mech",
        notes=(
            "Single-body Magi-Tech construct. Ship-deployable. "
            "Not a SPEL. Per-segment Havok stays later."
        ),
        color=(180, 140, 60, 0),
    ))
    kw_stone = add(kywd(
        "KW_MagitechStone",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Spellstone",
        notes="Physical caster socket stone. Not consumed. Not a launcher grenade.",
        color=(120, 80, 200, 0),
    ))
    kw_reagent = add(kywd(
        "KW_MagitechReagent",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Reagent",
        notes="Launcher socket vial / satchel. Consumed when MagiTechRuntime is present.",
        color=(200, 90, 40, 0),
    ))
    kw_grenade = add(kywd(
        "KW_MagitechGrenade",
        next_id(),
        type=KYWD_NONE,
        full="Magi-Tech Specialized Grenade",
        notes="Pre-mixed alchemical shell. Same lob as Arc_Proj_MagitechShell.",
        color=(220, 80, 40, 0),
    ))

    grenade_ids: list[int] = []
    for edid, full, desc, value, _reagent in GRENADES:
        rec = from_record(ammo_src, edid=edid, form_id=next_id(), full=full, desc=desc)
        patch(rec, "DATA", AMMO_DATA, value=value)
        patch(rec, "DNAM", AMMO_DNAM, projectile=proj_id)
        add(rec)
        grenade_ids.append(rec.form_id)
        recipe_cobj(f"co_{edid}", rec.form_id, full, recipe)

    reagent_ids: list[int] = []
    for edid, full, value, weight, desc in REAGENTS:
        rec = add(misc(
            edid, next_id(), full=full, value=value, weight=weight,
            keywords=[kw_reagent.form_id],
        ))
        rec.set_sub(b"DESC", desc.encode("utf-8") + b"\x00")
        reagent_ids.append(rec.form_id)
        recipe_cobj(f"co_{edid}", rec.form_id, full, cheap)

    stone_ids: list[int] = []
    for edid, full, value, weight, desc in STONES:
        rec = add(misc(
            edid, next_id(), full=full, value=value, weight=weight,
            keywords=[kw_stone.form_id],
        ))
        rec.set_sub(b"DESC", desc.encode("utf-8") + b"\x00")
        stone_ids.append(rec.form_id)
        recipe_cobj(f"co_{edid}", rec.form_id, full, cheap)

    minion_ids: list[int] = []
    for edid, full, value, weight, desc in MINION_CORES:
        rec = add(misc(
            edid, next_id(), full=full, value=value, weight=weight,
            keywords=[kw_mech.form_id],
        ))
        rec.set_sub(b"DESC", desc.encode("utf-8") + b"\x00")
        minion_ids.append(rec.form_id)
        recipe_cobj(f"co_{edid}", rec.form_id, full, cheap)

    mat_ids: list[int] = []
    for edid, full, value, weight in MATERIALS:
        rec = add(misc(edid, next_id(), full=full, value=value, weight=weight))
        mat_ids.append(rec.form_id)

    npc_ids: list[int] = []
    for spec in MECHS:
        donor = donors[spec["donor"]]
        acbs = ACBS.unpack(donor.sub(b"ACBS") or b"")
        flags = int(acbs.get("flags") or 0)
        if spec["unique"]:
            flags |= NPC_UNIQUE
            flags &= ~NPC_RESPAWN
        else:
            flags |= NPC_RESPAWN
            flags &= ~NPC_UNIQUE
        kws = _kwda(donor) + [kw_mech.form_id]
        npc = add(npc_from_record(
            donor,
            edid=f"Arc_NPC_MagitechMech{spec['key']}",
            form_id=next_id(),
            full=spec["full"],
            keywords=kws,
            acbs={
                "flags": flags,
                "level": spec["level"],
                "calc_min": max(1, spec["level"] - 8),
                "calc_max": spec["level"] + 12,
            },
            dnam={"health": min(0xFFFF, spec["health"])},
        ))
        npc_ids.append(npc.form_id)
        core = add(misc(
            f"Arc_Misc_MagitechMechCore{spec['key']}",
            next_id(),
            full=f"{spec['full']} Core",
            value=spec["value"],
            weight=4.5,
            keywords=[kw_mech.form_id],
        ))
        core.set_sub(b"DESC", spec["desc"].encode("utf-8") + b"\x00")
        add(from_record(
            hull_src,
            edid=f"Arc_GBFM_MagitechMech{spec['key']}",
            form_id=next_id(),
            full=spec["full"],
        ))
        recipe_cobj(
            f"co_Arc_Misc_MagitechMechCore{spec['key']}",
            core.form_id,
            spec["full"],
            recipe,
        )

    add(lvln("Arc_LVLN_MagitechMechs", next_id(), [(1, fid, 1) for fid in npc_ids]))
    add(lvli("Arc_LVLI_MagitechGrenades", next_id(), [(1, fid, 1) for fid in grenade_ids]))
    add(lvli("Arc_LVLI_MagitechReagents", next_id(), [(1, fid, 1) for fid in reagent_ids]))
    add(lvli("Arc_LVLI_MagitechStones", next_id(), [(1, fid, 1) for fid in stone_ids]))
    add(lvli("Arc_LVLI_MagitechMats", next_id(), [(1, fid, 1) for fid in mat_ids]))
    add(lvli("Arc_LVLI_MagitechMinionCores", next_id(), [(1, fid, 1) for fid in minion_ids]))
    add(flst(
        "Arc_FLST_MagitechMechs",
        next_id(),
        kw_mech.form_id,
        *npc_ids,
        full="Magi-Tech Mechs",
    ))

    missing = [r.editor_id for r in recs if r.editor_id and r.editor_id not in live]
    print(f"missing {len(missing)} of {len(recs)} authored", flush=True)
    for edid in missing:
        print(f" + {edid}", flush=True)

    print("injecting", flush=True)
    added, refs = inject_factory_records(doc, recs)
    print(f"inject returned added={added} refs={refs}", flush=True)
    dest = doc.save()
    print(f"injected {added} records + {refs} cell refs -> {dest}", flush=True)
    print(f"next_object {doc.next_object_id():#x}", flush=True)

    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}", flush=True)
        for p in problems[:20]:
            print(f"  - {p}", flush=True)
        return 1
    print(f"validate OK {summary}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
