"""Make the Arcane Conduit fire one projectile per trigger pull, not a shotgun volley.

Arc_Weap_Conduit is a clone of the Big Bang, used for its wide bore, and it kept
the Big Bang's projectile count: WAM2 byte 20 is 8 (Shotty 8, Coachman 5, every
rifle and pistol 1). The Conduit is a spell focus: a pull casts the docked
spell, and the weapon's own shot is at most that spell's single bolt
(LiveProjectile.cpp GunShotRole). Eight pellets made every spell look like the
same shotgun blast (user, 2026-12-05).

Only that one byte changes; every other byte of the plugin stays.

    python repair_conduit_shot.py --plan
    python repair_conduit_shot.py --stage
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
from sfplugin import validate_plugin  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
WEAPON = "Arc_Weap_Conduit"
HEADER = 24
COMPRESSED = 0x00040000
COUNT_AT = 20                      # WAM2: ammo, capacity, ammo list, projectile, shell casing, then the count


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true", help="show what would change; write nothing")
    ap.add_argument("--stage", action="store_true", help="write the patched plugin to Build/Data")
    ap.add_argument("--count", type=int, default=1, help="projectiles per pull (default 1)")
    ap.add_argument("--source", type=Path, help=f"plugin to patch (default: the installed {PLUGIN})")
    args = ap.parse_args()
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")
    if not 1 <= args.count <= 255:
        ap.error("--count must be 1..255")

    src = args.source or sfpaths.DATA / PLUGIN
    buf = bytearray(src.read_bytes())
    entry = next((e for e in load_index(src) if e.sig == "WEAP" and e.edid == WEAPON), None)
    if entry is None:
        raise SystemExit(f"{src.name}: no {WEAPON}")
    size, flags = struct.unpack_from("<II", buf, entry.offset + 4)
    if flags & COMPRESSED:
        raise SystemExit(f"{WEAPON} is a compressed record; this tool patches plain records only")
    off, end, where = entry.offset + HEADER, entry.offset + HEADER + size, -1
    while off < end:
        tag, ln = bytes(buf[off:off + 4]), struct.unpack_from("<H", buf, off + 4)[0]
        if tag == b"WAM2":
            if ln <= COUNT_AT:
                raise SystemExit(f"WAM2 is {ln} bytes; expected more than {COUNT_AT}")
            where = off + 6 + COUNT_AT
            break
        off += 6 + ln
    if where < 0:
        raise SystemExit(f"{WEAPON} has no WAM2")

    have = buf[where]
    print(f"{src.name}: {WEAPON} fires {have} projectile(s) per pull" + ("" if have == args.count else f" -> {args.count}"))
    if have == args.count:
        print("nothing to do")
        return 0
    if args.stage:
        buf[where] = args.count
        dest = sfpaths.STAGE / PLUGIN
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(buf)
        errors = [e for e in validate_plugin(dest) if not e.startswith("[walked")]   # the last line is a summary
        if errors:
            dest.unlink()
            raise SystemExit("patched plugin does not validate:\n  " + "\n  ".join(errors))
        print(f"staged {dest} (same size as the source)\n"
              f"install: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
