"""Find a minimal script-only QUST to clone as the controller's host.

We want the smallest possible start-game-enabled quest: a VMAD script holder
with no aliases, no stages and no objectives, so cloning it cannot drag in
dangling references to the base game's quest graph.

QUST DNAM layout (Starfield, 24 bytes) starts with:
    uint16 flags
    uint8  priority
    uint8  formVersion/unused
    uint32 questType ...
Flags of interest:
    0x0001 Start Game Enabled
    0x0100 Run Once
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

MASTER = (sfpaths.DATA / r"Starfield.esm")

QUST_START_GAME_ENABLED = 0x0001

# Subrecords that mean the quest owns machinery we do not want to inherit.
HEAVY = {b"ALST", b"ALLS", b"ALID", b"QSTA", b"QOBJ", b"INDX", b"SCHR", b"QSDT",
         b"NEXT", b"ANAM", b"CTDA"}


def main() -> int:
    entries = load_index(MASTER)
    qusts = [e for e in entries if e.sig == "QUST"]
    print(f"{len(qusts):,} QUST records; scanning smallest 400 for a clean host\n")

    qusts.sort(key=lambda e: e.size)
    shown = 0
    for e in qusts[:400]:
        rec = read_record(MASTER, e)
        tags = [s.tag for s in rec.subs]
        if b"VMAD" not in tags:
            continue
        heavy = sorted({t.decode("latin1") for t in tags if t in HEAVY})
        dnam = rec.sub(b"DNAM")
        if not dnam:
            continue
        flags = struct.unpack_from("<H", dnam, 0)[0]
        sge = bool(flags & QUST_START_GAME_ENABLED)
        vmad = rec.sub(b"VMAD")
        nscripts = struct.unpack_from("<h", vmad, 4)[0]
        print(f"{rec.form_id:08X}  {e.size:5d}B  flags=0x{flags:04X} "
              f"startGameEnabled={sge}  scripts={nscripts}  {rec.editor_id}")
        print(f"    subs: {b' '.join(tags).decode('latin1')}")
        print(f"    DNAM: {dnam.hex(' ')}  ({len(dnam)} bytes)")
        if heavy:
            print(f"    heavy machinery: {', '.join(heavy)}")
        shown += 1
        if shown >= 8:
            break
    if not shown:
        print("no clean script-only QUST found in the smallest 400")
    return 0


if __name__ == "__main__":
    sys.exit(main())
