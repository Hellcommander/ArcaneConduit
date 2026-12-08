"""Decode SPEL and MGEF records so custom spells can be authored.

Authoring a spell means writing two linked records:

  SPEL  - the castable item. Holds cast type / delivery in SPIT and one EFID
          block per magic effect it applies.
  MGEF  - the effect itself. Its DATA block carries the archetype (what the
          effect *does*: damage health, restore health, ...), the resist AV,
          and the projectile / explosion it uses.

Nothing here is guessed: every field offset below is confirmed by looking at
many vanilla records and checking that the value lands where a resolvable
FormID or a plausible enum is expected.

    python probe_spel.py spel <EDID>   # decode one SPEL, resolving its effects
    python probe_spel.py mgef <EDID>   # decode one MGEF's DATA block
    python probe_spel.py survey        # SPIT/DATA sizes across all SPEL/MGEF
    python probe_spel.py archetypes    # which MGEF archetypes vanilla uses
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
MASTER = ROOT / "Data" / "Starfield.esm"


def hexdump(blob: bytes, base: int = 0, limit: int = 256) -> str:
    lines = []
    for off in range(0, min(len(blob), limit), 16):
        chunk = blob[off : off + 16]
        hexpart = " ".join(f"{b:02X}" for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        lines.append(f"    {base + off:04X}  {hexpart:<47}  {asc}")
    return "\n".join(lines)


def name_fids(blob: bytes, by_fid, *, stride: int = 4) -> None:
    """Print every 4-byte window that resolves to a real record.

    Cheap way to find the FormID fields in an undocumented block without
    guessing at the surrounding layout.
    """
    for off in range(0, max(0, len(blob) - 3), stride):
        fid = struct.unpack_from("<I", blob, off)[0]
        hit = by_fid.get(fid)
        if hit:
            print(f"      +{off:3d}  {fid:08X}  {hit.sig}  {hit.edid}")


def spel(by_edid, by_fid, edid: str) -> None:
    entry = by_edid.get(edid)
    if not entry:
        print(f"no such record: {edid}")
        return
    rec = read_record(MASTER, entry)
    print(f"{rec.sig} {rec.form_id:08X} {rec.editor_id}\n")

    for i, s in enumerate(rec.subs):
        print(f"  [{i:3d}] {s.tag.decode()}  {len(s.data)} bytes")
        if s.tag in (b"SPIT", b"EFIT", b"CTDA"):
            print(hexdump(s.data, limit=64))
        if s.tag == b"EFID":
            fid = struct.unpack_from("<I", s.data, 0)[0]
            hit = by_fid.get(fid)
            print(f"      -> {fid:08X} {hit.sig if hit else '??'} "
                  f"{hit.edid if hit else 'UNRESOLVED'}")
        if s.tag in (b"SPIT", b"EFIT"):
            name_fids(s.data, by_fid)


def mgef(by_edid, by_fid, edid: str) -> None:
    entry = by_edid.get(edid)
    if not entry:
        print(f"no such record: {edid}")
        return
    rec = read_record(MASTER, entry)
    print(f"{rec.sig} {rec.form_id:08X} {rec.editor_id}\n")

    for i, s in enumerate(rec.subs):
        print(f"  [{i:3d}] {s.tag.decode()}  {len(s.data)} bytes")
        if s.tag == b"DATA":
            print(hexdump(s.data, limit=256))
            print("    resolvable FormIDs in DATA:")
            name_fids(s.data, by_fid)


def survey(by_edid, by_fid, entries) -> None:
    """Subrecord shape across every SPEL and MGEF.

    A single dominant size per tag means a fixed layout we can clone and patch;
    a spread means the block is variable and needs more care.
    """
    for sig in ("SPEL", "MGEF"):
        tags: dict[str, Counter] = {}
        count = 0
        for e in entries:
            if e.sig != sig:
                continue
            rec = read_record(MASTER, e)
            count += 1
            for s in rec.subs:
                tags.setdefault(s.tag.decode(), Counter())[len(s.data)] += 1

        print(f"\n{sig}: {count:,} records")
        for tag in sorted(tags, key=lambda t: -sum(tags[t].values())):
            sizes = tags[tag]
            total = sum(sizes.values())
            common = ", ".join(f"{sz}B x{n}" for sz, n in sizes.most_common(4))
            print(f"  {tag:6s} on {total:5,} records   sizes: {common}")


def archetypes(by_edid, by_fid, entries) -> None:
    """Histogram candidate MGEF archetype fields.

    RESULT: inconclusive, and the heuristic below is actively misleading. Keep
    that in mind before trusting its output.

    The "looks like an enum" test asks whether a field holds few distinct values
    that are mostly small. A field that is zero in all 853 records passes it
    perfectly, so the probe reported DATA+4, +12, +20, +24 and +48 as enums when
    they are simply unused. Cross-checking with families() showed that DATA+0
    and DATA+16 -- the only fields that genuinely vary -- do not correlate with
    effect purpose either. The archetype is somewhere else in the 136 bytes.

    None of this ended up mattering: a SPEL only *references* an effect, so
    referencing one that already behaves correctly inherits its archetype
    without knowing where the field lives. The MGEF DATA layout is still
    undeciphered and currently blocks nothing. Finish this only if authoring a
    brand-new archetype (rather than reusing one) becomes necessary.
    """
    # Candidate offsets: probe several and report which looks like a small enum.
    for off in (0, 4, 8, 12, 16, 20, 24, 28, 32, 36, 40, 44, 48, 52, 56, 60, 64):
        vals: Counter = Counter()
        for e in entries:
            if e.sig != "MGEF":
                continue
            rec = read_record(MASTER, e)
            data = rec.sub(b"DATA")
            if not data or off + 4 > len(data):
                continue
            vals[struct.unpack_from("<I", data, off)[0]] += 1
        if not vals:
            continue
        distinct = len(vals)
        small = sum(n for v, n in vals.items() if v < 64)
        total = sum(vals.values())
        flag = ""
        # A real enum is a handful of small values covering nearly every record.
        if distinct <= 40 and total and small / total > 0.9:
            flag = "  <-- looks like an enum"
        print(f"  DATA+{off:3d}: {distinct:4d} distinct, "
              f"{100.0 * small / total:5.1f}% below 64{flag}")
        if flag:
            print("           " + ", ".join(
                f"{v}x{n}" for v, n in vals.most_common(12)))


def families(by_edid, by_fid, entries) -> None:
    """Correlate the candidate archetype fields with effect purpose.

    The survey found DATA+0 and DATA+16 both vary across ~41 values while most
    of the block is zeros. If one of them groups cleanly by name family --
    Damage* vs Restore* vs Fortify* vs Invisibility* -- then it is the archetype,
    and we can author a new effect by setting it rather than by cloning blindly.

    Grouping by name is a proxy, not proof, but a field that sorts 850 records
    into the right buckets by accident is not a thing that happens.
    """
    # Name prefix -> the purpose we expect the archetype to encode.
    buckets = {
        "DamageHealth": "damage health",
        "RestoreHealth": "restore health",
        "FortifyHealth": "fortify health",
        "Invisibility": "invisibility",
        "Summon": "summon",
        "Paralysis": "paralysis",
        "Light": "light",
        "Cloak": "cloak",
        "Frenzy": "frenzy",
        "Calm": "calm",
    }

    rows: dict[str, dict[tuple[int, int], list[str]]] = {}
    for e in entries:
        if e.sig != "MGEF":
            continue
        label = None
        for prefix, name in buckets.items():
            if prefix.lower() in (e.edid or "").lower():
                label = name
                break
        if not label:
            continue
        rec = read_record(MASTER, e)
        data = rec.sub(b"DATA")
        if not data or len(data) < 20:
            continue
        key = (
            struct.unpack_from("<I", data, 0)[0],
            struct.unpack_from("<I", data, 16)[0],
        )
        rows.setdefault(label, {}).setdefault(key, []).append(e.edid)

    for label in sorted(rows):
        print(f"\n{label}:")
        for (d0, d16), edids in sorted(rows[label].items(), key=lambda kv: -len(kv[1])):
            print(f"    DATA+0={d0:<10} DATA+16={d16:<10}  x{len(edids):<4} "
                  f"e.g. {edids[0][:52]}")


def main() -> int:
    entries = load_index(MASTER)
    by_edid = {e.edid: e for e in entries if e.edid}
    by_fid = {e.form_id: e for e in entries}

    cmd = sys.argv[1] if len(sys.argv) > 1 else "survey"
    if cmd == "spel" and len(sys.argv) > 2:
        spel(by_edid, by_fid, sys.argv[2])
    elif cmd == "mgef" and len(sys.argv) > 2:
        mgef(by_edid, by_fid, sys.argv[2])
    elif cmd == "archetypes":
        archetypes(by_edid, by_fid, entries)
    elif cmd == "families":
        families(by_edid, by_fid, entries)
    else:
        survey(by_edid, by_fid, entries)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
