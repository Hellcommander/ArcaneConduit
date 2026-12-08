"""Tidy the workbench descriptions of the Conduit parts (Arc_OMOD_*).

Seen in the weapon workbench 2026-12-06: each description runs the part's
upside and its "Cost: ..." together on one line, up to 197 characters, so the
text spills out of the description box. Some also use arrows and a times sign
(the game font may not have them).

This puts "Cost:" on its own line and swaps those characters for plain text:
"<->" pairs become "/", "->" becomes "to", the times sign becomes "x". The
DESC subrecords are patched in place; every other byte of the plugin stays.

    python conduit_descs.py --plan
    python conduit_descs.py --stage
"""
from __future__ import annotations

import argparse
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(ROOT), str(HERE)]
import sfpaths  # noqa: E402
import patch_record as pr  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
PREFIX = "Arc_OMOD_"
SWAPS = (("↔", "/"), ("→", " to "), ("×", "x"))


def edid_of(body: bytes) -> str:
    for tag, s, e in pr._subs(body):
        if tag == b"EDID":
            return body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
    return ""


def tidy(text: str) -> str:
    for old, new in SWAPS:
        text = text.replace(old, new)
    text = re.sub(r"\s*\bCost:\s*", "\nCost: ", text, count=1)
    text = re.sub(r"[ \t]{2,}", " ", text)
    return text.strip()


def patch(body: bytes) -> tuple[bytes, list[str]]:
    notes: list[str] = []
    out = bytearray()
    for tag, s, e in pr._subs(body):
        data = bytes(body[s + 6:e])
        if tag == b"DESC":
            old = data.rstrip(b"\0").decode("utf-8")
            new = tidy(old)
            if new != old:
                data = new.encode("utf-8") + b"\0"
                notes.append(new.replace("\n", " | "))
        out += tag + struct.pack("<H", len(data)) + data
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
        if sig == b"OMOD" and edid_of(body).startswith(PREFIX):
            return patch(body)
        return None

    out, changed = pr.rewrite(buf, edit)
    print(f"source {src}")
    for edid, notes in changed[:6]:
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
