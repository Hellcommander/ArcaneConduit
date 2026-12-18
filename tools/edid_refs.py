"""Find by-name references to the mod's forms that no loaded plugin defines.

The CK-saved ArcaneConduit.esm renamed some EditorIDs (WRLD/CELL lost their
underscores: Arc_CELL_X -> ArcCELLX), while code, scripts, configs and a few
name strings inside the plugins kept the old spelling. Such a name binds to
nothing, silently: the Anchorage space cell was one (2026-12-05).

Scans
  * EditorIDs defined in Data/ArcaneConduit.esm and the companion plugins
  * string literals in SFCoreFixes/plugins/**/*.{cpp,h}, src/**
  * Papyrus sources (*.psc), INIs and JSON binds under Data/SFSE/Plugins
  * name strings stored inside the plugins (PNDT DNAM space cell, etc.)
and reports every Arc-style name that does not resolve, with the defined
name it most likely means (same letters ignoring '_' and case).

    python edid_refs.py            # report
    python edid_refs.py --json out.json
"""
from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402
from sfplugin import iter_records  # noqa: E402

GAME = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
PLUGINS = ["ArcaneConduit.esm"]
COMPANION_GLOBS = ["MadScience_*.esm", "EchoIntercept.esm", "ShipWeaponPowers.esm"]
# Names that look like ours. Prefixes used by the mods.
NAME_RE = re.compile(r"\b((?:Arc|SWP|MS|FLP|SFMAG|Echo)_?[A-Z][A-Za-z0-9_]{3,})\b")
# Things in code that look like names but are not EditorIDs.
IGNORE_SUFFIX = (".nif", ".dds", ".mat", ".psc", ".pex", ".esm", ".ini", ".json", ".wem", ".ba2")
SOURCE_DIRS = [
    ("cpp", GAME / "ArcaneConduit" / "MadScience", ("*.cpp", "*.h", "*.hpp", "*.inl")),
    ("cpp", GAME / "SFCoreFixes" / "plugins", ("*.cpp", "*.h", "*.hpp")),
    ("cpp", GAME / "SFCoreFixes" / "src", ("*.cpp", "*.h", "*.hpp")),
    ("psc", GAME / "ArcaneConduit" / "Papyrus", ("*.psc",)),
    ("psc", GAME / "SFCoreFixes" / "plugins", ("*.psc",)),
    ("cfg", GAME / "Data" / "SFSE" / "Plugins", ("*.ini", "*.json")),
]


def key(name: str) -> str:
    return name.replace("_", "").lower()


def defined_edids() -> dict[str, str]:
    """EditorID -> plugin, for the mod plugins and Starfield.esm's prefixes we could hit."""
    out: dict[str, str] = {}
    data = sfpaths.DATA
    files = [data / p for p in PLUGINS]
    for g in COMPANION_GLOBS:
        files += sorted(data.glob(g))
    for f in files:
        if not f.is_file():
            continue
        for rec in iter_records(f):
            ed = rec.sub(b"EDID")
            if ed:
                out[ed[:-1].decode("latin1")] = f.name
    return out


def plugin_strings(defined: dict[str, str]):
    """(plugin, record edid, tag, name) for name strings stored inside the mod plugins."""
    for f in [sfpaths.DATA / p for p in PLUGINS]:
        for rec in iter_records(f):
            ed = (rec.sub(b"EDID") or b"")[:-1].decode("latin1")
            for s in rec.subs:
                if s.tag in (b"EDID", b"FULL", b"DESC"):
                    continue
                for m in re.finditer(rb"((?:Arc|SWP)_?[A-Z][A-Za-z0-9_]{3,})", s.data):
                    yield f.name, ed, s.tag.decode("latin1"), m.group(1).decode("latin1")


def source_refs():
    for kind, root, pats in SOURCE_DIRS:
        if not root.is_dir():
            continue
        for pat in pats:
            for f in root.rglob(pat):
                if any(part in ("build", ".xmake", "_recovery_partial", "lib") for part in f.parts):
                    continue
                try:
                    text = f.read_text(encoding="utf-8", errors="replace")
                except OSError:
                    continue
                for ln, line in enumerate(text.splitlines(), 1):
                    if kind == "cpp" and '"' not in line:
                        continue
                    scan = " ".join(re.findall(r'"([^"]*)"', line)) if kind == "cpp" else line
                    for m in NAME_RE.finditer(scan):
                        name = m.group(1)
                        if name.lower().endswith(IGNORE_SUFFIX):
                            continue
                        yield kind, f, ln, name


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--json", type=Path)
    ap.add_argument("--all", action="store_true", help="also list unresolved names with no likely match")
    args = ap.parse_args(argv)

    defined = defined_edids()
    by_key = defaultdict(list)
    for n in defined:
        by_key[key(n)].append(n)

    fixable = defaultdict(list)   # wrong name -> [(where)]
    unknown = defaultdict(list)
    for plugin, ed, tag, name in plugin_strings(defined):
        if name in defined:
            continue
        cand = by_key.get(key(name))
        (fixable if cand else unknown)[name].append(f"{plugin}:{ed}:{tag}")
    for kind, f, ln, name in source_refs():
        if name in defined:
            continue
        cand = by_key.get(key(name))
        where = f"{f.relative_to(GAME)}:{ln}"
        (fixable if cand else unknown)[name].append(where)

    print(f"{len(defined)} EditorIDs defined in the mod plugins")
    print(f"\n== {len(fixable)} names that differ from a defined EditorID only by '_'/case:")
    for name in sorted(fixable):
        print(f"  {name} -> {by_key[key(name)][0]}  ({len(fixable[name])} refs)")
        for w in fixable[name][:6]:
            print(f"      {w}")
    if args.all:
        print(f"\n== {len(unknown)} names with no defined match (may be fine: other plugins, prefixes, comments):")
        for name in sorted(unknown):
            print(f"  {name} ({len(unknown[name])}) e.g. {unknown[name][0]}")
    if args.json:
        args.json.write_text(json.dumps({"fixable": {k: {"to": by_key[key(k)][0], "refs": v} for k, v in fixable.items()},
                                         "unknown": unknown}, indent=1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
