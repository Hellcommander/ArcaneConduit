"""Put the attach-point keyword back on the Conduit's part mods (Arc_OMOD_*).

Found 2026-12-05 by the spell-system test: in the installed ArcaneConduit.esm
every OMOD's attach point is 00000000. The September build
(ArcaneConduit.esm.pre-living-hazd, a medium master) had them; they were lost
when the plugin became a small master and its records were renumbered. With no
attach point no part can seat, the receiver included, so the Arcane Conduit is
a pile of loose pieces, the player holds fists, and the plugin never sees a
trigger pull.

The keyword is found by EditorID: the old record's attach point -> that
keyword's EditorID -> its ID in the installed plugin. A part the old plugin
does not have gets its slot from its name (Arc_OMOD_<Kind>...). Only the four
bytes of the attach point change; every other byte of the plugin stays.

    python repair_omod_attach.py --plan
    python repair_omod_attach.py --stage
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(ROOT), str(HERE)]
import sfpaths  # noqa: E402
from index import load_index  # noqa: E402
from sfplugin import iter_records, validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
OLD = "ArcaneConduit.esm.pre-living-hazd"
HEADER = 24
COMPRESSED = 0x00040000
MARK = b"InstanceData\0"          # ...TESObjectWEAP_InstanceData, then 2 bytes, then the attach point
KIND_SLOT = {"Receiver": "Spine", "Spine": "Spine", "Barrel": "Barrel", "Grip": "Grip", "Mag": "Mag",
             "Weave": "Weave", "Cell": "Cell", "Rods": "Rods", "Focus": "Focus"}


def ap_offset(data: bytes) -> int:
    i = data.find(MARK)
    return -1 if i < 0 else i + len(MARK) + 2


def old_slots(path: Path) -> dict[str, str]:
    """OMOD EditorID -> EditorID of its attach-point keyword, from the September plugin."""
    if not path.is_file():
        return {}
    kw = {r.form_id: r.editor_id for r in iter_records(path, {b"KYWD"})}
    out = {}
    for r in iter_records(path, {b"OMOD"}):
        data = r.sub(b"DATA") or b""
        off = ap_offset(data)
        if off >= 0:
            name = kw.get(struct.unpack_from("<I", data, off)[0])
            if name:
                out[r.editor_id] = name
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="show what would change; write nothing")
    ap.add_argument("--stage", action="store_true", help="write the patched plugin to Build/Data")
    ap.add_argument("--source", type=Path, help=f"plugin to patch (default: the installed {PLUGIN})")
    args = ap.parse_args()
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    src = args.source or sfpaths.DATA / PLUGIN
    buf = bytearray(src.read_bytes())
    entries = load_index(src)
    kw_id = {e.edid: e.form_id for e in entries if e.sig == "KYWD"}
    before = old_slots(sfpaths.DATA / OLD)

    fixed, fine, skipped = [], 0, []
    for e in entries:
        if e.sig != "OMOD":
            continue
        size, flags = struct.unpack_from("<II", buf, e.offset + 4)
        if flags & COMPRESSED:
            skipped.append(f"{e.edid}: compressed record")
            continue
        off, end, where = e.offset + HEADER, e.offset + HEADER + size, -1
        while off < end:                       # walk the subrecords to DATA
            tag, ln = bytes(buf[off:off + 4]), struct.unpack_from("<H", buf, off + 4)[0]
            if tag == b"DATA":
                rel = ap_offset(bytes(buf[off + 6:off + 6 + ln]))
                where = off + 6 + rel if rel >= 0 else -1
                break
            off += 6 + ln
        if where < 0:
            skipped.append(f"{e.edid}: no weapon instance data")
            continue
        if struct.unpack_from("<I", buf, where)[0] != 0:
            fine += 1
            continue
        slot = before.get(e.edid)
        how = "September plugin"
        if not slot:
            parts = e.edid.split("_")
            kind = parts[2] if len(parts) > 2 and parts[:2] == ["Arc", "OMOD"] else ""
            slot = f"ap_Arc_Conduit_{KIND_SLOT[kind]}" if kind in KIND_SLOT else None
            how = "name"
        if not slot or slot not in kw_id:
            skipped.append(f"{e.edid}: no attach point known ({slot or 'not a Conduit part name'})")
            continue
        struct.pack_into("<I", buf, where, kw_id[slot])
        fixed.append((e.edid, slot, how))

    by_slot: dict[str, int] = {}
    for _, slot, _ in fixed:
        by_slot[slot] = by_slot.get(slot, 0) + 1
    print(f"{src.name}: {len(fixed)} part mod(s) get their attach point back, {fine} already had one")
    for slot, n in sorted(by_slot.items()):
        print(f"  {slot:26} {n:3}  (0x{kw_id[slot]:08X})")
    named = [f for f in fixed if f[2] == "name"]
    if named:
        print(f"  slot taken from the part's name for {len(named)}: " + ", ".join(f[0] for f in named[:12]))
    for s in skipped:
        print("  SKIPPED", s)

    if args.stage:
        if not fixed:
            print("nothing to do")
            return 0
        dest = sfpaths.STAGE / PLUGIN
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(buf)
        errors = [e for e in validate_plugin(dest) if not e.startswith("[walked")]   # the last line is a summary
        if errors:
            dest.unlink()
            raise SystemExit("patched plugin does not validate:\n  " + "\n  ".join(errors))
        print(f"staged {dest} ({len(buf)} bytes, same size as the source)\n"
              f"install: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0 if not skipped else 1


if __name__ == "__main__":
    raise SystemExit(main())
