"""Hold the old struct tables of sfform.py against PluginForge's measured fields, and write the alias file.

    python pf_layout_check.py [--md ../docs/pf_layout_check.md]

pf_layout_legacy.json is the 76 tables as sfform.py had them (xEdit, CommonLibSF, Creation Kit
notes). For every field of every table:

  agree      PluginForge has a field at the same offset, same size, same kind of value  -> alias
  widened    same offset, both whole numbers, PluginForge's is another width            -> alias, PluginForge's width
  differ     PluginForge reads those bytes as another kind of value                     -> dropped
  old only   PluginForge has no field there (its measurement did not bear the claim out,
             or nobody claimed it: see PluginForge/docs/provenance/claims_sfform.md)   -> dropped

Writes pf_layout_aliases.json, which pf_layouts.py reads to build the tables the builders use, and
PluginForge/derive/claims_sfform.json (the old-only fields, as claims for derive/specs_batch20.py).
"""
from __future__ import annotations

import json
import struct
import sys
from pathlib import Path

import pf_layouts
from pf_layouts import HERE, MODULE_TABLES, ROOT, WHERE, measured

KIND = {"f": "float", "d": "float", "formid": "whole"}


def kind(fmt: str) -> str:
    return KIND.get(fmt, "whole")


def game_sizes(rtype: str, tag: str) -> dict:
    from pforge import modscan
    return modscan.survey().get("game_tags", {}).get(rtype, {}).get(f":{tag}", {}).get("sizes", {})


def main() -> int:
    legacy = json.loads((HERE / "pf_layout_legacy.json").read_text(encoding="utf-8"))
    out, claims = {}, []
    tot = {"agree": 0, "widened": 0, "differ": 0, "old only": 0, "new only": 0}
    L = ["# sfform.py struct tables held against PluginForge's measured fields", "",
         "`python ArcaneConduit/tools/pf_layout_check.py --md <this file>`. The builders' tables are now built from PluginForge "
         "(`pf_layouts.py`); this page says how the old hand-written tables compare. agree = same offset, size and kind of value. "
         "widened = same offset, a whole number of another width (PluginForge's is used). differ = PluginForge reads those bytes as "
         "another kind of value. old only = PluginForge has no field there. new only = PluginForge has a field the old table lacked.", "",
         "| table | record, subrecord | size old / now | agree | widened | differ | old only | new only |", "|---|---|---|---|---|---|---|---|"]
    detail = []
    for name in sorted(legacy, key=lambda k: (WHERE.get(k, ("~", "~")), k)):
        if name in MODULE_TABLES:
            same = {n: tuple(v) for n, v in legacy[name]["fields"].items()} == MODULE_TABLES[name][1]
            L.append(f"| {name} | (PluginForge reads it in its own module) | {legacy[name]['size']} / {MODULE_TABLES[name][0]} | "
                     f"{'all' if same else 'NOT THE SAME'} | | | | |")
            continue
        if name not in WHERE:
            L.append(f"| {name} | not used by any factory | | | | | | |")
            continue
        rtype, tag = WHERE[name]
        new = measured(rtype, tag)
        rows = {"agree": [], "widened": [], "differ": [], "old only": []}
        seen, aliases, dropped = set(), {}, {}
        for old_name, (fmt, off) in legacy[name]["fields"].items():
            code = fmt.lstrip("<")
            size = struct.calcsize(fmt)
            got = new.get(off)
            if got is None:
                inside = next((n for o, (n, _f, s2) in new.items() if o < off < o + s2), None)
                rows["old only"].append(f"`{old_name}` +{off} `{code}`" + (f" (inside PluginForge's `{inside}`)" if inside else ""))
                dropped[old_name] = (f"PluginForge reads byte {off} of {rtype} {tag} as part of `{inside}`" if inside else
                                     f"no field of PluginForge at byte {off} of {rtype} {tag}: the claim did not hold on the game's records "
                                     "(PluginForge/docs/provenance/claims_sfform.md)")
                claims.append({"table": name, "type": rtype, "tag": tag, "name": old_name, "off": off, "fmt": code, "size": legacy[name]["size"]})
                continue
            seen.add(off)
            new_name, new_fmt, new_size = got
            if kind(code) != kind(new_fmt):
                rows["differ"].append(f"`{old_name}` +{off} `{code}`: PluginForge has `{new_name}` `{new_fmt}`")
                dropped[old_name] = f"PluginForge reads byte {off} of {rtype} {tag} as `{new_name}` ({new_fmt}), not as {code}"
            elif new_size != size:
                rows["widened"].append(f"`{old_name}` +{off} `{code}`: PluginForge has `{new_name}` `{new_fmt}`")
                aliases[old_name] = new_name
            else:
                rows["agree"].append(old_name)
                aliases[old_name] = new_name
        extra = [f"`{n}` +{o} `{f}`" for o, (n, f, _s) in sorted(new.items()) if o not in seen]
        sizes = game_sizes(rtype, tag)
        old_size = legacy[name]["size"]
        extent = max((o + s for o, (_n, _f, s) in new.items()), default=0)
        # a subrecord the game writes in several lengths keeps the old table's length (its fixed part);
        # one the game always writes in one length takes that length
        if not sizes or str(old_size) in sizes or len(sizes) > 1:
            size_now = max(old_size, extent if not sizes else 0)
        else:
            size_now = int(next(iter(sizes)))
        out[name] = {"type": rtype, "tag": tag, "size": size_now, "aliases": aliases, "dropped": dropped}
        for k in rows:
            tot[k] += len(rows[k])
        tot["new only"] += len(extra)
        L.append(f"| {name} | {rtype} {tag} | {old_size} / {size_now} | {len(rows['agree'])} | {len(rows['widened'])} | {len(rows['differ'])} | "
                 f"{len(rows['old only'])} | {len(extra)} |")
        if rows["widened"] or rows["differ"] or rows["old only"] or size_now != old_size:
            detail.append(f"### {name} ({rtype} {tag})")
            if size_now != old_size:
                detail.append(f"- size: the old table wrote {old_size} bytes; the game's records have "
                              + ", ".join(f"{k} bytes x{v}" for k, v in list(sizes.items())[:4]))
            for k in ("widened", "differ", "old only"):
                detail += [f"- {k}: {x}" for x in rows[k]]
            detail.append("")
    L += ["", "Totals: " + ", ".join(f"{v} {k}" for k, v in tot.items()) + ".", "", "## Where they do not agree", "", *detail]
    (HERE / "pf_layout_aliases.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    (ROOT / "PluginForge" / "derive" / "claims_sfform.json").write_text(json.dumps(claims, indent=1), encoding="utf-8") if "--claims" in sys.argv else None
    if "--md" in sys.argv:
        Path(sys.argv[sys.argv.index("--md") + 1]).write_text("\n".join(L) + "\n", encoding="utf-8")
    print("Totals: " + ", ".join(f"{v} {k}" for k, v in tot.items()))
    pf_layouts._aliases.cache_clear()
    pf_layouts._table.cache_clear()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
