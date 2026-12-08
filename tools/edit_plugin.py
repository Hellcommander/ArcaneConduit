"""Patch the live CK plugin in place. Does not remake it from factories.

    python ArcaneConduit/tools/edit_plugin.py info
    python ArcaneConduit/tools/edit_plugin.py set-tes4 --small --author Arendeth
    python ArcaneConduit/tools/edit_plugin.py set-tes4 --plugin Data/SFMAG.esm --small
    python ArcaneConduit/tools/edit_plugin.py compact --small
    python ArcaneConduit/tools/edit_plugin.py compact --small --dry-run
    python ArcaneConduit/tools/edit_plugin.py sort
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from plugin_doc import PluginDocument, resolve_plugin  # noqa: E402
from sfplugin import TES4_FLAG_MASTER, TES4_FLAG_MEDIUM, TES4_FLAG_SMALL, validate_plugin  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def _flags(doc: PluginDocument) -> str:
    bits = []
    if doc.tes4_rec.flags & TES4_FLAG_MASTER:
        bits.append("Master")
    if doc.tes4_rec.flags & TES4_FLAG_SMALL:
        bits.append("Small")
    if doc.tes4_rec.flags & TES4_FLAG_MEDIUM:
        bits.append("Medium")
    return "+".join(bits) or "none"


def cmd_info(doc: PluginDocument) -> int:
    ids = doc.object_ids()
    prefix = doc.local_prefix()
    n = sum(1 for _ in doc.iter_records())
    print(f"{doc.path}")
    print(f"  flags     {_flags(doc)}  ({doc.tes4_rec.flags:#x})")
    print(f"  author    {doc.tes4.author!r}")
    print(f"  masters   {doc.tes4.masters}")
    print(f"  records   {n}  HEDR.count={doc.tes4.record_count}  next={doc.next_object_id():#x}")
    if ids:
        lo, hi = min(ids), max(ids)
        span = hi - lo + 1
        print(
            f"  local     prefix={prefix:02X}  object {lo:#x}..{hi:#x}  "
            f"unique={len(ids)}  span={span}  gaps={span - len(ids)}"
        )
        over = sum(1 for i in ids if i > 0xFFF)
        print(f"  small     {n} records need 12-bit IDs; {over} currently above 0xFFF")
        if n <= 0xFFF:
            print(f"  compact   fits small from 0x001..{n:#x}" + ("" if start_ok(n) else ""))
    return 0


def start_ok(n: int) -> bool:
    return n <= 0xFFF


def cmd_set_tes4(doc: PluginDocument, args: argparse.Namespace) -> int:
    if args.small and args.medium:
        print("cannot set both --small and --medium")
        return 2
    ids = doc.object_ids()
    if args.small and ids and max(ids) > 0xFFF:
        print(
            f"object IDs run to {max(ids):#x}; small needs <= 0xFFF. "
            "Run: python ArcaneConduit/tools/edit_plugin.py compact --small"
        )
        return 1
    doc.set_tes4(small=args.small, medium=args.medium, author=args.author)
    dest = doc.save()
    print(f"patched TES4 flags={_flags(doc)} author={doc.tes4.author!r} -> {dest}")
    return 0


def cmd_compact(doc: PluginDocument, args: argparse.Namespace) -> int:
    if not args.small and not args.medium:
        print("compact requires --small or --medium")
        return 2
    ids = doc.object_ids()
    n = len(ids)
    print(
        f"compact {'small' if args.small else 'medium'}: {n} local records "
        f"{min(ids):#x}..{max(ids):#x} -> "
        f"{'FE000001' if args.small else 'FD000800'}.."
    )
    if args.dry_run:
        if args.small:
            print(f"  would assign FE000001..FE{n:06X} and set Small+Master")
        else:
            print(f"  would assign FD000800..FD{0x800 + n - 1:06X} and set Medium+Master")
        print("  --dry-run: nothing written")
        return 0
    remap = doc.compact(small=args.small, medium=args.medium)
    dest = doc.save(Path(args.output) if args.output else None)
    print(f"rewrote {len(remap)} FormIDs -> {dest}  ({dest.stat().st_size:,} bytes)")
    problems = validate_plugin(dest)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    if problems:
        print(f"VALIDATION FAILED {summary}")
        for p in problems:
            print(f"  - {p}")
        return 1
    print(f"validation OK  {summary}")
    print("CK resave is still required so TESFile rewrites the plugin clean.")
    return 0


def cmd_sort(doc: PluginDocument) -> int:
    before = " ".join(g.label[:4].decode("latin1") for g in doc.tops if g.group_type == 0)
    doc.sort_groups()
    after = " ".join(g.label[:4].decode("latin1") for g in doc.tops if g.group_type == 0)
    dest = doc.save()
    print(f"sorted groups -> {dest}")
    print(f"  before {before}")
    print(f"  after  {after}")
    print("Do not use CK Sort Records. File → Save is enough after this.")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--plugin", help="plugin path (default: Data/ArcaneConduit.esp then .esm)")
    sub = ap.add_subparsers(dest="cmd", required=True)

    sub.add_parser("info", help="TES4 flags, FormID span, small-master fit")

    p_tes4 = sub.add_parser("set-tes4", help="restore Small/Medium bit in place (no remint)")
    p_tes4.add_argument("--small", action="store_true")
    p_tes4.add_argument("--medium", action="store_true")
    p_tes4.add_argument("--author")

    p_c = sub.add_parser("compact", help="pack local FormIDs into the small/medium window")
    p_c.add_argument("--small", action="store_true")
    p_c.add_argument("--medium", action="store_true")
    p_c.add_argument("--dry-run", action="store_true")
    p_c.add_argument("--output", help="write to this path instead of overwriting")

    sub.add_parser("sort", help="CELL/WRLD last so CK Sort Records is not needed")

    args = ap.parse_args()
    path = resolve_plugin(args.plugin)
    if not path.is_file():
        print(f"no plugin at {path}")
        return 1
    doc = PluginDocument.load(path)
    if args.cmd == "info":
        return cmd_info(doc)
    if args.cmd == "set-tes4":
        return cmd_set_tes4(doc, args)
    if args.cmd == "compact":
        return cmd_compact(doc, args)
    if args.cmd == "sort":
        return cmd_sort(doc)
    print(f"unknown command {args.cmd}")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
