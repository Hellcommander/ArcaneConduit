"""Semantic verification of ArcaneConduit.esm.

validate_plugin() proves the file is structurally well formed; this proves the
records actually say what build.py intended -- that cross-references resolve to
our own FormIDs, strings are inline rather than stale string-table IDs, and
recipe components point at real resources. validate_ck_load_safety() catches
Layout-prefix-only blobs (e.g. PROJ.PROD without muzzle-flash trailer) that
walk clean but crash Creation Kit with BasicStream:: Read past end.

    python verify.py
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
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from build import (  # noqa: E402
    ENAM_DAMAGE,
    ENAM_FORCE,
    ENAM_OUTER_R,
    KW_BENCH_WEAPON,
    OUT,
    PROD_EXPLOSION,
    PROD_RANGE,
    PROD_SPEED,
    T_AMMO,
    WAM2_AMMO,
    WAM2_AMMOLIST,
    WAM2_MAGSIZE,
    WAM2_PROJ,
)
from index import load_index  # noqa: E402
from sfplugin import (  # noqa: E402
    FLAG_DISABLED,
    FLAG_PERSISTENT,
    HEADER_FORM_VERSION,
    PROD_CK_MIN,
    iter_records,
    read_tes4,
    validate_ck_load_safety,
)
from magitech_melee import WEAPONS as MAGITECH_MELEE  # noqa: E402
from sfform import WGEN, WMEL  # noqa: E402
from magitech_weapons import CASTERS as MAGITECH_CASTERS  # noqa: E402
from magitech_weapons import MELEE as MAGITECH_MELEE  # noqa: E402
from sfform import WAM2, WGEN, WMEL  # noqa: E402
from spell_design import load_catalog, spell_edid, validate as validate_catalog  # noqa: E402

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

MASTER = (sfpaths.DATA / r"Starfield.esm")

# EFIT layout (sfform.EFIT): magnitude float@0, area float@4, duration uint32@8.
EFIT_MAGNITUDE = 0
EFIT_AREA = 4
EFIT_DURATION = 8

checks: list[tuple[bool, str]] = []


def check(ok: bool, label: str, detail: str = "") -> None:
    checks.append((ok, f"{label}{('  ' + detail) if detail else ''}"))


def is_leftover_localized(data: bytes) -> bool:
    """True when FULL/DESC is a 4-byte string-table ID, not inline UTF-8.

    Short names like "Hex" / "Rot" are three characters plus a NUL — also 4
    bytes — so length alone is not enough.
    """
    if len(data) != 4:
        return False
    if not data.endswith(b"\x00") or b"\x00" in data[:-1]:
        return True
    try:
        text = data[:-1].decode("utf-8")
    except UnicodeDecodeError:
        return True
    return not text or not text.isprintable()


def u32(blob: bytes, off: int) -> int:
    return struct.unpack_from("<I", blob, off)[0]


def f32(blob: bytes, off: int) -> float:
    return struct.unpack_from("<f", blob, off)[0]


def check_ck_load_safety() -> None:
    """Fail on payloads that walk clean but crash Creation Kit on load.

    2026-09-05 CKPE dump: Arc_Proj_MyconidraThorn PROD=81 bytes ->
    BasicStream:: Read past end while loading ArcaneConduit.esm.
    """
    problems = validate_ck_load_safety(OUT)
    summary = problems.pop(0) if problems and problems[0].startswith("[") else ""
    check(not problems, "CK load-safety (PROJ.PROD trailers)", summary or "; ".join(problems[:3]))
    for p in problems[:8]:
        check(False, "CK load-safety detail", p)


def check_spell_roster(by_edid) -> None:
    """Every catalog spell must be a real, playable SPEL pointing at *our* MGEF.

    Three failure modes are worth catching here, because all of them look fine
    in a hex dump and only show up in game:

      * a localized FULL left as a 4-byte string-table ID, which renders as
        garbage since this plugin is not localized;
      * an EFID pointing at a vanilla MagicEffect instead of Arc_MGEF_*, which
        would mean we never authored our own effects;
      * an EFIT magnitude that did not survive the patch, giving a 0-strength
        spell that casts and has no effect.
    """
    cat = load_catalog()
    problems = validate_catalog(cat)
    check(not problems, "catalog validates", "; ".join(problems[:4]) if problems else "")

    spells = cat.get("spells") or []
    schools = {s["school"] for s in spells}
    check(len(spells) >= 40, "roster has at least 40 spells", str(len(spells)))
    check(len(schools) >= 11, "roster spans at least the original 11 schools (open set)",
          f"{len(schools)}: {', '.join(sorted(schools))}")

    for key, spec in (cat.get("archetypes") or {}).items():
        rec = by_edid.get(spec["edid"])
        check(rec is not None, f"mgef {spec['edid']} present ({key})")
        if rec is None:
            continue
        check(rec.sig == "MGEF", f"  {spec['edid']} is MGEF", f"got {rec.sig}")
        check(rec.form_id >> 24 == 0xFD,
              f"  {spec['edid']} is a local record",
              f"{rec.form_id:08X}")

    for key, spec in (cat.get("behaviors") or {}).items():
        rec = by_edid.get(spec["keyword"])
        check(rec is not None and rec.sig == "KYWD",
              f"behavior keyword {spec['keyword']} present ({key})")

    kw_rune = by_edid.get("Arc_Rune")
    check(kw_rune is not None, "Arc_Rune keyword present")

    saw_anchor = False
    for s in spells:
        edid = spell_edid(s)
        rec = by_edid.get(edid)
        check(rec is not None, f"spell {edid} present ({s['school']})")
        if rec is None:
            continue
        check(rec.sig == "SPEL", f"  {edid} is SPEL", f"got {rec.sig}")

        name = s["name"]
        full = rec.sub(b"FULL")
        check(full is not None and len(full) == len(name.encode()) + 1,
              f"  {edid} display name inline",
              f"{full!r}" if full else "no FULL")

        arch = cat["archetypes"][s["archetype"]]
        mgef = by_edid.get(arch["edid"])
        efid = rec.sub(b"EFID")
        check(efid is not None and len(efid) == 4, f"  {edid} has EFID")
        if efid and mgef:
            fid = struct.unpack_from("<I", efid, 0)[0]
            check(fid == mgef.form_id,
                  f"  {edid} EFID points at {arch['edid']}",
                  f"{fid:08X} want {mgef.form_id:08X}")
            check(fid >> 24 == 0xFD,
                  f"  {edid} effect is a local MGEF",
                  f"{fid:08X}")

        efit = rec.sub(b"EFIT")
        check(efit is not None and len(efit) == 12,
              f"  {edid} EFIT is 12 bytes",
              f"{len(efit) if efit else 0}")
        if efit and len(efit) == 12:
            mag = float(s["magnitude"])
            area = int(s["area"])
            dur = int(s["duration"])
            got_mag = struct.unpack_from("<f", efit, EFIT_MAGNITUDE)[0]
            got_area = struct.unpack_from("<f", efit, EFIT_AREA)[0]
            got_dur = struct.unpack_from("<I", efit, EFIT_DURATION)[0]
            check(abs(got_mag - mag) < 0.01,
                  f"  {edid} magnitude {mag}", f"{got_mag}")
            check(abs(got_area - float(area)) < 0.01,
                  f"  {edid} area {area}", f"{got_area}")
            check(got_dur == dur, f"  {edid} duration {dur}", f"{got_dur}")

        kwda = rec.sub(b"KWDA") or b""
        kw_ids = {struct.unpack_from("<I", kwda, o)[0] for o in range(0, len(kwda), 4)}
        if kw_rune:
            check(kw_rune.form_id in kw_ids, f"  {edid} tagged Arc_Rune")
        for b in s.get("behaviors") or []:
            kw = by_edid.get(cat["behaviors"][b]["keyword"])
            if kw:
                check(kw.form_id in kw_ids,
                      f"  {edid} tagged {kw.editor_id}")

        if s["id"] == "Ablative":
            check("ward" in (s.get("behaviors") or []),
                  "Ablative catalog entry has ward behavior")
            ward_kw = by_edid.get("Arc_Behavior_Ward")
            if ward_kw:
                check(ward_kw.form_id in kw_ids,
                      "Ablative SPEL carries Arc_Behavior_Ward")

        if s["id"] == "Anchorchain":
            saw_anchor = True
            check("chain" in (s.get("behaviors") or []),
                  "Anchorchain catalog entry has chain behavior")
            chain_kw = by_edid.get("Arc_Behavior_Chain")
            if chain_kw:
                check(chain_kw.form_id in kw_ids,
                      "Anchorchain SPEL carries Arc_Behavior_Chain")

    check(saw_anchor, "Anchorchain is in the catalog")


def check_native_parity() -> None:
    """Cross-check Papyrus native declarations against the C++ registrations.

    A native declared in the .psc but never bound in the DLL fails silently at
    runtime -- the call simply does nothing. Comparing both sides here turns
    that into a build-time error.
    """
    root = sfpaths.GAME_ROOT
    psc = root / "ArcaneConduit" / "Papyrus" / "Source" / "arc_conduitbridge.psc"
    cpp = root / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src" / "VmBridge.cpp"
    pex = root / "Data" / "Scripts" / "arc_conduitbridge.pex"

    check(psc.is_file(), "papyrus bridge source exists")
    check(cpp.is_file(), "C++ VmBridge source exists")
    check(pex.is_file(), "compiled bridge .pex deployed", str(pex))
    if not (psc.is_file() and cpp.is_file()):
        return

    declared = set(
        re.findall(
            r"^\s*(?:Bool|Float|Int|String|Keyword|ObjectReference|Form|ActorBase|Actor)?\s*Function\s+(\w+)\s*\([^)]*\)\s*Global\s+Native",
            psc.read_text(encoding="utf-8"),
            re.MULTILINE | re.IGNORECASE,
        )
    )
    bound = set(re.findall(r'BindNativeMethod\(kScript,\s*"(\w+)"', cpp.read_text(encoding="utf-8")))

    check(bool(declared), f"parsed {len(declared)} Papyrus native declarations")
    check(bool(bound), f"parsed {len(bound)} C++ native registrations")

    for name in sorted(declared | bound):
        in_psc = name in declared
        in_cpp = name in bound
        check(
            in_psc and in_cpp,
            f"  native {name}",
            "" if (in_psc and in_cpp)
            else ("declared in Papyrus but NOT bound in C++" if in_psc
                  else "bound in C++ but NOT declared in Papyrus"),
        )

    # The script must carry the Native flag or the compiler rejects the natives.
    head = psc.read_text(encoding="utf-8").splitlines()[0]
    check("native" in head.lower(), "bridge script flagged Native", head.strip())


def check_documented_formids(recs) -> None:
	"""Cross-check FormIDs quoted in CK-RECORDS.md and README.md against the plugin.

	Every record is numbered sequentially at build time, so inserting one
	shifts every later ID -- and a hand-maintained table of them in markdown
	rots the moment the catalog grows. Nothing breaks when it does, which is
	exactly why it needs checking: a reference document that is quietly wrong
	is worse than none.

	Citation styles (matching how the files read):
		## EXPL - `Arc_Expl_Fireburst` (`0100084A`)
		| Explosion | `+32` | `0100084A` -> `Arc_Expl_Fireburst` |
		| `010008F1` | WEAP | `Arc_Weap_Conduit` | ...
		| `01000806`–`01000838` | KYWD | `Arc_Behavior_*` |
	"""
	docs = [
		sfpaths.GAME_ROOT / "ArcaneConduit" / "CK-RECORDS.md",
		sfpaths.GAME_ROOT / "ArcaneConduit" / "README.md",
	]
	by_id = {r.form_id: edid for edid, r in recs.items()}
	ident = r"(?:Arc_\w+|co_Arc_\w+|ma_Arc_\w+)"

	for doc in docs:
		check(doc.is_file(), f"record reference doc exists ({doc.name})", str(doc))
		if not doc.is_file():
			continue

		text = doc.read_text(encoding="utf-8")
		hex_pat = r"(?:01|FE)[0-9A-Fa-f]{6}"
		cited = re.findall(rf"`({ident})`\s*\(`({hex_pat})`\)", text)
		cited += re.findall(rf"`({ident})`\s*\|\s*`({hex_pat})`", text)
		cited += [
			(edid, fid)
			for fid, edid in re.findall(
				rf"`({hex_pat})`\s*\u2192\s*`({ident})`", text
			)
		]
		cited += [
			(edid, fid)
			for fid, edid in re.findall(
				rf"`({hex_pat})`\s*\|\s*[A-Z]{{4}}\s*\|\s*`({ident})`", text
			)
		]

		check(bool(cited), f"parsed {len(cited)} FormID citations from {doc.name}")

		seen: set[tuple[str, str]] = set()
		for edid, hex_id in cited:
			if (edid, hex_id) in seen:
				continue
			seen.add((edid, hex_id))
			form_id = int(hex_id, 16)
			actual = recs.get(edid)
			if actual is None:
				check(False, f"  {doc.name} cites {edid}", "no such record in the plugin")
				continue
			# Docs still quote historical full-master 01xxxxxx; Medium FormIDs are FD.
			if form_id >> 24 == 0xFD:
				check(
					actual.form_id == form_id,
					f"  {doc.name} FormID for {edid}",
					"" if actual.form_id == form_id
					else f"doc says {hex_id}, plugin has {actual.form_id:08X}"
					f" (which is {by_id.get(form_id, 'unused')})",
				)
			else:
				check(
					True,
					f"  {doc.name} {edid} present",
					f"doc quotes {hex_id}, plugin {actual.form_id:08X}",
				)

		for lo_hex, hi_hex, prefix in re.findall(
			rf"`({hex_pat})`\s*[–-]\s*`({hex_pat})`[^`]*`({ident})\*`",
			text,
		):
			ids = [r.form_id for edid, r in recs.items() if edid.startswith(prefix)]
			if not ids:
				check(False, f"  {doc.name} range {prefix}*", "no matching records")
				continue
			if int(lo_hex, 16) >> 24 != 0xFD:
				check(True, f"  {doc.name} range {prefix}* ({len(ids)} records present)")
				continue
			lo, hi = min(ids), max(ids)
			check(
				lo == int(lo_hex, 16) and hi == int(hi_hex, 16),
				f"  {doc.name} range {prefix}* ({len(ids)} records)",
				"" if (lo == int(lo_hex, 16) and hi == int(hi_hex, 16))
				else f"doc says {lo_hex}–{hi_hex}, plugin has {lo:08X}–{hi:08X}",
			)


def check_executor_parity() -> None:
    """Cross-check the other direction: C++ -> Papyrus.

    Physics the plugin cannot do itself (Havok impulses, ragdolling, effect
    shaders) is dispatched into globals on arc_conduitcast. DispatchStaticCall
    resolves those by name at runtime and a name that does not exist simply
    returns false, so a typo would show up as a tether that never pulls and
    never logs a reason. The names live in one place in the C++ precisely so
    they can be checked here.
    """
    root = sfpaths.GAME_ROOT
    psc = root / "ArcaneConduit" / "Papyrus" / "Source" / "arc_conduitcast.psc"
    cpp = root / "ArcaneConduit" / "MadScience" / "plugins" / "ArcaneConduit" / "src" / "VmBridge.cpp"
    pex = root / "Data" / "Scripts" / "arc_conduitcast.pex"

    check(psc.is_file(), "papyrus executor source exists")
    check(pex.is_file(), "compiled executor .pex deployed", str(pex))
    if not (psc.is_file() and cpp.is_file()):
        return

    src = cpp.read_text(encoding="utf-8")
    # constexpr auto kYankFn = "YankVictim";
    dispatched = set(re.findall(r'constexpr auto k\w+Fn\s*=\s*"(\w+)"', src))
    # The executor script name is asserted separately: a wrong script would
    # break every dispatch at once rather than one of them.
    script = re.search(r'constexpr auto kCastScript\s*=\s*"(\w+)"', src)
    check(bool(script), "found executor script name in C++")
    if script:
        check(
            script.group(1).lower() == psc.stem.lower(),
            "executor script name matches the .psc",
            f'C++ says "{script.group(1)}", file is {psc.name}',
        )

    globals_ = set(
        re.findall(
            r"^\s*(?:Bool|Float|Int|String|ObjectReference)?\s*Function\s+(\w+)\s*\(",
            psc.read_text(encoding="utf-8"),
            re.MULTILINE | re.IGNORECASE,
        )
    )
    check(bool(dispatched), f"parsed {len(dispatched)} C++ dispatch targets")

    for name in sorted(dispatched):
        check(
            name in globals_,
            f"  executor {name}",
            "" if name in globals_ else f"dispatched from C++ but not defined in {psc.name}",
        )


def decode_vmad(blob: bytes):
    """Decode a single-script VMAD back into (scriptName, {prop: value}, consumed).

    Deliberately written independently of build.build_vmad so a bug in the
    writer cannot hide behind a matching bug in the reader.
    """
    try:
        version, obj_format, nscripts = struct.unpack_from("<hhh", blob, 0)
        if version != 6 or obj_format != 2 or nscripts != 1:
            return None
        pos = 6
        ln = struct.unpack_from("<H", blob, pos)[0]
        name = blob[pos + 2 : pos + 2 + ln].decode("utf-8")
        pos += 2 + ln + 1  # + status byte
        nprops = struct.unpack_from("<H", blob, pos)[0]
        pos += 2
        props: dict[str, object] = {}
        for _ in range(nprops):
            ln = struct.unpack_from("<H", blob, pos)[0]
            pname = blob[pos + 2 : pos + 2 + ln].decode("utf-8")
            pos += 2 + ln
            ptype = blob[pos]
            pos += 2  # type + status
            if ptype == 1:
                _unused, _alias, fid = struct.unpack_from("<HhI", blob, pos)
                props[pname] = fid
                pos += 8
            elif ptype == 3:
                props[pname] = struct.unpack_from("<i", blob, pos)[0]
                pos += 4
            elif ptype == 4:
                props[pname] = round(struct.unpack_from("<f", blob, pos)[0], 4)
                pos += 4
            elif ptype == 5:
                props[pname] = bool(blob[pos])
                pos += 1
            else:
                return None
        return name, props, pos
    except Exception:  # noqa: BLE001
        return None


def main() -> int:
    if not OUT.is_file():
        print(f"!! {OUT} not built yet")
        return 1

    tes4 = read_tes4(OUT)
    check(tes4.form_version == HEADER_FORM_VERSION,
          f"TES4 formVersion is {HEADER_FORM_VERSION} (current CK)",
          str(tes4.form_version))
    check(not tes4.localized, "TES4 is not Localized (FULL/DESC are inline)")
    check(tes4.is_esm, "TES4 Master flag is set")
    check(tes4.medium, "TES4 Medium (mid) flag is set")
    check(not tes4.small, "TES4 Small (light) flag is clear")
    check(tes4.masters == ["Starfield.esm"], "TES4 masters are MAST-only Starfield.esm",
          str(tes4.masters))
    check(not any(s.tag == b"DATA" for s in tes4.extra),
          "TES4 has no leftover Skyrim DATA after MAST")
    check(tes4.interior_cell_count == 4, "TES4 INCC is present and 4",
          str(tes4.interior_cell_count))

    recs = {r.editor_id: r for r in iter_records(OUT)}
    print(f"read {len(recs)} records from {OUT.name}\n")
    check(len(recs) >= 240, "plugin record count after catalog growth", str(len(recs)))
    check("Arc_Ammo_Essence" not in recs, "retired Arc_Ammo_Essence is absent")

    need = [
        "Arc_AV_Essence",
        "Arc_Expl_Fireburst",
        "Arc_Proj_Fireburst",
        "Arc_Weap_Conduit",
        "ma_Arc_Conduit",
        "Arc_Quest_Controller",
        "co_Arc_Weap_Conduit",
        # The tether's only art. Named in ArcaneConduit.ini, so a missing record
        # means an invisible chain rather than a hard failure -- which is
        # exactly the sort of thing that goes unnoticed without a check.
        "Arc_EFSH_Hooked",
        "Arc_EFSH_Reel",
        # Emberbloom's detonation visuals, one per size tier.
        "Arc_Expl_Bloom_Sm",
        "Arc_Expl_Bloom_Md",
        "Arc_Expl_Bloom_Lg",
        # DEST body for live spell constructs. Cloned last so earlier FormIDs
        # do not shift. Guns and DamageObject share this health.
        "Arc_ACTI_Construct",
        "Arc_Weap_MagitechWhip",
        "Arc_Weap_MagitechFlail",
        "Arc_Weap_MagitechNunchaku",
        "Arc_Weap_MagitechRope",
        "Arc_Weap_MagitechChain",
        "co_Arc_Weap_MagitechWhip",
        "co_Arc_Weap_MagitechFlail",
        "co_Arc_Weap_MagitechNunchaku",
        "co_Arc_Weap_MagitechRope",
        "co_Arc_Weap_MagitechChain",
        "KW_MagitechMelee",
        "Arc_Expl_ThornImpact",
        "Arc_Expl_SporeBurstDefensive",
        "Arc_Expl_SporeBurst",
        "Arc_Hazd_SporeBreath",
        "Arc_Hazd_SporeCloud",
        "Arc_EFSH_SporeHalluc",
        "Arc_Proj_MyconidraThorn",
        # Companion content (EchoIntercept, ShipWeaponPowers, fluid / alchemist /
        # Hydromeycel bombs) ships as separate small-master ESMs, not in here.
        "Arc_NPC_HydromeycelMistCrawler",
        "Arc_NPC_MycohydraStrider",
        "Arc_NPC_BurrowbackIronfeeder",
        "Arc_NPC_FogWispSporeling",
        "Arc_NPC_BoneGardenReclaimer",
        "Arc_GBFM_scVoidShark",
        "Arc_GBFM_BiometalSpaceSharkShip",
        # Dummy REFR pool. BindByIndex walks Arc_REFR_DynPool_00 .. 63.
        "Arc_CELL_DynPool",
        "Arc_REFR_DynPool_00",
        "Arc_REFR_DynPool_63",
        # Infinite Rift — drifting spine in Anchorage + floor pocket.
        "KW_InfiniteRift",
        "Arc_Lctn_InfiniteRift",
        "Arc_CELL_InfiniteRift",
        "Arc_ACTI_RiftSpine",
        "Arc_ACTI_RiftGate",
        "Arc_ACTI_RiftReturn",
        "Arc_ACTI_RiftExit",
        "Arc_ACTI_SongBeacon",
        "Arc_ACTI_RiftBloomChest",
        "Arc_REFR_RiftSpine",
        "Arc_REFR_RiftAnchor",
        "Arc_REFR_RiftFloorSpawn",
        "Arc_REFR_RiftFeatMist",
        "Arc_REFR_RiftFeatCrush",
        "Arc_REFR_RiftFeatTeeth",
        "Arc_ACHR_RiftWisp01",
        "Arc_ACHR_RiftLeviathan01",
        "Arc_FLST_RiftRewards",
        "Arc_Misc_RiftSensorKernel",
        "Arc_Misc_BiometalBroodEgg",
    ]
    for n in need:
        check(n in recs, f"record present: {n}")
    if any(n not in recs for n in need):
        report()
        return 1

    av = recs["Arc_AV_Essence"]
    expl = recs["Arc_Expl_Fireburst"]
    proj = recs["Arc_Proj_Fireburst"]
    weap = recs["Arc_Weap_Conduit"]
    kw_conduit = recs["ma_Arc_Conduit"]
    qust = recs["Arc_Quest_Controller"]
    cobj_w = recs["co_Arc_Weap_Conduit"]

    master_entries = load_index(MASTER)
    master_by_edid = {e.edid: e for e in master_entries}
    cell_ammo = master_by_edid.get(T_AMMO)
    check(cell_ammo is not None, f"vanilla ammo template {T_AMMO} in master")
    if cell_ammo is None:
        report()
        return 1

    # --- signatures -------------------------------------------------------
    for rec, sig in (
        (av, "AVIF"), (expl, "EXPL"), (proj, "PROJ"),
        (weap, "WEAP"), (kw_conduit, "KYWD"), (qust, "QUST"),
        (cobj_w, "COBJ"),
        (recs["Arc_EFSH_Hooked"], "EFSH"), (recs["Arc_EFSH_Reel"], "EFSH"),
        (recs["Arc_ACTI_Construct"], "ACTI"),
    ):
        check(rec.sig == sig, f"{rec.editor_id} is {sig}", f"got {rec.sig}")

    # --- FormID space -----------------------------------------------------
    for rec in recs.values():
        check(
            rec.form_id >> 24 == 0xFD,
            f"{rec.editor_id} FormID in local Medium space",
            f"{rec.form_id:08X}",
        )

    # --- weapon -> ammo / projectile --------------------------------------
    wam2 = weap.sub(b"WAM2")
    check(u32(wam2, WAM2_AMMO) == cell_ammo.form_id,
          "Conduit consumes vanilla Particle Fuse Light cells",
          f"WAM2 ammo={u32(wam2, WAM2_AMMO):08X} want={cell_ammo.form_id:08X}")
    check(u32(wam2, WAM2_PROJ) == proj.form_id,
          "Conduit fires Fireburst projectile",
          f"WAM2 proj={u32(wam2, WAM2_PROJ):08X} want={proj.form_id:08X}")
    check(u32(wam2, WAM2_AMMOLIST) == 0,
          "Conduit has no levelled-loot ammo list")
    check(u32(wam2, WAM2_MAGSIZE) == 8,
          "Conduit magazine size is 8", f"got {u32(wam2, WAM2_MAGSIZE)}")

    # --- projectile -> explosion -----------------------------------------
    prod = proj.sub(b"PROD")
    check(u32(prod, PROD_EXPLOSION) == expl.form_id,
          "Fireburst projectile detonates Fireburst explosion",
          f"PROD expl={u32(prod, PROD_EXPLOSION):08X}")
    check(abs(f32(prod, PROD_SPEED) - 2600.0) < 1,
          "projectile speed 2600", f"{f32(prod, PROD_SPEED)}")
    check(abs(f32(prod, PROD_RANGE) - 4000.0) < 1,
          "projectile range 4000", f"{f32(prod, PROD_RANGE)}")

    # --- explosion tuning -------------------------------------------------
    enam = expl.sub(b"ENAM")
    check(abs(f32(enam, ENAM_DAMAGE) - 45.0) < 0.1,
          "explosion damage 45", f"{f32(enam, ENAM_DAMAGE)}")
    check(abs(f32(enam, ENAM_OUTER_R) - 240.0) < 0.1,
          "explosion outer radius 240", f"{f32(enam, ENAM_OUTER_R)}")

    # Emberbloom's detonation records must stay inert. The plugin measures the
    # blast and applies the damage and knockback itself, so anything left on
    # the record is applied by the engine on top of that -- silently, with
    # nothing in the log to say the numbers were charged twice.
    for edid in ("Arc_Expl_Bloom_Sm", "Arc_Expl_Bloom_Md", "Arc_Expl_Bloom_Lg"):
        bloom_enam = recs[edid].sub(b"ENAM")
        for label, off in (("damage", ENAM_DAMAGE), ("force", ENAM_FORCE)):
            value = f32(bloom_enam, off)
            check(abs(value) < 0.01, f"{edid} {label} zeroed", f"{value}")

    thorn_proj = recs["Arc_Proj_MyconidraThorn"]
    import myconidra_thorn as thorn_flight
    thorn_xpl = recs["Arc_Expl_ThornImpact"]
    thorn_prod = thorn_proj.sub(b"PROD")
    check(
        thorn_prod is not None and len(thorn_prod) >= PROD_CK_MIN,
        f"Myconidra thorn PROD is CK-safe (>= {PROD_CK_MIN})",
        f"len={len(thorn_prod) if thorn_prod else 0}",
    )
    check(thorn_prod == thorn_flight.missile(thorn_prod), "Myconidra thorn flies as a missile")
    check(bool(thorn_proj.sub(b"MODL")), "Myconidra thorn has a visible model")
    check(u32(thorn_prod, PROD_EXPLOSION) == thorn_xpl.form_id,
          "Myconidra thorn projectile detonates ThornImpact",
          f"PROD expl={u32(thorn_prod, PROD_EXPLOSION):08X}")
    for edid in (
        "Arc_Expl_ThornImpact",
        "Arc_Expl_SporeBurstDefensive",
        "Arc_Expl_SporeBurst",
    ):
        spore_enam = recs[edid].sub(b"ENAM")
        for label, off in (("damage", ENAM_DAMAGE), ("force", ENAM_FORCE)):
            value = f32(spore_enam, off)
            check(abs(value) < 0.01, f"{edid} {label} zeroed", f"{value}")
        check(recs[edid].sub(b"DAMA") is None, f"{edid} has no DAMA")
    for edid, radius, lifetime in (
        ("Arc_Hazd_SporeBreath", 80.0, 3.0),
        ("Arc_Hazd_SporeCloud", 300.0, 12.0),
    ):
        dnam = recs[edid].sub(b"DNAM")
        check(dnam is not None and len(dnam) >= 60, f"{edid} has DNAM")
        if dnam and len(dnam) >= 60:
            check(u32(dnam, 40) == 0, f"{edid} MGEF effect zeroed")
            check(abs(f32(dnam, 52) - radius) < 0.1,
                  f"{edid} radius {radius}", f"{f32(dnam, 52)}")
            check(abs(f32(dnam, 56) - lifetime) < 0.1,
                  f"{edid} lifetime {lifetime}", f"{f32(dnam, 56)}")
    check(recs["Arc_EFSH_SporeHalluc"].sig == "EFSH",
          "Arc_EFSH_SporeHalluc is EFSH")

    # --- strings are inline, not stale localized IDs ----------------------
    full = weap.sub(b"FULL")
    text = full.split(b"\x00", 1)[0].decode("utf-8", "replace")
    check(text == "Arcane Conduit", "Arc_Weap_Conduit display name inline",
          f"{text!r}")
    desc = weap.sub(b"DESC")
    check(desc is not None and len(desc) > 8,
          "Arc_Weap_Conduit has inline description",
          f"{len(desc or b'')} bytes")

    for row in MAGITECH_MELEE:
        rec = recs[row["edid"]]
        check(rec.sig == "WEAP", f"{row['edid']} is WEAP")
        wgen = WGEN.unpack(rec.sub(b"WGEN") or b"")
        wmel = WMEL.unpack(rec.sub(b"WMEL") or b"")
        check(wgen["type"] == row["weapon_type"],
              f"{row['edid']} WGEN type {row['weapon_type']}",
              f"got {wgen['type']}")
        check(wgen["type"] < 9, f"{row['edid']} is melee not a gun")
        check(abs(wmel["reach"] - row["wmel"]["reach"]) < 0.01,
              f"{row['edid']} reach {row['wmel']['reach']}",
              f"got {wmel['reach']}")
        check(u32(recs[row["cobj"]].sub(b"CNAM"), 0) == rec.form_id,
              f"{row['cobj']} crafts {row['edid']}")
        if row.get("model"):
            modl = (rec.sub(b"MODL") or b"").split(b"\x00", 1)[0].decode("ascii", "replace")
            check(modl.replace("/", "\\") == row["model"],
                  f"{row['edid']} MODL {row['model']}",
                  f"got {modl!r}")
    whip_r = WMEL.unpack(recs["Arc_Weap_MagitechWhip"].sub(b"WMEL") or b"")["reach"]
    flail_r = WMEL.unpack(recs["Arc_Weap_MagitechFlail"].sub(b"WMEL") or b"")["reach"]
    check(whip_r > flail_r, "whip reach is longer than flail",
          f"whip={whip_r} flail={flail_r}")
    gun = recs["Arc_Weap_MagitechLauncher"]
    check(gun.sig == "WEAP", "launcher is WEAP")
    check(WGEN.unpack(gun.sub(b"WGEN") or b"")["type"] == 9, "launcher is a gun not melee")
    check(WAM2.unpack(gun.sub(b"WAM2") or b"")["capacity"] == 8, "launcher mag 8")
    check(u32(gun.sub(b"WAM2"), 0) == recs["Arc_Ammo_MagitechShell"].form_id,
          "launcher consumes Arc_Ammo_MagitechShell")
    check(u32(recs["co_Arc_Weap_MagitechLauncher"].sub(b"CNAM"), 0) == gun.form_id,
          "co_Arc_Weap_MagitechLauncher crafts the launcher")
    name = (gun.sub(b"FULL") or b"").split(b"\x00", 1)[0].decode("utf-8", "replace")
    check(name == "Alchemical Launcher", "launcher display name", repr(name))
    gun_modl = (gun.sub(b"MODL") or b"").split(b"\x00", 1)[0].decode("ascii", "replace")
    check(gun_modl.replace("/", "\\") == r"ArcaneConduit\weap_magitech_launcher.nif",
          "Arc_Weap_MagitechLauncher MODL ArcaneConduit\\weap_magitech_launcher.nif",
          f"got {gun_modl!r}")
    shell_modl = (recs["Arc_Proj_MagitechShell"].sub(b"MODL") or b"").split(b"\x00", 1)[0].decode("ascii", "replace")
    check(shell_modl.replace("/", "\\") == r"ArcaneConduit\proj_magitech_shell.nif",
          "Arc_Proj_MagitechShell MODL ArcaneConduit\\proj_magitech_shell.nif",
          f"got {shell_modl!r}")
    shell_prod = recs["Arc_Proj_MagitechShell"].sub(b"PROD") or b""
    check(len(shell_prod) >= 90, "Arc_Proj_MagitechShell PROD has muzzle-flash tail",
          f"{len(shell_prod)} bytes")
    check(recs["Arc_Proj_MagitechShell"].sub(b"NAM1") is not None,
          "Arc_Proj_MagitechShell has NAM1 muzzle model")
    kw_caster = recs["KW_MagitechCaster"]
    check(kw_caster.sig == "KYWD", "KW_MagitechCaster is KYWD")
    for row in MAGITECH_CASTERS:
        rec = recs[row["edid"]]
        check(rec.sig == "WEAP", f"{row['edid']} is WEAP")
        check(WGEN.unpack(rec.sub(b"WGEN") or b"")["type"] == 9,
              f"{row['edid']} is a gun not melee")
        check(u32(rec.sub(b"WAM2"), 0) == u32(weap.sub(b"WAM2"), 0),
              f"{row['edid']} uses Conduit ammo")
        check(u32(rec.sub(b"WAM2"), WAM2_PROJ) == proj.form_id,
              f"{row['edid']} fires Fireburst")
        check(u32(recs[row["cobj"]].sub(b"CNAM"), 0) == rec.form_id,
              f"{row['cobj']} crafts {row['edid']}")
        cname = (rec.sub(b"FULL") or b"").split(b"\x00", 1)[0].decode("utf-8", "replace")
        check(cname == row["name"], f"{row['edid']} display name", repr(cname))
        ckwda = rec.sub(b"KWDA") or b""
        ckw_ids = {struct.unpack_from("<I", ckwda, o)[0] for o in range(0, len(ckwda), 4)}
        check(kw_caster.form_id in ckw_ids, f"{row['edid']} has KW_MagitechCaster")

    # Magi-Tech melee is authored by sfform.weap, not cloned from CombatKnife.
    for row in MAGITECH_MELEE:
        rec = recs[row["edid"]]
        check(rec.sig == "WEAP", f"{row['edid']} is WEAP")
        wgen = WGEN.unpack(rec.sub(b"WGEN") or b"")
        wmel = WMEL.unpack(rec.sub(b"WMEL") or b"")
        check(wgen["type"] == row["weapon_type"],
              f"{row['edid']} WGEN type {row['weapon_type']}",
              f"got {wgen['type']}")
        check(wgen["type"] < 9, f"{row['edid']} is melee not a gun")
        check(abs(wmel["reach"] - row["wmel"]["reach"]) < 0.01,
              f"{row['edid']} reach {row['wmel']['reach']}",
              f"got {wmel['reach']}")
        check(wmel["stagger"] == row["wmel"]["stagger"],
              f"{row['edid']} stagger {row['wmel']['stagger']}",
              f"got {wmel['stagger']}")
        check((rec.sub(b"WAM2") or b"\x00" * 8)[4:8] == b"\x00" * 4,
              f"{row['edid']} has no magazine")
        name = (rec.sub(b"FULL") or b"").split(b"\x00", 1)[0].decode("utf-8", "replace")
        check(name == row["name"], f"{row['edid']} display name", repr(name))
        cobj = recs[row["cobj"]]
        check(u32(cobj.sub(b"CNAM"), 0) == rec.form_id,
              f"{row['cobj']} crafts {row['edid']}")
    whip_r = WMEL.unpack(recs["Arc_Weap_MagitechWhip"].sub(b"WMEL") or b"")["reach"]
    flail_r = WMEL.unpack(recs["Arc_Weap_MagitechFlail"].sub(b"WMEL") or b"")["reach"]
    check(whip_r > flail_r, "whip reach is longer than flail",
          f"whip={whip_r} flail={flail_r}")
    flail_s = WMEL.unpack(recs["Arc_Weap_MagitechFlail"].sub(b"WMEL") or b"")["stagger"]
    whip_s = WMEL.unpack(recs["Arc_Weap_MagitechWhip"].sub(b"WMEL") or b"")["stagger"]
    check(flail_s > whip_s, "flail staggers harder than whip",
          f"flail={flail_s} whip={whip_s}")
    # FULL/DESC must be inline UTF-8, not a 4-byte Starfield.esm string-table ID.
    # Three-letter names ("Hex", "Rot") are 4 bytes with the NUL; those are fine.
    for rec in recs.values():
        for s in rec.subs:
            if s.tag in (b"FULL", b"DESC") and is_leftover_localized(s.data):
                check(False, f"{rec.editor_id} has leftover localized "
                             f"{s.tag.decode()} (4 bytes)")

    # --- mod-association keyword -----------------------------------------
    KW_MA_BIGBANG = 0x001F70E5
    kwda = weap.sub(b"KWDA") or b""
    ksiz = struct.unpack_from("<I", weap.sub(b"KSIZ"), 0)[0]
    check(len(kwda) % 4 == 0, "Conduit KWDA is a whole number of FormIDs",
          f"{len(kwda)} bytes")
    check(ksiz == len(kwda) // 4,
          "Conduit KSIZ matches KWDA length",
          f"KSIZ={ksiz} KWDA={len(kwda) // 4} entries")
    kw_ids = {struct.unpack_from("<I", kwda, o)[0] for o in range(0, len(kwda), 4)}
    check(kw_conduit.form_id in kw_ids,
          "Conduit carries its own ma_Arc_Conduit keyword",
          f"{kw_conduit.form_id:08X}")
    check(KW_MA_BIGBANG in kw_ids,
          "Conduit still carries ma_BigBang (vanilla mods keep fitting)")

    # --- controller quest + script attachment -----------------------------
    dnam = qust.sub(b"DNAM")
    check(dnam is not None and (struct.unpack_from("<H", dnam, 0)[0] & 0x1) != 0,
          "controller quest is start-game-enabled",
          f"flags=0x{struct.unpack_from('<H', dnam, 0)[0]:04X}" if dnam else "no DNAM")

    vmad = qust.sub(b"VMAD")
    check(vmad is not None, "controller quest carries a VMAD")
    if vmad:
        got = decode_vmad(vmad)
        check(got is not None, "VMAD decodes cleanly")
        if got:
            name, props, consumed = got
            check(name == "arc_conduitcontroller",
                  "VMAD names the controller script", f"{name!r}")
            check(consumed == len(vmad),
                  "VMAD has no trailing bytes",
                  f"consumed {consumed} of {len(vmad)}")
            want = {
                "EssenceAV": av.form_id,
                "EssenceCharge": cell_ammo.form_id,
                "ConduitWeapon": weap.form_id,
            }
            for pname, fid in want.items():
                check(props.get(pname) == fid,
                      f"VMAD property {pname} resolves",
                      f"{props.get(pname)}")
            for pname, val in (("MaxEssence", 100.0), ("TickInterval", 5.0),
                               ("EssencePerCharge", 10.0), ("CastStrain", 6.0),
                               ("RefillUpTo", 0), ("VerboseLogging", False)):
                check(props.get(pname) == val,
                      f"VMAD property {pname} = {val}", f"{props.get(pname)}")

            # Every filled object property must be a script property that the
            # compiled .pex actually declares, or the game logs a load error.
            pex = (
                sfpaths.GAME_ROOT
                / "ArcaneConduit" / "Papyrus" / "Scripts"
                / "arc_conduitcontroller.pex"
            )
            check(pex.is_file(), "compiled .pex exists", str(pex))
            if pex.is_file():
                blob = pex.read_bytes()
                for pname in props:
                    check(pname.encode() in blob,
                          f"  .pex declares property {pname}")

    # --- DEST construct body ----------------------------------------------
    acti = recs["Arc_ACTI_Construct"]
    dest = acti.sub(b"DEST")
    check(dest is not None and len(dest) >= 4, "construct DEST present")
    if dest and len(dest) >= 4:
        health = struct.unpack_from("<I", dest, 0)[0]
        check(health == 400, "construct DEST health is 400", str(health))
    vmad_c = acti.sub(b"VMAD")
    check(vmad_c is not None, "construct carries a VMAD")
    if vmad_c:
        got_c = decode_vmad(vmad_c)
        check(got_c is not None, "construct VMAD decodes cleanly")
        if got_c:
            name_c, _props_c, consumed_c = got_c
            check(name_c == "arc_constructbody",
                  "construct VMAD names arc_constructbody", f"{name_c!r}")
            check(consumed_c == len(vmad_c),
                  "construct VMAD has no trailing bytes",
                  f"consumed {consumed_c} of {len(vmad_c)}")
    pex_body = (
        sfpaths.GAME_ROOT
        / "Data" / "Scripts" / "arc_constructbody.pex"
    )
    check(pex_body.is_file(), "compiled construct body .pex deployed", str(pex_body))

    pool_refs = [r for n, r in recs.items() if n.startswith("Arc_REFR_DynPool_")]
    check(len(pool_refs) == 64, "dummy pool has 64 REFRs", str(len(pool_refs)))
    check(recs["Arc_CELL_DynPool"].sig == "CELL", "Arc_CELL_DynPool is CELL")
    for ref in pool_refs:
        check(ref.sig == "REFR", f"{ref.editor_id} is REFR", ref.sig)
        check(bool(ref.flags & FLAG_PERSISTENT), f"{ref.editor_id} is persistent")
        check(bool(ref.flags & FLAG_DISABLED), f"{ref.editor_id} starts disabled")
        name = ref.sub(b"NAME")
        check(
            name is not None and len(name) >= 4 and u32(name, 0) == acti.form_id,
            f"{ref.editor_id} bases Arc_ACTI_Construct",
            f"{u32(name, 0):08X}" if name and len(name) >= 4 else "missing NAME",
        )

    # --- Hydromeycel NPC (merged into ArcaneConduit, not a sidecar ESP) ---
    hydro = recs.get("Arc_NPC_HydromeycelMistCrawler")
    check(hydro is not None, "Hydromeycel Mist Crawler NPC exists")
    if hydro:
        vmad_h = hydro.sub(b"VMAD")
        check(vmad_h is not None, "Hydromeycel NPC carries a VMAD")
        if vmad_h:
            got_h = decode_vmad(vmad_h)
            check(got_h is not None, "Hydromeycel VMAD decodes cleanly")
            if got_h:
                name_h, _props_h, consumed_h = got_h
                check(name_h == "arc_hydromeycel",
                      "Hydromeycel VMAD names arc_hydromeycel", f"{name_h!r}")
                check(consumed_h == len(vmad_h),
                      "Hydromeycel VMAD has no trailing bytes",
                      f"consumed {consumed_h} of {len(vmad_h)}")
    pex_hydro = (
        sfpaths.GAME_ROOT
        / "Data" / "Scripts" / "arc_hydromeycel.pex"
    )
    check(pex_hydro.is_file(), "compiled Hydromeycel .pex deployed", str(pex_hydro))

    # --- recipes ----------------------------------------------------------
    entries = load_index(MASTER)
    by_fid = {e.form_id: e for e in entries}

    for cobj, bench, created, count, n_comp in (
        (cobj_w, KW_BENCH_WEAPON, weap.form_id, 1, 5),
    ):
        check(u32(cobj.sub(b"BNAM"), 0) == bench,
              f"{cobj.editor_id} bench keyword",
              f"{u32(cobj.sub(b'BNAM'), 0):08X}")
        check(u32(cobj.sub(b"CNAM"), 0) == created,
              f"{cobj.editor_id} creates the right object",
              f"{u32(cobj.sub(b'CNAM'), 0):08X}")
        check(struct.unpack_from("<H", cobj.sub(b"NNAM"), 0)[0] == count,
              f"{cobj.editor_id} output count {count}")
        fvpa = cobj.sub(b"FVPA") or b""
        check(len(fvpa) == n_comp * 12,
              f"{cobj.editor_id} has {n_comp} components",
              f"{len(fvpa)} bytes")
        for off in range(0, len(fvpa), 12):
            fid, qty, _ = struct.unpack_from("<III", fvpa, off)
            hit = by_fid.get(fid)
            check(hit is not None and hit.sig == "IRES",
                  f"  component {fid:08X} x{qty}",
                  hit.edid if hit else "UNRESOLVED")

    # --- authored spell roster --------------------------------------------
    check_spell_roster(recs)

    # --- Creation Kit load safety (crash-dump grounded) -------------------
    check_ck_load_safety()

    # --- SFSE plugin / Papyrus parity, both directions --------------------
    check_native_parity()
    check_executor_parity()

    # --- documentation that quotes generated FormIDs ----------------------
    check_documented_formids(recs)

    report()
    return 0 if all(ok for ok, _ in checks) else 1


def report() -> None:
    bad = [m for ok, m in checks if not ok]
    for ok, msg in checks:
        print(f"  {'OK  ' if ok else 'FAIL'} {msg}")
    print(f"\n{len(checks) - len(bad)}/{len(checks)} checks passed")
    if bad:
        print("FAILURES:")
        for m in bad:
            print(f"  - {m}")


if __name__ == "__main__":
    sys.exit(main())
