"""Offline test for map_commit.py on a copy of the real ArcaneConduit.esm.

    python ArcaneConduit/tools/test_map_commit.py

Nothing under Data or Build/Data is touched: the plugin is copied into a
temporary Data folder and staged into a temporary stage folder.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import json
import math
import shutil
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_commit as mc  # noqa: E402
from plugin_doc import PluginDocument  # noqa: E402
from sfplugin import FLAG_DISABLED  # noqa: E402

SLOT = 0x123  # any small-master load slot: only the low 12 bits matter


def rt(obj: int) -> str:
    return f"0x{0xFE000000 | (SLOT << 12) | (obj & 0xFFF):08X}"


def raw_records(path: Path) -> dict:
    b = path.read_bytes()
    out = {}

    def walk(pos, end):
        while pos < end:
            size = struct.unpack_from("<I", b, pos + 4)[0]
            if b[pos:pos + 4] == b"GRUP":
                walk(pos + 24, pos + size)
                pos += size
            else:
                out[(b[pos:pos + 4], struct.unpack_from("<I", b, pos + 12)[0])] = b[pos:pos + 24 + size]
                pos += 24 + size
    walk(0, len(b))
    return out


def main() -> int:
    fails = []

    def check(cond, what):
        print(("ok    " if cond else "FAIL  ") + what)
        if not cond:
            fails.append(what)

    src = sfpaths.DATA / "ArcaneConduit.esm"
    with tempfile.TemporaryDirectory() as tmp:
        data, stage = Path(tmp) / "Data", Path(tmp) / "Stage"
        data.mkdir()
        shutil.copy2(src, data / src.name)

        idx = mc.PluginIndex.build(src.name, PluginDocument.load(data / src.name))
        check(len(idx.cells) > 100 and len(idx.refs) > 500, f"indexed {len(idx.cells)} cells, {len(idx.refs)} refs")

        # A static REFR whose base is in Starfield.esm, in an interior or exterior cell.
        obj, (rec, cell_obj) = next(
            (o, v) for o, v in idx.refs.items()
            if v[0].signature == b"REFR" and v[0].sub(b"NAME") and struct.unpack_from("<I", v[0].sub(b"NAME"), 0)[0] >> 24 == 0
        )
        base = struct.unpack_from("<I", rec.sub(b"NAME"), 0)[0]
        cell_edid = idx.cells[cell_obj].record.editor_id if cell_obj in idx.cells else "?"
        print(f"      test ref {rec.form_id:#010x} base {base:#010x} in cell {cell_edid}")

        edit = {"op": "edit", "form": rt(obj), "cell_form": rt(cell_obj), "base": f"0x{base:08X}",
                "pos": [1.5, -2.25, 3.0], "angle": [0.0, 0.0, 90.0], "scale": 1.25}
        hide_obj, (hide_rec, hide_cell) = next(
            (o, v) for o, v in idx.refs.items() if o != obj and v[0].signature == b"REFR" and not v[0].flags & FLAG_DISABLED)
        hide = {"op": "hide", "form": rt(hide_obj), "cell_form": rt(hide_cell)}
        add = {"op": "add", "cell_form": rt(cell_obj), "base": f"0x{base:08X}", "base_edid": "",
               "pos": [4.0, 5.0, 0.0], "angle": [0.0, 0.0, 45.0], "scale": 1.0, "edid": "ModBotEd_test_crate1"}
        created = {"op": "edit", "form": "0xFF001234", "cell_form": rt(cell_obj), "base": f"0x{base:08X}",
                   "pos": [0, 0, 0], "angle": [0, 0, 0]}
        wrongbase = dict(edit, base="0x00ABCDEF", pos=[9, 9, 9])

        res = mc.commit([edit, hide, add, created, wrongbase], data=data, stage=stage, source="test")
        print(mc.report(res))
        out = stage / src.name
        check(out.is_file() and not res.errors, "patched plugin staged without validation errors")
        check(len(res.applied) == 3, "edit, hide and add applied")
        reasons = [why for _, why in res.skipped]
        check(any("created at run time" in w for w in reasons), "a run-time-created object is refused")
        check(any("base mismatch" in w for w in reasons), "a base-form mismatch is refused")

        new = PluginDocument.load(out)
        nidx = mc.PluginIndex.build(src.name, new)
        r2 = nidx.refs[obj][0]
        x, y, z, rx, ry, rz = struct.unpack("<6f", r2.sub(b"DATA"))
        check(abs(x - 1.5) < 1e-5 and abs(y + 2.25) < 1e-5 and abs(rz - math.radians(90)) < 1e-5, "DATA holds the new position and yaw (radians)")
        check(abs(struct.unpack("<f", r2.sub(b"XSCL"))[0] - 1.25) < 1e-6, "XSCL holds the new scale")
        check(nidx.refs[hide_obj][0].flags & FLAG_DISABLED, "hidden ref is initially disabled")
        added = nidx.by_edid.get("ModBotEd_test_crate1")
        check(added is not None and nidx.refs.get(nidx.obj(added.form_id), (None, -1))[1] == cell_obj, "new REFR sits in the right cell")

        before, after = raw_records(data / src.name), raw_records(out)
        changed = {k for k in before if before[k] != after.get(k)}
        expect = {(b"REFR", rec.form_id), (b"REFR", hide_rec.form_id)}
        check(changed - {(b"TES4", 0)} == expect, f"only the edited records changed ({len(changed)} incl. TES4 header)")
        check(len(after) == len(before) + 1, "exactly one record added")

        man = json.loads((stage / (src.name + mc.MANIFEST_SUFFIX)).read_text())
        check(man["base_sha256"] == mc.sha256(data / src.name) and len(man["changes"]) == 3, "manifest records base hash and changes")

        # Second commit: earlier staged changes replay on Data; the add is not duplicated.
        res2 = mc.commit([dict(edit, pos=[2.0, 2.0, 2.0])], data=data, stage=stage)
        n2 = mc.PluginIndex.build(src.name, PluginDocument.load(out))
        check(not res2.errors and sum(1 for e in n2.by_edid if e == "ModBotEd_test_crate1") == 1
              and len(raw_records(out)) == len(before) + 1, "re-commit replays the journal without duplicating the add")
        check(abs(struct.unpack("<6f", n2.refs[obj][0].sub(b"DATA"))[0] - 2.0) < 1e-5, "re-commit applies the newer move")

        # Dry run stages nothing new.
        mtime = out.stat().st_mtime
        mc.commit([dict(edit, pos=[7.0, 7.0, 7.0])], data=data, stage=stage, dry_run=True)
        check(out.stat().st_mtime == mtime, "dry run leaves the staged file alone")

        # install_build's gate for a patched CK plugin.
        sys.path.insert(0, str(sfpaths.GAME_ROOT / "tools"))
        import install_build as ib
        ok, why = ib.mapedit_patch_ok(out, data / src.name)
        check(ok, f"install gate accepts the patch of the current Data copy ({why})")
        changed_data = data / src.name
        changed_data.write_bytes(changed_data.read_bytes() + b"")  # same bytes: still ok
        check(ib.mapedit_patch_ok(out, changed_data)[0], "install gate: unchanged Data still accepted")
        orig = changed_data.read_bytes()
        changed_data.write_bytes(orig[:-1] + bytes([orig[-1] ^ 1]))
        ok, why = ib.mapedit_patch_ok(out, changed_data)
        check(not ok and "CK save" in why, "install gate refuses after Data changed (CK save)")
        changed_data.write_bytes(orig)
        out.write_bytes(out.read_bytes() + b"\0")
        check(not ib.mapedit_patch_ok(out, changed_data)[0], "install gate refuses a staged file edited after commit")

    check(sfpaths.DATA.joinpath("ArcaneConduit.esm").read_bytes() == src.read_bytes(), "real Data copy untouched")
    print(f"\n{'PASS' if not fails else 'FAIL'}: {len(fails)} failure(s)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
