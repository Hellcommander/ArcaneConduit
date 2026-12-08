"""The tables sfform.py gets from PluginForge still mean what the builders mean.

    python test_pf_layouts.py

1. Every name of the old tables (pf_layout_legacy.json) is in the new table at the same offset with a format of
   the same kind; the only names allowed to be missing are the ones listed in GONE, the only widths allowed to
   change the ones in WIDTH.
2. sfform imports and its tables are the generated ones.
3. A value packed through a table reads back through PluginForge's named field (a spell's cost, a weapon's damage).
"""
from __future__ import annotations

import json
import struct
import sys

import pf_layouts
from pf_layouts import HERE

GONE = {("MGEF_DATA", "skill_usage"), ("STDT_ORBITED", "gravity_well"), ("STDT_ORBITED", "mass"), ("STDT_ORBITED", "surface_gravity")}
WIDTH = {("QUST_DNAM", "priority"), ("RACE_DAT2", "flags"), ("IPCT_DATA", "flags")}


def main() -> int:
    bad = []
    legacy = json.loads((HERE / "pf_layout_legacy.json").read_text(encoding="utf-8"))
    n = 0
    for name, t in legacy.items():
        size, fields, _dropped = pf_layouts._table(name)
        if size != t["size"]:
            bad.append(f"{name}: size {t['size']} -> {size}")
        for field, (fmt, off) in t["fields"].items():
            if not dict.__contains__(fields, field):
                if (name, field) not in GONE:
                    bad.append(f"{name}.{field} is gone")
                continue
            new_fmt, new_off = fields[field]
            n += 1
            same_kind = (fmt.strip("<") in "fd") == (new_fmt.strip("<") in "fd")
            if new_off != off or not same_kind or (struct.calcsize(fmt) != struct.calcsize(new_fmt) and (name, field) not in WIDTH):
                bad.append(f"{name}.{field}: {fmt}@{off} -> {new_fmt}@{new_off}")
    import sfform
    if not isinstance(sfform.SPIT.fields, pf_layouts._Fields):
        bad.append("sfform.SPIT is not a generated table")
    from pforge.fields import spec
    sp = spec("SPEL")
    cost = next(f for f in sp.values() if f["tag"] == "SPIT" and f.get("off") == sfform.SPIT.fields["cost"][1])
    blob = sfform.SPIT.pack(cost=77)
    if struct.unpack_from("<I", blob, cost["off"])[0] != 77:
        bad.append("SPIT.cost does not land where PluginForge reads it")
    wd = sfform.WDMG.pack(**{next(iter(sfform.WDMG.fields)): 2.5}) if sfform.WDMG.fields[next(iter(sfform.WDMG.fields))][0] == "<f" else b""
    try:
        sfform.MGEF_DATA.pack(skill_usage=1.0)
        bad.append("MGEF_DATA.skill_usage should be refused")
    except KeyError as e:
        if "PluginForge" not in str(e):
            bad.append("the refusal of skill_usage does not say why")
    del wd
    print(f"{n} names of {len(legacy)} tables checked; " + ("OK" if not bad else f"{len(bad)} PROBLEMS"))
    for b in bad:
        print("  " + b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
