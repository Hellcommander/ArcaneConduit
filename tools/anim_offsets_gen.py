"""Generate Meshes\\AnimTextData\\AnimationOffsets\\<key>.txt from real clips (2026-12-07).

anim_textdata.py used to copy the donor's AnimationOffsets with the paths renamed. That file holds, per clip the
graph tree plays outside the locomotion blends (attacks, dodges, jumps, ladders, traversal, cover...), the root
motion, duration, playback flags and event times; a copied one moved our creatures by the donor's distances (a
QuadrupedC lunge for a kitten bite). This writes it from the clips that are really there.

Format "V5" (decoded 2026-12-07; every one of the 1900 vanilla files parses to its last byte):
    "V5\\n"  str(graph)  u32 n  n * (str tag, str path)          the graph's clip generators found in the set
    u32 m  records until the end of the file                       (32 human files say m = records + 1; the
                                                                    reader goes by the end of the file)
    record: str(path)  f32 duration  u16 A  u16 B  u32 C            path = Actors\\X\\Animations\\...\\File, no .af
            u32 nT  nT * (f32 t, f32 x, f32 y, f32 z)             root translation keys, metres, from frame 0
            u32 nR  nR * (f32 t, f32 qx, f32 qy, f32 qz, f32 qw)  root rotation keys
            u32 nE  nE * (f32 t, str event)                       the clip's .afx events, frame / 30
    str = u8 length (with the NUL) + text + NUL.
Flag words from the .afx <flags> (FLAGS below; 0 mismatches over the 2469 vanilla records that have an .afx):
    A: 4 No IK, 8 Additive, 16 Motion Driven, 32 Animation Driven, 128 Allow Rotation, 512 Is Attack Not Ready
    B: 2 Is Jumping, 32 Block POV Switch, 64 the clip has events
    C: 1 Disable Interpolation, 2 Disable Foot IK, 8 Should Pivot to Camera, 512 Cumulative Rotation
    ("Is Jumping" and "Disable Interpolation" only ever occur together in vanilla: B 2 / C 1 could be swapped.)
Events: the .afx events at frame / 30 (frame -1 = (last - 1) / 30), spelled as vanilla offsets spell them; AnimObj*
    and StartAnimatedCamera carry their payload in the name ("AnimObjLoad.AnimObjectTechReader01", empty = ".(null)");
    SoundPlay is never written. Duration = last frame / 30 (the .af header's frame count when the bones barely move;
    a one-frame clip 1/30 s). Root motion keys are relative to frame 0 and thinned where linear in-between is exact.
    The skeleton is the clip's own actor folder's (Actors\\Human\\_1stPerson\\CharacterAssets for first person).
Which clips get a record:
    * template mode (build_from_template, used by anim_textdata.py): the donor's own record list, its paths renamed
      to the new folder. Creature sets list the graph's event clips; human/NPC sets also list clips their nested
      sub-graph state machines play (ladders, traversal, dives, shuffles). A renamed clip that is missing is left
      out; a record whose path was not renamed (a shared vanilla clip) is kept from its own clip.
    * clip-generator mode (build): ClipGeneratorData\\<crc(graph)>.txt tags the folder has (creature sets only).

    python ArcaneConduit/tools/anim_offsets_gen.py --check [key ...]   regenerate vanilla sets from vanilla clips and
                                                                      compare (default: QuadrupedC + a human NPC_Gun set)
"""
from __future__ import annotations

import argparse
import importlib
import math
import os
import re
import struct
import sys
import tempfile
import types
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

FPS = 30.0
ROOT_BONE = "Root"
FLAGS = {   # .afx flag -> (word, bit)
    "no ik": ("A", 4), "additive": ("A", 8), "motion driven": ("A", 16), "animation driven": ("A", 32),
    "allow rotation": ("A", 128), "is attack not ready": ("A", 512),
    "is jumping": ("B", 2), "block pov switch": ("B", 32),
    "disable interpolation": ("C", 1), "disable foot ik": ("C", 2), "should pivot to camera": ("C", 8),
    "cumulative rotation": ("C", 512),
}
EVENTS_BIT = 64
VANILLA = "Starfield - Animations.ba2"


# ---------------------------------------------------------------------------------------------- format
def _s(text: str) -> bytes:
    b = text.encode("latin1") + b"\0"
    if len(b) > 0xFF:
        raise ValueError(f"string too long for the format: {text!r}")
    return bytes([len(b)]) + b


class _Reader:
    def __init__(self, blob: bytes, at: int = 0) -> None:
        self.b, self.p = blob, at

    def s(self) -> str:
        n = self.b[self.p]
        v = self.b[self.p + 1:self.p + n]
        self.p += 1 + n
        return v.rstrip(b"\0").decode("latin1")

    def u(self, fmt: str):
        v = struct.unpack_from("<" + fmt, self.b, self.p)
        self.p += struct.calcsize("<" + fmt)
        return v if len(v) > 1 else v[0]

    def more(self) -> bool:
        return self.p < len(self.b)


def parse(blob: bytes) -> dict:
    """{"graph", "tags": [(tag, path)], "count": m as written, "records": [record dict]} of an offsets file."""
    r = _Reader(blob, 3)
    graph = r.s()
    tags = [(r.s(), r.s()) for _ in range(r.u("I"))]
    count = r.u("I")
    recs = []
    while r.more() and len(recs) < count:
        start = r.p
        path = r.s()
        dur, a, b, c = r.u("fHHI")
        tk = [r.u("4f") for _ in range(r.u("I"))]
        rk = [r.u("5f") for _ in range(r.u("I"))]
        ev = []
        for _ in range(r.u("I")):
            t = r.u("f")
            ev.append((t, r.s()))
        recs.append({"path": path, "dur": dur, "A": a, "B": b, "C": c, "T": tk, "R": rk, "E": ev, "raw": blob[start:r.p]})
    if r.more():
        raise ValueError(f"offsets: {len(blob) - r.p} byte(s) left over")
    return {"graph": graph, "tags": tags, "count": count, "records": recs}


def write(graph: str, tags: list[tuple[str, str]], records: list[bytes]) -> bytes:
    out = bytearray(b"V5\n" + _s(graph) + struct.pack("<I", len(tags)))
    for tag, path in tags:
        out += _s(tag) + _s(path)
    out += struct.pack("<I", len(records))
    for rec in records:
        out += rec
    return bytes(out)


# ---------------------------------------------------------------------------------------------- clips
_API = None


def api():
    global _API
    if _API is None:
        addon = Path(os.environ["APPDATA"]) / "Blender Foundation" / "Blender" / "5.0" / "scripts" / "addons" / "sf_animation_io"
        if str(addon) not in sys.path:
            sys.path.insert(0, str(addon))
        sys.modules.setdefault("imp", types.ModuleType("imp"))
        _API = importlib.import_module("API.AnimConverterFunc")
    return _API


def root_track(rig: Path, af: Path) -> tuple[int, list, list]:
    """(last frame, [(frame, xyz)], [(frame, xyzw)]) of the clip's Root bone."""
    a = api()
    scene = a._LoadAnimationSceneFromSFBGSFormatC(a._list_to_wchar_arr([str(rig), str(af)]), 2, False)
    if not scene or a._GetAnimationCountC(scene) != 1:
        raise ValueError(f"cannot read {af}")
    anim = a._GetAnimationC(scene, 0, False)
    last, tr, rot = 0, [], []
    for i in range(a._GetAnimationBlockCountC(anim)):
        block = a._GetAnimationBlockC(anim, i, False)
        last = max(last, a._GetLastFrameInAnimBlockC(block))
        if a._GetAnimBlockBoneNameC(block).decode() != ROOT_BONE:
            continue
        for kind, out, pre, axes in (("Translation", tr, "_GetVector3D", "XYZ"), ("Rotation", rot, "_GetQuaternion", "XYZW")):
            for j in range(getattr(a, f"_Get{kind}SqSizeC")(block)):
                key = getattr(a, f"_Get{kind}FromSqC")(block, j, False)
                val = getattr(a, f"_GetValueFrom{kind}EntryC")(key)
                out.append((getattr(a, f"_GetFrameFrom{kind}EntryC")(key), tuple(getattr(a, pre + x)(val) for x in axes)))
    return last, tr, rot


def _reduce(keys: list, tol: float) -> list:
    """Drop keys that linear interpolation between their neighbours reproduces within tol (first/last kept)."""
    if len(keys) <= 2:
        return keys
    out = [keys[0]]
    for i in range(1, len(keys) - 1):
        (t0, a), (t1, b), (t2, c) = out[-1], keys[i], keys[i + 1]
        w = (t1 - t0) / (t2 - t0) if t2 != t0 else 0.0
        if max(abs(a[k] + (c[k] - a[k]) * w - b[k]) for k in range(len(b))) > tol:
            out.append(keys[i])
    out.append(keys[-1])
    return out


_EVENT_CASE: dict[str, str] | None = None


def event_case() -> dict[str, str]:
    """Event spellings: anim_events.xtbl, overridden by the spelling the vanilla offsets files use.

    Bethesda's exporter wrote events with the case of whichever spelling its string pool met first (preHitFrame,
    weaponSwing, EnableCollision where the .afx says PreHitFrame / WeaponSwing / enableCollision). BSFixedString
    compares without case, so it does not matter to the game; it keeps generated files identical to theirs.
    Cached in Build/cache/offsets_event_case.json."""
    global _EVENT_CASE
    if _EVENT_CASE is not None:
        return _EVENT_CASE
    import json
    cache = sfpaths.GAME_ROOT / "Build" / "cache" / "offsets_event_case.json"
    if cache.is_file():
        _EVENT_CASE = json.loads(cache.read_text(encoding="utf-8"))
        return _EVENT_CASE
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
    import ba2
    from collections import Counter
    arc = sfpaths.DATA / VANILLA
    out: dict[str, str] = {}
    for _i, _n, off, packed, unpacked in ba2.iter_names(arc, ("meshes/animtextdata/tables/anim_events.xtbl",)):
        t = ba2.extract_one(arc, off, packed, unpacked).decode("latin1")
        out = {n.lower(): n for n in re.findall(r"<name0>([^<]+)</name0>", t)}
    seen: dict[str, Counter] = {}
    for _i, name, off, packed, unpacked in ba2.iter_names(arc, ("meshes/animtextdata/animationoffsets/",)):
        if not name.endswith(".txt") or "persistant" in name:
            continue
        for rec in parse(ba2.extract_one(arc, off, packed, unpacked))["records"]:
            for _t, ev in rec["E"]:
                seen.setdefault(ev.lower(), Counter())[ev] += 1
    out.update({k: c.most_common(1)[0][0] for k, c in seen.items()})
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(out, indent=0, sort_keys=True), encoding="utf-8")
    _EVENT_CASE = out
    return out


def afx_flags(afx_text: str) -> tuple[int, int, int]:
    words = {"A": 0, "B": 0, "C": 0}
    for f in re.findall(r"<flag>([^<]+)</flag>", afx_text):
        hit = FLAGS.get(f.strip().lower())
        if hit:
            words[hit[0]] |= hit[1]
    return words["A"], words["B"], words["C"]


# Events written as "Name.Payload", and events never written (no exceptions over all vanilla records).
# An empty payload is written ".(null)" (AnimObjUnequipAll.(null), 150 records).
PAYLOAD_IN_NAME = {"animobjdraw", "animobjhide", "animobjload", "animobjunequip", "animobjunequipall", "startanimatedcamera"}
NOT_WRITTEN = {"soundplay"}


def header_frames(blob: bytes) -> int | None:
    """Frame count from the .af header (the u16 run 5, bones, frames, 2|8|0x1C), or None.
    An empty clip (no bones, 64 bytes: the first-person Gun_Idle, 241 frames) has the run at an odd offset, d 0."""
    for i in range(0x18, min(0x40, len(blob) - 8)):
        a, bones, frames, d = struct.unpack_from("<4H", blob, i)
        if a == 5 and 0 < frames < 100000 and ((d in (2, 8, 0x1C) and 0 < bones < 512) or (bones == 0 and d == 0)):
            return frames
    return None


def clip_record(rig: Path, af: Path, afx_text: str, path: str) -> bytes:
    """One record computed from the clip and its .afx."""
    last, tr, rot = root_track(rig, af)
    # Clips whose bones barely move store one key per bone; their length is in the header (Gun_Idle: 8.67 s).
    hf = header_frames(af.read_bytes())
    if hf and hf - 1 > last:
        last = hf - 1
    a, b, c = afx_flags(afx_text)
    ev_case = event_case()
    events = []
    for fr, n, pl in re.findall(r"<event><frame>(-?\d+)</frame><name>([^<]+)</name><payload>([^<]*)</payload>", afx_text):
        if n.lower() in NOT_WRITTEN:
            continue
        name = ev_case.get(n.lower(), n) + (f".{pl or '(null)'}" if n.lower() in PAYLOAD_IN_NAME else "")
        # Frame -1 is "at the end": vanilla writes it at (last - 1) / 30 (ShuffleEnd in the four cover shuffles).
        events.append(((int(fr) if int(fr) >= 0 else max(last - 1, 0)) / FPS, name))
    events.sort()
    if events:
        b |= EVENTS_BIT
    t0 = tr[0][1] if tr else (0.0, 0.0, 0.0)
    tk = [(f / FPS, tuple(v[k] - t0[k] for k in range(3))) for f, v in tr]
    if all(max(abs(x) for x in v) < 1e-3 for _t, v in tk):
        tk = []
    tk = _reduce(tk, 0.01)
    r0 = rot[0][1] if rot else (0.0, 0.0, 0.0, 1.0)
    rk = [(f / FPS, v) for f, v in rot]
    if all(abs(abs(sum(v[k] * r0[k] for k in range(4))) - 1.0) < 1e-4 for _t, v in rk):
        rk = []
    rk = _reduce(rk, 0.002)
    out = bytearray(_s(path))
    out += struct.pack("<fHHI", max(last, 1) / FPS, a, b, c)   # a one-frame clip lasts 1/30 s
    out += struct.pack("<I", len(tk))
    for t, v in tk:
        out += struct.pack("<4f", t, *v)
    out += struct.pack("<I", len(rk))
    for t, v in rk:
        out += struct.pack("<5f", t, *v)
    out += struct.pack("<I", len(events))
    for t, n in events:
        out += struct.pack("<f", t) + _s(n)
    return bytes(out)


# ---------------------------------------------------------------------------------------------- resolvers
def rig_for(path: str) -> str:
    """Actors\\X\\Animations\\... -> Actors\\X\\CharacterAssets\\skeleton.rig (Actors\\Human\\_1stPerson\\Animations\\...
    -> the first-person rig: with the third-person one its root motion came out 4x too long)."""
    i = path.lower().find("\\animations\\")
    base = path[:i] if i > 0 else "\\".join(path.split("\\")[:2])
    return base + "\\CharacterAssets\\skeleton.rig"


class LooseResolver:
    """Clips under Data\\Meshes (or another Meshes root): path -> (af, afx text, rig) or None."""

    def __init__(self, meshes: Path | None = None) -> None:
        self.meshes = meshes or sfpaths.DATA / "Meshes"

    def __call__(self, path: str):
        af = self.meshes / Path(*path.split("\\")).with_suffix(".af")
        afx = af.with_suffix(".afx")
        rig = self.meshes / Path(*rig_for(path).split("\\"))
        if not (af.is_file() and afx.is_file() and rig.is_file()):
            return None
        return af, afx.read_text(encoding="utf-8", errors="replace"), rig


class VanillaResolver:
    """Clips from "Starfield - Animations.ba2", extracted to a temp folder on demand (for --check)."""

    def __init__(self) -> None:
        sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
        import ba2
        self.ba2 = ba2
        self.arc = sfpaths.DATA / VANILLA
        self.names = {n[1]: n for n in ba2.iter_names(self.arc, ("meshes/actors/",))}
        self.tmp = Path(tempfile.mkdtemp(prefix="animoffsets_"))

    def _get(self, rel: str) -> Path | None:
        key = ("meshes/" + rel.replace("\\", "/")).lower()
        n = self.names.get(key)
        if not n:
            return None
        dest = self.tmp / key
        if not dest.is_file():
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(self.ba2.extract_one(self.arc, n[2], n[3], n[4]))
        return dest

    def __call__(self, path: str):
        af, afx, rig = self._get(path + ".af"), self._get(path + ".afx"), self._get(rig_for(path))
        if not (af and afx and rig):
            return None
        return af, afx.read_text(encoding="utf-8", errors="replace"), rig


# ---------------------------------------------------------------------------------------------- builders
def _rename(path: str, renames: list[tuple[str, str]]) -> tuple[str, bool]:
    low = path.lower()
    for old, new in renames:
        if low.startswith(old.lower()):
            return new + path[len(old):], True
    return path, False


def build_from_template(template: bytes, graph: str, renames: list[tuple[str, str]], resolve) -> tuple[bytes, dict]:
    """Offsets for a set laid out like `template` (the donor's own file), with every clip recomputed.

    renames: (old path prefix, new) pairs, e.g. [("Actors\\QuadrupedC\\Animations", "Actors\\RoboKitten\\Animations")].
    resolve(path) -> (af, afx text, rig) | None. Renamed clips that do not resolve are left out; unrenamed ones
    that do not resolve keep the template's record (a vanilla clip the set shares)."""
    t = parse(template)
    stats = {"computed": 0, "kept": 0, "dropped": [], "template": len(t["records"])}
    recs, have = [], set()
    for rec in t["records"]:
        path, renamed = _rename(rec["path"], renames)
        got = resolve(path)
        if got:
            af, afx, rig = got
            recs.append(clip_record(rig, af, afx, path))
            stats["computed"] += 1
            have.add(path.lower())
        elif renamed:
            stats["dropped"].append(path)
        else:
            recs.append(rec["raw"])
            stats["kept"] += 1
            have.add(path.lower())
    # A tag is listed whether or not its clip has a record (vanilla lists GripOffset_RightArm_MirrorCover with none);
    # only a renamed clip the new set lacks is left out.
    tags = []
    for tag, path in t["tags"]:
        new, renamed = _rename(path, renames)
        if not renamed or new.lower() in have or resolve(new):
            tags.append((tag, new))
    return write(graph, tags, recs), stats


def build(graph: str, anim_path: str, folder: Path, rig: Path, clipgen_tags: list[str]) -> tuple[bytes, list[str]]:
    """Clip-generator mode (creature sets): one record per graph event clip the folder has."""
    by_tag: dict[str, tuple[Path, str]] = {}
    for afx in sorted(folder.glob("*.afx")):
        t = afx.read_text(encoding="utf-8", errors="replace")
        m = re.search(r"<tag>([^<]+)</tag>", t)
        fm = re.search(r"<filename>([^<]+)</filename>", t)
        if m and not re.search(r"<prefix>", t):
            af = folder / (fm.group(1).strip() if fm else afx.with_suffix(".af").name)
            if not af.is_file():
                af = afx.with_suffix(".af")
            if af.is_file():
                by_tag.setdefault(m.group(1).strip().lower(), (af, t))
    tags, recs, missing = [], [], []
    for tag in clipgen_tags:
        if tag.lower() not in by_tag:
            missing.append(tag)
            continue
        af, t = by_tag[tag.lower()]
        fm = re.search(r"<filename>([^<]+)</filename>", t)
        path = f"{anim_path}\\{Path(fm.group(1).strip()).stem if fm else af.stem}"
        tags.append((tag, path))
        recs.append(clip_record(rig, af, t, path))
    return write(graph, tags, recs), missing


def clipgen_tags(blob: bytes) -> list[str]:
    """Clip generator tags of a ClipGeneratorData file, in order, without repeats."""
    r = _Reader(blob, 3)
    r.s()
    seen: list[str] = []
    for _ in range(r.u("I")):
        r.s()
        tag = r.s()
        r.p += 14
        for _ in range(r.u("I")):
            r.s()
            r.p += 5
        if tag not in seen:
            seen.append(tag)
    return seen


# ---------------------------------------------------------------------------------------------- check
def compare(van: dict, gen: dict) -> tuple[int, list[str]]:
    """Number of records that differ beyond tolerance, and their descriptions."""
    bad = []
    g = {r["path"].lower(): r for r in gen["records"]}
    if [t.lower() for t, _p in van["tags"]] != [t.lower() for t, _p in gen["tags"]]:
        bad.append("tag list differs")
    for v in van["records"]:
        r = g.get(v["path"].lower())
        if r is None:
            bad.append(f"missing {v['path']}")
            continue
        vt = v["T"][-1][1:] if v["T"] else (0.0, 0.0, 0.0)
        gt = r["T"][-1][1:] if r["T"] else (0.0, 0.0, 0.0)
        vr = v["R"][-1][1:] if v["R"] else (0.0, 0.0, 0.0, 1.0)
        gr = r["R"][-1][1:] if r["R"] else (0.0, 0.0, 0.0, 1.0)
        why = []
        if abs(v["dur"] - r["dur"]) > 0.02:
            why.append(f"dur {v['dur']:.3f}/{r['dur']:.3f}")
        if (v["A"], v["B"], v["C"]) != (r["A"], r["B"], r["C"]):
            why.append(f"flags {(v['A'], v['B'], v['C'])}/{(r['A'], r['B'], r['C'])}")
        if math.dist(vt, gt) > 0.05:
            why.append(f"end move {tuple(round(x, 2) for x in vt)}/{tuple(round(x, 2) for x in gt)}")
        if 1.0 - abs(sum(a * b for a, b in zip(vr, gr))) > 1e-3:
            why.append("end turn")
        if sorted((round(t, 3), n) for t, n in v["E"]) != sorted((round(t, 3), n) for t, n in r["E"]):
            why.append(f"events {len(v['E'])}/{len(r['E'])}")
        if why:
            bad.append(f"{v['path']}: {', '.join(why)}")
    return len(bad), bad


def check(keys: list[str]) -> int:
    sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
    import ba2
    arc = sfpaths.DATA / VANILLA
    names = {n[1]: n for n in ba2.iter_names(arc, ("meshes/animtextdata/animationoffsets/",))}
    res = VanillaResolver()
    fails = 0
    for key in keys:
        n = names[f"meshes/animtextdata/animationoffsets/{key}.txt"]
        blob = ba2.extract_one(arc, n[2], n[3], n[4])
        van = parse(blob)
        mine, stats = build_from_template(blob, van["graph"], [], res)
        gen = parse(mine)
        nbad, bad = compare(van, gen)
        fails += nbad
        print(f"{key}: {van['graph']}  {len(van['records'])} records (file says {van['count']}), "
              f"computed {stats['computed']}, kept {stats['kept']}; {nbad} differ")
        for line in bad[:12]:
            print("   ", line)
    return 1 if fails else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", nargs="*", metavar="KEY",
                    help="vanilla data-set keys to regenerate and compare (default: QuadrupedC and an NPC_Gun set)")
    args = ap.parse_args()
    if args.check is not None:
        return check(args.check or ["15063132165105157659", "10414416760079645816"])
    ap.print_help()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
