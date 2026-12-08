"""Measure Starfield plugin headers against CreationKit.exe.

Grounds sfplugin.py in:

  * TES4 + first-record headers of CK-authored and generated plugins
  * Form-version histogram from Starfield.esm
  * GRUP type histogram
  * TESFile / plugin-format strings and RTTI from CreationKit.exe

    python probe_ck_plugin.py tes4
    python probe_ck_plugin.py versions
    python probe_ck_plugin.py grups
    python probe_ck_plugin.py ck
    python probe_ck_plugin.py cksafe [plugin.esm]
    python probe_ck_plugin.py all
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import mmap
import re
import struct
import sys
from collections import Counter
from pathlib import Path

ROOT = sfpaths.GAME_ROOT
DATA = ROOT / "Data"
CK = ROOT / "CreationKit.exe"
SF = ROOT / "Starfield.exe"
TOOLS = Path(__file__).resolve().parent
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

HEADER = 24
TES4_FLAGS = {
    0: "Master",
    4: "Optimized",
    7: "Localized",
    8: "Small",
    9: "Update",
    10: "Medium",
    11: "Blueprint",
}

GROUP_TYPES = {
    0: "Top",
    1: "World Children",
    2: "Interior Cell Block",
    3: "Interior Cell Sub-Block",
    4: "Exterior Cell Block",
    5: "Exterior Cell Sub-Block",
    6: "Cell Children",
    7: "Topic Children",
    8: "Cell Persistent Children",
    9: "Cell Temporary Children",
    10: "Cell Visible Distant Children",
}

PLUGINS = [
    "Starfield.esm",
    "ShatteredSpace.esm",
    "BlueprintShips-Starfield.esm",
    "SFBGS003.esm",
    "Constellation.esm",
    "OldMars.esm",
    "poisons.esm",
    "ArcaneConduit.esm",
    "SFMAG.esm",
    "EchoIntercept.esm",
    "ShipWeaponPowers.esm",
    "MadScience_FluidBombs.esm",
    "MadScience_AlchemistBombs.esm",
    "MadScience_AlchemistBombs_Hydromeycel.esm",
    "unofficial starfield patch.esm",
]


def hexdump(blob: bytes, base: int = 0, limit: int = 96) -> str:
    lines = []
    for off in range(0, min(len(blob), limit), 16):
        chunk = blob[off : off + 16]
        hx = " ".join(f"{b:02X}" for b in chunk)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
        lines.append(f"    {base + off:08X}  {hx:<47}  {asc}")
    return "\n".join(lines)


def flag_names(flags: int, table: dict[int, str]) -> str:
    bits = [table[i] for i in sorted(table) if flags & (1 << i)]
    extra = flags & ~sum(1 << i for i in table)
    if extra:
        bits.append(f"+0x{extra:X}")
    return ", ".join(bits) or "(none)"


def parse_subs(payload: bytes) -> list[tuple[bytes, bytes]]:
    out: list[tuple[bytes, bytes]] = []
    pos = 0
    override = None
    while pos + 6 <= len(payload):
        tag = payload[pos : pos + 4]
        slen = struct.unpack_from("<H", payload, pos + 4)[0]
        pos += 6
        if tag == b"XXXX":
            override = struct.unpack_from("<I", payload, pos)[0]
            pos += slen
            continue
        if override is not None:
            slen = override
            override = None
        out.append((tag, payload[pos : pos + slen]))
        pos += slen
    return out


def dump_tes4(path: Path) -> None:
    data = path.read_bytes()[: 64 * 1024]
    if data[:4] != b"TES4":
        print(f"\n=== {path.name}: not TES4 ===")
        return
    size, flags, fid = struct.unpack_from("<III", data, 4)
    vcs1, form_ver, vcs2 = struct.unpack_from("<IHH", data, 16)
    payload = data[HEADER : HEADER + size]
    print(f"\n=== {path.name} TES4 ({path.stat().st_size:,} bytes) ===")
    print(f"  dataSize     : {size}")
    print(f"  flags        : 0x{flags:08X}  {flag_names(flags, TES4_FLAGS)}")
    print(f"  formID       : 0x{fid:08X}")
    print(f"  VCS1         : 0x{vcs1:08X}")
    print(f"  formVersion  : {form_ver} (0x{form_ver:04X})")
    print(f"  VCS2         : 0x{vcs2:04X}")
    print(hexdump(data[: HEADER + min(size, 80)]))
    print("  subrecords:")
    for tag, body in parse_subs(payload):
        preview = ""
        if tag == b"HEDR" and len(body) >= 12:
            ver, nrec, next_id = struct.unpack_from("<fiI", body, 0)
            preview = f"version={ver} records={nrec} next=0x{next_id:08X}"
        elif tag in (b"CNAM", b"SNAM", b"MAST", b"BNAM"):
            preview = body.split(b"\x00", 1)[0].decode("utf-8", "replace")
        elif tag == b"DATA":
            preview = body.hex(" ") + (f"  u64={struct.unpack('<Q', body)[0]}" if len(body) == 8 else "")
        elif tag == b"INTV" and len(body) == 4:
            preview = f"u32={struct.unpack('<I', body)[0]}"
        elif tag == b"INCC" and len(body) == 4:
            preview = f"interiorCells={struct.unpack('<I', body)[0]}"
        elif tag == b"ONAM":
            n = len(body) // 4
            preview = f"{n} overridden FormIDs"
        elif tag == b"CHGL":
            preview = f"{len(body)} bytes  {body[:24].hex(' ')}"
        else:
            preview = f"{len(body)} bytes  {body[:24].hex(' ')}"
        print(f"    {tag.decode('latin1')} [{len(body):>5}]  {preview}")
    nxt = data[HEADER + size : HEADER + size + 4]
    print(f"  next sig     : {nxt!r}")
    if nxt == b"GRUP":
        gsize, label, gtype = struct.unpack_from("<I4si", data, HEADER + size + 4)
        gstamp, gunk = struct.unpack_from("<II", data, HEADER + size + 16)
        print(
            f"  first GRUP   : {label!r} type={gtype} ({GROUP_TYPES.get(gtype, '?')}) "
            f"size={gsize} stamp=0x{gstamp:08X} unk=0x{gunk:08X}"
        )
        rec_off = HEADER + size + HEADER
        if rec_off + 24 <= len(data) and data[rec_off : rec_off + 4] != b"GRUP":
            rsig = data[rec_off : rec_off + 4]
            rsize, rflags, rfid = struct.unpack_from("<III", data, rec_off + 4)
            rvcs1, rver, rvcs2 = struct.unpack_from("<IHH", data, rec_off + 16)
            print(
                f"  first record : {rsig!r} size={rsize} flags=0x{rflags:08X} "
                f"fid=0x{rfid:08X} VCS1=0x{rvcs1:08X} formVersion={rver} VCS2=0x{rvcs2:04X}"
            )


def cmd_tes4(_argv: list[str]) -> int:
    for name in PLUGINS:
        p = DATA / name
        if p.is_file():
            dump_tes4(p)
        else:
            print(f"\n=== {name}: missing ===")
    return 0


def cmd_versions(_argv: list[str]) -> int:
    path = DATA / "Starfield.esm"
    versions: Counter[int] = Counter()
    tes4_ver = 0
    n = 0
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            tes4_size = struct.unpack_from("<I", mm, 4)[0]
            tes4_ver = struct.unpack_from("<H", mm, 20)[0]
            pos = HEADER + tes4_size
            size = len(mm)
            while pos + 8 <= size:
                sig = bytes(mm[pos : pos + 4])
                if sig == b"GRUP":
                    pos += HEADER
                    continue
                data_size = struct.unpack_from("<I", mm, pos + 4)[0]
                ver = struct.unpack_from("<H", mm, pos + 20)[0]
                versions[ver] += 1
                n += 1
                pos += HEADER + data_size
                if n % 500_000 == 0:
                    print(f"  ... {n:,}", flush=True)
        finally:
            mm.close()
    print(f"TES4 formVersion: {tes4_ver}")
    print(f"{n:,} records:")
    for ver, count in versions.most_common():
        pct = 100.0 * count / n
        print(f"  {ver:>5}  {count:>10,}  {pct:6.2f}%")
    return 0


def cmd_grups(_argv: list[str]) -> int:
    path = DATA / "Starfield.esm"
    types: Counter[int] = Counter()
    stamps: Counter[int] = Counter()
    unks: Counter[int] = Counter()
    n = 0
    with path.open("rb") as fh:
        mm = mmap.mmap(fh.fileno(), 0, access=mmap.ACCESS_READ)
        try:
            tes4_size = struct.unpack_from("<I", mm, 4)[0]
            pos = HEADER + tes4_size
            size = len(mm)
            while pos + 8 <= size:
                sig = bytes(mm[pos : pos + 4])
                if sig == b"GRUP":
                    gsize = struct.unpack_from("<I", mm, pos + 4)[0]
                    gtype = struct.unpack_from("<i", mm, pos + 12)[0]
                    gstamp, gunk = struct.unpack_from("<II", mm, pos + 16)
                    types[gtype] += 1
                    stamps[gstamp] += 1
                    unks[gunk] += 1
                    n += 1
                    pos += HEADER
                    continue
                data_size = struct.unpack_from("<I", mm, pos + 4)[0]
                pos += HEADER + data_size
        finally:
            mm.close()
    print(f"{n:,} GRUPs in Starfield.esm")
    print("types:")
    for t, c in sorted(types.items()):
        print(f"  {t:>3}  {GROUP_TYPES.get(t, 'UNKNOWN'):<32} {c:>10,}")
    print(f"unique stamps: {len(stamps)}  most common:")
    for v, c in stamps.most_common(8):
        print(f"  stamp 0x{v:08X}  {c:,}")
    print(f"unique unk (bytes 20-23): {len(unks)}  most common:")
    for v, c in unks.most_common(8):
        fv, vcs2 = v & 0xFFFF, (v >> 16) & 0xFFFF
        print(f"  unk 0x{v:08X}  formVer?={fv} VCS2?={vcs2}  {c:,}")
    return 0


RTTI = re.compile(rb"\.\?A[UV]([A-Za-z0-9_@]+)@@")
ASCII = re.compile(rb"[\x20-\x7e]{6,180}")
UTF16 = re.compile(rb"(?:[\x20-\x7e]\x00){6,90}")

CK_KEEP = re.compile(
    r"("
    r"TESFile|TESForm|TES4|HEDR|TESDataHandler|FormID|Form Version|"
    r"plugin|Plugin|Master File|\.esm|\.esp|\.esl|"
    r"Localized|Small File|Medium File|Blueprint|"
    r"Compressed|zlib|Next Object|Interior Cell|"
    r"GRUP|Group Type|Overrid|"
    r"Version Control|formVersion|FormVersion|"
    r"TESRecord|LoadForm|SaveForm|WriteRecord|ReadRecord"
    r")",
    re.I,
)

CK_RTTI_KEEP = re.compile(
    r"(TESFile|TESForm|TES4|TESDataHandler|BGSSaveForm|BGSLoadForm|"
    r"TESObject|IFormFactory|TESRecord|PluginFile|ModFile)",
    re.I,
)


def cmd_ck(_argv: list[str]) -> int:
    print(f"scanning {CK.name} ({CK.stat().st_size:,} bytes) ...", flush=True)
    data = CK.read_bytes()
    rtti = sorted({m.group(1).decode("ascii", "replace").replace("@", "::") for m in RTTI.finditer(data)})
    print(f"\n--- RTTI ({len(rtti)} names), plugin-related ---")
    for name in rtti:
        if CK_RTTI_KEEP.search(name):
            print(f"  {name}")

    print("\n--- ASCII strings ---")
    seen: set[str] = set()
    for m in ASCII.finditer(data):
        s = m.group().decode("ascii", "replace")
        if s in seen:
            continue
        if CK_KEEP.search(s):
            seen.add(s)
            print(f"  {s}")

    print("\n--- UTF-16 strings ---")
    seen16: set[str] = set()
    for m in UTF16.finditer(data):
        s = m.group().decode("utf-16le", "replace")
        if s in seen16:
            continue
        if CK_KEEP.search(s):
            seen16.add(s)
            print(f"  {s}")

    # Immediate neighbours of TESFile / TES4 chunk names
    needles = (
        b"TESFile",
        b"HEDR",
        b"INCC",
        b"CHGL",
        b"Small File",
        b"Medium File",
        b"Blueprint",
        b"Localized",
        b"Next Object ID",
        b"Form Version",
        b"Interior Cell Count",
    )
    print("\n--- context around key needles ---")
    for needle in needles:
        off = data.find(needle)
        n = 0
        while off != -1 and n < 3:
            ctx = data[max(0, off - 32) : off + len(needle) + 64]
            printable = "".join(chr(b) if 32 <= b < 127 else "." for b in ctx)
            print(f"  {needle!r} @{off:#x}: {printable}")
            off = data.find(needle, off + 1)
            n += 1
    return 0


def cmd_cksafe(argv: list[str]) -> int:
    """Scan plugins for CK-load crash classes (PROD trailer, etc.).

    Grounded in CKPE crash CreationKit.exe_20260905_210338: loading
    ArcaneConduit.esm hit BasicStream:: Read past end on
    Arc_Proj_MyconidraThorn (PROJ.PROD was Layout prefix only, 81 bytes).
    """
    from sfplugin import PROD_CK_MIN, validate_ck_load_safety  # noqa: E402

    names = argv or ["ArcaneConduit.esm"]
    worst = 0
    for name in names:
        path = Path(name)
        if not path.is_file():
            path = DATA / name
        if not path.is_file():
            print(f"!! missing {name}")
            worst = max(worst, 2)
            continue
        print(f"\n=== CK load-safety: {path.name} ===")
        print(
            f"rule: PROJ.PROD >= {PROD_CK_MIN} bytes "
            f"(81-byte Layout prefix + muzzle-flash trailer)"
        )
        problems = validate_ck_load_safety(path, max_errors=80)
        for line in problems:
            print(f"  {line}")
        real = [p for p in problems if not p.startswith("[")]
        if real:
            worst = max(worst, 1)
            print(f"FAIL {len(real)} hazard(s) — CK will likely crash on load")
        else:
            print("OK")
    return worst


def main(argv: list[str]) -> int:
    cmd = argv[0] if argv else "all"
    if cmd == "tes4":
        return cmd_tes4(argv[1:])
    if cmd == "versions":
        return cmd_versions(argv[1:])
    if cmd == "grups":
        return cmd_grups(argv[1:])
    if cmd == "ck":
        return cmd_ck(argv[1:])
    if cmd == "cksafe":
        return cmd_cksafe(argv[1:])
    if cmd == "all":
        cmd_tes4([])
        cmd_versions([])
        cmd_grups([])
        cmd_ck([])
        return cmd_cksafe([])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
