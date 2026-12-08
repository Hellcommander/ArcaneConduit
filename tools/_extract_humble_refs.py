"""Dump Humble PDF opening pages + heading-like lines for design notes.

Does not copy spell body text. Output is for mapping themes into Conduit.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
import sys
from pathlib import Path

from pypdf import PdfReader

ROOT = sfpaths.location("assets_references")
OUT = Path(__file__).resolve().parent / "_humble_extract.txt"


def main() -> int:
    lines: list[str] = []
    for p in sorted(ROOT.glob("*.pdf")):
        r = PdfReader(str(p))
        n = len(r.pages)
        lines.append("=" * 72)
        lines.append(f"{p.name}  pages={n}")
        # Opening pages: credits + TOC
        for i in range(min(16, n)):
            t = r.pages[i].extract_text() or ""
            lines.append(f"--- page {i + 1} ---")
            lines.append(t)
        # Sample later pages for spell-name headings (Title Case short lines)
        name_hits: list[str] = []
        for i in range(16, min(n, 80)):
            t = r.pages[i].extract_text() or ""
            for raw in t.splitlines():
                s = raw.strip()
                if 3 <= len(s) <= 48 and re.match(r"^[A-Z][A-Za-z' /-]+$", s):
                    if s.lower() not in {
                        "contents",
                        "introduction",
                        "appendix",
                        "index",
                        "credits",
                        "open game license",
                    }:
                        name_hits.append(f"p{i + 1}: {s}")
        if name_hits:
            lines.append("--- heading-like lines (sample) ---")
            # unique preserve order
            seen: set[str] = set()
            kept = []
            for h in name_hits:
                key = h.split(": ", 1)[-1].lower()
                if key in seen:
                    continue
                seen.add(key)
                kept.append(h)
            lines.extend(kept[:80])
        lines.append("")
    OUT.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {OUT} ({OUT.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
