"""Drift check: does a Starfield or CommonLibSF update break this plugin?

verify.py proves the *mod* is internally consistent -- records say what build.py
intended, and the Papyrus and C++ sides of the bridge agree. This proves the mod
still agrees with the things underneath it, which change without asking:

    the game        a new build moves every address and can invalidate layouts
    CommonLibSF     a vendored update renumbers vtable slots and struct offsets
    the ini         a new tunable read by C++ but never documented is invisible

Run it after a game update, after pulling CommonLibSF, or before shipping:

    python maintenance.py

Exit status is 0 when nothing has drifted, 1 when something has. Warnings do not
fail the run; they are things to look at, not things that are broken.

There is deliberately no --update mode. The layout contract below is pinned by
hand because a change to it needs a human to decide whether the *code* that
depends on it is still correct. Auto-blessing a moved struct offset would turn
a loud failure into a silent memory corruption, which is the entire failure mode
this script exists to prevent.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import ctypes
import ctypes.wintypes as wintypes
import re
import sys
from pathlib import Path

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

GAME = sfpaths.GAME_ROOT
SFCF = GAME / "SFCoreFixes"
CLIB = SFCF / "lib" / "commonlibsf" / "include"
SRC = GAME / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src"

# --- the layout contract ---------------------------------------------------
#
# Every entry here is a byte offset or a vtable slot that plugin code writes
# through or calls by index. These are the assumptions that a CommonLibSF bump
# can invalidate *without breaking the build*, which is what makes them worth
# pinning: the code keeps compiling and starts writing to the wrong field.
#
# Anything the compiler would catch on its own -- a renamed member, a changed
# signature -- is deliberately absent. It does not need a test.

# Records.cpp writes these fields on Arc_-prefixed PROJ records.
PROJECTILE_FIELDS = {
    "gravity": 0x4C,
    "speed": 0x50,
    "range": 0x54,
    "explosionProximity": 0x58,
    "explosionTimer": 0x5C,
    "fadeOutTime": 0x64,
    "force": 0x68,
    "coneSpread": 0x6C,
    "collisionRadius": 0x70,
    "lifetime": 0x74,
    "relaunchInterval": 0x78,
}

# LiveProjectile.cpp writes these on the flying instance, never the PROJ record.
# Offsets come from the trailing comments on RE::Projectile -- sizeof(Projectile)
# in the header is 0x250 while comments continue to 0x25C, so the comments are
# the contract, not the static_assert.
INSTANCE_PROJECTILE_FIELDS = {
    "avEffect": 0x1A8,
    "speedMult": 0x218,
    "range": 0x21C,
    "damage": 0x224,
}

# Stamped onto Projectile::ImpactData before ProcessImpacts. colObj is Havok NP
# and is deliberately not pinned: this plugin must not write it.
IMPACT_DATA_FIELDS = {
    "collidee": 0x30,
    "materialType": 0x40,
    "collisionLayer": 0x4C,
    "resultOverride": 0x58,
}

# Imbue.cpp reads these on TESHitEvent to tell a bash from a gun shot.
TES_HIT_EVENT_FIELDS = {
    "target": 0xF0,
    "cause": 0xF8,
    "sourceFormID": 0x108,
    "projectileFormID": 0x10C,
    "usesHitData": 0x110,
}

HIT_DATA_FIELDS = {
    "weapon": 0x58,
}

# Records.cpp writes these on Arc_-prefixed HAZD records. radius, lifetime and
# imageSpaceRadius are integers, which is why Slot rounds on write.
HAZARD_FIELDS = {
    "radius": 0x48,
    "lifetime": 0x4C,
    "imageSpaceRadius": 0x50,
    "targetInterval": 0x54,
}

STRUCT_SIZES = {
    ("RE/B/BGSProjectile.h", "BGSProjectileData"): 0x98,
    ("RE/B/BGSHazard.h", "BGSHazardData"): 0x70,
    ("RE/B/BGSProjectile.h", "BGSProjectile"): 0x288,
    ("RE/B/BGSHazard.h", "BGSHazard"): 0x1B0,
    ("RE/P/Projectile.h", "ImpactData"): 0x80,
    ("RE/E/Events.h", "TESHitEvent"): 0x120,
    ("RE/E/Events.h", "HitData"): 0xF0,
}

# Motion.cpp calls SetPosition through the vtable rather than by address, which
# is the only reason native pushes are possible at all -- so the slot is
# load-bearing. LiveProjectile.cpp hooks InitializeImpl, ProcessImpacts, and
# IsGrenadeProjectile on every projectile primary vtable. UpdateImpl (0x139)
# is EchoIntercept's and must not be reused. IsGrenadeProjectile is the bounce
# gate grenades already take; ricochet missiles lie about it so ProcessImpacts
# reflects off the engine-filled contact normal.
VTABLE_SLOTS = {
    ("RE/A/Actor.h", "SetPosition"): 0x137,
    ("RE/P/Projectile.h", "InitializeImpl"): 0x154,
    ("RE/P/Projectile.h", "ProcessImpacts"): 0x13A,
    ("RE/P/Projectile.h", "IsGrenadeProjectile"): 0x131,
}

checks: list[tuple[bool, str]] = []
warnings: list[str] = []


def check(ok: bool, label: str, detail: str = "") -> None:
    checks.append((ok, f"{label}{('  ' + detail) if detail else ''}"))


def warn(label: str, detail: str = "") -> None:
    warnings.append(f"{label}{('  ' + detail) if detail else ''}")


def read(rel: Path | str) -> str:
    path = rel if isinstance(rel, Path) else CLIB / rel
    try:
        return path.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return ""


# --- game build ------------------------------------------------------------


class FixedFileInfo(ctypes.Structure):
    _fields_ = [
        ("dwSignature", wintypes.DWORD),
        ("dwStrucVersion", wintypes.DWORD),
        ("dwFileVersionMS", wintypes.DWORD),
        ("dwFileVersionLS", wintypes.DWORD),
        ("dwProductVersionMS", wintypes.DWORD),
        ("dwProductVersionLS", wintypes.DWORD),
        ("dwFileFlagsMask", wintypes.DWORD),
        ("dwFileFlags", wintypes.DWORD),
        ("dwFileOS", wintypes.DWORD),
        ("dwFileType", wintypes.DWORD),
        ("dwFileSubtype", wintypes.DWORD),
        ("dwFileDateMS", wintypes.DWORD),
        ("dwFileDateLS", wintypes.DWORD),
    ]


def file_version(path: Path) -> tuple[int, int, int, int] | None:
    """(major, minor, build, revision) from a PE's version resource."""
    if not path.is_file():
        return None
    ver = ctypes.windll.version
    size = ver.GetFileVersionInfoSizeW(str(path), None)
    if not size:
        return None
    buf = ctypes.create_string_buffer(size)
    if not ver.GetFileVersionInfoW(str(path), 0, size, buf):
        return None
    ptr = ctypes.c_void_p()
    length = ctypes.c_uint()
    if not ver.VerQueryValueW(buf, "\\", ctypes.byref(ptr), ctypes.byref(length)):
        return None
    info = ctypes.cast(ptr, ctypes.POINTER(FixedFileInfo)).contents
    return (
        info.dwFileVersionMS >> 16,
        info.dwFileVersionMS & 0xFFFF,
        info.dwFileVersionLS >> 16,
        info.dwFileVersionLS & 0xFFFF,
    )


def check_game_build() -> tuple[int, int, int, int] | None:
    """The plugin declares compatibility with CommonLibSF's RUNTIME_LATEST only.

    That is the coupling that bites hardest on a game update: SFSE reads the
    declared list and simply refuses to load a plugin that does not name the
    running build, so the mod vanishes with no in-game symptom to debug. The
    fix is always the same -- update the vendored CommonLibSF -- and this is
    the check that tells you that is what happened.
    """
    exe = GAME / "Starfield.exe"
    version = file_version(exe)
    check(version is not None, "read Starfield.exe version", str(exe))
    if version is None:
        return None

    text = read(SFCF / "lib" / "commonlibsf" / "include" / "SFSE" / "Version.h")
    known = {
        tuple(int(n) for n in m.groups())
        for m in re.finditer(
            r"RUNTIME_SF_[\d_]+\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)", text
        )
    }
    latest_name = re.search(r"RUNTIME_LATEST\s*=\s*(RUNTIME_SF_[\d_]+)", text)
    check(bool(known), f"parsed {len(known)} known runtimes from SFSE/Version.h")
    check(bool(latest_name), "found RUNTIME_LATEST in SFSE/Version.h")

    shown = ".".join(str(n) for n in version)
    latest = None
    if latest_name:
        m = re.search(
            rf"{latest_name.group(1)}\(\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*\)", text
        )
        if m:
            latest = tuple(int(n) for n in m.groups())

    check(version in known, f"game build {shown} is a runtime CommonLibSF knows")
    if latest is not None:
        pinned = ".".join(str(n) for n in latest)
        check(
            version == latest,
            f"game build matches CommonLibSF RUNTIME_LATEST ({pinned})",
            ""
            if version == latest
            else (
                f"game is {shown}; the DLL declares only {pinned}, so SFSE will refuse "
                "to load it -- update lib/commonlibsf and rebuild"
            ),
        )
    return version


def check_address_library(version: tuple[int, int, int, int] | None) -> None:
    """The address library is per-build, and a missing one is a hard stop.

    CommonLibSF resolves every REL::ID through it, so without a file for the
    running build the plugin cannot even start. It ships separately from the
    mod, which is exactly why it goes missing after an update.
    """
    plugins = GAME / "Data" / "SFSE" / "Plugins"
    have = sorted(p.name for p in plugins.glob("versionlib-*.bin")) if plugins.is_dir() else []
    check(bool(have), "address library present in Data/SFSE/Plugins", ", ".join(have))
    if version is None or not have:
        return
    wanted = "versionlib-{}-{}-{}-{}.bin".format(*version)
    check(
        wanted in have,
        f"address library covers the running build ({wanted})",
        "" if wanted in have else f"found {', '.join(have)}",
    )


def check_loader() -> None:
    """Informational: the loader is how the plugin gets into the process."""
    found = sorted(p.name for p in GAME.glob("sfse*"))
    if not found:
        warn(
            "no sfse_loader.exe in the game folder",
            "not necessarily wrong if you launch through a mod manager, but the "
            "plugin only loads when SFSE is injected",
        )


# --- CommonLibSF layout ----------------------------------------------------


def struct_body(text: str, name: str) -> str:
    """Body of `struct name` / `class name`, brace-matched."""
    m = re.search(rf"\b(?:struct|class)\s+{re.escape(name)}\b[^;{{]*{{", text)
    if not m:
        return ""
    depth = 0
    start = m.end() - 1
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start + 1 : i]
    return ""


def member_offsets(body: str) -> dict[str, int]:
    """Members carrying a trailing `// XX` offset comment, as CommonLibSF writes them."""
    out: dict[str, int] = {}
    for line in body.splitlines():
        m = re.match(r"^\s*[\w:<>,\s\*&\[\]]+?\b(\w+)\s*(?:\[[^\]]*\])?\s*;\s*//\s*([0-9A-Fa-f]+)\b", line)
        if m:
            out[m.group(1)] = int(m.group(2), 16)
    return out


def check_layout() -> None:
    for (header, struct), expected in STRUCT_SIZES.items():
        text = read(header)
        m = re.search(rf"static_assert\(sizeof\({re.escape(struct)}\)\s*==\s*(0x[0-9A-Fa-f]+)\)", text)
        actual = int(m.group(1), 16) if m else None
        check(
            actual == expected,
            f"sizeof({struct}) is 0x{expected:X}",
            "" if actual == expected else (f"header says 0x{actual:X}" if actual else "no static_assert found"),
        )

    for header, struct, fields, what in (
        ("RE/B/BGSProjectile.h", "BGSProjectileData", PROJECTILE_FIELDS, "projectile"),
        ("RE/B/BGSHazard.h", "BGSHazardData", HAZARD_FIELDS, "hazard"),
        ("RE/P/Projectile.h", "Projectile", INSTANCE_PROJECTILE_FIELDS, "live projectile"),
        ("RE/P/Projectile.h", "ImpactData", IMPACT_DATA_FIELDS, "impact data"),
        ("RE/E/Events.h", "TESHitEvent", TES_HIT_EVENT_FIELDS, "TESHitEvent"),
        ("RE/E/Events.h", "HitData", HIT_DATA_FIELDS, "HitData"),
    ):
        body = struct_body(read(header), struct)
        check(bool(body), f"found {struct} in {header}")
        if not body:
            continue
        offsets = member_offsets(body)
        for field, expected in fields.items():
            actual = offsets.get(field)
            check(
                actual == expected,
                f"  {what} {field} at 0x{expected:X}",
                ""
                if actual == expected
                else (
                    f"now 0x{actual:X} -- Records.cpp writes this field, so check it before shipping"
                    if actual is not None
                    else "field is gone from the header"
                ),
            )

    for (header, func), expected in VTABLE_SLOTS.items():
        text = read(header)
        m = re.search(rf"virtual\s+[\w:\*&\s]+\b{re.escape(func)}\s*\([^;]*;\s*//\s*([0-9A-Fa-f]+)", text)
        actual = int(m.group(1), 16) if m else None
        check(
            actual == expected,
            f"{header.rsplit('/', 1)[-1]} {func} at vtable slot 0x{expected:X}",
            "" if actual == expected else (f"now 0x{actual:X}" if actual is not None else "not found"),
        )


# --- unmapped address library IDs -----------------------------------------


def parse_ids() -> dict[str, int]:
    """Fully-qualified ID name -> value, from RE/IDs.h."""
    text = read("RE/IDs.h")
    ids: dict[str, int] = {}
    stack: list[str] = []
    depth = 0
    pending: str | None = None
    for line in text.splitlines():
        stripped = line.strip()
        ns = re.match(r"^namespace\s+([\w:]+)\s*(\{)?", stripped)
        if ns:
            pending = ns.group(1)
            if ns.group(2):
                stack.append(pending)
                depth += 1
                pending = None
            continue
        if stripped.startswith("{") and pending:
            stack.append(pending)
            depth += 1
            pending = None
            continue
        if stripped.startswith("}"):
            if stack:
                stack.pop()
                depth -= 1
            continue
        m = re.match(r"^inline\s+constexpr\s+REL::ID\s+(\w+)\s*\{\s*(\d+)\s*\}", stripped)
        if m and stack:
            ids["::".join(stack[1:] + [m.group(1)])] = int(m.group(2))
    return ids


def check_unmapped_ids() -> None:
    """Fail on stubbed IDs behind statics this plugin calls by qualified name.

    Many entries in IDs.h are `{ 0 }` placeholders -- the function exists in the
    game but nobody has mapped it for this build, and calling one jumps to the
    image base. Only fully qualified `RE::Type::Method` call sites are matched,
    because those are the ones whose ID can be identified with certainty; an
    unqualified `Clear()` or `Read()` is far more likely to be our own method
    than the engine's, and matching on the bare name reports mostly noise.

    Member calls through a pointer cannot be resolved this way, so this is a
    floor on the problem rather than a proof of absence.
    """
    ids = parse_ids()
    check(bool(ids), f"parsed {len(ids)} address library IDs from RE/IDs.h")
    if not ids:
        return

    called: set[str] = set()
    for path in SRC.glob("*.cpp"):
        called |= {
            f"{m.group(1)}::{m.group(2)}"
            for m in re.finditer(r"\bRE::(\w+)::(\w+)\s*[(<]", read(path))
        }

    stubbed = sorted(name for name in called if ids.get(name) == 0)
    check(
        not stubbed,
        f"every qualified engine static this plugin calls is mapped ({len(called)} call sites)",
        ", ".join(stubbed) if stubbed else "",
    )


# --- ini documentation parity ---------------------------------------------


def check_ini_parity() -> None:
    """Every key Config.cpp reads should exist in the shipped ini.

    A tunable that only exists in code is undiscoverable: it works, it has a
    default, and nobody knows it is there. The ini is the documentation, so a
    missing key is a documentation bug caught here rather than never.
    """
    cfg = read(SRC / "Config.cpp")
    ini_path = SFCF / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini"
    ini = read(ini_path)
    check(bool(cfg), "read Config.cpp")
    check(bool(ini), "read ArcaneConduit.ini", str(ini_path))
    if not (cfg and ini):
        return

    documented: set[tuple[str, str]] = set()
    section = ""
    for line in ini.splitlines():
        stripped = line.strip()
        head = re.match(r"^\[(\w+)\]$", stripped)
        if head:
            section = head.group(1)
            continue
        key = re.match(r"^(\w+)\s*=", stripped)
        if key and section:
            documented.add((section, key.group(1)))

    # ini.GetFloat("Motion", "fDrag", _motionDrag)
    read_keys = {
        (m.group(1), m.group(2))
        for m in re.finditer(r'ini\.Get(?:Bool|Int|UInt|Float|String)\(\s*"(\w+)"\s*,\s*"(\w+)"', cfg)
    }
    check(bool(read_keys), f"parsed {len(read_keys)} ini keys read by Config.cpp")

    # Open-ended sections are enumerated wholesale, so they have no fixed keys.
    # The tuning sections reach GetSectionPairs through a local helper, so they
    # are named here rather than found by pattern.
    open_ended = set(re.findall(r'GetSectionPairs\(\s*"(\w+)"', cfg))
    open_ended |= {"ProjectileTuning", "HazardTuning"}
    check(bool(open_ended), f"parsed {len(open_ended)} open-ended ini sections", ", ".join(sorted(open_ended)))

    for sect, key in sorted(read_keys):
        if sect in open_ended:
            continue
        check(
            (sect, key) in documented,
            f"  [{sect}] {key} documented in the ini",
            "" if (sect, key) in documented else "read by Config.cpp but absent from ArcaneConduit.ini",
        )


def check_tunable_parity() -> None:
    """The tunable field list exists in three places; they must agree.

    The offsets pinned at the top of this file, the names Records.cpp will
    accept, and the names the ini advertises to whoever is editing it. Drift
    between the first two is a bug; drift in the third is a field that works but
    that nobody knows exists, or worse, one the ini promises and the code
    rejects.
    """
    src = read(SRC / "Records.cpp")
    ini = read(SFCF / "plugins" / "ArcaneConduit" / "ArcaneConduit.ini")
    check(bool(src), "read Records.cpp")
    if not (src and ini):
        return

    for func, pinned, section, what in (
        ("ProjectileSlot", PROJECTILE_FIELDS, "ProjectileTuning", "projectile"),
        ("HazardSlot", HAZARD_FIELDS, "HazardTuning", "hazard"),
    ):
        # Both resolvers sit inside an anonymous namespace, so the function's own
        # closing brace is at two tabs. Stopping at one would run into the next
        # resolver and mix the two field sets together.
        body = src.partition(f"Slot {func}(")[2].partition("\n\t\t}")[0]
        accepted = set(re.findall(r'a_field == "(\w+)"', body))
        check(
            accepted == set(pinned),
            f"{what} fields accepted by Records.cpp match the pinned offsets",
            ""
            if accepted == set(pinned)
            else f"code-only {sorted(accepted - set(pinned))}, pinned-only {sorted(set(pinned) - accepted)}",
        )

        # The banner above each section lists what may be tuned. Anchor on the
        # real section header rather than the first mention of the name, because
        # the banner quotes its own section in a comment line first.
        header = re.search(rf"^\[{section}\]\s*$", ini, re.MULTILINE)
        check(bool(header), f"found the [{section}] section in the ini")
        if not header:
            continue
        banner = ini[: header.start()].rpartition("Tunable fields:")[2]
        listed = set(re.findall(r"\b([a-z]\w+)\b", banner))
        missing = sorted(set(pinned) - listed)
        check(
            not missing,
            f"ini advertises every tunable {what} field",
            "" if not missing else f"missing {missing}",
        )


def report() -> int:
    bad = [m for ok, m in checks if not ok]
    for ok, msg in checks:
        print(f"  {'OK  ' if ok else 'FAIL'} {msg}")
    if warnings:
        print()
        for msg in warnings:
            print(f"  WARN {msg}")
    print(f"\n{len(checks) - len(bad)}/{len(checks)} checks passed, {len(warnings)} warning(s)")
    if bad:
        print("FAILURES:")
        for m in bad:
            print(f"  - {m}")
    return 1 if bad else 0


def main() -> int:
    version = check_game_build()
    check_address_library(version)
    check_loader()
    check_layout()
    check_unmapped_ids()
    check_ini_parity()
    check_tunable_parity()
    return report()


if __name__ == "__main__":
    sys.exit(main())
