"""Rewrite Opt* S() rows in humble_starfield_spell_bridge.py from OPT specs.

  python ArcaneConduit/tools/_opt_sync_bridge.py
  python ArcaneConduit/tools/_opt_sync_bridge.py --dry-run
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))

from _opt_wire_catalog import OPT  # noqa: E402

BRIDGE = TOOLS / "humble_starfield_spell_bridge.py"

# Match one S( ... ) call whose first string arg is Opt*
_S_CALL = re.compile(
    r'S\(\s*"(Opt[A-Za-z0-9]+)"\s*,(?P<body>.*?)\n\s*\)',
    re.DOTALL,
)


def _fmt_list(vals: list[str]) -> str:
    return "[" + ", ".join(f'"{v}"' for v in vals) + "]"


def _patch_kwargs(body: str, spec: dict) -> str:
    """Replace behaviors / hazard / ship / slot kwargs; leave other args alone."""
    out = body

    beh = _fmt_list(list(spec["behaviors"]))
    if re.search(r"behaviors\s*=", out):
        out = re.sub(r"behaviors\s*=\s*\[[^\]]*\]", f"behaviors={beh}", out, count=1)
    else:
        # insert before material= or kind= or trailing
        out = re.sub(
            r"(,\s*)(material=|kind=|hidden=|ship=|slot=)",
            rf", behaviors={beh},\n        \2",
            out,
            count=1,
        )
        if f"behaviors={beh}" not in out:
            out = out.rstrip() + f",\n        behaviors={beh}"

    haz = spec.get("hazard") or ""
    if haz:
        if re.search(r"hazard\s*=", out):
            out = re.sub(r'hazard\s*=\s*"[^"]*"', f'hazard="{haz}"', out, count=1)
        else:
            out = re.sub(
                r"(behaviors\s*=\s*\[[^\]]*\])",
                rf'\1,\n        hazard="{haz}"',
                out,
                count=1,
            )
    else:
        out = re.sub(r",\s*hazard\s*=\s*\"[^\"]*\"", "", out)

    ship = spec.get("ship") or ""
    if ship:
        if re.search(r"ship\s*=", out):
            out = re.sub(r'ship\s*=\s*"[^"]*"', f'ship="{ship}"', out, count=1)
        else:
            out = re.sub(
                r"(behaviors\s*=\s*\[[^\]]*\](?:,\s*\n\s*hazard\s*=\s*\"[^\"]*\")?)",
                rf'\1,\n        ship="{ship}"',
                out,
                count=1,
            )
    else:
        # Only strip explicit ship= if OPT says no ship (auto-forbid may still apply)
        pass

    slot = spec.get("slot") or ""
    if slot:
        if re.search(r"slot\s*=", out):
            out = re.sub(r'slot\s*=\s*"[^"]*"', f'slot="{slot}"', out, count=1)
        else:
            out = re.sub(
                r"(behaviors\s*=\s*\[[^\]]*\](?:,\s*\n\s*hazard\s*=\s*\"[^\"]*\")?(?:,\s*\n\s*ship\s*=\s*\"[^\"]*\")?)",
                rf'\1,\n        slot="{slot}"',
                out,
                count=1,
            )

    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    text = BRIDGE.read_text(encoding="utf-8")
    patched = 0
    missing: list[str] = []
    seen: set[str] = set()

    def repl(m: re.Match[str]) -> str:
        nonlocal patched
        sid = m.group(1)
        seen.add(sid)
        spec = OPT.get(sid)
        if not spec:
            return m.group(0)
        new_body = _patch_kwargs(m.group("body"), spec)
        patched += 1
        return f'S(\n        "{sid}",{new_body}\n    )'

    new_text = _S_CALL.sub(repl, text)
    for sid in OPT:
        if sid not in seen:
            missing.append(sid)

    if args.dry_run:
        print(f"would patch {patched} Opt S() rows; missing in bridge: {missing}")
        # show a few diffs for OptCograil / OptEscapement
        for probe in ("OptEscapement", "OptCograil", "OptGlyphLatch"):
            om = _S_CALL.search(text)
            # find specifically
            m = re.search(
                rf'S\(\s*"{probe}"\s*,(?P<body>.*?)\n\s*\)',
                text,
                re.DOTALL,
            )
            n = re.search(
                rf'S\(\s*"{probe}"\s*,(?P<body>.*?)\n\s*\)',
                new_text,
                re.DOTALL,
            )
            if m and n:
                print(f"\n--- {probe} BEFORE behaviors/hazard ---")
                bh = re.search(r"behaviors\s*=\s*\[[^\]]*\]", m.group("body"))
                hz = re.search(r'hazard\s*=\s*"[^"]*"', m.group("body"))
                print(bh.group(0) if bh else "(no behaviors)", hz.group(0) if hz else "(no hazard)")
                print(f"--- {probe} AFTER ---")
                bh = re.search(r"behaviors\s*=\s*\[[^\]]*\]", n.group("body"))
                hz = re.search(r'hazard\s*=\s*"[^"]*"', n.group("body"))
                print(bh.group(0) if bh else "(no behaviors)", hz.group(0) if hz else "(no hazard)")
        return 0

    if new_text == text:
        print(f"no changes (patched logic matched {patched}); missing {missing}")
        return 0

    BRIDGE.write_text(new_text, encoding="utf-8")
    print(f"patched {patched} Opt S() rows in {BRIDGE.name}; missing {missing}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
