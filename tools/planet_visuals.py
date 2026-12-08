"""Give Chaos Anchorage's star and planets a body to draw, in place.

Found 2026-12-05 by comparing with Starfield.esm ("the system has no star,
planets are missing textures, planets are barren"):

* STDT: every vanilla star has TESPlanetModel_Component (MODL
  HoudiniPlanet_star.nif + XMPM material swap naming its star materials).
  Arc_Star_ChaosAnchorage had none, so nothing is drawn.
* PNDT: vanilla planets carry TESPlanetModel_Component (HoudiniPlanet*.nif +
  XMPM -> HoudiniPlanet_<Name>.mat / _atmosphere.mat in materialsbeta.cdb,
  which hold the BiomeMasks textures). The mod's planets put the NIF path
  in TESModel_Component instead and have no XMPM, so the globe has no
  material. HoudiniData_Component (PCCC) is CK-only and is not copied.
* PNDT DNAM named the space cell `Arc_CELL_ChaosAnchorage`; the CK-saved
  cell is `ArcCELLChaosAnchorage`, so the system got a generated space cell
  without the warp marker, nodes and teeth (Anchorage effects never fired).
* Star-map survey rows were blank: no Planet* classification keywords.

Biomes are NOT touched here. Vanilla biomes carry 4-5 placement tiers with
70-200 objects; the mod's carry 3. Borrowing vanilla scatter was tried
(2026-12-05 10:59) and undone at the user's request: the planets must not
look like the base game. Their ground content comes from their own props.

Each body borrows from a vanilla donor (table below): the star and planets
get the donor's planet model component, so a planet looks like the donor
from orbit until it has its own materials. Same contract as
patch_record.py: only these records grow, group sizes are rewritten,
everything else keeps its bytes.

    python planet_visuals.py --plan
    python planet_visuals.py --stage          # from the installed plugin
    python planet_visuals.py --stage --source <plugin>

Stages to Build/Data; install with tools/install_build.py --only ArcaneConduit.esm.
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from patch_record import _subs, rewrite  # noqa: E402
from sfplugin import iter_records  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
PLANET_MODEL = b"TESPlanetModel_Component\0"
MODEL = b"TESModel_Component\0"
STAR_EDID = "Arc_Star_ChaosAnchorage"
STAR_DONOR = "SolStar"  # fallback when no vanilla star shares our spectral class

# planet stem -> vanilla PNDT EditorID whose look it borrows
PLANET_DONORS = {
    "VeilNursery": "KumasiIPlanetData",
    "Pyrezero": "TitanPlanetData",
    "Foldwake": "BohrIPlanetData",
    "Fluxmere": "SerpentisIIIPlanetData",
    "Hollowmere": "BohrIVPlanetData",
    "Patchwork": "HuygensIIIPlanetData",
    "Alkahest": "MaalIVPlanetData",
    "Shattercrust": "GroombridgeIIPlanetData",
}

# Survey classification keywords (Starfield.esm EditorIDs without the "Planet"
# prefix). Every vanilla planet carries one of each family; the star map's
# survey rows (type, temperature, atmosphere, gravity, fauna, flora, water,
# magnetosphere) are blank without them. Values follow each world's design
# numbers in chaos_anchorage.py (temperature_c, gravity, atmosphere, water).
CLASSIFICATION = {
    "VeilNursery": ["Type07Rock", "Temperature03Temperate", "AtmosphereType05O2", "Pressure02Terrestrial",
                    "Gravity01Terrestrial", "WaterAbundance02Terrestrial", "WaterQuality02Biological",
                    "FaunaExists", "FaunaAbundance04Abundant", "FaunaProbability03Probable",
                    "FloraAbundance04Abundant", "FloraProbability03Probable", "MagnetosphereType03Average"],
    "Pyrezero": ["Type05Ice", "Temperature01Frozen", "AtmosphereType03M", "Pressure03High",
                 "Gravity01Terrestrial", "WaterAbundance03Oceanic", "WaterQuality03Chemical",
                 "FaunaExists", "FaunaAbundance03Moderate", "FaunaProbability02Possible",
                 "FloraAbundance03Moderate", "FloraProbability02Possible", "MagnetosphereType02Weak"],
    "Foldwake": ["Type07Rock", "Temperature04Hot", "AtmosphereType04N2", "Pressure01Thin",
                 "Gravity02High", "WaterAbundance00None", "WaterQuality00None",
                 "FaunaExists", "FaunaAbundance02Marginal", "FaunaProbability02Possible",
                 "FloraAbundance02Marginal", "FloraProbability02Possible", "MagnetosphereType05VeryStrong"],
    "Fluxmere": ["Type07Rock", "Temperature03Temperate", "AtmosphereType07LowO2", "Pressure02Terrestrial",
                 "Gravity00Low", "WaterAbundance03Oceanic", "WaterQuality01Safe",
                 "FaunaExists", "FaunaAbundance03Moderate", "FaunaProbability02Possible",
                 "FloraAbundance03Moderate", "FloraProbability02Possible", "MagnetosphereType04Strong"],
    "Hollowmere": ["Type07Rock", "Temperature02Cold", "AtmosphereType04N2", "Pressure01Thin",
                   "Gravity00Low", "WaterAbundance01Scarce", "WaterQuality01Safe",
                   "FaunaExists", "FaunaAbundance02Marginal", "FaunaProbability02Possible",
                   "FloraAbundance01Primordial", "FloraProbability01Unlikely", "MagnetosphereType01VeryWeak"],
    "Patchwork": ["Type07Rock", "Temperature03Temperate", "AtmosphereType05O2", "Pressure02Terrestrial",
                  "Gravity01Terrestrial", "WaterAbundance02Terrestrial", "WaterQuality02Biological",
                  "FaunaExists", "FaunaAbundance04Abundant", "FaunaProbability03Probable",
                  "FloraAbundance04Abundant", "FloraProbability03Probable", "MagnetosphereType03Average"],
    "Alkahest": ["Type07Rock", "Temperature04Hot", "AtmosphereType01CO2", "Pressure03High",
                 "Gravity01Terrestrial", "WaterAbundance02Terrestrial", "WaterQuality03Chemical",
                 "FaunaExists", "FaunaAbundance03Moderate", "FaunaProbability02Possible",
                 "FloraAbundance03Moderate", "FloraProbability02Possible", "MagnetosphereType06Powerful"],
    "Shattercrust": ["Type07Rock", "Temperature02Cold", "AtmosphereType04N2", "Pressure01Thin",
                     "Gravity00Low", "WaterAbundance00None", "WaterQuality00None",
                     "FaunaAbundance01Primordial", "FaunaProbability01Unlikely",
                     "FloraAbundance00None", "FloraProbability00None", "MagnetosphereType07Extreme"],
}


def _sub(tag: bytes, data: bytes) -> bytes:
    if len(data) > 0xFFFF:
        return b"XXXX" + struct.pack("<HI", 4, len(data)) + tag + struct.pack("<H", 0) + data
    return tag + struct.pack("<H", len(data)) + data


def _edid(body: bytes) -> str:
    for tag, s, e in _subs(body):
        if tag == b"EDID":
            return body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
    return ""


def _component(rec, name: bytes) -> bytes:
    """Raw bytes of one BFCB..BFCE component block of a vanilla record."""
    out, inside = [], False
    for s in rec.subs:
        if s.tag == b"BFCB":
            inside = s.data == name
        if inside:
            out.append(_sub(s.tag, s.data))
            if s.tag == b"BFCE":
                break
    return b"".join(out)


def _star_class(data: bytes) -> str:
    """Spectral class string of BGSStarDataComponent DATA (len-prefixed catalogue, then class)."""
    n = struct.unpack_from("<I", data, 0)[0]
    o = 4 + n
    m = struct.unpack_from("<I", data, o)[0]
    return data[o + 4:o + 4 + m].decode("latin1")


def load_donors(master: Path, star_class: str) -> tuple[bytes, str, dict[str, bytes]]:
    want_p = set(PLANET_DONORS.values())
    planets: dict[str, bytes] = {}
    star = b""
    star_name = ""
    fallback = b""
    for rec in iter_records(master, {b"STDT", b"PNDT"}):
        ed = (rec.sub(b"EDID") or b"")[:-1].decode("latin1")
        if rec.signature == b"STDT":
            block = _component(rec, PLANET_MODEL)
            if not block:
                continue
            if ed == STAR_DONOR:
                fallback = block
            if not star:
                sd = next((s.data for i, s in enumerate(rec.subs) if s.tag == b"DATA" and i > 0
                           and rec.subs[i - 1].data.startswith(b"BGSStarDataComponent")), None)
                if sd and star_class and _star_class(sd) == star_class:
                    star, star_name = block, ed
        elif rec.signature == b"PNDT" and ed in want_p:
            planets[ed] = _component(rec, PLANET_MODEL)
    if not star:
        star, star_name = fallback, STAR_DONOR
    missing = want_p - planets.keys()
    if missing:
        raise SystemExit(f"donors not found in {master.name}: {sorted(missing)}")
    empty = [k for k, v in planets.items() if not v]
    if empty or not star:
        raise SystemExit(f"donor without TESPlanetModel_Component: {empty or STAR_DONOR}")
    return star, star_name, planets


def load_keywords(master: Path) -> dict[str, int]:
    want = {"Planet" + k for v in CLASSIFICATION.values() for k in v}
    found = {}
    for rec in iter_records(master, {b"KYWD"}):
        ed = (rec.sub(b"EDID") or b"")[:-1].decode("latin1")
        if ed in want:
            found[ed] = rec.form_id
    missing = want - found.keys()
    if missing:
        raise SystemExit(f"keywords not found in {master.name}: {sorted(missing)}")
    return found


def _add_keywords(body: bytes, ids: list[int]) -> tuple[bytes, int]:
    """Append FormIDs to the BGSKeywordForm_Component KWDA (KSIZ updated); skip ones already there."""
    subs = _subs(body)
    k = next(((s, e) for t, s, e in subs if t == b"KWDA"), None)
    n = next(((s, e) for t, s, e in subs if t == b"KSIZ"), None)
    if not k or not n:
        raise ValueError("record has no keyword component")
    kw = body[k[0] + 6:k[1]]
    have = {struct.unpack_from("<I", kw, i)[0] for i in range(0, len(kw), 4)}
    add = [i for i in ids if i not in have]
    if not add:
        return body, 0
    kw += b"".join(struct.pack("<I", i) for i in add)
    out = (body[:n[0]] + _sub(b"KSIZ", struct.pack("<I", len(kw) // 4)) + body[n[1]:k[0]]
           + _sub(b"KWDA", kw) + body[k[1]:])
    return out, len(add)


def _fix_space_cell(body: bytes, cells: set[str]) -> tuple[bytes, str]:
    """PNDT DNAM (after BDST) = u32 len + zstring space-cell EditorID + u8 unique.

    The generator wrote `Arc_CELL_ChaosAnchorage`; the CK-saved plugin names
    the cell `ArcCELLChaosAnchorage`. An unresolved name gives the system a
    generated space cell without the warp marker, nodes and teeth, so every
    space-only Anchorage effect stays off. Rewrites to the existing cell.
    """
    seen = False
    for tag, s, e in _subs(body):
        if tag == b"BDST":
            seen = True
        if seen and tag == b"DNAM":
            data = body[s + 6:e]
            n = struct.unpack_from("<I", data, 0)[0]
            name = data[4:4 + n].split(b"\0", 1)[0].decode("latin1")
            if not name or name in cells:
                return body, ""
            fixed = name.replace("_", "")
            if fixed not in cells:
                return body, f"space cell '{name}' unresolved (no '{fixed}' either)"
            raw = fixed.encode("latin1") + b"\0"
            new = struct.pack("<I", len(raw)) + raw + data[4 + n:]
            return body[:s] + _sub(b"DNAM", new) + body[e:], f"space cell {name} -> {fixed}"
    return body, ""


def _drop_model_path(body: bytes) -> bytes:
    """Remove MODL from TESModel_Component (vanilla planets keep only FLLD there)."""
    out, inside = [], False
    for tag, s, e in _subs(body):
        if tag == b"BFCB":
            inside = body[s + 6:e] == MODEL
        elif tag == b"BFCE":
            inside = False
        if inside and tag == b"MODL":
            continue
        out.append(body[s:e])
    return b"".join(out)


def _has_planet_model(body: bytes) -> bool:
    return any(t == b"BFCB" and body[s + 6:e] == PLANET_MODEL for t, s, e in _subs(body))


def _after_edid(body: bytes, block: bytes) -> bytes:
    subs = _subs(body)
    cut = next(e for t, _s, e in subs if t == b"EDID")
    return body[:cut] + block + body[cut:]


def _star_edit(body: bytes, block: bytes) -> bytes:
    """Insert the planet model component after BGSStarDataComponent (vanilla order)."""
    subs = _subs(body)
    cut = None
    seen = False
    for t, s, e in subs:
        if t == b"BFCB" and body[s + 6:e].startswith(b"BGSStarDataComponent"):
            seen = True
        if seen and t == b"BFCE":
            cut = e
            break
    if cut is None:
        return _after_edid(body, block)
    return body[:cut] + block + body[cut:]



def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, help="plugin to patch (default: installed Data copy)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    src = args.source or sfpaths.DATA / PLUGIN
    buf = src.read_bytes()

    star_cls = ""
    for rec in iter_records(src, {b"STDT"}):
        if (rec.sub(b"EDID") or b"")[:-1].decode("latin1") == STAR_EDID:
            for i, s in enumerate(rec.subs):
                if s.tag == b"DATA" and rec.subs[i - 1].data.startswith(b"BGSStarDataComponent"):
                    star_cls = _star_class(s.data)
    star_block, star_donor, planet_blocks = load_donors(sfpaths.DATA / "Starfield.esm", star_cls)
    keywords = load_keywords(sfpaths.DATA / "Starfield.esm")
    cells = {(rec.sub(b"EDID") or b"")[:-1].decode("latin1") for rec in iter_records(src, {b"CELL"})}
    print(f"star class {star_cls or '?'} -> donor {star_donor}")

    def edit(sig: bytes, _fid: int, body: bytes):
        ed = _edid(body)
        if sig == b"STDT" and ed == STAR_EDID:
            if _has_planet_model(body):
                return None
            return _star_edit(body, star_block), [f"planet model from {star_donor}"]
        if sig == b"PNDT" and ed.startswith("Arc_Pndt_"):
            stem = ed[len("Arc_Pndt_"):]
            new, cell_note = _fix_space_cell(body, cells)
            notes = [cell_note] if cell_note else []
            donor = PLANET_DONORS.get(stem)
            if not donor:
                return (new, notes) if new != body else None
            if not _has_planet_model(new):
                new = _after_edid(_drop_model_path(new), planet_blocks[donor])
                notes.append(f"planet model from {donor}")
            new, added = _add_keywords(new, [keywords["Planet" + k] for k in CLASSIFICATION[stem]])
            if added:
                notes.append(f"+{added} survey keywords")
            return (new, notes) if new != body else None
        return None

    out, changed = rewrite(buf, edit)
    for edid, notes in changed:
        print(f"  {edid}: " + ", ".join(notes))
    print(f"{len(changed)} record(s) would change; {len(out) - len(buf):+d} bytes")
    if args.stage and changed:
        dest = sfpaths.STAGE / PLUGIN
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(out)
        from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
        _pforge_finish(dest)
        print(f"staged {dest}\ninstall: python tools/install_build.py --only {PLUGIN} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
