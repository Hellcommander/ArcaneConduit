"""Give Arc_Weap_Conduit one build template: the Conduit kit.

Found 2026-12-06 in the weapon workbench: the WEAP still carried the ten
object templates (OBTE/OBTS) of the vanilla Big Bang shotgun it was cloned
from. Template 1 holds the Conduit kit (frame, grip, mag, cell, weave,
barrel); templates 2-10 hold only Big Bang quality-tier mods, which roll
vanilla barrels, sights and stocks ("Smuggler's Advanced Arcane Conduit",
Extended Barrel, Reflex Sight, Ergonomic Stock) and none of the Conduit's
parts. With no frame, the Conduit parts that were there had nothing to seat
on and floated: the "floating box". AddItem / loot picks a template at
random, so most Conduits came out that way.

This keeps template 1 only and drops three vanilla entries from it:
mod_BigBang_Quality_TiersAny (rolls a tier with vanilla parts),
mod_Bigbang_Laser_None and mod_Bigbang_Optics_IronSights (vanilla slots the
Conduit has no sockets for). The record is patched in place; every other byte
of the plugin stays.

    python conduit_one_template.py --plan
    python conduit_one_template.py --stage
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
import patch_record as pr  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
WEAPON = "Arc_Weap_Conduit"
DROP = {
    0x00131D4C: "mod_BigBang_Quality_TiersAny",
    0x00044588: "mod_Bigbang_Laser_None",
    0x00044586: "mod_Bigbang_Optics_IronSights",
}
HEAD = 18   # OBTS header before the 7-byte include entries
ENTRY = 7


def edid_of(body: bytes) -> str:
    for tag, s, e in pr._subs(body):
        if tag == b"EDID":
            return body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
    return ""


def patch(body: bytes) -> tuple[bytes, list[str]]:
    notes: list[str] = []
    subs = pr._subs(body)
    out = bytearray()
    in_templates = False
    kept_first = False
    dropped_templates = 0
    for tag, s, e in subs:
        data = bytes(body[s + 6:e])
        if tag == b"OBTE":
            count = struct.unpack_from("<I", data, 0)[0]
            if count != 1:
                notes.append(f"OBTE templates {count} -> 1")
            data = struct.pack("<I", 1)
            in_templates = True
        elif tag == b"STOP":
            in_templates = False
        elif in_templates and tag in (b"OBTF", b"OBTS"):
            if tag == b"OBTS" and not kept_first:
                kept_first = True
                n = struct.unpack_from("<I", data, 0)[0]
                if n * ENTRY != len(data) - HEAD:
                    raise SystemExit(f"template 1 is not laid out as expected ({len(data)} bytes, {n} entries)")
                entries = [data[HEAD + ENTRY * i:HEAD + ENTRY * (i + 1)] for i in range(n)]
                keep = [en for en in entries if struct.unpack_from("<I", en, 0)[0] not in DROP]
                for en in entries:
                    fid = struct.unpack_from("<I", en, 0)[0]
                    if fid in DROP:
                        notes.append(f"template 1: drop {DROP[fid]} ({fid:08X})")
                data = struct.pack("<I", len(keep)) + data[4:HEAD] + b"".join(keep)
            elif tag == b"OBTF" and not kept_first:
                pass  # the first template's flag marker stays
            else:
                if tag == b"OBTS":
                    dropped_templates += 1
                continue
        out += tag + struct.pack("<H", len(data)) + data
    if dropped_templates:
        notes.append(f"dropped {dropped_templates} vanilla Big Bang template(s)")
    return bytes(out), notes


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    args = ap.parse_args()
    if not (args.plan or args.stage):
        raise SystemExit("pick --plan or --stage")
    staged, installed = sfpaths.STAGE / PLUGIN, sfpaths.DATA / PLUGIN
    src = staged if staged.is_file() and staged.read_bytes() != installed.read_bytes() else installed
    buf = src.read_bytes()

    def edit(sig: bytes, fid: int, body: bytes):
        if sig == b"WEAP" and edid_of(body) == WEAPON:
            return patch(body)
        return None

    out, changed = pr.rewrite(buf, edit)
    print(f"source {src}")
    for edid, notes in changed:
        for n in notes:
            print(f"  {edid}: {n}")
    print(f"{len(changed)} record(s) change; {len(out) - len(buf):+d} bytes")
    if args.stage and changed:
        staged.parent.mkdir(parents=True, exist_ok=True)
        staged.write_bytes(out)
        from pforge_gate import finish
        finish(staged)
        print(f"staged {staged}\ninstall: python Tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
