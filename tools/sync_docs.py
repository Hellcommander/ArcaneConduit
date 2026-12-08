"""Rewrite the FormIDs quoted in CK-RECORDS.md and README.md to match the build.

Records are numbered sequentially at build time, so adding a single spell to the
catalog shifts every later ID and silently rots the reference docs. `verify.py`
catches that; this is the other half, so the fix is not a hand edit of hex
values every time the catalog grows.

    python tools/sync_docs.py
    python tools/sync_docs.py --dry-run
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

sys.path.insert(0, str(Path(__file__).parent))

from plugin_doc import resolve_plugin  # noqa: E402
from sfplugin import iter_records  # noqa: E402

ROOT = sfpaths.GAME_ROOT
DOCS = [
	ROOT / "ArcaneConduit" / "CK-RECORDS.md",
	ROOT / "ArcaneConduit" / "README.md",
]

IDENT = r"(?:Arc_\w+|co_Arc_\w+|ma_Arc_\w+|ap_Arc_\w+|KW_\w+)"
HEX = r"(?:(?:01|FE)[0-9A-Fa-f]{6})"


def rewrite(text: str, by_edid: dict[str, int]) -> tuple[str, list[tuple[str, str, str]], set[str]]:
	fixed: list[tuple[str, str, str]] = []
	unknown: set[str] = set()

	def replace(edid: str, old: str) -> str:
		want = by_edid.get(edid)
		if want is None:
			unknown.add(edid)
			return old
		new = f"{want:08X}"
		if new.upper() != old.upper():
			fixed.append((edid, old, new))
		return new

	def range_for(prefix: str) -> tuple[int, int] | None:
		ids = [fid for edid, fid in by_edid.items() if edid.startswith(prefix)]
		if not ids:
			return None
		return min(ids), max(ids)

	# `EditorID` (`HEX`) -- headings.
	text = re.sub(
		rf"`({IDENT})`(\s*\(`)({HEX})(`\))",
		lambda m: f"`{m[1]}`{m[2]}{replace(m[1], m[3])}{m[4]}",
		text,
	)
	# `EditorID` | `HEX` -- CK-RECORDS table rows.
	text = re.sub(
		rf"`({IDENT})`(\s*\|\s*`)({HEX})(`)",
		lambda m: f"`{m[1]}`{m[2]}{replace(m[1], m[3])}{m[4]}",
		text,
	)
	# `HEX` | SIG | `EditorID` -- README summary table.
	text = re.sub(
		rf"`({HEX})`(\s*\|\s*[A-Z]{{4}}\s*\|\s*`)({IDENT})(`)",
		lambda m: f"`{replace(m[3], m[1])}`{m[2]}{m[3]}{m[4]}",
		text,
	)
	# `HEX` -> `EditorID` -- cross-references. The arrow is a real U+2192.
	text = re.sub(
		rf"`({HEX})`(\s*\u2192\s*`)(\w+)(`)",
		lambda m: f"`{replace(m[3], m[1])}`{m[2]}{m[3]}{m[4]}",
		text,
	)
	# `HEX`–`HEX` | SIG | `Prefix_*` -- README range rows (extra backticks allowed).
	def range_sub(m: re.Match[str]) -> str:
		prefix = m[5]
		span = range_for(prefix)
		if span is None:
			unknown.add(prefix + "*")
			return m[0]
		lo, hi = span
		old_lo, old_hi = m[1], m[3]
		if f"{lo:08X}" != old_lo.upper() or f"{hi:08X}" != old_hi.upper():
			fixed.append((prefix + "*", f"{old_lo}-{old_hi}", f"{lo:08X}-{hi:08X}"))
		return f"`{lo:08X}`{m[2]}`{hi:08X}`{m[4]}{prefix}*{m[6]}"

	text = re.sub(
		rf"`+({HEX})`(\s*[–-]\s*`+)({HEX})`([^`]*`)({IDENT})\*(`)",
		range_sub,
		text,
	)
	return text, fixed, unknown


def main(argv: list[str]) -> int:
	dry = "--dry-run" in argv

	plugin = resolve_plugin()
	if not plugin.is_file():
		print(f"!! {plugin} not found -- build the plugin first")
		return 1

	by_edid = {r.editor_id: r.form_id for r in iter_records(plugin) if r.editor_id}
	any_fixed = False
	any_unknown = False

	for doc in DOCS:
		if not doc.is_file():
			print(f"!! {doc} missing")
			any_unknown = True
			continue
		text, fixed, unknown = rewrite(doc.read_text(encoding="utf-8"), by_edid)
		print(f"{doc.name}:")
		if not fixed:
			print("  all cited FormIDs already match the build")
		for edid, old, new in fixed:
			print(f"  {edid:28} {old} -> {new}")
		for edid in sorted(unknown):
			print(f"  !! {edid} is cited but not in the built plugin")
			any_unknown = True
		if fixed:
			any_fixed = True
			if not dry:
				doc.write_text(text, encoding="utf-8")
				print(f"  rewrote {len(fixed)} citation(s)")
			else:
				print(f"  {len(fixed)} citation(s) would change (dry run)")

	if not any_fixed and not any_unknown:
		return 0
	return 1 if any_unknown else 0


if __name__ == "__main__":
	raise SystemExit(main(sys.argv[1:]))
