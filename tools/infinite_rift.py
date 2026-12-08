"""Infinite Rift — moving dungeon spine inside Chaos Anchorage.

Starbound-style space encounter: a drifting Rift Spine REFR in the Anchorage
space cell. Boarding opens Arc_CELL_InfiniteRift, a regenerable floor pocket
with Anchor (return-to-start), Gate (next floor), Song Beacon (Phase Drift
regen), and Bloom chest. Fauna pads reuse existing Veil NPC bases as stand-ins
for the encounter table until dedicated riftlings ship.

Returns (rift_cell, persist_refs, temp_refs, spine_acti) so build.py can place
the spine exterior in ArcCELLChaosAnchorage and pack the interior.
"""
from __future__ import annotations

import struct
from typing import Callable

from sfform import (
    CELL_TYPE_INTERIOR,
    KYWD_NONE,
    acti,
    cell,
    flst,
    kywd,
    location,
    misc,
    achr,
    refr,
    stat,
)
from sfplugin import Record, Sub

CELL_EDID = "Arc_CELL_InfiniteRift"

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
    kw_system: int,
    star_id: int = 91001,
    npc_wisp: int = 0,
    npc_shard: int = 0,
    npc_riftling: int = 0,
    npc_leviathan: int = 0,
    hazd_mist: int = 0,
    hazd_crush: int = 0,
    hazd_teeth: int = 0,
    reward_forms: list[int] | None = None,
) -> tuple[Record, list[Record], list[Record], Record]:
    kw_rift = add(kywd(
        "KW_InfiniteRift",
        next_id(),
        type=KYWD_NONE,
        full="Infinite Rift",
        notes="Floor pocket + drifting spine encounter inside Chaos Anchorage.",
        color=(120, 40, 200, 0),
    ))

    loc_rift = add(location(
        "Arc_Lctn_InfiniteRift",
        next_id(),
        full="Infinite Rift",
        star_id=star_id,
        parent=loc_system,
        keywords=[kw_system, kw_rift.form_id],
    ))

    # Spell kernels / mod components as MISC until compiler graft hooks land.
    kernel = add(misc(
        "Arc_Misc_RiftSensorKernel",
        next_id(),
        full="Sensor Buff Kernel",
        value=120,
        weight=0.1,
    ))
    scale_mod = add(misc(
        "Arc_Misc_ScaleLauncherMod",
        next_id(),
        full="Scale Launcher Mod",
        value=180,
        weight=0.25,
    ))
    rift_seed = add(misc(
        "Arc_Misc_RiftSeedstock",
        next_id(),
        full="Rift Seedstock",
        value=350,
        weight=0.15,
    ))
    filament = add(misc(
        "Arc_Misc_SynapticFilament",
        next_id(),
        full="Synaptic Filament",
        value=220,
        weight=0.08,
    ))
    brood = add(misc(
        "Arc_Misc_BiometalBroodEgg",
        next_id(),
        full="Biometal Brood Egg",
        value=500,
        weight=0.4,
    ))

    reward_ids = list(reward_forms or [])
    reward_ids.extend([
        kernel.form_id,
        scale_mod.form_id,
        rift_seed.form_id,
        filament.form_id,
        brood.form_id,
    ])
    add(flst("Arc_FLST_RiftRewards", next_id(), *reward_ids, full="Infinite Rift Rewards"))

    # Modes on arc_riftdungeon:
    # 0 board spine, 1 advance gate, 2 return-to-start, 3 exit to spine,
    # 4 song beacon regen, 5 bloom claim
    spine = add(acti(
        "Arc_ACTI_RiftSpine",
        next_id(),
        full="Rift Spine — Board",
        color=(140, 50, 220, 0),
    ))
    _attach_vmad(spine, "arc_riftdungeon", [("Mode", PROP_INT32, 0)])

    gate = add(acti(
        "Arc_ACTI_RiftGate",
        next_id(),
        full="Rift Gate — Next Floor",
        color=(90, 40, 180, 0),
    ))
    _attach_vmad(gate, "arc_riftdungeon", [("Mode", PROP_INT32, 1)])

    ret = add(acti(
        "Arc_ACTI_RiftReturn",
        next_id(),
        full="Anchor Hub — Return to Start",
        color=(60, 160, 220, 0),
    ))
    _attach_vmad(ret, "arc_riftdungeon", [("Mode", PROP_INT32, 2)])

    exit_act = add(acti(
        "Arc_ACTI_RiftExit",
        next_id(),
        full="Rift Lane — Exit to Spine",
        color=(180, 40, 220, 0),
    ))
    _attach_vmad(exit_act, "arc_riftdungeon", [("Mode", PROP_INT32, 3)])

    beacon = add(acti(
        "Arc_ACTI_SongBeacon",
        next_id(),
        full="Song Beacon — Stabilize / Regen Floor",
        color=(220, 180, 60, 0),
    ))
    _attach_vmad(beacon, "arc_riftdungeon", [("Mode", PROP_INT32, 4)])

    bloom = add(acti(
        "Arc_ACTI_RiftBloomChest",
        next_id(),
        full="Bloom Cache",
        color=(40, 200, 120, 0),
    ))
    _attach_vmad(bloom, "arc_riftdungeon", [("Mode", PROP_INT32, 5)])

    node = add(stat("Arc_Stat_RiftNode", next_id(), full="Rift Node"))

    room = cell(
        CELL_EDID,
        next_id(),
        full="Infinite Rift",
        interior_type=CELL_TYPE_INTERIOR,
        location=loc_rift.form_id,
        gravity_scale=0.55,
    )

    # Layout (top-down, CK Cell View units):
    #   Anchor hub at origin, spawn east of hub, gate further east (advance),
    #   exit/return south (back to spine / start), Song Beacon NW, Bloom NE.
    #   Encounter pads ring the corridor so world_map.py can edit visually.
    persist: list[Record] = [
        refr(
            "Arc_REFR_RiftAnchor",
            next_id(),
            base=node.form_id,
            pos=(0.0, 0.0, 64.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_RiftFloorSpawn",
            next_id(),
            base=node.form_id,
            pos=(160.0, 0.0, 32.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_RiftGate",
            next_id(),
            base=gate.form_id,
            pos=(420.0, 0.0, 24.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_RiftReturn",
            next_id(),
            base=ret.form_id,
            pos=(-80.0, -140.0, 24.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_RiftExit",
            next_id(),
            base=exit_act.form_id,
            pos=(0.0, -200.0, 24.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_SongBeacon",
            next_id(),
            base=beacon.form_id,
            pos=(-160.0, 120.0, 24.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
        refr(
            "Arc_REFR_RiftBloomChest",
            next_id(),
            base=bloom.form_id,
            pos=(280.0, 180.0, 24.0),
            persistent=True,
            location=loc_rift.form_id,
        ),
    ]

    # Per-floor feature HAZDs — scripts enable the matching feature only.
    # Start disabled so Quiet / wrong-theme floors stay clean.
    feature_pads = [
        ("Arc_REFR_RiftFeatMist", hazd_mist, (200.0, 20.0, 8.0), 1),
        ("Arc_REFR_RiftFeatCrush", hazd_crush, (400.0, -10.0, 8.0), 2),
        ("Arc_REFR_RiftFeatTeeth", hazd_teeth, (300.0, 80.0, 8.0), 4),
    ]
    for edid, base, pos, kind in feature_pads:
        if not base:
            continue
        pad = refr(
            edid,
            next_id(),
            base=base,
            pos=pos,
            persistent=True,
            disabled=True,
            location=loc_rift.form_id,
        )
        _attach_vmad(pad, "arc_riftfeature", [("FeatureKind", PROP_INT32, kind)])
        persist.append(pad)

    # Encounter stand-ins along the spine corridor (existing Anchorage fauna).
    # Disabled by default; arc_riftencounter enables the rolled EncounterKind.
    pads = [
        ("Arc_ACHR_RiftWisp01", npc_wisp, (220.0, -80.0, 0.0), 1),
        ("Arc_ACHR_RiftWisp02", npc_wisp, (260.0, 60.0, 0.0), 1),
        ("Arc_ACHR_RiftShard01", npc_shard, (320.0, -40.0, 0.0), 2),
        ("Arc_ACHR_Riftling01", npc_riftling, (360.0, 100.0, 0.0), 3),
        ("Arc_ACHR_RiftLeviathan01", npc_leviathan, (480.0, 40.0, 0.0), 4),
    ]
    for edid, npc, pos, kind in pads:
        if not npc:
            continue
        actor = achr(
            edid,
            next_id(),
            npc=npc,
            pos=pos,
            persistent=True,
            disabled=True,
            location=loc_rift.form_id,
        )
        _attach_vmad(actor, "arc_riftencounter", [("EncounterKind", PROP_INT32, kind)])
        persist.append(actor)

    _ = kw_rift
    return room, persist, [], spine
