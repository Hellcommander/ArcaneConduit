"""Trim Arc_Weap_Conduit's workbench slots to the Conduit's own.

Found 2026-12-06 in the weapon workbench: the slot list read Laser / Optic /
Muzzle / Skin / .... The WEAP was cloned from the vanilla Big
Bang and kept its attach-parent slots (APPR) and its mod keyword:

- ap_gun_Laser, ap_gun_Scope, ap_gun_Muzzle: Big Bang slots the Conduit has
  no sockets for. The bench listed them, and offered Big Bang parts for them
  (Double Barrel Muzzle, Laser Sight, ...).
- ap_Legendary_rank_1..4 stay (user, 2026-12-06): the bench shows them as
  locked legendary slots, room for Conduit-only legendary mods later.

This drops those three slots from APPR. ma_BigBang stays: mod_BigBang_ParticleWeapons (in the template)
targets it, and with the three slots gone no Big Bang part has anywhere to
attach. Skin (ap_AVM_Weapon_Skin) and
Stat Upgrade (ap_weapon_gun_StatUpgrade) stay: vanilla systems that work on
any gun, both named. The record is patched in place; every other byte of the
plugin stays.

    python conduit_slots.py --plan
    python conduit_slots.py --stage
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
DROP_SLOTS = {
    0x000191EE: "ap_gun_Laser",
    0x00022499: "ap_gun_Scope",
    0x0002249C: "ap_gun_Muzzle",
}
DROP_KEYWORDS: dict[int, str] = {}  # ma_BigBang stays, see above
DROP_TEMPLATE: dict[int, str] = {}  # Legendary_None stays with its slots
HEAD = 18   # OBTS header before the 7-byte include entries
ENTRY = 7


def edid_of(body: bytes) -> str:
    for tag, s, e in pr._subs(body):
        if tag == b"EDID":
            return body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
    return ""


def _filter_ids(data: bytes, drop: dict[int, str], what: str, notes: list[str]) -> bytes:
    ids = struct.unpack(f"<{len(data) // 4}I", data)
    keep = [x for x in ids if x not in drop]
    for x in ids:
        if x in drop:
            notes.append(f"{what}: drop {drop[x]} ({x:08X})")
    return struct.pack(f"<{len(keep)}I", *keep)


def patch(body: bytes) -> tuple[bytes, list[str]]:
    notes: list[str] = []
    out = bytearray()
    first_obts = True
    kwda_count = None
    for tag, s, e in pr._subs(body):
        data = bytes(body[s + 6:e])
        if tag == b"APPR":
            data = _filter_ids(data, DROP_SLOTS, "slots", notes)
        elif tag == b"KWDA":
            data = _filter_ids(data, DROP_KEYWORDS, "keywords", notes)
            kwda_count = len(data) // 4
        elif tag == b"OBTS" and first_obts:
            first_obts = False
            n = struct.unpack_from("<I", data, 0)[0]
            if n * ENTRY != len(data) - HEAD:
                raise SystemExit(f"template 1 is not laid out as expected ({len(data)} bytes, {n} entries)")
            entries = [data[HEAD + ENTRY * i:HEAD + ENTRY * (i + 1)] for i in range(n)]
            keep = [en for en in entries if struct.unpack_from("<I", en, 0)[0] not in DROP_TEMPLATE]
            for en in entries:
                fid = struct.unpack_from("<I", en, 0)[0]
                if fid in DROP_TEMPLATE:
                    notes.append(f"template 1: drop {DROP_TEMPLATE[fid]} ({fid:08X})")
            data = struct.pack("<I", len(keep)) + data[4:HEAD] + b"".join(keep)
        out += tag + struct.pack("<H", len(data)) + data
    if kwda_count is not None:
        # KSIZ (keyword count) precedes KWDA; fix it to match.
        body2 = bytes(out)
        fixed = bytearray()
        for tag, s, e in pr._subs(body2):
            data = body2[s + 6:e]
            if tag == b"KSIZ":
                data = struct.pack("<I", kwda_count)
            fixed += tag + struct.pack("<H", len(data)) + data
        out = fixed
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
