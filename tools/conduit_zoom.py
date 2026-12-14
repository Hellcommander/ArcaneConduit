"""Give the Arcane Conduit its own aim data (ZOOM record), patched into ArcaneConduit.esm in place.

User, 2026-12-12: "can we have our own unique aim data for this". Until now the Conduit's iron
sights (Arc_OMOD_Sights_Iron, a clone of mod_Bigbang_Optics_IronSights, conduit_sight.py) used the
vanilla zoom record ZM_BigBang_IronSights, so the sight line had to stay where the Big Bang's is and
the new body (conduit_body.py) was squeezed under it. With our own record the offsets can follow the
new gun.

What it does (stages Build/Data/ArcaneConduit.esm; the CK plugin is never regenerated):
  * ZM_Arc_Conduit_IronSights (FE000748, claimed on the agent hub): a copy of
    ZM_BigBang_IronSights with its ZNAM values from TUNE below;
  * Arc_OMOD_Sights_Iron: its zoom-data property (ZDTA) points at the new record instead.

ZNAM layout, read from the two vanilla Big Bang records (35 bytes; meaning of the fields is a
best reading of their values, NOT confirmed in game):
    0  u32  0            (overlay?)
    4  u32  0
    8  f32  offset a     irons -0.100, reflex 0.000
   12  f32  offset b     irons  0.075, reflex 0.0425   <- looks like the height of the eye
   16  f32  offset c     0
   20  u8   0
   21  f32  zoom         irons -10, reflex -20
   25  u8 1, f32 0.1     (ease in?)
   30  u8 1, f32 0.1     (ease out?)
TUNE starts as the Big Bang's values with b raised by the Conduit's sight rise (2026-12-12).

    python conduit_zoom.py --plan
    python conduit_zoom.py --stage [--b 0.095]      # set a field for a tuning run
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
from sfplugin import iter_records  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
VANILLA_ZOOM = 0x0016ADB8          # ZM_BigBang_IronSights
NEW_ID = 0xFE000748                # claimed on the agent hub (claude-conduit-concept)
NEW_EDID = "ZM_Arc_Conduit_IronSights"
SIGHT_OMOD = "Arc_OMOD_Sights_Iron"
# b: the Big Bang's 0.075 plus the Conduit's 0.025 sight rise (conduit_body.SIGHT_RISE) - a first guess,
# on the reading that b is the eye height; to be tuned in game.
# 12-14: the Conduit now uses AnimGripHeavy (conduit_weapon.py grip). The heavy-grip weapons' records are
# ZM_Microgun (0, 0, 0, zoom 0) and ZM_MagStorm (0, -0.024, 0, zoom 0); the Big Bang-derived guess above
# (a -0.1, b 0.1, zoom -10) put the aiming eye down at the bore. Start from the Microgun's values.
TUNE = {"a": 0.0, "b": 0.0, "c": 0.0, "zoom": 0.0}
FIELDS = {"a": 8, "b": 12, "c": 16, "zoom": 21}


def zs(text: str) -> bytes:
    return text.encode("latin1") + b"\0"


def sub(tag: bytes, data: bytes) -> bytes:
    return tag + struct.pack("<H", len(data)) + data


def vanilla_zoom() -> bytes:
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"ZOOM"}):
        if r.form_id == VANILLA_ZOOM:
            return bytes(r.sub(b"ZNAM"))
    raise SystemExit(f"{VANILLA_ZOOM:08X} not in Starfield.esm")


def zoom_record(head16: bytes, tune: dict) -> bytes:
    znam = bytearray(vanilla_zoom())
    for k, v in tune.items():
        struct.pack_into("<f", znam, FIELDS[k], v)
    body = sub(b"EDID", zs(NEW_EDID)) + sub(b"ZNAM", bytes(znam))
    h = bytearray(head16)
    struct.pack_into("<I", h, 0, 0)          # flags: none
    struct.pack_into("<I", h, 4, NEW_ID)
    return b"ZOOM" + struct.pack("<I", len(body)) + bytes(h) + body


def top_groups(buf: bytes):
    o = 24 + struct.unpack_from("<I", buf, 4)[0]
    while o < len(buf):
        size = struct.unpack_from("<I", buf, o + 4)[0]
        yield o, size, buf[o + 8:o + 12]
        o += size


def patch(buf: bytes, tune: dict) -> tuple[bytes, list[str]]:
    notes = []
    groups = list(top_groups(buf))
    # 1. The sight part: point its zoom-data property at our record (same size, in place).
    out = bytearray(buf)
    i = buf.find(zs(SIGHT_OMOD))
    if i < 0:
        raise SystemExit(f"{SIGHT_OMOD} not in the plugin")
    rec = buf.rindex(b"OMOD", 0, i)
    size, flags = struct.unpack_from("<II", buf, rec + 4)
    if flags & 0x40000:
        raise SystemExit(f"{SIGHT_OMOD} is compressed")
    body = buf[rec + 24:rec + 24 + size]
    head16 = buf[rec + 8:rec + 24]
    for old, new in ((VANILLA_ZOOM, NEW_ID),):
        at = body.find(b"ZDTA" + struct.pack("<I", old))
        if at >= 0:
            struct.pack_into("<I", out, rec + 24 + at + 4, new)
            notes.append(f"{SIGHT_OMOD}: zoom data {old:08X} -> {new:08X}")
        elif body.find(b"ZDTA" + struct.pack("<I", NEW_ID)) >= 0:
            notes.append(f"{SIGHT_OMOD}: already uses {NEW_ID:08X}")
        else:
            raise SystemExit(f"{SIGHT_OMOD}: no ZDTA property naming {old:08X}")
    buf = bytes(out)
    # 2. The record: replace ours if a ZOOM group already holds it, else append a new ZOOM group.
    new_rec = zoom_record(head16, tune)
    zoom = next(((o, s) for o, s, lab in groups if lab == b"ZOOM"), None)
    if zoom is None:
        tmpl = next(o for o, s, lab in groups if lab == b"OMOD")
        grup = b"GRUP" + struct.pack("<I", 24 + len(new_rec)) + b"ZOOM" + buf[tmpl + 12:tmpl + 24]
        buf = buf + grup + new_rec
        notes.append(f"new ZOOM group with {NEW_EDID} ({NEW_ID:08X}) {fmt(tune)}")
    else:
        o, s = zoom
        inner = buf[o + 24:o + s]
        j = inner.find(zs(NEW_EDID))
        if j >= 0:
            r0 = inner.rindex(b"ZOOM", 0, j)
            r1 = r0 + 24 + struct.unpack_from("<I", inner, r0 + 4)[0]
            inner = inner[:r0] + new_rec + inner[r1:]
            notes.append(f"{NEW_EDID} updated {fmt(tune)}")
        else:
            inner = inner + new_rec
            notes.append(f"{NEW_EDID} added {fmt(tune)}")
        buf = buf[:o] + b"GRUP" + struct.pack("<I", 24 + len(inner)) + buf[o + 8:o + 24] + inner + buf[o + s:]
    return buf, notes


def fmt(t: dict) -> str:
    return "(" + ", ".join(f"{k}={v:g}" for k, v in t.items()) + ")"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    for k in FIELDS:
        ap.add_argument(f"--{k}", type=float, default=None, help=f"ZNAM field {k} (default {TUNE[k]})")
    a = ap.parse_args()
    if not (a.plan or a.stage):
        ap.error("pick --plan or --stage")
    tune = {k: (getattr(a, k) if getattr(a, k) is not None else v) for k, v in TUNE.items()}
    staged, installed = sfpaths.STAGE / PLUGIN, sfpaths.DATA / PLUGIN
    src = staged if staged.is_file() and staged.read_bytes() != installed.read_bytes() else installed
    buf = src.read_bytes()
    out, notes = patch(buf, tune)
    print(f"source {src}")
    for n in notes:
        print("  " + n)
    print(f"{len(out) - len(buf):+d} bytes")
    if a.stage:
        staged.parent.mkdir(parents=True, exist_ok=True)
        staged.write_bytes(out)
        from pforge_gate import finish
        finish(staged)
        print(f"staged {staged}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
