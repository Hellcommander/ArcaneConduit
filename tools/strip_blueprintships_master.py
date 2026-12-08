"""Strip BlueprintShips-*.esm from plugin master lists.

Creation Kit auto-adds BlueprintShips-Starfield.esm. Blueprint plugins load
after regular plugins, so that master is not a usable dependency. Official
Bethesda files are left alone.

Safe remap: record headers, GRUP FormID labels, ONAM, 4-byte FormID
subrecords, CTDA parameters, KWDA, and VMAD object properties. Numeric
values that only *look* like BlueprintShips FormIDs (OMOD DATA, Papyrus
strings) are not retargeted.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import argparse
import shutil
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from sfplugin import (  # noqa: E402
    FLAG_COMPRESSED,
    GRUP_HEADER_SIZE,
    HEADER_SIZE,
    Sub,
    compress,
    decompress,
    encode_subs,
    parse_subs,
    parse_tes4,
    read_tes4,
    read_zstring,
    validate_plugin,
)

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
BACKUP = ROOT / "_backup_strip_blueprintships"

OFFICIAL = {
    "starfield.esm",
    "shatteredspace.esm",
    "constellation.esm",
    "oldmars.esm",
    "blueprintships-starfield.esm",
    "blueprintships-sfbgs050.esm",
}

FID_GRUP_TYPES = {1, 6, 7, 8, 9, 10}

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")


def is_blueprintships(name: str) -> bool:
    return name.lower().startswith("blueprintships")


def plugin_paths() -> list[Path]:
    return sorted(
        (
            p
            for p in DATA.iterdir()
            if p.is_file() and p.suffix.lower() in {".esm", ".esp", ".esl"}
        ),
        key=lambda p: p.name.lower(),
    )


def is_formid_prefix(p: int, nmasters: int, small: bool, medium: bool) -> bool:
    if small and p == 0xFE:
        return False
    if medium and p == 0xFD:
        return False
    if p < nmasters:
        return True
    return (not small) and (not medium) and p == nmasters


def remap_fid(
    fid: int, removed: set[int], nmasters: int, small: bool, medium: bool
) -> int:
    """Shift masters after a removed entry. Do not rewrite the removed prefix."""
    p = (fid >> 24) & 0xFF
    if not is_formid_prefix(p, nmasters, small, medium):
        return fid
    if p in removed:
        return fid
    shift = sum(1 for r in removed if r < p)
    if not shift:
        return fid
    return ((p - shift) << 24) | (fid & 0x00FFFFFF)


def patch_u32(buf: bytearray, off: int, remap) -> int:
    fid = struct.unpack_from("<I", buf, off)[0]
    new = remap(fid)
    if new == fid:
        return 0
    struct.pack_into("<I", buf, off, new)
    return 1


def _rd_wstr(buf: bytes, pos: int, end: int) -> int:
    if pos + 2 > end:
        raise ValueError("wstring header")
    ln = struct.unpack_from("<H", buf, pos)[0]
    pos += 2
    if pos + ln > end:
        raise ValueError("wstring body")
    return pos + ln


def _patch_script_object(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> tuple[int, int]:
    if pos + 8 > end:
        raise ValueError("script object")
    fid_off = pos + 4 if obj_format == 2 else pos
    n = patch_u32(buf, fid_off, remap)
    return pos + 8, n


def _patch_prop_value(
    buf: bytearray, pos: int, end: int, ptype: int, obj_format: int, remap
) -> tuple[int, int]:
    changed = 0
    if ptype == 0 or ptype == 6:
        return pos, 0
    if ptype == 1:
        pos, n = _patch_script_object(buf, pos, end, obj_format, remap)
        return pos, n
    if ptype == 2:
        return _rd_wstr(buf, pos, end), 0
    if ptype in (3, 4):
        if pos + 4 > end:
            raise ValueError("int/float prop")
        return pos + 4, 0
    if ptype == 5:
        if pos + 1 > end:
            raise ValueError("bool prop")
        return pos + 1, 0
    if ptype == 7:
        return _patch_struct(buf, pos, end, obj_format, remap)
    if ptype == 11:
        if pos + 4 > end:
            raise ValueError("object array count")
        count = struct.unpack_from("<I", buf, pos)[0]
        pos += 4
        for _ in range(count):
            pos, n = _patch_script_object(buf, pos, end, obj_format, remap)
            changed += n
        return pos, changed
    if ptype == 12:
        if pos + 4 > end:
            raise ValueError("string array count")
        count = struct.unpack_from("<I", buf, pos)[0]
        pos += 4
        for _ in range(count):
            pos = _rd_wstr(buf, pos, end)
        return pos, 0
    if ptype in (13, 14):
        if pos + 4 > end:
            raise ValueError("numeric array count")
        count = struct.unpack_from("<I", buf, pos)[0]
        pos += 4
        pos += 4 * count
        if pos > end:
            raise ValueError("numeric array body")
        return pos, 0
    if ptype == 15:
        if pos + 4 > end:
            raise ValueError("bool array count")
        count = struct.unpack_from("<I", buf, pos)[0]
        pos += 4
        pos += count
        if pos > end:
            raise ValueError("bool array body")
        return pos, 0
    if ptype == 16:
        if pos + 4 > end:
            raise ValueError("var array")
        return pos + 4, 0
    if ptype == 17:
        if pos + 4 > end:
            raise ValueError("struct array count")
        count = struct.unpack_from("<I", buf, pos)[0]
        pos += 4
        for _ in range(count):
            pos, n = _patch_struct(buf, pos, end, obj_format, remap)
            changed += n
        return pos, changed
    raise ValueError(f"unhandled VMAD property type {ptype}")


def _patch_struct(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> tuple[int, int]:
    if pos + 4 > end:
        raise ValueError("struct count")
    count = struct.unpack_from("<I", buf, pos)[0]
    pos += 4
    changed = 0
    for _ in range(count):
        pos = _rd_wstr(buf, pos, end)
        if pos + 2 > end:
            raise ValueError("struct member type")
        ptype = buf[pos]
        pos += 2
        pos, n = _patch_prop_value(buf, pos, end, ptype, obj_format, remap)
        changed += n
    return pos, changed


def _patch_script_entry(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> tuple[int, int]:
    pos = _rd_wstr(buf, pos, end)
    if pos + 3 > end:
        raise ValueError("script status/props")
    pos += 1
    nprops = struct.unpack_from("<H", buf, pos)[0]
    pos += 2
    changed = 0
    for _ in range(nprops):
        pos = _rd_wstr(buf, pos, end)
        if pos + 2 > end:
            raise ValueError("property type")
        ptype = buf[pos]
        pos += 2
        pos, n = _patch_prop_value(buf, pos, end, ptype, obj_format, remap)
        changed += n
    return pos, changed


def patch_vmad(buf: bytearray, off: int, length: int, rec_sig: bytes, remap) -> int:
    end = off + length
    pos = off
    if pos + 6 > end:
        return 0
    _version, obj_format, script_count = struct.unpack_from("<hhh", buf, pos)
    pos += 6
    changed = 0
    for _ in range(script_count):
        pos, n = _patch_script_entry(buf, pos, end, obj_format, remap)
        changed += n
    if pos >= end:
        return changed
    if rec_sig == b"QUST":
        return changed + _patch_quest_fragments(buf, pos, end, obj_format, remap)
    if rec_sig == b"PERK":
        return changed + _patch_perk_tail(buf, pos, end, obj_format, remap)
    if rec_sig == b"INFO":
        return changed + _patch_info_tail(buf, pos, end, obj_format, remap)
    return changed


def _patch_quest_fragments(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> int:
    if pos >= end:
        return 0
    changed = 0
    pos += 1  # extra bind version
    if pos + 2 > end:
        return 0
    frag_count = struct.unpack_from("<H", buf, pos)[0]
    pos += 2
    name_len = struct.unpack_from("<H", buf, pos)[0]
    pos = _rd_wstr(buf, pos, end)
    if name_len:
        if pos + 3 > end:
            return 0
        pos += 1  # flags
        nprops = struct.unpack_from("<H", buf, pos)[0]
        pos += 2
        for _ in range(nprops):
            pos = _rd_wstr(buf, pos, end)
            if pos + 2 > end:
                raise ValueError("quest fragment property")
            ptype = buf[pos]
            pos += 2
            pos, n = _patch_prop_value(buf, pos, end, ptype, obj_format, remap)
            changed += n
    for _ in range(frag_count):
        if pos + 9 > end:
            raise ValueError("quest fragment")
        pos += 9  # stage u32, index u32, unknown u8
        pos = _rd_wstr(buf, pos, end)
        pos = _rd_wstr(buf, pos, end)
    if pos + 2 > end:
        return changed
    alias_count = struct.unpack_from("<h", buf, pos)[0]
    pos += 2
    if alias_count < 0:
        return changed
    for _ in range(alias_count):
        pos, n = _patch_script_object(buf, pos, end, obj_format, remap)
        changed += n
        if pos + 6 > end:
            raise ValueError("alias vmad header")
        _av, aformat, ascripts = struct.unpack_from("<hhh", buf, pos)
        pos += 6
        for _s in range(ascripts):
            pos, n = _patch_script_entry(buf, pos, end, aformat, remap)
            changed += n
    return changed


def _patch_perk_tail(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> int:
    if pos >= end:
        return 0
    pos += 1  # extra bind
    return _patch_script_entry(buf, pos, end, obj_format, remap)[1]


def _patch_info_tail(buf: bytearray, pos: int, end: int, obj_format: int, remap) -> int:
    if pos + 2 > end:
        return 0
    pos += 1  # extra bind
    flags = buf[pos]
    pos += 1
    pos, changed = _patch_script_entry(buf, pos, end, obj_format, remap)
    nfrag = (flags & 1) + ((flags >> 1) & 1)
    for _ in range(nfrag):
        if pos + 1 > end:
            break
        pos += 1
        pos = _rd_wstr(buf, pos, end)
        pos = _rd_wstr(buf, pos, end)
    return changed


def patch_sub(
    buf: bytearray, tag: bytes, rec_sig: bytes, off: int, length: int, remap
) -> int:
    if length <= 0:
        return 0
    if tag == b"VMAD":
        try:
            return patch_vmad(buf, off, length, rec_sig, remap)
        except ValueError:
            return 0
    if tag == b"CTDA" and length >= 32:
        changed = 0
        for rel in (4, 12, 16, 24, 28):
            if rel + 4 <= length:
                changed += patch_u32(buf, off + rel, remap)
        for rel in range(32, length - 3, 4):
            changed += patch_u32(buf, off + rel, remap)
        return changed
    if tag in {b"KWDA", b"FLFM"} or length == 4:
        changed = 0
        for rel in range(0, length - 3, 4):
            changed += patch_u32(buf, off + rel, remap)
        return changed
    if rec_sig == b"MGEF" and tag == b"DATA":
        changed = 0
        for rel in range(0, length - 3, 4):
            changed += patch_u32(buf, off + rel, remap)
        return changed
    return 0


def patch_payload(payload: bytes, rec_sig: bytes, remap) -> tuple[bytes, int]:
    buf = bytearray(payload)
    pos = 0
    end = len(buf)
    override: int | None = None
    changed = 0
    while pos + 6 <= end:
        tag = bytes(buf[pos : pos + 4])
        slen = struct.unpack_from("<H", buf, pos + 4)[0]
        pos += 6
        if tag == b"XXXX":
            override = struct.unpack_from("<I", buf, pos)[0]
            pos += slen
            continue
        if override is not None:
            slen = override
            override = None
        changed += patch_sub(buf, tag, rec_sig, pos, slen, remap)
        pos += slen
    return bytes(buf), changed


def rewrite_tes4(data: bytes, drop_names: set[str]) -> tuple[bytes, list[str], set[int]]:
    tes4_size = struct.unpack_from("<I", data, 4)[0]
    header = data[:HEADER_SIZE]
    payload = data[HEADER_SIZE : HEADER_SIZE + tes4_size]
    flags = struct.unpack_from("<I", data, 8)[0]
    parsed = parse_tes4(payload, flags=flags)
    old_masters = list(parsed.masters)
    drop_l = {n.lower() for n in drop_names}
    removed = {i for i, m in enumerate(old_masters) if m.lower() in drop_l}
    new_masters = [m for m in old_masters if m.lower() not in drop_l]

    rebuilt: list[Sub] = []
    skip_data = False
    for s in parse_subs(payload):
        if skip_data:
            skip_data = False
            if s.tag == b"DATA":
                continue
        if s.tag == b"MAST":
            name = read_zstring(s.data)
            if name.lower() in drop_l:
                skip_data = True
                continue
            rebuilt.append(s)
            continue
        if s.tag == b"ONAM":
            fids = bytearray(s.data)

            def remap_onam(fid: int, _p=parsed, _r=removed) -> int:
                return remap_fid(fid, _r, len(old_masters), _p.small, _p.medium)

            for i in range(0, len(fids) - 3, 4):
                patch_u32(fids, i, remap_onam)
            rebuilt.append(Sub(b"ONAM", bytes(fids)))
            continue
        rebuilt.append(s)

    new_payload = encode_subs(rebuilt)
    new_header = header[:4] + struct.pack("<I", len(new_payload)) + header[8:]
    return new_header + new_payload, new_masters, removed


def strip_plugin(path: Path, *, dry_run: bool) -> dict:
    tes4 = read_tes4(path)
    old_masters = list(tes4.masters)
    removed_idx = {i for i, m in enumerate(old_masters) if is_blueprintships(m)}
    if not removed_idx:
        return {"status": "skip", "reason": "no BlueprintShips master"}
    if path.name.lower() in OFFICIAL:
        return {"status": "skip", "reason": "official Bethesda file"}

    nmasters = len(old_masters)
    small, medium = tes4.small, tes4.medium

    def remap(fid: int) -> int:
        return remap_fid(fid, removed_idx, nmasters, small, medium)

    data = path.read_bytes()
    tes4_end = HEADER_SIZE + struct.unpack_from("<I", data, 4)[0]
    header_changes = 0
    grup_changes = 0
    payload_changes = 0

    def walk(start: int, end: int) -> bytes:
        nonlocal header_changes, payload_changes, grup_changes
        chunk = bytearray()
        pos = start
        while pos < end:
            sig = data[pos : pos + 4]
            if sig == b"GRUP":
                gsize, label, gtype = struct.unpack_from("<III", data, pos + 4)
                new_label = label
                if gtype in FID_GRUP_TYPES:
                    nl = remap(label)
                    if nl != label:
                        grup_changes += 1
                        new_label = nl
                inner = walk(pos + GRUP_HEADER_SIZE, pos + gsize)
                if (
                    inner == data[pos + GRUP_HEADER_SIZE : pos + gsize]
                    and new_label == label
                ):
                    chunk += data[pos : pos + gsize]
                else:
                    chunk += (
                        b"GRUP"
                        + struct.pack("<I", len(inner) + GRUP_HEADER_SIZE)
                        + struct.pack("<I", new_label)
                        + data[pos + 12 : pos + GRUP_HEADER_SIZE]
                        + inner
                    )
                pos += gsize
                continue
            rec_size, flags, fid = struct.unpack_from("<III", data, pos + 4)
            new_fid = remap(fid)
            if new_fid != fid:
                header_changes += 1
            raw = data[pos + HEADER_SIZE : pos + HEADER_SIZE + rec_size]
            payload = decompress(flags, raw) if flags & FLAG_COMPRESSED else raw
            new_payload, nch = patch_payload(payload, sig, remap)
            payload_changes += nch
            if new_fid == fid and nch == 0:
                chunk += data[pos : pos + HEADER_SIZE + rec_size]
            else:
                stored = compress(new_payload) if flags & FLAG_COMPRESSED else new_payload
                chunk += (
                    sig
                    + struct.pack("<I", len(stored))
                    + struct.pack("<I", flags)
                    + struct.pack("<I", new_fid)
                    + data[pos + 16 : pos + HEADER_SIZE]
                    + stored
                )
            pos += HEADER_SIZE + rec_size
        return bytes(chunk)

    new_body = walk(tes4_end, len(data))
    drop_names = {old_masters[i] for i in removed_idx}
    new_tes4, new_masters, _ = rewrite_tes4(data, drop_names)
    result = new_tes4 + new_body

    dropped = [old_masters[i] for i in sorted(removed_idx)]
    info = {
        "status": "ok",
        "dropped": dropped,
        "old_masters": old_masters,
        "new_masters": new_masters,
        "header_changes": header_changes,
        "grup_changes": grup_changes,
        "payload_changes": payload_changes,
        "bytes_before": len(data),
        "bytes_after": len(result),
    }
    if dry_run:
        info["status"] = "dry-run"
        return info

    BACKUP.mkdir(parents=True, exist_ok=True)
    bak = BACKUP / path.name
    if not bak.exists():
        shutil.copy2(path, bak)
    path.write_bytes(result)
    problems = validate_plugin(path)
    real = [
        p
        for p in problems
        if not p.startswith("[")
        and p != "TES4: missing or empty HEDR"
    ]
    if real:
        shutil.copy2(bak, path)
        info["status"] = "reverted"
        info["problems"] = real
        return info
    tes4_after = read_tes4(path)
    if any(is_blueprintships(m) for m in tes4_after.masters):
        shutil.copy2(bak, path)
        info["status"] = "reverted"
        info["problems"] = ["BlueprintShips master still present after write"]
        return info
    info["validate"] = problems[0] if problems else "ok"
    return info


def cmd_scan() -> int:
    for path in plugin_paths():
        try:
            tes4 = read_tes4(path)
        except Exception as exc:
            print(f"FAIL {path.name}: {exc}")
            continue
        bp = [i for i, m in enumerate(tes4.masters) if is_blueprintships(m)]
        if not bp:
            continue
        kind = "official" if path.name.lower() in OFFICIAL else "mod"
        compact = "small" if tes4.small else ("medium" if tes4.medium else "full")
        print(f"{kind:8} {compact:6} {path.name}")
        print(f"         masters={tes4.masters}  BP={bp}")
    return 0


def cmd_strip(*, dry_run: bool) -> int:
    n_ok = n_skip = n_fail = 0
    for path in plugin_paths():
        tes4 = read_tes4(path)
        if not any(is_blueprintships(m) for m in tes4.masters):
            continue
        info = strip_plugin(path, dry_run=dry_run)
        status = info["status"]
        if status == "skip":
            n_skip += 1
            print(f"SKIP {path.name}: {info['reason']}")
            continue
        if status == "reverted":
            n_fail += 1
            print(f"FAIL {path.name}: {info.get('problems')}")
            continue
        n_ok += 1
        print(
            f"{status.upper()} {path.name}\n"
            f"  dropped {info['dropped']}\n"
            f"  masters {info['old_masters']} -> {info['new_masters']}\n"
            f"  remapped header={info['header_changes']} grup={info['grup_changes']} "
            f"payload={info['payload_changes']}"
        )
    print(f"\ndone  changed={n_ok} skipped={n_skip} failed={n_fail}  backup={BACKUP}")
    return 1 if n_fail else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("scan", help="list plugins that master BlueprintShips")
    p = sub.add_parser("strip", help="remove BlueprintShips masters in place")
    p.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()
    if args.cmd == "scan":
        return cmd_scan()
    return cmd_strip(dry_run=args.dry_run)


if __name__ == "__main__":
    sys.exit(main())
