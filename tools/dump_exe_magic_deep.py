"""Exhaustive magitech dump of Starfield.exe (and Skyrim SE for diff).

The first pass (_magic_exe_compare.txt) filtered RTTI by keyword and dropped
names over 80 chars. This one keeps everything, records file offsets, pulls
GameSetting names, UTF-16 strings, and cross-checks CommonLibSF RTTI IDs.

Slow on purpose: full ASCII + UTF-16 scans of ~100 MB + ~38 MB.
"""
from __future__ import annotations

import sys as _sfp_sys
from pathlib import Path as _SfpPath
_sfp_root = str(next(p for p in _SfpPath(__file__).resolve().parents if (p / "sfpaths.py").is_file()))
if _sfp_root not in _sfp_sys.path:
    _sfp_sys.path.append(_sfp_root)
import sfpaths  # noqa: E402

import re
import struct
import time
from pathlib import Path

SF = (sfpaths.GAME_ROOT / r"Starfield.exe")
SK = (sfpaths.location("skyrim_se") / r"SkyrimSE.exe")
OUT_DIR = (sfpaths.GAME_ROOT / r"ArcaneConduit\tools")
CLIB_RTTI = Path(
    str((sfpaths.GAME_ROOT / r"SFCoreFixes\lib\commonlibsf\include\RE\IDs_RTTI.h"))
)
CLIB_ARCH = Path(
    str((sfpaths.GAME_ROOT / r"SFCoreFixes\lib\commonlibsf\include\RE\E\EffectArchetypes.h"))
)

RTTI_RE = re.compile(rb"\.\?A[UV]([A-Za-z0-9_@]+)@@")
ASCII_RE = re.compile(rb"[\x20-\x7e]{6,200}")
# Bethesda GameSetting: fMagicWardPowerMaxBase:General
SETTING_RE = re.compile(
    rb"[bisfluBISFLU][A-Z][A-Za-z0-9_]{2,96}:[A-Za-z][A-Za-z0-9_]{1,48}"
)
CLIB_ID_RE = re.compile(
    r"inline constexpr REL::ID\s+(\w+)\s*\{\s*(\d+)\s*\}"
)
ARCH_RE = re.compile(r"k(\w+)\s*=\s*(-?\d+|static_cast[^,]+)")

# Magitech / TES-magic / Starfield-unique physics. Used to *categorise*,
# not to drop the all-RTTI dumps.
KEEP = re.compile(
    r"("
    r"magic|spell|mgef|magicka|cast|projectile|explosion|hazard|"
    r"shader|imagespace|particle|gravity|antigrav|force|slowtime|"
    r"cloak|invis|paraly|telekin|summon|reanimat|absorb|dualcast|"
    r"enchant|shout|wordofpower|ward|soul|scroll|staff|concentration|"
    r"boundweapon|detectlife|nighteye|ethereal|banish|stagger|disarm|"
    r"frenzy|werewolf|vampire|grabactor|boostpack|chameleon|starborn|"
    r"starpower|plasma|emitter|beam|flame|barrier|cone|missile|arrow|"
    r"grenade|spline|decal|artobject|visualeffect|referenceeffect|"
    r"procedural|alteration|conjuration|illusion|restoration|"
    r"voicepoint|dragonsoul|rune|havok|bhk|impulse|ragdoll|"
    r"jetpack|zero.?g|gravjump|grav.?drive|afflict|radiation|"
    r"activeeffect|effectsetting|magicitem|magiccaster|magictarget|"
    r"dualvalue|peakvalue|accumulat|stimpak|spawnHazard|guideeffect|"
    r"commanded|turnundead|rally|calm|demoralize|lockeffect|openeffect|"
    r"lighteffect|darknesseffect|disguise|immunity|scriptedref|"
    r"resetflora|dropresources|capacityvalue|enhanceweapon|"
    r"trackdamage|gravitywielder"
    r")",
    re.I,
)

# Tighter buckets for the magitech report.
BUCKETS = {
    "casters": re.compile(r"MagicCaster|MagicTarget|ActiveEffect|EffectSetting|MagicItem|SpellItem|EnchantmentItem|ScrollItem|AlchemyItem|IngredientItem", re.I),
    "effects": re.compile(r"(Effect)$|EffectVisitor|ActiveEffect", re.I),
    "projectiles": re.compile(r"Projectile", re.I),
    "hazards_explosions": re.compile(r"Hazard|Explosion", re.I),
    "wards_cloaks": re.compile(r"Ward|Cloak", re.I),
    "dual_concentration": re.compile(r"DualCast|Concentration|FireAndForget|CastingType", re.I),
    "shouts_soul": re.compile(r"Shout|WordOfPower|SoulGem|SoulTrap|VoicePoint|DragonSoul", re.I),
    "gravity_force": re.compile(r"Gravity|Antigrav|ForceData|Force\b|ZeroG|GravJump|GravDrive|Jetpack|Boostpack", re.I),
    "splines_plasma": re.compile(r"Spline|Plasma|Emitter|Bendable", re.I),
    "time_space": re.compile(r"SlowTime|TimeDilat|ImageSpace|ReferenceEffect|ShaderReference|ModelReference", re.I),
    "combat_ai": re.compile(r"CombatMagic|CombatBehavior.*[Cc]ast|CombatInventoryItemMagic", re.I),
}


def pe_map(data: bytes) -> dict:
    info: dict = {"ok": False}
    if data[:2] != b"MZ":
        return info
    e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
    if data[e_lfanew : e_lfanew + 4] != b"PE\0\0":
        return info
    coff = e_lfanew + 4
    machine, nsec, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, coff)
    opt = coff + 20
    magic = struct.unpack_from("<H", data, opt)[0]
    pe32plus = magic == 0x20B
    if pe32plus:
        image_base = struct.unpack_from("<Q", data, opt + 24)[0]
        section_align = struct.unpack_from("<I", data, opt + 32)[0]
        file_align = struct.unpack_from("<I", data, opt + 36)[0]
        size_of_image = struct.unpack_from("<I", data, opt + 56)[0]
    else:
        image_base = struct.unpack_from("<I", data, opt + 28)[0]
        section_align = struct.unpack_from("<I", data, opt + 32)[0]
        file_align = struct.unpack_from("<I", data, opt + 36)[0]
        size_of_image = struct.unpack_from("<I", data, opt + 56)[0]
    sec_off = opt + opt_size
    sections = []
    for i in range(nsec):
        o = sec_off + i * 40
        name = data[o : o + 8].split(b"\0", 1)[0].decode("ascii", "ignore")
        vsize, va, raw_size, raw_ptr = struct.unpack_from("<IIII", data, o + 8)
        sections.append(
            {
                "name": name,
                "va": va,
                "vsize": vsize,
                "raw_ptr": raw_ptr,
                "raw_size": raw_size,
            }
        )
    info.update(
        {
            "ok": True,
            "machine": hex(machine),
            "pe32plus": pe32plus,
            "image_base": image_base,
            "section_align": section_align,
            "file_align": file_align,
            "size_of_image": size_of_image,
            "sections": sections,
        }
    )
    return info


def file_to_rva(pe: dict, file_off: int) -> int | None:
    if not pe.get("ok"):
        return None
    for s in pe["sections"]:
        rp, rs = s["raw_ptr"], s["raw_size"]
        if rp <= file_off < rp + max(rs, 1):
            return s["va"] + (file_off - rp)
    return None


def fmt_loc(pe: dict, file_off: int) -> str:
    rva = file_to_rva(pe, file_off)
    if rva is None:
        return f"file=0x{file_off:X}"
    va = pe["image_base"] + rva
    return f"file=0x{file_off:X} rva=0x{rva:X} va=0x{va:X}"


def demangle_rtti(raw: bytes) -> str:
    return raw.decode("ascii", "ignore").replace("@", "::")


def extract_rtti(data: bytes) -> dict[str, int]:
    """name -> first file offset of the .?AV/.?AU blob."""
    found: dict[str, int] = {}
    for m in RTTI_RE.finditer(data):
        name = demangle_rtti(m.group(1))
        if name not in found:
            found[name] = m.start()
    return found


def extract_ascii(data: bytes) -> list[tuple[int, str]]:
    out: list[tuple[int, str]] = []
    for m in ASCII_RE.finditer(data):
        s = m.group().decode("ascii", "ignore")
        out.append((m.start(), s))
    return out


def extract_utf16(data: bytes, min_chars: int = 6) -> list[tuple[int, str]]:
    """UTF-16LE runs of printable ASCII. Skips every other byte == 0."""
    out: list[tuple[int, str]] = []
    n = len(data)
    i = 0
    # Bound the scan: require even alignment for speed.
    while i + min_chars * 2 <= n:
        if data[i + 1] != 0 or not (0x20 <= data[i] <= 0x7E):
            i += 1
            continue
        j = i
        chars: list[str] = []
        while j + 1 < n and data[j + 1] == 0 and 0x20 <= data[j] <= 0x7E:
            chars.append(chr(data[j]))
            j += 2
        if len(chars) >= min_chars:
            out.append((i, "".join(chars)))
            i = j
        else:
            i += 1
    return out


def extract_settings(data: bytes) -> dict[str, int]:
    found: dict[str, int] = {}
    for m in SETTING_RE.finditer(data):
        s = m.group().decode("ascii", "ignore")
        if s not in found:
            found[s] = m.start()
    return found


def load_clib_ids() -> dict[str, int]:
    if not CLIB_RTTI.is_file():
        return {}
    text = CLIB_RTTI.read_text(encoding="utf-8", errors="ignore")
    return {m.group(1): int(m.group(2)) for m in CLIB_ID_RE.finditer(text)}


def load_archetypes() -> list[tuple[str, str]]:
    if not CLIB_ARCH.is_file():
        return []
    text = CLIB_ARCH.read_text(encoding="utf-8", errors="ignore")
    rows = []
    for m in ARCH_RE.finditer(text):
        rows.append((m.group(1), m.group(2).strip()))
    return rows


def write_lines(path: Path, lines: list[str]) -> None:
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"  wrote {path.name}  ({len(lines):,} lines, {path.stat().st_size:,} bytes)")


def dump_one(label: str, path: Path) -> dict:
    t0 = time.perf_counter()
    print(f"reading {label} {path} ({path.stat().st_size:,} bytes)...")
    data = path.read_bytes()
    pe = pe_map(data)
    print(f"  pe ok={pe.get('ok')} image_base={hex(pe.get('image_base', 0))} sections={len(pe.get('sections', []))}")
    print("  scanning RTTI...")
    rtti = extract_rtti(data)
    print(f"  rtti unique={len(rtti):,}")
    print("  scanning GameSettings...")
    settings = extract_settings(data)
    print(f"  settings unique={len(settings):,}")
    print("  scanning ASCII strings (this is the slow pass)...")
    ascii_hits = extract_ascii(data)
    print(f"  ascii strings={len(ascii_hits):,}")
    print("  scanning UTF-16LE strings...")
    utf16_hits = extract_utf16(data)
    print(f"  utf16 strings={len(utf16_hits):,}")
    elapsed = time.perf_counter() - t0
    print(f"  {label} scanned in {elapsed:.1f}s")
    return {
        "label": label,
        "path": path,
        "size": path.stat().st_size,
        "pe": pe,
        "rtti": rtti,
        "settings": settings,
        "ascii": ascii_hits,
        "utf16": utf16_hits,
        "elapsed": elapsed,
    }


def first_ascii(hits: list[tuple[int, str]], needle: str) -> tuple[int, str] | None:
    n = needle.lower()
    for off, s in hits:
        if n in s.lower():
            return off, s
    return None


def unique_matching(hits: list[tuple[int, str]], pattern: re.Pattern) -> dict[str, int]:
    found: dict[str, int] = {}
    for off, s in hits:
        if pattern.search(s) and s not in found:
            found[s] = off
    return found


def rtti_matching(rtti: dict[str, int], pattern: re.Pattern) -> dict[str, int]:
    return {k: v for k, v in rtti.items() if pattern.search(k)}


def main() -> int:
    t_all = time.perf_counter()
    clib = load_clib_ids()
    archetypes = load_archetypes()
    print(f"CommonLibSF RTTI IDs: {len(clib):,}  archetypes: {len(archetypes)}")

    sf = dump_one("starfield", SF)
    sk = dump_one("skyrim", SK) if SK.is_file() else None

    pe = sf["pe"]
    rtti = sf["rtti"]
    settings = sf["settings"]

    # --- all-RTTI dumps ---
    def rtti_listing(blob: dict) -> list[str]:
        lines = [
            f"{blob['label']} all RTTI",
            f"exe={blob['path']} size={blob['size']}",
            f"count={len(blob['rtti'])}",
            "",
        ]
        for name, off in sorted(blob["rtti"].items(), key=lambda kv: kv[0].lower()):
            lines.append(f"{name}\t{fmt_loc(blob['pe'], off)}")
        return lines

    write_lines(OUT_DIR / "_exe_rtti_all_starfield.txt", rtti_listing(sf))
    if sk:
        write_lines(OUT_DIR / "_exe_rtti_all_skyrim.txt", rtti_listing(sk))

    # --- all GameSettings ---
    set_lines = [
        "Starfield.exe GameSetting-style strings (Name:Category)",
        f"count={len(settings)}",
        "",
    ]
    for name, off in sorted(settings.items(), key=lambda kv: kv[0].lower()):
        set_lines.append(f"{name}\t{fmt_loc(pe, off)}")
    write_lines(OUT_DIR / "_exe_settings_all_starfield.txt", set_lines)

    # --- magitech deep report ---
    magic_rtti = {k: v for k, v in rtti.items() if KEEP.search(k)}
    magic_set = {k: v for k, v in settings.items() if KEEP.search(k)}
    magic_ascii = unique_matching(sf["ascii"], KEEP)
    magic_utf16 = unique_matching(sf["utf16"], KEEP)

    # Effect-class RTTI specifically (not Scaleform, not BS* shader soup unless TES).
    effect_rtti = {
        k: v
        for k, v in rtti.items()
        if k.endswith("Effect")
        and "Scaleform" not in k
        and "BSImagespace" not in k
        and "Shader" not in k
        and not k.startswith("BS")
    }

    clib_names = set(clib)
    rtti_leaf = {k.split("::")[-1] for k in rtti}
    in_exe_not_clib = sorted(
        (n for n in rtti_leaf if KEEP.search(n) and n not in clib_names),
        key=str.lower,
    )
    in_clib_not_exe = sorted(
        (n for n in clib_names if KEEP.search(n) and n not in rtti_leaf),
        key=str.lower,
    )
    effect_in_clib = sorted(n for n in effect_rtti if n.split("::")[-1] in clib_names)
    effect_not_clib = sorted(n for n in effect_rtti if n.split("::")[-1] not in clib_names)

    lines: list[str] = [
        "Starfield.exe magitech DEEP dump",
        f"exe={SF} size={sf['size']}",
        f"scan_seconds={sf['elapsed']:.1f}",
        f"rtti_all={len(rtti)} rtti_magic={len(magic_rtti)}",
        f"settings_all={len(settings)} settings_magic={len(magic_set)}",
        f"ascii_all={len(sf['ascii'])} ascii_magic_unique={len(magic_ascii)}",
        f"utf16_all={len(sf['utf16'])} utf16_magic_unique={len(magic_utf16)}",
        f"commonlib_rtti_ids={len(clib)}",
        "",
        "=== PE ===",
        f"machine={pe.get('machine')} pe32plus={pe.get('pe32plus')} image_base={hex(pe.get('image_base', 0))}",
        f"size_of_image={pe.get('size_of_image')}",
    ]
    for s in pe.get("sections", []):
        lines.append(
            f"  {s['name']:<8} va=0x{s['va']:08X} vsize=0x{s['vsize']:X} "
            f"file=0x{s['raw_ptr']:X} raw=0x{s['raw_size']:X}"
        )

    lines += ["", "=== CommonLib EffectArchetypes (header, not exe) ==="]
    for name, val in archetypes:
        # Map archetype name to likely *Effect RTTI.
        guess = {
            "ValueModifier": "ValueModifierEffect",
            "Script": "ScriptEffect",
            "Dispel": "DispelEffect",
            "CureDisease": "CureEffect",
            "Absorb": "AbsorbEffect",
            "DualValueModifier": "DualValueModifierEffect",
            "Calm": "CalmEffect",
            "Demoralize": "DemoralizeEffect",
            "Frenzy": "FrenzyEffect",
            "Disarm": "DisarmEffect",
            "CommandSummoned": "CommandSummonedEffect",
            "Invisibility": "InvisibilityEffect",
            "Light": "LightEffect",
            "Darkness": "DarknessEffect",
            "NightEye": "NightEyeEffect",
            "Lock": "LockEffect",
            "Open": "OpenEffect",
            "BoundWeapon": None,
            "SummonCreature": "SummonCreatureEffect",
            "DetectLife": "DetectLifeEffect",
            "Telekinesis": "TelekinesisEffect",
            "Paralysis": "ParalysisEffect",
            "Reanimate": "ReanimateEffect",
            "SoulTrap": "SoulTrapEffect",
            "TurnUndead": "TurnUndeadEffect",
            "Guide": "GuideEffect",
            "SummonDuplicate": "SummonDuplicateEffect",
            "CureParalysis": "CureEffect",
            "CureAddiction": "CureEffect",
            "CurePoison": "CureEffect",
            "Concussion": None,
            "Stimpak": "StimpakEffect",
            "AccumulatingMagnitude": "AccumulatingValueModifierEffect",
            "Stagger": "StaggerEffect",
            "PeakValueModifier": "PeakValueModifierEffect",
            "Cloak": "CloakEffect",
            "Command": "CommandEffect",
            "SlowTime": "SlowTimeEffect",
            "Rally": "RallyEffect",
            "EnhanceWeapon": "EnhanceWeaponEffect",
            "SpawnHazard": "SpawnHazardEffect",
            "Etherealize": "EtherealizationEffect",
            "Banish": "BanishEffect",
            "SpawnScriptedRef": "ScriptedRefEffect",
            "Disguise": "DisguiseEffect",
            "Damage": "DamageEffect",
            "Immunity": "ImmunityEffect",
            "PermanentReanimate": "ReanimateEffect",
            "Boostpack": "JetpackEffect",
            "Chameleon": None,
            "CapacityValueModifier": "CapacityValueModifierEffect",
            "ResetFlora": "ResetFloraEffect",
            "DropResources": "DropResourcesEffect",
            "Antigravity": "AntiGravityEffect",
        }.get(name)
        in_exe = ""
        if guess:
            hit = next((k for k in rtti if k.split("::")[-1] == guess), None)
            in_exe = f"  rtti={hit}" if hit else "  rtti=MISSING"
            cid = clib.get(guess)
            in_exe += f"  clib={cid}" if cid else "  clib=MISSING"
        else:
            in_exe = "  (no single Effect class mapping)"
        lines.append(f"  k{name}={val}{in_exe}")

    lines += ["", "=== TES *Effect RTTI in exe (non-shader) ==="]
    for name, off in sorted(effect_rtti.items(), key=lambda kv: kv[0].lower()):
        leaf = name.split("::")[-1]
        cid = clib.get(leaf)
        flag = f"clib={cid}" if cid else "clib=UNMAPPED"
        lines.append(f"  {name}\t{fmt_loc(pe, off)}\t{flag}")

    lines += [
        "",
        f"=== TES *Effect in exe but no CommonLib REL::ID ({len(effect_not_clib)}) ===",
        *([f"  {n}" for n in effect_not_clib] or ["  (none)"]),
        "",
        f"=== magic-ish RTTI leaf in exe, no CommonLib ID ({len(in_exe_not_clib)}) ===",
    ]
    lines.extend(f"  {n}" for n in in_exe_not_clib)

    lines += ["", "=== magic-ish CommonLib IDs not found as RTTI leaf in exe ==="]
    lines.extend(f"  {n} id={clib[n]}" for n in in_clib_not_exe[:400])
    if len(in_clib_not_exe) > 400:
        lines.append(f"  ... truncated {len(in_clib_not_exe) - 400} more")

    for bucket, pat in BUCKETS.items():
        hits = rtti_matching(rtti, pat)
        lines += ["", f"=== bucket {bucket} (rtti={len(hits)}) ==="]
        for name, off in sorted(hits.items(), key=lambda kv: kv[0].lower()):
            lines.append(f"  {name}\t{fmt_loc(pe, off)}")

    lines += ["", f"=== magic GameSettings ({len(magic_set)}) ==="]
    for name, off in sorted(magic_set.items(), key=lambda kv: kv[0].lower()):
        lines.append(f"  {name}\t{fmt_loc(pe, off)}")

    # High-value named strings with first offset (ASCII then UTF-16).
    needles = [
        "CloakEffect",
        "SlowTimeEffect",
        "TelekinesisEffect",
        "AntiGravityEffect",
        "GravityWielderEffect",
        "WardPower",
        "WardDeflection",
        "Dual Cast",
        "DualCast",
        "Concentration",
        "Fire and Forget",
        "ActorMagicCaster",
        "NonActorMagicCaster",
        "CombatMagicCasterWard",
        "CombatMagicCasterCloak",
        "HoldWard",
        "PlasmaProjectile",
        "EmitterProjectile",
        "BarrierProjectile",
        "BeamProjectile",
        "FlameProjectile",
        "ConeProjectile",
        "MissileProjectile",
        "BGSBendableSpline",
        "BGSForceData",
        "GenerateBendableSpline",
        "fMagicWardPowerMaxBase",
        "fCloakEffectUpdateInterval",
        "fMagicConcentrationNotCasterMaintainedTimer",
        "sMagicSlowTimeNoRecast",
        "sMagicConcentration",
        "Magicka",
        "StarPower",
        "TESShout",
        "TESSoulGem",
        "BGSDualCastData",
        "BGSReferenceEffect",
        "DoCombatSpellApply",
        "InterruptCast",
        "GetEquippedSpell",
        "EquipSpell",
        "CastSpell",
        "ApplyHavokImpulse",
        "PushActorAway",
        "SplineTranslateTo",
        "PlaceAtMe",
        "IncreasedGravity",
        "ReversedGravity",
        "JetpackEffect",
        "Chameleon",
        "GrabActor",
        "BoundWeapon",
        "DetectLife",
        "SoulTrap",
        "SummonCreature",
        "SpawnHazard",
        "PeakValueModifier",
        "AccumulatingMagnitude",
        "CapacityValueModifier",
        "TrackDamageEffect",
        "OnWardHit",
        "OnSpellCast",
        "OnMagicEffectApply",
        "MagicMenu",
        "EnchantConstructMenu",
        "ShoutMeter",
        "bhkTelekinesisListener",
    ]
    lines += ["", "=== named string first-hit (ascii, then utf16) ==="]
    ascii_index = {s: off for off, s in ((o, t) for o, t in sf["ascii"])}
    # exact first-hit via scan
    ascii_first: dict[str, tuple[int, str]] = {}
    utf_first: dict[str, tuple[int, str]] = {}
    lower_needles = [(n, n.lower()) for n in needles]
    for off, s in sf["ascii"]:
        sl = s.lower()
        for orig, low in lower_needles:
            if orig in ascii_first:
                continue
            if low in sl:
                ascii_first[orig] = (off, s)
        if len(ascii_first) == len(needles):
            break
    for off, s in sf["utf16"]:
        sl = s.lower()
        for orig, low in lower_needles:
            if orig in utf_first:
                continue
            if low in sl:
                utf_first[orig] = (off, s)
        if len(utf_first) == len(needles):
            break
    for n in needles:
        a = ascii_first.get(n)
        u = utf_first.get(n)
        a_s = f"ascii[{fmt_loc(pe, a[0])}] `{a[1][:96]}`" if a else "ascii=MISS"
        u_s = f"utf16[{fmt_loc(pe, u[0])}] `{u[1][:96]}`" if u else "utf16=MISS"
        lines.append(f"  {n}: {a_s} | {u_s}")

    lines += ["", f"=== magic ASCII unique strings ({len(magic_ascii)}) ==="]
    for name, off in sorted(magic_ascii.items(), key=lambda kv: kv[0].lower()):
        if len(name) > 160:
            continue
        lines.append(f"  {name}\t{fmt_loc(pe, off)}")

    lines += ["", f"=== magic UTF-16 unique strings ({len(magic_utf16)}) ==="]
    for name, off in sorted(magic_utf16.items(), key=lambda kv: kv[0].lower()):
        if len(name) > 160:
            continue
        lines.append(f"  {name}\t{fmt_loc(pe, off)}")

    if sk:
        sk_rtti = set(sk["rtti"])
        sf_rtti = set(rtti)
        sk_magic = {n for n in sk_rtti if KEEP.search(n)}
        sf_magic = {n for n in sf_rtti if KEEP.search(n)}
        lines += [
            "",
            "=== DIFF vs Skyrim (magic-filtered RTTI, NO 80-char cutoff) ===",
            f"skyrim rtti_all={len(sk_rtti)} magic={len(sk_magic)}",
            f"starfield rtti_all={len(sf_rtti)} magic={len(sf_magic)}",
            "",
            f"--- magic RTTI only in SKYRIM ({len(sk_magic - sf_magic)}) ---",
        ]
        lines.extend(f"  {n}" for n in sorted(sk_magic - sf_magic, key=str.lower))
        lines += ["", f"--- magic RTTI only in STARFIELD ({len(sf_magic - sk_magic)}) ---"]
        lines.extend(f"  {n}" for n in sorted(sf_magic - sk_magic, key=str.lower))

        sk_set = set(sk["settings"])
        sf_set = set(settings)
        sk_mset = {n for n in sk_set if KEEP.search(n)}
        sf_mset = {n for n in sf_set if KEEP.search(n)}
        lines += [
            "",
            f"--- magic settings only in SKYRIM ({len(sk_mset - sf_mset)}) ---",
        ]
        lines.extend(f"  {n}" for n in sorted(sk_mset - sf_mset, key=str.lower))
        lines += ["", f"--- magic settings only in STARFIELD ({len(sf_mset - sk_mset)}) ---"]
        lines.extend(f"  {n}" for n in sorted(sf_mset - sk_mset, key=str.lower))

    write_lines(OUT_DIR / "_exe_magic_deep.txt", lines)
    print(f"done in {time.perf_counter() - t_all:.1f}s")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
