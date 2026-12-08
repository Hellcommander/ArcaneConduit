"""Generate real Conduit piece art: SD still -> TRELLIS -> export-conduit-weapon.

  python build_conduit_parts.py              # all missing conduit_piece jobs
  python build_conduit_parts.py --id weap_conduit_grip
  python build_conduit_parts.py --skip-generate   # prep+export only if GLB exists
"""

from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
CATALOG = Path(__file__).resolve().parent / "fx_catalog.json"
PIPELINE = ROOT / "SFMAG" / "tools" / "asset_pipeline.py"
JOBS = ROOT / "SFMAG" / "dist" / "jobs"
PYTHON = sys.executable
LOG = Path(__file__).resolve().parent / "conduit_parts_build.log"

# Skip full gun pieces already shipped with unique CPA unless --force.
DEFAULT_IDS = (
	"weap_conduit_grip",
	"weap_conduit_cell",
	"weap_conduit_mag",
	"weap_conduit_weave",
	"weap_conduit_rods",
	"weap_conduit_focus",
)


def _log(msg: str) -> None:
	line = f"{time.strftime('%H:%M:%S')} {msg}"
	print(line, flush=True)
	with LOG.open("a", encoding="utf-8") as fh:
		fh.write(line + "\n")


def _pipeline(args: list[str], timeout: int = 3600) -> tuple[int, str]:
	cmd = [PYTHON, str(PIPELINE), *args]
	proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
	out = (proc.stdout or "") + (proc.stderr or "")
	return proc.returncode, out


def _catalog_entries(want: set[str] | None) -> list[dict]:
	data = json.loads(CATALOG.read_text(encoding="utf-8"))
	out = []
	for entry in data.get("jobs") or []:
		if entry.get("kind") != "weapon" or not entry.get("conduit_piece"):
			continue
		ident = entry["id"]
		if want is not None and ident not in want:
			continue
		out.append(entry)
	return out


def _installed_mesh_bytes(nif: Path) -> int:
	"""Starfield NIFs are tiny; real art lives in Data/geometries/<hash>/<hash>.mesh."""
	if not nif.is_file():
		return 0
	try:
		text = nif.read_bytes().decode("latin-1", errors="ignore")
	except OSError:
		return 0
	import re

	m = re.search(r"([0-9a-f]{20})\\([0-9a-f]{20})", text)
	if not m:
		return 0
	mesh = ROOT / "Data" / "geometries" / m.group(1) / f"{m.group(2)}.mesh"
	return mesh.stat().st_size if mesh.is_file() else 0


def run_one(entry: dict, *, skip_generate: bool, force: bool, seed: int) -> str:
	ident = entry["id"]
	piece = entry["conduit_piece"]
	job = JOBS / ident
	glb = job / "input" / "model.glb"
	prep = job / "prep" / "model_prep.glb"
	nif = ROOT / "Data" / "Meshes" / "ArcaneConduit" / f"{entry['name']}.nif"

	# Stub cubes ship ~420 B .mesh payloads; real TRELLIS pieces are >> 5 KB.
	mesh_bytes = _installed_mesh_bytes(nif)
	if mesh_bytes > 5000 and not force:
		_log(f"[skip] {ident} already installed ({mesh_bytes} B mesh)")
		return "ok"

	if not skip_generate or not glb.is_file():
		_log(f"[gen] {ident} piece={piece}")
		gen_args = [
			"generate",
			"--job",
			ident,
			"--kind",
			"weapon",
			"--piece",
			entry.get("piece") or piece,
			"--prompt",
			entry["prompt"],
			"--seed",
			str(seed),
			"--autostart",
		]
		code, out = _pipeline(gen_args, timeout=7200)
		# One retry: SD often fails if a dead TRELLIS holder starved the GPU lock.
		if code != 0 and ("timed out" in out or "actively refused" in out or "GPU-HUB" in out):
			_log(f"[retry] {ident} generate after GPU/SD contention")
			time.sleep(5)
			code, out = _pipeline(gen_args, timeout=7200)
		(LOG.parent / "conduit_parts_last.txt").write_text(out[-20000:], encoding="utf-8")
		if code != 0:
			_log(f"[fail] {ident} generate exit {code}\n{out[-1500:]}")
			return "fail"
	else:
		_log(f"[skip-gen] {ident} using existing {glb.name}")

	_log(f"[prep] {ident}")
	code, out = _pipeline(["prep", "--job", ident, "--hard-surface"])
	if code != 0:
		_log(f"[fail] {ident} prep exit {code}\n{out[-1200:]}")
		return "fail"

	_log(f"[export] {ident} -> conduit_piece={piece}")
	export = [
		"export-conduit-weapon",
		"--job",
		ident,
		"--name",
		entry["name"],
		"--piece",
		piece,
		"--install-data",
	]
	if entry.get("material"):
		export += ["--material", entry["material"]]
	code, out = _pipeline(export)
	(LOG.parent / "conduit_parts_last.txt").write_text(out[-20000:], encoding="utf-8")
	if code != 0:
		_log(f"[fail] {ident} export exit {code}\n{out[-1500:]}")
		return "fail"

	_log(f"[ok] {ident} installed {nif}")
	return "ok"


def main() -> int:
	ap = argparse.ArgumentParser(description=__doc__)
	ap.add_argument("--id", action="append", dest="ids", help="job id (repeatable)")
	ap.add_argument("--skip-generate", action="store_true")
	ap.add_argument("--force", action="store_true")
	ap.add_argument("--seed", type=int, default=42)
	args = ap.parse_args()

	want = set(args.ids) if args.ids else set(DEFAULT_IDS)
	entries = _catalog_entries(want)
	if not entries:
		print(f"no matching weapon jobs in {CATALOG}", file=sys.stderr)
		return 2

	_log(f"=== conduit parts build ({len(entries)} jobs) ===")
	results: dict[str, str] = {}

	def _run(entry: dict, *, force: bool, seed: int) -> str:
		try:
			return run_one(
				entry,
				skip_generate=args.skip_generate,
				force=force,
				seed=seed,
			)
		except subprocess.TimeoutExpired:
			_log(f"[fail] {entry['id']} timeout")
			return "timeout"
		except Exception as exc:  # noqa: BLE001
			_log(f"[fail] {entry['id']} {exc}")
			return "error"

	for entry in entries:
		results[entry["id"]] = _run(
			entry,
			force=args.force,
			seed=args.seed + abs(hash(entry["id"])) % 1000,
		)

	# Second pass: GPU/SD contention often kills the first generate attempt.
	retry = [e for e in entries if results.get(e["id"]) not in ("ok",)]
	if retry and not args.skip_generate:
		_log(f"=== retry {len(retry)} failed job(s) ===")
		for entry in retry:
			results[entry["id"]] = _run(
				entry,
				force=True,
				seed=args.seed + 17 + abs(hash(entry["id"])) % 1000,
			)

	ok = sum(1 for v in results.values() if v == "ok")
	_log(f"=== done {ok}/{len(results)} ok ===")
	for k, v in results.items():
		_log(f"  {k}: {v}")
	return 0 if ok == len(results) else 1


if __name__ == "__main__":
	raise SystemExit(main())
