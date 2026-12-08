"""Locate ReadDirectoryChangesW call sites and the notify buffer size."""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import struct
from pathlib import Path

EXE = (sfpaths.GAME_ROOT / r"Starfield.exe")


def read_pe(data: bytes) -> None:
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    pe = e_lfanew
    magic = struct.unpack_from("<H", data, pe + 24)[0]
    assert magic == 0x20B, hex(magic)  # PE32+
    opt = pe + 24
    image_base = struct.unpack_from("<Q", data, opt + 24)[0]
    num_rva_sizes = struct.unpack_from("<I", data, opt + 108)[0]
    dd = opt + 112
    import_rva, import_size = struct.unpack_from("<II", data, dd + 8)  # DataDirectory[1]
    num_sections = struct.unpack_from("<H", data, pe + 6)[0]
    size_opt = struct.unpack_from("<H", data, pe + 20)[0]
    sec_off = pe + 24 + size_opt
    sections = []
    for i in range(num_sections):
        o = sec_off + i * 40
        name = data[o : o + 8].split(b"\0", 1)[0]
        vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, o + 8)
        sections.append((name, va, vsize, rawptr, rawsize))

    def rva_to_off(rva: int) -> int | None:
        for name, va, vsize, rawptr, rawsize in sections:
            if va <= rva < va + max(vsize, rawsize):
                return rawptr + (rva - va)
        return None

    print(f"image_base={hex(image_base)} import_rva={hex(import_rva)}")

    off = rva_to_off(import_rva)
    assert off is not None
    iat_rva_for_rdc = None
    while True:
        orig_ft, timedate, chain, name_rva, first_thunk = struct.unpack_from("<IIIII", data, off)
        if orig_ft == 0 and name_rva == 0:
            break
        dll_off = rva_to_off(name_rva)
        dll = data[dll_off:].split(b"\0", 1)[0].decode("ascii", "ignore") if dll_off else "?"
        ift = orig_ft or first_thunk
        thunk_off = rva_to_off(ift)
        iat_off = rva_to_off(first_thunk)
        idx = 0
        while thunk_off is not None:
            hint_rva = struct.unpack_from("<Q", data, thunk_off + idx * 8)[0]
            if hint_rva == 0:
                break
            if hint_rva & (1 << 63):
                idx += 1
                continue
            n_off = rva_to_off(hint_rva + 2)
            fname = data[n_off:].split(b"\0", 1)[0].decode("ascii", "ignore") if n_off else ""
            if fname == "ReadDirectoryChangesW":
                iat_rva_for_rdc = first_thunk + idx * 8
                print(f"IAT {dll}!{fname} rva={hex(iat_rva_for_rdc)}")
            idx += 1
        off += 20

    if iat_rva_for_rdc is None:
        print("no IAT slot")
        return

    # Scan .text for call/jmp qword ptr [rip+disp] targeting this IAT RVA.
    text = next(s for s in sections if s[0] == b".text")
    _, va, vsize, rawptr, rawsize = text
    blob = data[rawptr : rawptr + rawsize]
    hits = []
    i = 0
    while i + 6 <= len(blob):
        # FF 15 disp32  = CALL [rip+disp]
        # FF 25 disp32  = JMP  [rip+disp]
        if blob[i] == 0xFF and blob[i + 1] in (0x15, 0x25):
            disp = struct.unpack_from("<i", blob, i + 2)[0]
            instr_rva = va + i
            next_rva = instr_rva + 6
            target = (next_rva + disp) & 0xFFFFFFFF
            if target == iat_rva_for_rdc:
                hits.append((instr_rva, blob[i + 1], i))
        i += 1
    print(f"call/jmp sites: {len(hits)}")
    for rva, kind, local in hits[:20]:
        start = max(0, local - 48)
        ctx = blob[start : local + 6]
        print(f"  {hex(rva)} kind={hex(kind)} pre={ctx.hex(' ')}")


if __name__ == "__main__":
    read_pe(EXE.read_bytes())
