"""Verify facilities through the actual ship -> hab -> interior -> furniture links."""
import math
import struct
import sys
from functools import lru_cache
from pathlib import Path

import build_biometal_plugin as b
from plugin_doc import PluginDocument


def check(path):
    doc = PluginDocument.load(path)
    local = {r.form_id: r for r in doc.iter_records()}
    source = b.Source()

    def resolve(fid):
        return local.get(fid) or source.record_fid(fid)

    @lru_cache(None)
    def room(hab):
        pack = resolve(b._linked_interior(resolve(hab))[1])
        cell = struct.unpack("<I", pack.sub(b"CNAM"))[0]
        if cell in local:
            _, group, i = doc._find_cell(local[cell].editor_id)
            groups = group.children[i + 1].children
            refs = [r for g in groups for r in g.children]
        else:
            refs = [r for group in source.cell_children(cell).values() for r in group]
        return [(struct.unpack("<I", r.sub(b"NAME"))[0], struct.unpack("<6f", r.sub(b"DATA")))
                for r in refs if r.sub(b"NAME") and r.sub(b"DATA") and not r.sub(b"XESP")]

    ships = [r for r in local.values() if r.signature == b"GBFM" and r.sub(b"BUO4")]
    assert len(ships) == len(b.SHIPS) + sum(head for _, _, head in b.OTHER_MODULES)
    for ship in ships:
        data = ship.sub(b"BUO4")
        def module(offset):
            fid, y = struct.unpack_from("<I8xf", data, offset)
            return room(fid), y

        aft, ay = module(b.BUO4_HAB_STORAGE)
        berth, by = module(b.BUO4_HAB_BERTHING)
        name = ship.editor_id
        assert ay < by, name
        seats = [p for f, p in aft if f == 0xCC45B]
        bowls = [p for f, p in aft if f == 0x28B37E]
        assert seats and seats == bowls and seats[0][1] < 0, name
        assert math.isclose(seats[0][2], -1.25, abs_tol=.001), name
        assert not any(f == 0x6AEC6 or (f == 0x6CC9F and p[0] > 0) for f, p in aft), name
        beds = [p for f, p in berth if f == 0x2EB0C2]
        assert {0x63F2D, 0x63F36} <= {f for f, _ in berth}, name
        assert len(beds) >= 2 and math.cos(beds[0][5] - beds[1][5]) < -.99, name
    print(f"{len(ships)} prefabs verified with paired aft toilet and seat plus opposing compact bunks")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv) > 1 else b.OUT)
