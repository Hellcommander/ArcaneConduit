"""Check the live Conduit weapon set. Use --stage DIR to prepare a corrected BA2 in an empty stage."""
import argparse
from pathlib import Path
import re

import ba2_pack

ROOT = Path(__file__).resolve().parents[2]
ARCHIVE = "ArcaneConduit - Main.ba2"
GEOMETRY = re.compile(rb"([0-9a-f]{20})[\\/]([0-9a-f]{20})", re.I)


def weapon_set(data):
    parts = {}
    for path in (data / "Meshes/ArcaneConduit").glob("weap_conduit*.nif"):
        nif = path.read_bytes()
        name = path.relative_to(data).as_posix().lower()
        parts[name] = nif
        if name.endswith("/weap_conduit.nif"):
            for group in (b"ArcStock_frame", b"ArcKit_sling"):
                if group not in nif:
                    raise ValueError(f"Missing {group!r} in {path}")
        for folder, stem in GEOMETRY.findall(nif):
            mesh = f"geometries/{folder.decode()}/{stem.decode()}.mesh".lower()
            if mesh not in parts:
                parts[mesh] = (data / mesh).read_bytes()
    if "meshes/arcaneconduit/weap_conduit.nif" not in parts or not any(
        key.endswith(".mesh") for key in parts
    ) or not all(parts.values()):
        raise ValueError("Incomplete weapon assets")
    return parts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path)
    parser.add_argument("--source", type=Path, default=ROOT / "Data" / ARCHIVE)
    args = parser.parse_args()
    assets = weapon_set(ROOT / "Data")
    entries = {}
    for name, blob in ba2_pack.read(args.source):
        key = name.lower().replace("\\", "/")
        if key in entries:
            raise ValueError(f"Duplicate archive entry {name}")
        if key.startswith("meshes/arcaneconduit/weap_conduit") and key.endswith(".nif") and key not in assets:
            raise ValueError(f"Missing loose model {name}")
        entries[key] = (name, blob)
    changed = 0
    for key, blob in assets.items():
        name, old = entries.get(key, (key, None))
        if blob != old:
            if old is not None and key.endswith(".mesh"):
                raise ValueError(f"Conflicting geometry at {key}")
            changed += 1
            entries[key] = (name, blob)
    print(f"{len(assets)} weapon assets checked, {changed} missing or stale")
    if not args.stage:
        return int(changed > 0)
    out = args.stage / ARCHIVE
    if out.exists() or out.resolve().is_relative_to((ROOT / "Data").resolve()):
        raise ValueError("Choose a fresh stage outside live Data")
    hashes = set()
    for key in entries:
        folder, _, filename = key.rpartition("/")
        stem, _, ext = filename.rpartition(".")
        record = ba2_pack.bscrc(stem), ext[:4], ba2_pack.bscrc(folder.replace("/", "\\"))
        if record in hashes:
            raise ValueError(f"BA2 hash collision at {key}")
        hashes.add(record)
    expected = sorted(entries.values())
    out.parent.mkdir(parents=True, exist_ok=True)
    ba2_pack.write(expected, out)
    if ba2_pack.read(out) != expected or ba2_pack.check(out):
        raise ValueError(f"Verification failed for {out}")
    print(f"Verified {len(expected)} entries in {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
