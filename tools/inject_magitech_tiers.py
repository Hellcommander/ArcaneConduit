"""Inject Magi-Tech launcher Mk II / Mk III / Flamelord into the live CK plugin.

Does not --rebuild. Clones the CK-saved Alchemical Launcher, shells, and COBJ.
New EditorIDs only; Mk I and the shared shell PROJ/EXPL stay.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, inject_factory_records, resolve_plugin  # noqa: E402
from sfplugin import validate_plugin  # noqa: E402
from sfform import (  # noqa: E402
    AMMO_DATA,
    AMMO_DNAM,
    WDMG,
    WFIR,
    WGEN,
    WRLO,
    from_record,
    patch,
    weapon_from_record,
)

# Magi-Tech chemicalgrenadelauncher*.item vs Mk I (fireTime 1.2, reload 2.0, price 2500).
_MK1_FIRE = 1.2
_MK1_RELOAD = 2.0
_MK1_PRICE = 2500.0


def _bump_fvpa(raw: bytes, add: int) -> bytes:
    out = bytearray()
    for i in range(0, len(raw), 12):
        fid, qty, extra = struct.unpack_from("<III", raw, i)
        out += struct.pack("<III", fid, qty + add, extra)
    return bytes(out)


def main() -> int:
    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()
    print(f"EDIDs {len(live)} next_obj {doc.next_object_id():#x}", flush=True)

    needed = (
        "Arc_Weap_MagitechLauncher",
        "Arc_Ammo_MagitechShell",
        "co_Arc_Weap_MagitechLauncher",
        "Arc_Proj_MagitechShell",
    )
    missing_src = [e for e in needed if e not in live]
    if missing_src:
        print(f"missing source {missing_src}", flush=True)
        return 1

    weap_src = live["Arc_Weap_MagitechLauncher"]
    ammo_src = live["Arc_Ammo_MagitechShell"]
    cobj_src = live["co_Arc_Weap_MagitechLauncher"]
    proj_id = live["Arc_Proj_MagitechShell"].form_id

    atk = WFIR.unpack(weap_src.sub(b"WFIR") or b"")["attack_seconds"]
    rld = WRLO.unpack(weap_src.sub(b"WRLO") or b"")["reload_seconds"]
    dmg = WDMG.unpack(weap_src.sub(b"WDMG") or b"")["damage"]
    val = WGEN.unpack(weap_src.sub(b"WGEN") or b"")["value"]
    ammo_val = AMMO_DATA.unpack(ammo_src.sub(b"DATA") or b"")["value"]
    fvpa = cobj_src.sub(b"FVPA") or b""

    n = [0x01018000]
    recs: list = []

    def next_id() -> int:
        n[0] += 1
        return n[0]

    def add(r):
        recs.append(r)
        return r

    def make_ammo(*, edid: str, full: str, desc: str, value: int):
        rec = from_record(ammo_src, edid=edid, form_id=next_id(), full=full, desc=desc)
        patch(rec, "DATA", AMMO_DATA, value=value)
        patch(rec, "DNAM", AMMO_DNAM, projectile=proj_id)
        return add(rec)

    def make_weap(
        *,
        edid: str,
        full: str,
        desc: str,
        ammo_id: int,
        fire_time: float,
        reload_time: float,
        price: int,
        dmg_mul: float,
        capacity: int,
        range_min: float,
        range_max: float,
        weight: float,
    ):
        return add(
            weapon_from_record(
                weap_src,
                edid=edid,
                form_id=next_id(),
                full=full,
                desc=desc,
                wam2={"ammo": ammo_id, "capacity": capacity, "projectile": proj_id},
                wfir={"attack_seconds": atk * (fire_time / _MK1_FIRE)},
                wrlo={"reload_seconds": rld * (reload_time / _MK1_RELOAD)},
                wdmg={
                    "damage": dmg * dmg_mul,
                    "range_min": range_min,
                    "range_max": range_max,
                },
                wgen={
                    "value": int(round(val * (price / _MK1_PRICE))),
                    "weight": weight,
                },
            )
        )

    def make_cobj(*, edid: str, desc: str, created_id: int, fvpa_add: int):
        rec = from_record(cobj_src, edid=edid, form_id=next_id(), desc=desc)
        rec.set_sub(b"CNAM", struct.pack("<I", created_id))
        if fvpa:
            rec.set_sub(b"FVPA", _bump_fvpa(fvpa, fvpa_add))
        return add(rec)

    ammo2 = make_ammo(
        edid="Arc_Ammo_MagitechShell_Mk2",
        full="Hardened Shell",
        desc=(
            "A hardened grenade shell with reinforced casing that resists heat "
            "and pressure. Same lob as the alchemical launcher; mix is the reagents."
        ),
        value=max(1, ammo_val * 2),
    )
    ammo3 = make_ammo(
        edid="Arc_Ammo_MagitechShell_Mk3",
        full="Arcane Shell",
        desc=(
            "An arcane-infused grenade shell with self-stabilizing wards. "
            "Same lob as the alchemical launcher; mix is the reagents."
        ),
        value=max(1, ammo_val * 4),
    )

    weap2 = make_weap(
        edid="Arc_Weap_MagitechLauncher_Mk2",
        full="Alchemical Launcher Mk II",
        desc=(
            "An enhanced alchemical launcher with ornate filigree and improved "
            "barrel design. Features advanced heat dissipation and mana-infused "
            "components. Mixes reagent shells and lobs them on a fuse."
        ),
        ammo_id=ammo2.form_id,
        fire_time=1.0,
        reload_time=1.5,
        price=5000,
        dmg_mul=1.15,
        capacity=8,
        range_min=9.0,
        range_max=24.0,
        weight=6.8,
    )
    weap3 = make_weap(
        edid="Arc_Weap_MagitechLauncher_Mk3",
        full="Alchemical Launcher Mk III",
        desc=(
            "A legendary alchemical launcher with arcane-infused plating and "
            "glowing runes. Channels pure magical energy to enhance chemical "
            "reactions. Mixes reagent shells and lobs them on a fuse."
        ),
        ammo_id=ammo3.form_id,
        fire_time=0.8,
        reload_time=1.0,
        price=10000,
        dmg_mul=1.35,
        capacity=10,
        range_min=10.0,
        range_max=26.0,
        weight=7.2,
    )
    flame = make_weap(
        edid="Arc_Weap_MagitechFlamelord",
        full="Flamelord's Grenade Gun",
        desc=(
            "Forged from molten iron and blessed by the Flamelord. Channels fire "
            "essence through the same reagent-shell lob as the alchemical launcher. "
            "Faster cycle; mix is still the loaded vials."
        ),
        ammo_id=live["Arc_Ammo_MagitechShell"].form_id,
        fire_time=0.6,
        reload_time=0.8,
        price=15000,
        dmg_mul=1.5,
        capacity=8,
        range_min=11.0,
        range_max=28.0,
        weight=7.5,
    )

    make_cobj(
        edid="co_Arc_Weap_MagitechLauncher_Mk2",
        desc="Alchemical Launcher Mk II",
        created_id=weap2.form_id,
        fvpa_add=1,
    )
    make_cobj(
        edid="co_Arc_Weap_MagitechLauncher_Mk3",
        desc="Alchemical Launcher Mk III",
        created_id=weap3.form_id,
        fvpa_add=2,
    )
    make_cobj(
        edid="co_Arc_Weap_MagitechFlamelord",
        desc="Flamelord's Grenade Gun",
        created_id=flame.form_id,
        fvpa_add=2,
    )

    missing = [r.editor_id for r in recs if r.editor_id and r.editor_id not in live]
    print(f"missing {len(missing)}", flush=True)
    for edid in missing:
        print(f" + {edid}", flush=True)

    print("injecting", flush=True)
    added, refs = inject_factory_records(doc, recs)
    print(f"inject returned added={added} refs={refs}", flush=True)
    dest = doc.save()
    print(f"injected {added} records + {refs} cell refs -> {dest}", flush=True)
    print(f"next_object {doc.next_object_id():#x}", flush=True)

    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"validate FAIL {summary}", flush=True)
        for p in problems[:20]:
            print(f"  - {p}", flush=True)
        return 1
    print(f"validate OK {summary}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
