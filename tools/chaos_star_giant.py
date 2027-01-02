"""Stage Emberveil and its orbit locations in the installed Chaos Anchorage system."""
from __future__ import annotations

import hashlib
import json
import math
import shutil
import struct
import sys
import zlib

from chaos_star import BUILD, MATERIALS, NIF, ROOT, STAGE, material_id, material_path, sfpaths, verify_bundle
from plugin_doc import PluginDocument
from sfform import PNDT_ORBITAL, location
from sfplugin import FLAG_COMPRESSED, Record, Sub, encode_subs, encode_written, iter_records, zstring

sys.path.insert(0, str(ROOT / "PluginForge"))
from pforge.layouts import pack, parse

PLUGIN = "ArcaneConduit.esm"
NAME = "Emberveil"
PLANET = "Arc_Pndt_Emberveil"
STAR = "Arc_Star_ChaosAnchorage"
SYSTEM = "Arc_Lctn_ChaosAnchorage"
KW_SYSTEM = "KW_ChaosAnchorage"
# Reserve a fresh body number beyond the retired Anchorage/Rift planet slots.
BODY_ID = 40
FIRST_OBJECT = 0xFDF
ASSET_STAGE = BUILD / "Install" / "Data"


def globe_swaps():
    shape = next(iter(MATERIALS))
    name = shape.encode("ascii")
    parent = material_path(shape).rsplit("/", 1)[0]
    return (b"\x01\x00\x07\x00default\x01\x00" + struct.pack("<H", len(name)) + name
            + struct.pack("<I4sI", material_id(shape), b"mat\0", material_id(parent)))


def make_planet(form_id, source, star_id, star_values, system_keyword, orbit):
    orbit_values = PNDT_ORBITAL.overlay(
        source.sub(b"ENAM"), major_axis=orbit, minor_axis=orbit,
        mean_orbit=orbit, aphelion=orbit, eccentricity=0., incline=.055,
    )
    survey = parse("pndt_hnam", source.sub(b"HNAM"))
    donor_orbit = PNDT_ORBITAL.unpack(source.sub(b"ENAM"))["mean_orbit"]
    survey.update(spectral_class=star_values["spectral_class"] + b"\0",
                  catalogue_id=b"", system_name=zstring("Chaos Anchorage"),
                  habitable_zone_inner=star_values["habitable_zone_inner"],
                  habitable_zone_outer=star_values["habitable_zone_outer"],
                  perihelion=orbit, year_days=survey["year_days"]*(orbit/donor_orbit)**1.5,
                  perihelion_angle=0.)
    keywords = struct.pack("<I", system_keyword) + source.sub(b"KWDA")
    replacements = {
        b"EDID": zstring(PLANET), b"FULL": zstring(NAME), b"ANAM": zstring(NAME),
        b"MODL": zstring("Data/" + NIF), b"XMPM": globe_swaps(),
        b"ENAM": orbit_values, b"HNAM": pack("pndt_hnam", survey),
        b"PHLA": struct.pack("<f", 0.), b"RSCS": struct.pack("<I", zlib.crc32(PLANET.encode())),
        b"KSIZ": struct.pack("<I", len(keywords)//4), b"KWDA": keywords,
    }
    subs = []
    for sub in source.subs:
        if sub.tag in {b"MCQP", b"XMSP", b"XLMS"}:  # Saturn's rings
            continue
        data = replacements.get(sub.tag, sub.data)
        if sub.tag == b"GNAM" and len(data) == 12:
            data = struct.pack("<III", star_id, 0, BODY_ID)
        subs.append(Sub(sub.tag, data))
    return Record(b"PNDT", form_id, source.flags & ~FLAG_COMPRESSED, source.version, encode_subs(subs))


def build():
    verify_bundle()
    path = sfpaths.DATA / PLUGIN
    base = path.read_bytes()
    doc = PluginDocument.load(path)
    existing = {r.form_id: encode_written(r) for r in doc.iter_records()}
    records = doc.by_edid()
    if PLANET in records:
        raise ValueError(f"{PLANET} is already installed")
    if doc.tes4.masters != ["Starfield.esm"] or not doc.tes4.small:
        raise ValueError("Unexpected master list or file type")
    ids = [0xFE000000 | i for i in range(FIRST_OBJECT, FIRST_OBJECT+4)]
    if set(ids).intersection(existing):
        raise ValueError("Reserved FormIDs are in use")
    star = records[STAR]
    star_id, = struct.unpack("<I", star.sub(b"DNAM"))
    system = records[SYSTEM]
    assert system.sub(b"XNAM") == star.sub(b"DNAM")
    data = [s.data for s in star.subs if s.tag == b"DATA"]
    star_values = parse("stdt_star", data[1])
    system_keyword = records[KW_SYSTEM].form_id

    occupied = {}
    for r in doc.iter_records():
        if r.signature != b"PNDT":
            continue
        galaxy = next(s.data for s in r.subs if s.tag == b"GNAM" and len(s.data) == 12)
        system_id, _, body_id = struct.unpack("<III", galaxy)
        if system_id == star_id:
            occupied[body_id] = PNDT_ORBITAL.unpack(r.sub(b"ENAM"))
    if BODY_ID in occupied:
        raise ValueError(f"Body slot {BODY_ID} is already used in Chaos Anchorage")
    outer = max(max(v["mean_orbit"], v["aphelion"],
                    v["major_axis"]*(1+v["eccentricity"])) for v in occupied.values())
    orbit = math.ceil(outer*1.20/1e8)*1e8

    master = sfpaths.DATA / "Starfield.esm"
    wanted = {"SaturnPlanetData", "LocTypePlanet", "LocTypeMajorOrbital", "LocTypeSurface", "LocTypeOrbit"}
    donors = {}
    for record in iter_records(master, {b"PNDT", b"KYWD"}):
        if record.editor_id in wanted:
            donors[record.editor_id] = record
            if donors.keys() == wanted:
                break
    body = make_planet(ids[0], donors["SaturnPlanetData"], star_id, star_values, system_keyword, orbit)
    location_stem = "Arc_Lctn_Emberveil"
    locations = [
        location(location_stem + suffix, fid, full=NAME, star_id=star_id, planet_id=BODY_ID,
                 parent=parent, keywords=[system_keyword, *(donors[k].form_id for k in keys)])
        for suffix, fid, parent, keys in (
            ("", ids[1], system.form_id, ("LocTypePlanet", "LocTypeMajorOrbital")),
            ("_Surface", ids[2], ids[1], ("LocTypeSurface",)),
            ("_Orbit", ids[3], ids[1], ("LocTypeOrbit",)),
        )
    ]
    added = [body, *locations]
    assert body.sub(b"CNAM") == b"" and body.sub(b"FNAM") == bytes(4) and not body.sub(b"PPBD")
    assert body.sub(b"DNAM") == bytes(5)
    assert parse("pndt_hnam", body.sub(b"HNAM"))["body_type"] == b"Gas G.\0"
    assert doc.inject_records(added) == len(added)
    doc.sync_hedr()

    # Keep all existing record bytes and group order. Only append the body and locations.
    patched = encode_written(doc.tes4_rec) + b"".join(group.encode() for group in doc.tops)
    ASSET_STAGE.mkdir(parents=True, exist_ok=True)
    dest = ASSET_STAGE / PLUGIN
    dest.write_bytes(patched)
    staged = PluginDocument.load(dest)
    after = {r.form_id: encode_written(r) for r in staged.iter_records()}
    assert after.keys() - existing.keys() == set(ids)
    assert all(after[fid] == blob for fid, blob in existing.items())
    assert len(list(staged.iter_records())) == len(existing) + len(added)
    assert staged.by_edid()[STAR].form_id == star.form_id
    manifest = {"base_sha256": hashlib.sha256(base).hexdigest(),
                "staged_sha256": hashlib.sha256(patched).hexdigest(),
                "changes": [[rec.editor_id, ["add orbital body" if rec is body else "add location"]] for rec in added]}
    dest.with_suffix(".esm.mapedit.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
    nif = (STAGE / NIF).read_bytes()
    import re
    refs = re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", nif)
    from chaos_star import texture_path
    files = [NIF, *(material_path(k) for k in MATERIALS), *(texture_path(k) for k in MATERIALS),
             *("geometries/" + ref.decode().replace("\\", "/") + ".mesh" for ref in refs)]
    for rel in files:
        target = ASSET_STAGE / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(STAGE / rel, target)
    print(f"Staged {NAME} at {orbit/1e6:g} million km with body ID {BODY_ID} and FormID {ids[0]:08X}.")
    print(f"All {len(existing)} existing records round-tripped byte for byte. {ASSET_STAGE}")


if __name__ == "__main__":
    build()
