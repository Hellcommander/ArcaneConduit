"""Find and decode a VMAD (script attachment) subrecord.

Papyrus only runs if a record carries a VMAD naming the script. To attach
arc_ scripts without a Creation Kit round trip we need the exact binary layout,
so pull a real example out of Starfield.esm and decode it.

VMAD (Fallout 4 / Starfield lineage) is roughly:

    int16  version            (5 or 6)
    int16  objectFormat       (1 or 2)
    int16  scriptCount
    repeat scriptCount:
        wstring scriptName    (uint16 length + chars, not null terminated)
        int8    status        (present in version >= 4)
        int16   propertyCount
        repeat propertyCount:
            wstring propertyName
            int8    propertyType
            int8    status
            <value, type dependent>
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from index import load_index, read_record  # noqa: E402
from sfplugin import iter_records  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"

PROP_TYPES = {
    1: "object", 2: "wstring", 3: "int32", 4: "float", 5: "bool",
    11: "array<object>", 12: "array<wstring>", 13: "array<int32>",
    14: "array<float>", 15: "array<bool>",
}


def rd_wstring(blob: bytes, pos: int) -> tuple[str, int]:
    ln = struct.unpack_from("<H", blob, pos)[0]
    pos += 2
    return blob[pos : pos + ln].decode("utf-8", "replace"), pos + ln


def decode_vmad(blob: bytes) -> None:
    pos = 0
    version, obj_format, count = struct.unpack_from("<hhh", blob, pos)
    pos += 6
    print(f"    version={version} objectFormat={obj_format} scripts={count}")
    for _ in range(count):
        name, pos = rd_wstring(blob, pos)
        status = blob[pos]
        pos += 1
        nprops = struct.unpack_from("<H", blob, pos)[0]
        pos += 2
        print(f"      script {name!r} status={status} properties={nprops}")
        for _ in range(nprops):
            pname, pos = rd_wstring(blob, pos)
            ptype = blob[pos]
            pstatus = blob[pos + 1]
            pos += 2
            tname = PROP_TYPES.get(ptype, f"type{ptype}")
            if ptype == 1:
                # objectFormat 2 (Starfield): uint16 unused, int16 alias, uint32 formID.
                # objectFormat 1 is the reverse. Verified against
                # SE_Player_Patrol02, whose alias props resolve to the quest's
                # own FormID with a real alias index.
                _unused, alias, fid = struct.unpack_from("<HhI", blob, pos)
                pos += 8
                print(f"        {pname}: {tname} formID={fid:08X} alias={alias}")
            elif ptype == 3:
                (v,) = struct.unpack_from("<i", blob, pos)
                pos += 4
                print(f"        {pname}: {tname} = {v}")
            elif ptype == 4:
                (v,) = struct.unpack_from("<f", blob, pos)
                pos += 4
                print(f"        {pname}: {tname} = {v}")
            elif ptype == 5:
                v = blob[pos]
                pos += 1
                print(f"        {pname}: {tname} = {bool(v)}")
            elif ptype == 2:
                v, pos = rd_wstring(blob, pos)
                print(f"        {pname}: {tname} = {v!r}")
            else:
                print(f"        {pname}: {tname} (stopping, unhandled)")
                return
        print(f"      consumed {pos} of {len(blob)} bytes")


def main() -> int:
    want_sig = sys.argv[1].upper() if len(sys.argv) > 1 else "QUST"
    src = DATA / "Starfield.esm"
    entries = load_index(src)
    n = 0
    for e in entries:
        if e.sig != want_sig:
            continue
        rec = read_record(src, e)
        vmad = rec.sub(b"VMAD")
        if not vmad:
            continue
        print(f"  {rec.sig} {rec.form_id:08X} {rec.editor_id}  VMAD {len(vmad)} bytes")
        print(f"    raw: {vmad[:64].hex(' ')}")
        try:
            decode_vmad(vmad)
        except Exception as exc:  # noqa: BLE001
            print(f"    decode failed: {exc}")
        n += 1
        if n >= 3:
            break
    if not n:
        print(f"no {want_sig} record with VMAD found")
    return 0


if __name__ == "__main__":
    sys.exit(main())
