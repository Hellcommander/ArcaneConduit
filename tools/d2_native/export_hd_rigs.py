"""Stage rigged HD intermediates with original animation banks and all LODs."""
import argparse
import json
from pathlib import Path

import creature_glb
from source import D, ROOT, CONTENT
from hd_references import inventory


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mod", choices=sorted(CONTENT))
    parser.add_argument("--out", type=Path, default=ROOT / "Build/D2HD/Converted")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    results = {}
    for mod, rows in inventory(D).items():
        if args.mod and mod != args.mod:
            continue
        for row in rows:
            if row["kind"] != "character":
                continue
            folder = (D / mod / row["model"]).parent
            if folder.name in results:
                raise ValueError(f"Duplicate character name {folder.name}")
            creature_glb.main([str(folder), "--out", str(args.out)])
            report = json.loads((args.out / (folder.name + ".json")).read_bytes())
            results[folder.name] = dict(mod=mod, joints=report["joints"],
                clips=len(report["clips"]), lods=len(report["lods"]),
                skeleton=row["skeleton"], animations=row["animations"], albedo=report["albedo"])
    target = args.out.parent / ((args.mod or "all") + ".rigs.json")
    target.write_text(json.dumps(results, indent=2) + "\n", encoding="utf8")
    print(len(results), "characters,", sum(r["lods"] for r in results.values()), "rigged GLBs")


if __name__ == "__main__":
    main()
