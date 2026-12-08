"""Hold the single-value subrecords the sfform.py factories write against PluginForge.

    python pf_factory_check.py [--md ../docs/pf_factory_check.md]

A factory writes most subrecords one value at a time: f.u32("TNAM", ...), f.string("FULL", ...),
f.formid("BNAM", ...). Each such line is a claim: "a <record type> has a <tag> that is one <kind>".
This reads sfform.py's source, takes every such line of every factory, and looks the claim up:

  named      PluginForge has a named field for that subrecord, of that kind
  size       no named field of that kind, but every record of the game that has the subrecord on
             that type has it in exactly that size (the survey's catalogue of the game's files)
  differ     PluginForge or the game's records say something else (kind or size)
  nobody     no record of the game's files has that subrecord on that type (the audit calls it "alone")

The struct tables are checked by pf_layout_check.py; subrecords written as ready-made bytes are not looked at here.
"""
from __future__ import annotations

import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

import pf_layouts  # noqa: F401  (puts PluginForge on the path)
from pf_layouts import HERE

SIZE = {"u32": 4, "i32": 4, "f32": 4, "formid": 4, "u16": 2, "u8": 1, "f64": 8, "marker": 0, "rgba": 4, "bgra": 4, "vec3": 12}
KIND = {"u32": "whole", "i32": "whole", "u16": "whole", "u8": "whole", "f32": "float", "f64": "float", "formid": "formid",
        "string": "text", "marker": "marker", "rgba": "whole", "bgra": "whole", "vec3": "float"}


def claims() -> list[tuple]:
    src = (HERE / "sfform.py").read_text(encoding="utf-8")
    defs = [(m.start(), m.group(1)) for m in re.finditer(r"^def (\w+)\(", src, re.M)] + [(len(src), "")]
    out = []
    for (a, name), (b, _n) in zip(defs, defs[1:]):
        body = src[a:b]
        sig = re.search(r'Form\(\s*["\'](\w{4})["\']', body)
        if not sig or name == "self_test":
            continue
        for m in re.finditer(r'\bf\.(u32|i32|u16|u8|f32|f64|formid|string|marker|rgba|bgra|vec3)\(\s*["\'](\w{4})["\']', body):
            out.append((sig.group(1), m.group(2), m.group(1), name))
    return sorted(set(out))


def look_up(rtype: str, tag: str, method: str) -> tuple[str, str]:
    from pforge import modscan
    from pforge.fields import spec
    try:
        fields = [f for f in spec(rtype).values() if f["tag"] == tag and not f.get("component")]
    except Exception:
        fields = []
    want = KIND[method]
    game = modscan.survey().get("game_tags", {}).get(rtype, {})
    fact = game.get(f":{tag}")
    for f in fields:
        k = f["kind"]
        have = ("formid" if k == "formid" else "text" if k in ("zstring", "lstring", "text", "repeat_text", "repeat_lstring") else
                "marker" if k == "marker" else
                ("float" if f.get("fmt") in ("f", "d") else "formid" if f.get("fmt") == "formid" else "whole") if k in ("scalar", "repeat") else None)
        if have == want or (want == "whole" and have == "formid") or (want == "formid" and have == "whole"):
            return "named", f"PluginForge: {k}{':' + f['fmt'] if 'fmt' in f else ''}"
        if have is None and k in ("struct", "floats", "formid_list", "rows", "struct_list", "sound", "hex", "data", "layout", "conditions", "scripts"):
            continue
    if fact is None:
        inside = [k for k in game if k.endswith(":" + tag)]
        return "nobody", ("the game's records have it inside " + inside[0].split(":")[0]) if inside else "no record of the game has it on this type"
    sizes = fact["sizes"]
    if method == "string":
        if fields:
            return "differ", "PluginForge reads it as " + ", ".join(sorted({f["kind"] for f in fields}))
        return ("size", f"text or a 4-byte string ID in the game's records ({', '.join(list(sizes)[:3])} bytes)")
    if fact["kinds"] == 1 and str(SIZE[method]) in sizes:
        note = "; PluginForge reads parts of it by name (" + ", ".join(sorted({f["kind"] for f in fields})) + ")" if fields else ""
        return "size", f"{SIZE[method]} bytes in all {fact['n']:,} of the game's records that have it{note}"
    if str(SIZE[method]) in sizes:
        return "size", (f"{SIZE[method]} bytes in {sizes[str(SIZE[method])]:,} of the game's records; the type uses the tag in several "
                        "places and sizes (" + ", ".join(f"{k} bytes x{v}" for k, v in list(sizes.items())[:3]) + ")")
    return "differ", "the game's records have it in " + ", ".join(f"{k} bytes x{v}" for k, v in list(sizes.items())[:4]) + \
        (f"; PluginForge reads it as {', '.join(sorted({f['kind'] for f in fields}))}" if fields else "")


def main() -> int:
    rows = [(r, t, m, fn, *look_up(r, t, m)) for r, t, m, fn in claims()]
    c = Counter(v for *_x, v, _n in rows)
    by = defaultdict(list)
    for r, t, m, fn, v, note in rows:
        by[v].append((r, t, m, fn, note))
    L = ["# The factories' single-value subrecords held against PluginForge", "",
         "`python ArcaneConduit/tools/pf_factory_check.py --md <this file>`. Each row is one line of a factory in `sfform.py` that writes a "
         "subrecord as one value. named = PluginForge has a named, measured field of that kind. size = no such field, but the game's own "
         "records all have that subrecord in exactly that size on that record type. differ = PluginForge or the game's records say something "
         "else. nobody = no record of the game's files has that subrecord on that type.", "",
         f"{len(rows)} lines: " + ", ".join(f"{c.get(k, 0)} {k}" for k in ("named", "size", "differ", "nobody")) + ".", ""]
    for v in ("differ", "nobody", "size"):
        if by[v]:
            L += [f"## {v} ({len(by[v])})", "", "| record | subrecord | written as | factory | what PluginForge and the game's records say |", "|---|---|---|---|---|"]
            L += [f"| {r} | {t} | {m} | {fn} | {note} |" for r, t, m, fn, note in by[v]]
            L.append("")
    text = "\n".join(L) + "\n"
    if "--md" in sys.argv:
        Path(sys.argv[sys.argv.index("--md") + 1]).write_text(text, encoding="utf-8")
    print(L[4])
    for r, t, m, fn, note in by["differ"] + by["nobody"]:
        print(f"  {r} {t} {m} ({fn}): {note}"[:230])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
