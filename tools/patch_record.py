"""Add subrecords to records of the installed ArcaneConduit.esm, in place.

Same contract as trim_planets.py: the CK-maintained plugin is never
regenerated. Only the named records grow; their size, and the sizes of the
groups that contain them, are rewritten. Everything else keeps its bytes.
Stages to Build/Data; install with tools/install_build.py.

Used for creature NPC_ records that lacked what every vanilla creature has
(class, default package list, combat package list): see `creature_ai`.

    python patch_record.py creature_ai --plan
    python patch_record.py creature_ai --stage [--only Arc_NPC_MyconidraPredatrix]
"""
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(next(p for p in HERE.parents if (p / "sfpaths.py").is_file())))
import sfpaths  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
COMPRESSED = 0x40000
SIMPLE_ACTOR = 1 << 20  # NPC_ ACBS flag

# Vanilla pointers (Starfield.esm), as used by LvlSwimmerA and other creatures.
ECOR_COMBAT_PACKAGES = 0x000102ED   # DefaultCombatMasterPackageList
DPLT_CREATURE_PACKAGES = 0x0026F68A  # DefaultMasterPackageList_Creature


def _sub(tag: bytes, data: bytes) -> bytes:
    return tag + struct.pack("<H", len(data)) + data


def _subs(body: bytes) -> list[tuple[bytes, int, int]]:
    """(tag, start, end) of each subrecord, honouring XXXX."""
    out = []
    i = big = 0
    while i + 6 <= len(body):
        tag = body[i:i + 4]
        n = struct.unpack_from("<H", body, i + 4)[0]
        if big:
            n, big = big, 0
        if tag == b"XXXX":
            big = struct.unpack_from("<I", body, i + 6)[0]
        out.append((tag, i, i + 6 + n))
        i += 6 + n
    return out


def add_creature_ai(body: bytes, class_id: int | None) -> tuple[bytes, list[str]]:
    """Insert ECOR (before AIDT), CNAM (before FULL) and DPLT (after MWGT) when absent."""
    subs = _subs(body)
    have = {tag for tag, _s, _e in subs}
    inserts: list[tuple[int, bytes, str]] = []

    def pos_before(tag: bytes) -> int | None:
        return next((s for t, s, _e in subs if t == tag), None)

    def pos_after(tag: bytes) -> int | None:
        return next((e for t, _s, e in subs if t == tag), None)

    if b"ECOR" not in have and (at := pos_before(b"AIDT")) is not None:
        inserts.append((at, _sub(b"ECOR", struct.pack("<I", ECOR_COMBAT_PACKAGES)), "ECOR combat package list"))
    # Vanilla order is ... STOP, CNAM, FULL, DATA.
    if b"CNAM" not in have and class_id and (at := pos_before(b"FULL") or pos_before(b"DATA")) is not None:
        inserts.append((at, _sub(b"CNAM", struct.pack("<I", class_id)), f"CNAM class {class_id:08X}"))
    if b"DPLT" not in have and (at := pos_after(b"MWGT")) is not None:
        inserts.append((at, _sub(b"DPLT", struct.pack("<I", DPLT_CREATURE_PACKAGES)), "DPLT creature package list"))

    out = body
    for at, blob, _why in sorted(inserts, key=lambda x: -x[0]):
        out = out[:at] + blob + out[at:]
    return out, [why for _a, _b, why in inserts]


def rewrite(buf: bytes, edit) -> tuple[bytes, list[tuple[str, list[str]]]]:
    """Walk the file; `edit(sig, form_id, body) -> (new_body, notes) | None` for each uncompressed record."""
    changed: list[tuple[str, list[str]]] = []

    def edid_of(body: bytes) -> str:
        for tag, s, e in _subs(body):
            if tag == b"EDID":
                return body[s + 6:e].split(b"\0", 1)[0].decode("latin1")
        return ""

    def walk(off: int, end: int) -> bytes:
        out = []
        while off < end:
            sig = buf[off:off + 4]
            size = struct.unpack_from("<I", buf, off + 4)[0]
            if sig == b"GRUP":
                inner = walk(off + 24, off + size)
                # Compare content, not length: a same-size edit (a changed number) must be kept.
                if inner == buf[off + 24:off + size]:
                    out.append(buf[off:off + size])
                else:
                    out.append(sig + struct.pack("<I", len(inner) + 24) + buf[off + 8:off + 24] + inner)
                off += size
            else:
                flags = struct.unpack_from("<I", buf, off + 8)[0]
                body = buf[off + 24:off + 24 + size]
                result = None if flags & COMPRESSED else edit(sig, struct.unpack_from("<I", buf, off + 12)[0], body)
                if result and result[0] != body:
                    new_body, notes = result
                    out.append(sig + struct.pack("<I", len(new_body)) + buf[off + 8:off + 24] + new_body)
                    changed.append((edid_of(body), notes))
                else:
                    out.append(buf[off:off + 24 + size])
                off += 24 + size
        return b"".join(out)

    head = 24 + struct.unpack_from("<I", buf, 4)[0]
    return buf[:head] + walk(head, len(buf)), changed


# race_movement: our race builder (sfform.race) wrote DAT2 with everything past the height/weight block zeroed:
# race flags 0 (no "Walks" 0x100, which every vanilla race has, CritterRace included), accel/decel/turn rate 0,
# size 0, and the trailing block vanilla walking races fill. PathToReference then fails at once with "Could not
# build path" for every one of these creatures (2026-12-07, kitten and Thornquill Rat, any cell). Fix: keep the
# race's own bytes 0-31 (heights, morph weights) and take the rest of DAT2 from the vanilla race whose graph the
# race uses (first SGNM). Races with no SGNM are left alone and listed.
RACE_DONOR_BY_GRAPH = {
    "animtextdata\\tables\\graphs\\creature_nonstrafing.agx": "QuadrupedCRace",
    "animtextdata\\tables\\graphs\\creature_strafing.agx": "HexapodARace",
    "animtextdata\\tables\\graphs\\creature_wrapping_swimmera.agx": "SwimmerARace",
    "animtextdata\\tables\\graphs\\creature_flying.agx": "FlyerARace",
}
DAT2_OWN = 32  # bytes kept from our record: male/female height + 6 morph weights
# Races with no SGNM at all (deforms on a vanilla rig: Cryosil's five, SporeFlier, IronShell) have no subgraph either.
# They name the vanilla skeleton (ANAM) and clip folder (DNAM), so they take that vanilla race's DAT2 AND its graph
# links (SGNM/SAPT/SRAF, written like anim_textdata.add_subgraph).
RACE_DONOR_BY_SKELETON = {
    "actors\\hexapoda\\": "HexapodARace",
    "actors\\flyera\\": "FlyerARace",
}


def _vanilla_dat2(names: set[str]) -> dict[str, bytes]:
    return {k: v[0] for k, v in _vanilla_race(names).items()}


def _vanilla_race(names: set[str]) -> dict[str, tuple[bytes, list[tuple[str, str, int]]]]:
    """EditorID -> (DAT2, [(SGNM, SAPT, SRAF)] without repeats) from Starfield.esm."""
    sys.path.insert(0, str(HERE))
    from sfplugin import iter_records
    out = {}
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"RACE"}):
        if r.editor_id not in names:
            continue
        dat2 = next(s.data for s in r.subs if s.tag == b"DAT2")
        triples, seen, cur = [], set(), {}
        for s in r.subs:
            if s.tag in (b"SGNM", b"SAPT"):
                cur[s.tag] = s.data.split(b"\0", 1)[0].decode("latin1")
            elif s.tag == b"SRAF" and len(cur) == 2:
                # Same graph + folder may appear under two roles (HexapodA: SRAF 1 and 6): keep each role.
                key = (cur[b"SGNM"].lower(), cur[b"SAPT"].lower(), s.data[:4])
                if key not in seen:
                    seen.add(key)
                    triples.append((cur[b"SGNM"], cur[b"SAPT"], struct.unpack("<I", s.data[:4])[0]))
                cur = {}
        out[r.editor_id] = (dat2, triples)
    missing = names - out.keys()
    if missing:
        raise SystemExit(f"Starfield.esm: no RACE {sorted(missing)}")
    return out


def race_movement(body: bytes, donors: dict[str, tuple[bytes, list]], skipped: list[str]) -> tuple[bytes, list[str]] | None:
    def text(tag: bytes) -> str:
        return next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in _subs(body) if t == tag), "")

    edid, graph, skel = text(b"EDID"), text(b"SGNM").lower(), text(b"ANAM").lower()
    notes: list[str] = []
    if graph:
        donor = RACE_DONOR_BY_GRAPH.get(graph)
    else:
        donor = next((d for k, d in RACE_DONOR_BY_SKELETON.items() if skel.startswith(k)), None)
        if donor:
            from anim_textdata import add_subgraph
            linked = add_subgraph(body, donors[donor][1])
            if not linked:
                skipped.append(f"{edid} (no PTOP to put graph links before)")
                return None
            body, link_notes = linked
            notes += link_notes
    if not donor:
        skipped.append(f"{edid} (graph {graph or 'none'}, skeleton {skel or 'none'})")
        return None
    subs = _subs(body)
    dat = next(((s, e) for t, s, e in subs if t == b"DAT2"), None)
    if not dat:
        skipped.append(f"{edid} (no DAT2)")
        return None
    s, e = dat
    own = body[s + 6:e]
    van = donors[donor][0]
    if len(own) != len(van):
        skipped.append(f"{edid} (DAT2 {len(own)} bytes, {donor} {len(van)})")
        return None
    new = own[:DAT2_OWN] + van[DAT2_OWN:]
    if new == own and not notes:
        return None
    flags = struct.unpack_from("<Q", new, 32)[0]
    return body[:s + 6] + new + body[e:], [f"DAT2 movement from {donor} (flags {flags:#x})"] + notes


# race_combat: every race sfform.race wrote (16 of them) had attacks (ATKD/ATKE) with no weapon (ATKW), no unarmed
# weapon (UNWP) and no movement type (WKMV). Vanilla QuadrupedC: 22 of 24 attacks carry a weapon, plus UNWP and
# WKMV; the Robo-Kitten (5 attacks, 5 weapons, UNWP, WKMV) was the only creature of ours that ever entered combat.
# Ours stayed hostile but out of combat (StartCombat: IsInCombat false, no target; chase probe 2026-12-07).
# Weapons by attack event as Starfield.esm pairs them; UNWP / WKMV from the vanilla race of the same graph.
ATTACK_WEAPON = (("bite", 0x2D01C9), ("claw", 0x29EAEB), ("head", 0x56CBF), ("tail", 0x56CC0))
ATTACK_WEAPON_DEFAULT = 0x29EAEC   # MeleeAttack01/02, power, stomp, anything else


def _vanilla_race_links(names: set[str]) -> dict[str, dict[bytes, bytes]]:
    sys.path.insert(0, str(HERE))
    from sfplugin import iter_records
    out = {}
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"RACE"}):
        if r.editor_id in names:
            out[r.editor_id] = {s.tag: bytes(s.data) for s in r.subs if s.tag in (b"UNWP", b"WKMV")}
    return out


def race_combat(body: bytes, links: dict[str, dict[bytes, bytes]], skipped: list[str]) -> tuple[bytes, list[str]] | None:
    subs = _subs(body)
    def text(tag: bytes) -> str:
        return next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in subs if t == tag), "")
    edid, graph = text(b"EDID"), text(b"SGNM").lower()
    donor = RACE_DONOR_BY_GRAPH.get(graph)
    if not donor:
        skipped.append(f"{edid} (graph {graph or 'none'})")
        return None
    have = {t for t, _s, _e in subs}
    out, notes, added = [], [], 0
    for k, (t, s, e) in enumerate(subs):
        out.append(body[s:e])
        if t == b"ATKE" and b"ATKW" not in have:  # a race that already pairs weapons (a vanilla clone) stays as is
            nxt = subs[k + 1][0] if k + 1 < len(subs) else b""
            if nxt != b"ATKW":
                ev = body[s + 6:e].split(b"\0", 1)[0].decode("latin1").lower()
                w = next((fid for key, fid in ATTACK_WEAPON if key in ev), ATTACK_WEAPON_DEFAULT)
                out.append(_sub(b"ATKW", struct.pack("<I", w)))
                added += 1
        if t == b"VNAM" and (k + 1 >= len(subs) or subs[k + 1][0] != b"VNAM"):
            for tag in (b"UNWP", b"WKMV"):
                if tag not in have and tag in links[donor]:
                    out.append(_sub(tag, links[donor][tag]))
                    notes.append(f"{tag.decode()} {struct.unpack('<I', links[donor][tag][:4])[0]:#x} from {donor}")
    if added:
        notes.insert(0, f"{added} ATKW")
    if not notes:
        return None
    return b"".join(out), notes


# creature_props: every vanilla creature NPC (858 of 858) carries PRPS, an actor-value list that sets SpeedMult 100
# (plus SPECIAL, Health, Oxygen at 0). Ours had none, so SpeedMult was 0: speed x 0. They never walked, and
# StartCombat never took (bisect 2026-12-07: a vanilla NPC body on our race entered combat; halves without PRPS
# did not). Vanilla order: right after RNAM.
VANILLA_PRPS_NPC = "AudioTemplate_Creature_QuadrupedC_Aa"


def _vanilla_prps() -> bytes:
    sys.path.insert(0, str(HERE))
    from sfplugin import iter_records
    for r in iter_records(sfpaths.DATA / "Starfield.esm", {b"NPC_"}):
        if r.editor_id == VANILLA_PRPS_NPC:
            return bytes(next(s.data for s in r.subs if s.tag == b"PRPS"))
    raise SystemExit(f"Starfield.esm: {VANILLA_PRPS_NPC} not found")


def creature_props(body: bytes, prps: bytes) -> tuple[bytes, list[str]] | None:
    subs = _subs(body)
    if any(t in (b"PRPS", b"TPLT") for t, _s, _e in subs):
        return None
    at = next((e for t, _s, e in subs if t == b"RNAM"), None)
    if at is None:
        return None
    return body[:at] + _sub(b"PRPS", prps) + body[at:], ["PRPS (SpeedMult 100) after RNAM"]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["creature_ai", "race_movement", "creature_flags", "race_combat", "creature_props"])
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--only", action="append", default=[], help="EditorID (repeatable); default: every Arc creature NPC / race")
    ap.add_argument("--class-id", default="0", help="hex FormID for CNAM when a record has no class (0 = leave out)")
    ap.add_argument("--plugin", default=PLUGIN, help="plugin in Data to patch (race_movement: also ArcaneConduit_RoboKitten.esm)")
    args = ap.parse_args(argv)
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    plugin = args.plugin
    src = sfpaths.DATA / plugin
    buf = src.read_bytes()
    class_id = int(args.class_id, 16) or None
    only = set(args.only)
    donors = _vanilla_race(set(RACE_DONOR_BY_GRAPH.values()) | set(RACE_DONOR_BY_SKELETON.values())) if args.what == "race_movement" else {}
    skipped: list[str] = []

    links = _vanilla_race_links({"QuadrupedCRace", "HexapodARace", "SwimmerARace", "FlyerARace"}) if args.what == "race_combat" else {}

    prps = _vanilla_prps() if args.what == "creature_props" else b""

    def edit(sig: bytes, _fid: int, body: bytes):
        if args.what == "creature_props":
            if sig != b"NPC_":
                return None
            subs = _subs(body)
            eid = next((body[s + 6:e].split(bytes(1), 1)[0].decode("latin1") for t, s, e in subs if t == b"EDID"), "")
            if not eid.startswith("Arc_") or (only and eid not in only):
                return None
            return creature_props(body, prps)
        if args.what == "race_combat":
            if sig != b"RACE":
                return None
            edid = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in _subs(body) if t == b"EDID"), "")
            if not edid.startswith("Arc_") or (only and edid not in only):
                return None
            return race_combat(body, links, skipped)
        if args.what == "creature_flags":
            # Clear ACBS Simple Actor (bit 20) on our creature NPCs: sfform.creature() set it on all of them; no
            # vanilla creature has it, and with it they never entered combat or walked (2026-12-07).
            if sig != b"NPC_":
                return None
            subs = _subs(body)
            edid = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in subs if t == b"EDID"), "")
            if not edid.startswith("Arc_") or (only and edid not in only):
                return None
            acbs = next(((s, e) for t, s, e in subs if t == b"ACBS"), None)
            if not acbs:
                return None
            s, _e = acbs
            flags = struct.unpack_from("<I", body, s + 6)[0]
            if not flags & SIMPLE_ACTOR:
                return None
            new = bytearray(body)
            struct.pack_into("<I", new, s + 6, flags & ~SIMPLE_ACTOR)
            return bytes(new), [f"ACBS flags {flags:#x} -> {flags & ~SIMPLE_ACTOR:#x} (Simple Actor off)"]
        if args.what == "race_movement":
            if sig != b"RACE":
                return None
            edid = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in _subs(body) if t == b"EDID"), "")
            if not edid.startswith("Arc_") or (only and edid not in only):
                return None
            return race_movement(body, donors, skipped)
        if sig != b"NPC_":
            return None
        edid = next((body[s + 6:e].split(b"\0", 1)[0].decode("latin1") for t, s, e in _subs(body) if t == b"EDID"), "")
        if only and edid not in only:
            return None
        # Creatures only: a race of this plugin (file byte FE) and no template.
        tags = {t for t, _s, _e in _subs(body)}
        if b"TPLT" in tags or b"RNAM" not in tags:
            return None
        return add_creature_ai(body, class_id)

    out, changed = rewrite(buf, edit)
    for edid, notes in changed:
        print(f"  {edid}: + " + ", ".join(notes))
    for s in skipped:
        print(f"  skipped {s}")
    print(f"{len(changed)} record(s) would change; {len(out) - len(buf):+d} bytes")
    if args.stage and changed:
        dest = sfpaths.STAGE / plugin
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(out)
        from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
        _pforge_finish(dest)
        print(f"staged {dest}\ninstall: python tools/install_build.py --only {plugin} --allow-factory-esm --apply")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
