"""Inject unique Shardwright hover race/skin and retarget the Adaptive NPC.

Does not --rebuild. New EditorIDs only. Points Arc_NPC_MagitechMechShardwright
at Arc_Race_MagitechMechShardwright (COM hover skeleton + TRELLIS body).
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, inject_factory_records, resolve_plugin  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402
from sfform import ARMA_IS_SKIN, arma, armo, race  # noqa: E402

SKELETON = r"Actors\MagitechMech\CharacterAssets\skeleton.nif"
SKIN_NIF = r"Actors\MagitechMech\Mesh\Shardwright_Body\Shardwright_Body.nif"
# Pointer only — hit locations, not deform bone names.
SWIMMER_A_BPTD = 0x0026AECB

NPC_EDID = "Arc_NPC_MagitechMechShardwright"
RACE_EDID = "Arc_Race_MagitechMechShardwright"
ARMA_EDID = "Arc_ARMA_ShardwrightBody"
ARMO_EDID = "Arc_ARMO_Skin_Shardwright"


def main() -> int:
    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    print(f"EDIDs {len(live)} next_obj {doc.next_object_id():#x}", flush=True)

    needed = (NPC_EDID, "KW_MagitechMech")
    missing = [e for e in needed if e not in live]
    if missing:
        print(f"missing source {missing}", flush=True)
        return 1

    kw_mech = live["KW_MagitechMech"].form_id
    n = [0x0101B000]
    recs = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    race_id = next_id()
    arma_rec = add(
        arma(
            ARMA_EDID,
            next_id(),
            race=race_id,
            model=SKIN_NIF,
            flags=ARMA_IS_SKIN,
        )
    )
    skin_rec = add(
        armo(
            ARMO_EDID,
            next_id(),
            race=race_id,
            full="Shardwright Hull",
            addons=[(0, arma_rec.form_id)],
        )
    )
    add(
        race(
            RACE_EDID,
            race_id,
            movement="SwimmerARace",  # graph: Creature_Wrapping_SwimmerA
            full="Magitech Shardwright",
            desc=(
                "Piloted Magi-Tech hover turret. Unique COM skeleton and "
                "TRELLIS MULTI_MESH hull — not a Hydromeycel or HexapodA deform."
            ),
            skeleton=SKELETON,
            skin=skin_rec.form_id,
            body_part_data=SWIMMER_A_BPTD,
            keywords=[kw_mech],
            male_height=1.0,
            female_height=1.0,
        )
    )

    print("injecting", flush=True)
    added, refs = inject_factory_records(doc, recs)
    print(f"inject returned added={added} refs={refs}", flush=True)

    live = doc.by_edid()
    race_rec = live.get(RACE_EDID)
    skin_live = live.get(ARMO_EDID)
    npc = live.get(NPC_EDID)
    if race_rec is None or skin_live is None or npc is None:
        print("missing race/skin/npc after inject", flush=True)
        return 1

    npc.set_sub(b"RNAM", struct.pack("<I", race_rec.form_id))
    npc.set_sub(b"WNAM", struct.pack("<I", skin_live.form_id))
    npc.sync()
    print(
        f"patched {NPC_EDID} RNAM={race_rec.form_id:08X} WNAM={skin_live.form_id:08X}",
        flush=True,
    )

    dest = doc.save()
    print(f"saved {dest} next_object {doc.next_object_id():#x}", flush=True)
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
