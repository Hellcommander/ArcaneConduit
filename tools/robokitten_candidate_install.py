"""Install the new-body Robo-Kitten set (Build/RoboKitten-Smooth/Mod) into its MO2 mod folder.

Only on the user's word, and only with the game closed. What it does:

    1. backup     the whole mod folder is copied to Build/RoboKitten-Smooth/Backup-<time>/ first
    2. install    every file of the set replaces its counterpart in the mod (written beside it, then swapped in)
    3. stale      loose files under the mod's meshes/ and geometries/ that the new set does not have are removed
                  (the old tail-aim poses, the old body mesh): they are in the backup. Scripts, SFSE, textures the
                  set does not name and meta.ini are left alone.
    4. verify     every installed file is read back and compared with the set

    python ArcaneConduit/tools/robokitten_candidate_install.py --plan              what would change
    python ArcaneConduit/tools/robokitten_candidate_install.py --apply             back up, install, verify
    python ArcaneConduit/tools/robokitten_candidate_install.py --restore <backup>  put a backup back
"""
from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path[:0] = [str(HERE), str(ROOT / "SFMAG" / "tools"), str(ROOT)]
import sfpaths  # noqa: E402

STALE_TOPS = ("meshes", "geometries")


def game_running() -> bool:
    out = subprocess.run(["tasklist", "/FI", "IMAGENAME eq Starfield.exe", "/NH"], capture_output=True, text=True, check=False)
    return "Starfield.exe" in out.stdout


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def tree(folder: Path) -> dict[str, Path]:
    """Files of a folder by lower-case relative path (Windows paths: the mod uses 'meshes', the set 'Meshes')."""
    return {p.relative_to(folder).as_posix().lower(): p for p in folder.rglob("*") if p.is_file()}


def place(mod: Path, rel: str) -> Path:
    """Where `rel` goes in the mod, reusing the mod's own spelling of folders that already exist."""
    at = mod
    for part in Path(rel).parts:
        match = next((c for c in at.iterdir() if c.name.lower() == part.lower()), None) if at.is_dir() else None
        at = match if match is not None else at / part
    return at


def copy_tree(src: Path, dst: Path) -> int:
    n = 0
    for rel, p in tree(src).items():
        out = dst / p.relative_to(src)
        out.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(p, out)
        n += 1
    return n


KITTEN_DIRS = ("Meshes/Actors/RoboKitten", "Materials/Actors/RoboKitten", "Textures/RoboKitten")


def kitten_files(base: Path, new: dict[str, Path]) -> dict[str, Path]:
    """The kitten's files under a Data-shaped folder: everything in its own folders, the files the set names, and
    the body meshes its own models name (old ones included)."""
    import re

    found = {}
    for top in KITTEN_DIRS:
        folder = base / top
        if folder.is_dir():
            found.update({p.relative_to(base).as_posix().lower(): p for p in folder.rglob("*") if p.is_file()})
    for rel in new:
        if (base / rel).is_file():
            found[rel] = base / rel
    keys = set()
    for rel, p in list(found.items()):
        if rel.endswith(".nif"):
            keys.update(m.decode().replace("\\", "/") for m in re.findall(rb"[0-9a-f]{20}\\[0-9a-f]{20}", p.read_bytes()))
    for key in keys:
        mesh = base / "geometries" / (key + ".mesh")
        if mesh.is_file():
            found[mesh.relative_to(base).as_posix().lower()] = mesh
    return found


def install_to_data(root: Path, apply: bool) -> int:
    """The new kitten replaces the old one in the game's Data (user, 2026-12-10: 'you shouldnt be installing to the
    repair mod, its meant to replace the old version'). The set goes in through tools/install_build.py (the only
    tool that writes Data), pointed at the set as its stage; before that every kitten file Data holds is copied to
    a backup, and afterwards the loose kitten files the set does not have (old clips, old body meshes) are taken
    out, so nothing of the old kitten is left beside the new one. Build/Data, the main stage, gets the same files
    and the same pruning: otherwise the next plain install_build.py run would put the old kitten back."""
    src = root / "Mod"
    new = tree(src)
    if "arcaneconduit_robokitten - main.ba2" not in new:
        print(f"no set in {src}: run robokitten_candidate_pack.py", file=sys.stderr)
        return 1
    data, stage = sfpaths.DATA, sfpaths.STAGE
    report = {}
    for label, base in (("Data", data), ("Build/Data", stage)):
        have = kitten_files(base, new)
        report[label] = (have, [rel for rel in have if rel not in new],
                         [rel for rel in new if rel not in have or digest(new[rel]) != digest(have[rel])])
        print(f"{label:11s} {len(have)} kitten files; {len(report[label][2])} to write, {len(report[label][1])} stale to remove")
    if not apply:
        print("plan only: nothing was changed" + ("  (Starfield is running: applying would refuse)" if game_running() else ""))
        return 0
    stamp = time.strftime("%Y%m%d-%H%M%S")
    for label, base in (("Data", data), ("Build/Data", stage)):
        have = report[label][0]
        backup = root / f"{label.replace('/', '')}Backup-{stamp}"
        for rel, p in have.items():
            out = backup / p.relative_to(base)
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(p, out)
        wrong = [rel for rel, p in have.items() if digest(p) != digest(backup / p.relative_to(base))]
        if wrong:
            print(f"{label}: backup does not match ({len(wrong)} files): nothing installed", file=sys.stderr)
            return 1
        print(f"backup       {label}: {len(have)} files -> {backup}")
    done = subprocess.run([sys.executable, "-B", str(sfpaths.GAME_ROOT / "tools" / "install_build.py"), "--stage", str(src), "--apply"],
                          capture_output=True, text=True, check=False)
    tail = [ln for ln in done.stdout.splitlines() if ln.strip()][-3:]
    print("install_build: " + " | ".join(tail))
    if done.returncode:
        print(f"install_build.py stopped ({done.returncode}): {done.stderr.strip()[-400:]}", file=sys.stderr)
        return done.returncode
    for rel, p in new.items():                       # the main stage holds the same set
        dest = place(stage, rel)
        dest.parent.mkdir(parents=True, exist_ok=True)
        if not dest.is_file() or digest(dest) != digest(p):
            shutil.copy2(p, dest)
    ok = True
    for label, base in (("Data", data), ("Build/Data", stage)):
        have, stale, _write = report[label]
        for rel in stale:
            have[rel].unlink()
        for top in (*KITTEN_DIRS, "geometries"):
            folder = base / top
            if folder.is_dir():
                for sub in sorted((p for p in folder.rglob("*") if p.is_dir()), key=lambda p: -len(p.parts)):
                    if not any(sub.iterdir()):
                        sub.rmdir()
        after = kitten_files(base, new)
        bad = [rel for rel in new if rel not in after or digest(new[rel]) != digest(after[rel])]
        extra = [rel for rel in after if rel not in new]
        ok = ok and not bad and not extra
        print(f"verify       {label}: {len(new) - len(bad)} of {len(new)} files match the set; {len(stale)} stale removed"
              + (f"; DIFFER {bad[:4]}" if bad else "") + (f"; still extra {extra[:4]}" if extra else ""))
    print(f"undo         copy the two backup folders of {stamp} back over Data and Build/Data (game closed)")
    return 0 if ok else 1


def main(argv: list[str] | None = None) -> int:
    import kitten_gaits

    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", type=Path, default=sfpaths.GAME_ROOT / "Build" / "RoboKitten-Smooth")
    ap.add_argument("--mod", type=Path, default=kitten_gaits.MOD, help="the kitten's MO2 mod folder")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--plan", action="store_true")
    mode.add_argument("--apply", action="store_true")
    mode.add_argument("--restore", type=Path, metavar="BACKUP")
    mode.add_argument("--data-plan", action="store_true", help="what installing into the game's Data would change")
    mode.add_argument("--data-apply", action="store_true", help="replace the old kitten in the game's Data (and Build/Data)")
    args = ap.parse_args(argv)
    mod, root = args.mod, args.root.resolve()
    if args.data_plan or args.data_apply:
        if args.data_apply and game_running():
            print("Starfield is running: close the game first", file=sys.stderr)
            return 2
        return install_to_data(root, args.data_apply)
    if not mod.is_dir():
        print(f"no mod folder {mod}", file=sys.stderr)
        return 1
    if not args.plan and game_running():
        print("Starfield is running: close the game first (its archives are open and cannot be replaced)", file=sys.stderr)
        return 2

    if args.restore:
        back = args.restore.resolve()
        if not (back / "meta.ini").is_file():
            print(f"{back} is not a backup of the mod folder", file=sys.stderr)
            return 1
        old, now = tree(back), tree(mod)
        for rel, p in now.items():
            if rel not in old:
                p.unlink()
        n = copy_tree(back, mod)
        bad = [rel for rel, p in old.items() if digest(p) != digest(place(mod, rel))]
        print(f"restored {n} files from {back}; {len(now.keys() - old.keys())} newer files removed; "
              f"{'all match the backup' if not bad else f'{len(bad)} DIFFER: {bad[:5]}'}")
        return 1 if bad else 0

    src = root / "Mod"
    new, have = tree(src), tree(mod)
    if "arcaneconduit_robokitten - main.ba2" not in new:
        print(f"no set in {src}: run robokitten_candidate_pack.py", file=sys.stderr)
        return 1
    changed = [rel for rel in new if rel not in have or digest(new[rel]) != digest(have[rel])]
    stale = [rel for rel in have if rel not in new and rel.split("/", 1)[0] in STALE_TOPS]
    kept = [rel for rel in have if rel not in new and rel not in stale]
    print(f"set          {len(new)} files in {src}")
    print(f"mod          {len(have)} files in {mod}")
    print(f"to write     {len(changed)} (new or different); {len(new) - len(changed)} already identical")
    print(f"to remove    {len(stale)} stale loose files (e.g. {', '.join(sorted(stale)[:3])})")
    print(f"left alone   {len(kept)}: {', '.join(sorted(kept))}")
    if args.plan:
        print("plan only: nothing was changed" + ("  (Starfield is running: --apply would refuse)" if game_running() else ""))
        return 0

    backup = root / f"Backup-{time.strftime('%Y%m%d-%H%M%S')}"
    n = copy_tree(mod, backup)
    wrong = [rel for rel, p in have.items() if digest(p) != digest(backup / p.relative_to(mod))]
    if wrong:
        print(f"backup does not match the mod ({len(wrong)} files): nothing installed", file=sys.stderr)
        return 1
    print(f"backup       {n} files -> {backup}")
    for rel in changed:
        dest = place(mod, rel)
        dest.parent.mkdir(parents=True, exist_ok=True)
        tmp = dest.with_name(dest.name + ".installing")
        shutil.copy2(new[rel], tmp)
        tmp.replace(dest)
    for rel in stale:
        have[rel].unlink()
    for top in STALE_TOPS:                      # empty folders left behind by the removals
        base = place(mod, top)
        if base.is_dir():
            for folder in sorted((p for p in base.rglob("*") if p.is_dir()), key=lambda p: -len(p.parts)):
                if not any(folder.iterdir()):
                    folder.rmdir()
    after = tree(mod)
    bad = [rel for rel in new if rel not in after or digest(new[rel]) != digest(after[rel])]
    left = [rel for rel in stale if rel in after]
    print(f"installed    {len(changed)} written, {len(stale)} stale removed")
    print(f"verify       {len(new) - len(bad)} of {len(new)} files match the set" + (f"; DIFFER: {bad[:5]}" if bad else "")
          + (f"; stale still there: {left[:5]}" if left else ""))
    print(f"undo         python ArcaneConduit/tools/robokitten_candidate_install.py --restore \"{backup}\"")
    return 1 if bad or left else 0


if __name__ == "__main__":
    raise SystemExit(main())
