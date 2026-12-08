"""Retarget leftover 0x01 factory FormIDs that compact could not rewrite.

Those IDs were never local records (so remap skipped them). Map them onto the
live EditorIDs they were meant to be.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, resolve_plugin  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

# Factory IDs written into WEAP OBTS / QUST VMAD during a 0x01 rebuild.
STALE_EDID = {
    0x01000A0F: "Arc_Weap_Conduit",
    0x01000A25: "Arc_OMOD_Receiver",
    0x01000A4B: "Arc_OMOD_Grip",
    0x01000A5B: "Arc_OMOD_Mag",
    0x01000A65: "Arc_OMOD_Weave",
}


def main() -> int:
    path = resolve_plugin()
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    remap: dict[int, int] = {}
    for old, edid in STALE_EDID.items():
        rec = live.get(edid)
        if rec is None:
            print(f"missing {edid}")
            return 1
        remap[old] = rec.form_id
        remap[0xFE000000 | (old & 0xFFFFFF)] = rec.form_id
        print(f"  {old:08X} -> {rec.form_id:08X} {edid}")

    n = 0
    for rec in doc.iter_records():
        for sub in rec.subs:
            data = bytearray(sub.data)
            changed = False
            for old, new in remap.items():
                needle = struct.pack("<I", old)
                repl = struct.pack("<I", new)
                if needle == repl:
                    continue
                count = data.count(needle)
                if count:
                    data = data.replace(needle, repl)
                    n += count
                    changed = True
            if changed:
                sub.data = bytes(data)
        if rec._subs is not None:
            rec.sync()

    print(f"replaced {n} FormID occurrence(s)")
    dest = doc.save()
    print(f"saved {dest}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
