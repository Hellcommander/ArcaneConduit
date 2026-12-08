import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402
from pathlib import Path

p = (sfpaths.GAME_ROOT / r"Starfield.exe")
d = p.read_bytes()
needles = [
    b"ReadDirectoryChangesW",
    b"ReadDirectoryChangesExW",
    b"FindFirstChangeNotification",
    b"FindNextChangeNotification",
    b"FILE_NOTIFY",
    b"_setmaxstdio",
    b"too many files",
    b"Too many files",
    b"Too many archives",
    b"maximum archives",
    b"archive limit",
    b"Failed to open archive",
    b"Could not open archive",
    b"RegisterArchive",
    b"GNRL",
    b"DX10",
    b"Archive2",
    b"sResourceArchiveList",
    b"iMaxArchives",
]
for n in needles:
    i = d.find(n)
    print(f"{n.decode('ascii', 'replace'):40} {'FOUND':8} {hex(i) if i >= 0 else 'missing'}")
