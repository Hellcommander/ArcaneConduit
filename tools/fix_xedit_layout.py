"""Patch xEdit layout errors in the live CK plugin. Does not --rebuild.

PHZD XLCN, KYWD/SPEL subrecord order, HAZD Effect=MGEF, missing RACE VTCK,
CELL/WRLD last. CK File → Save after this; do not use Sort Records.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, resolve_plugin  # noqa: E402
from sfform import (  # noqa: E402
    CAST_FIRE_FORGET,
    DELIVER_TOUCH,
    HAZD_DNAM,
    RACE_VTYP_FEMALE,
    RACE_VTYP_MALE,
    SPELL_SPELL,
    patch,
    spel,
)
from sfplugin import Sub  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

KYWD_ORDER = (b"EDID", b"CNAM", b"DNAM", b"TNAM", b"FNAM", b"FULL")

HAZD_EFFECT = {
    "Arc_Hazd_SilicreteBloom": "Arc_Spell_CatalyticHeat",
    "Arc_Hazd_SilanePocket": "Arc_Spell_CatalyticHeat",
    "Arc_Hazd_CryoFissure": "Arc_Spell_CatalyticHeat",
    "Arc_Hazd_MethaneFog": "Arc_Spell_MethaneFog",
    "Arc_Hazd_SilicateDust": "Arc_Spell_SilicateAbrasion",
}


def _tags(rec) -> list[bytes]:
    return [s.tag for s in rec.subs]


def drop_sub(rec, tag: bytes) -> bool:
    if rec.sub(tag) is None:
        return False
    rec._subs = [s for s in rec.subs if s.tag != tag]
    rec.sync()
    return True


def reorder_kywd(rec) -> bool:
    want = [t for t in KYWD_ORDER if rec.sub(t) is not None]
    have = [s.tag for s in rec.subs if s.tag in KYWD_ORDER]
    if have == want:
        return False
    by_tag: dict[bytes, Sub] = {}
    extras: list[Sub] = []
    for s in rec.subs:
        if s.tag in KYWD_ORDER and s.tag not in by_tag:
            by_tag[s.tag] = s
        else:
            extras.append(s)
    rec._subs = [by_tag[t] for t in KYWD_ORDER if t in by_tag] + extras
    rec.sync()
    return True


def move_spel_keywords(rec) -> bool:
    tags = _tags(rec)
    if b"KSIZ" not in tags or b"SPIT" not in tags:
        return False
    if tags.index(b"KSIZ") < tags.index(b"SPIT"):
        return False
    ksiz = [s for s in rec.subs if s.tag == b"KSIZ"]
    kwda = [s for s in rec.subs if s.tag == b"KWDA"]
    rest = [s for s in rec.subs if s.tag not in (b"KSIZ", b"KWDA")]
    out: list[Sub] = []
    inserted = False
    for s in rest:
        out.append(s)
        if s.tag == b"FULL" and not inserted:
            out.extend(ksiz + kwda)
            inserted = True
    if not inserted:
        out2: list[Sub] = []
        for s in out:
            if s.tag == b"SPIT" and not inserted:
                out2.extend(ksiz + kwda)
                inserted = True
            out2.append(s)
        out = out2
    rec._subs = out
    rec.sync()
    return True


def insert_race_vtck(rec) -> bool:
    if rec.sub(b"VTCK") is not None:
        return False
    blob = struct.pack("<II", RACE_VTYP_MALE, RACE_VTYP_FEMALE)
    last_mtnm = max((i for i, s in enumerate(rec.subs) if s.tag == b"MTNM"), default=None)
    if last_mtnm is None:
        rec.set_sub(b"VTCK", blob)
    else:
        rec.subs.insert(last_mtnm + 1, Sub(b"VTCK", blob))
        rec.sync()
    return True


def ensure_env_spells(doc: PluginDocument, live: dict) -> list[str]:
    added: list[str] = []
    kw = live["KW_Chemosilicon"].form_id
    specs = (
        (
            "Arc_Spell_MethaneFog",
            "Methane Freezing Fog",
            "Methane-ethane fog. Gait hitch from solvent freeze, not a toxin.",
            "Arc_MGEF_MethaneFogHitch",
            22.0,
            6,
            620.0,
        ),
        (
            "Arc_Spell_SilicateAbrasion",
            "Silicate Dust Abrasion",
            "Mineral dust etches armor and skin. Slow HP, not ballistic.",
            "Arc_MGEF_SilicateAbrasion",
            4.0,
            8,
            900.0,
        ),
    )
    new_recs = []
    for edid, full, desc, mgef_edid, mag, dur, rng in specs:
        if edid in live:
            continue
        mgef = live.get(mgef_edid)
        if mgef is None:
            print(f"missing {mgef_edid}; skip {edid}")
            continue
        rec = spel(
            edid,
            doc.alloc(),
            full=full,
            desc=desc,
            effect=mgef.form_id,
            magnitude=mag,
            duration=dur,
            cost=0,
            spell_type=SPELL_SPELL,
            cast_type=CAST_FIRE_FORGET,
            delivery=DELIVER_TOUCH,
            range=rng,
            keywords=[kw],
        )
        new_recs.append(rec)
        added.append(edid)
    if new_recs:
        doc.inject_records(new_recs)
        live.update({r.editor_id: r for r in new_recs})
    return added


def patch_hazd_effects(live: dict) -> int:
    n = 0
    for hazd_edid, spell_edid in HAZD_EFFECT.items():
        rec = live.get(hazd_edid)
        spell = live.get(spell_edid)
        if rec is None or spell is None:
            print(f"skip HAZD {hazd_edid} -> {spell_edid}")
            continue
        dnam = rec.sub(b"DNAM") or b""
        current = struct.unpack_from("<I", dnam, 40)[0] if len(dnam) >= 44 else 0
        if current == spell.form_id:
            continue
        patch(rec, "DNAM", HAZD_DNAM, effect=spell.form_id)
        n += 1
    return n


def main() -> int:
    path = resolve_plugin()
    print(f"loading {path}", flush=True)
    doc = PluginDocument.load(path)
    live = doc.by_edid()

    phzd_n = 0
    for rec in doc.iter_records():
        if rec.signature == b"PHZD" and drop_sub(rec, b"XLCN"):
            phzd_n += 1
    print(f"PHZD stripped XLCN: {phzd_n}")

    kywd_n = 0
    for rec in doc.iter_records():
        if rec.signature == b"KYWD" and reorder_kywd(rec):
            kywd_n += 1
    print(f"KYWD reordered: {kywd_n}")

    spel_n = 0
    for rec in doc.iter_records():
        if rec.signature == b"SPEL" and move_spel_keywords(rec):
            spel_n += 1
    print(f"SPEL keywords moved: {spel_n}")

    race_n = 0
    for rec in doc.iter_records():
        if rec.signature == b"RACE" and insert_race_vtck(rec):
            race_n += 1
    print(f"RACE VTCK added: {race_n}")

    added = ensure_env_spells(doc, live)
    print(f"SPEL injected: {added}")
    hazd_n = patch_hazd_effects(live)
    print(f"HAZD effect -> SPEL: {hazd_n}")

    doc.sort_groups()
    doc.sync_hedr()
    dest = doc.save()
    tops = " ".join(g.label[:4].decode("latin1") for g in doc.tops if g.group_type == 0)
    print(f"saved {dest} next={doc.next_object_id():#x}")
    print(f"tops {tops}")
    print("CK File → Save (not Sort Records), then:")
    print("  python ArcaneConduit/tools/edit_plugin.py set-tes4 --small --author Arendeth")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
