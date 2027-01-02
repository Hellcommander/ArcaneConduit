"""Give the mod's custom-rig creatures the animation data the game needs.

What the game does (Starfield 1.16.244, FUN_1422ab9a0 and friends):

* It only knows a rig, animation or animation-data file that it found while
  registering an ARCHIVE named "Starfield - Animations.ba2" or matching
  `.* - Main[0-9]*\\.ba2`. Loose files are never registered.
* A race's skeleton.nif must be in an archive as well: with it loose the actor
  gets no 3D model at all (it spawns invisible and never moves). Proven in
  game 2026-12-04: same race, same files, the model loads only once
  skeleton.nif is in "ArcaneConduit - Main.ba2".
* Per creature it reads four files named by one 64-bit number:
      high 32 bits = BSCRC32(lowercase RACE SAPT, e.g. "actors\\swimmera\\animations")
      low  32 bits = BSCRC32(lowercase RACE SGNM, the behaviour graph path)
  (CRC-32 table 0xEDB88320, start 0, no final xor) in
      Meshes\\AnimTextData\\AnimationFileData|AnimationOffsets|
      AnimationStanceData|DynamicIdleData\\<number>.txt

Every custom creature here is a re-skin of a vanilla one: its root graph is a
copy of Creature_Root.agx with one vanilla animation folder renamed, and its
animation set has the donor's file names. So the donor's four data files are
re-keyed and their paths rewritten, the race gets SGNM/SAPT/SRAF, and
everything is packed into "ArcaneConduit - Main.ba2".

    python anim_textdata.py --plan
    python anim_textdata.py --stage          # Build/Data: .ba2 and patched .esm

A companion plugin with its own creatures passes its plugin and archive; it
packs only its creatures (no Meshes/ArcaneConduit models):

    python anim_textdata.py --stage --source Build/Data/ArcaneConduit_RoboKitten.esm \
        --archive "ArcaneConduit_RoboKitten - Main.ba2" --no-models

Re-run after adding a creature or an animation file.
"""
from __future__ import annotations

import argparse
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = next(p for p in HERE.parents if (p / "sfpaths.py").is_file())
sys.path.insert(0, str(ROOT))
import sfpaths  # noqa: E402

import material_links  # noqa: E402

sys.path.insert(0, str(sfpaths.SFMAG_TOOLS))
sys.path.insert(0, str(HERE))
import ba2  # noqa: E402
import patch_record as pr  # noqa: E402

PLUGIN = "ArcaneConduit.esm"
ARCHIVE = "ArcaneConduit - Main.ba2"
MODEL_ROOTS = ("ArcaneConduit", "CombatShields")   # folders under Data\Meshes whose NIFs are packed with the creatures
# Actors\<X> folders that are Starfield's own (a race pointing its ANAM there uses a vanilla skeleton).
VANILLA_ACTOR_DIRS = {"hexapoda", "flyera", "quadrupeda", "quadrupedb", "quadrupedc", "swimmera", "critter", "octopedea"}
VANILLA = "Starfield - Animations.ba2"
ATD = "meshes/animtextdata/"
# AnimationStanceData is left out on purpose: it holds model-space transforms
# for the DONOR's bone numbers (2..50 for SwimmerA). On a rig with fewer bones
# those numbers are out of range and the game dies when the actor spawns.
KEYED = ("animationfiledata", "animationoffsets", "dynamicidledata")
KEYED_OUT = {"animationfiledata": "AnimationFileData", "animationoffsets": "AnimationOffsets",
             "animationstancedata": "AnimationStanceData", "dynamicidledata": "DynamicIdleData"}
ROOT_GRAPH = ATD + "tables/graphs/creature_root.agx"
SUBGRAPH_HEADER = b"Role\tPerspective\tActor Keyword(s)\tTarget Keyword(s)\tBehavior Path\tAnimation Path(s)\r\n"
ANIM_EXTS = {".af", ".afx"}
BS = "\\"

def stage_weapon_materials(asset_data: Path, archive_tree: Path, paths: set[str]) -> int:
    """Pack the authored surfaces used by the weapon models."""
    written = 0
    for path in sorted(paths):
        parts = path.replace("\\", "/").lower().split("/")
        if len(parts) < 3 or parts[0] != "materials" or parts[1] not in {"arcaneconduit", "combatshields"}:
            continue
        relative = Path("Materials", *parts[1:])
        source = asset_data / relative
        if not source.is_file():
            raise FileNotFoundError(f"Weapon material missing: {source}")
        dest = archive_tree / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, dest)
        written += 1
    return written


_TABLE = []
for _i in range(256):
    _c = _i
    for _ in range(8):
        _c = (_c >> 1) ^ 0xEDB88320 if _c & 1 else _c >> 1
    _TABLE.append(_c)


def bscrc(text: str) -> int:
    c = 0
    for b in text.lower().encode("latin1"):
        c = (c >> 8) ^ _TABLE[(c ^ b) & 0xFF]
    return c


def data_key(anim_path: str, graph: str) -> int:
    return (bscrc(anim_path) << 32) | bscrc(graph)


class Vanilla:
    def __init__(self) -> None:
        self.arc = sfpaths.DATA / VANILLA
        self.names = {n[1]: n for n in ba2.iter_names(self.arc, (ATD,))}

    def read(self, name: str) -> bytes:
        n = self.names[name]
        return ba2.extract_one(self.arc, n[2], n[3], n[4])

    def keys_for(self, anim_path: str) -> list[int]:
        hi = bscrc(anim_path)
        pre = ATD + "animationoffsets/"
        return sorted(k for k in (int(n[len(pre):-4]) for n in self.names if n.startswith(pre) and n[len(pre):-4].isdigit()) if k >> 32 == hi)


def _zstr(data: bytes) -> str:
    return data.split(b"\0", 1)[0].decode("latin1")


def creature_races(plugin: Path) -> list[dict]:
    """RACE records of the plugin whose animation folder is not a vanilla one."""
    buf = plugin.read_bytes()
    found: list[dict] = []

    def look(sig: bytes, fid: int, body: bytes):
        if sig == b"RACE":
            f: dict = {"fid": fid}
            for tag, s, e in pr._subs(body):
                if tag in (b"EDID", b"ANAM", b"NAM5", b"NAM6", b"DNAM", b"SGNM", b"SAPT"):
                    f.setdefault(tag.decode(), _zstr(body[s + 6:e]))
            found.append(f)
        return None

    pr.rewrite(buf, look)
    return found


def terrain_files(plugin: Path) -> list[str]:
    """File names of the height files (Data\\TERRAIN\\<name>.btd) the plugin's surface blocks use."""
    names: set[str] = set()

    def look(sig: bytes, _fid: int, body: bytes):
        if sig == b"SFBK":
            for tag, start, end in pr._subs(body):
                if tag == b"ANAM":
                    path = _zstr(body[start + 6:end]).replace("/", BS)
                    if path.lower().startswith("data\\terrain\\") and path.lower().endswith(".btd"):
                        names.add(path.rsplit(BS, 1)[-1])
        return None

    pr.rewrite(plugin.read_bytes(), look)
    return sorted(names)


def donor_of(root_graph_rel: str, anim_path: str, vanilla_root: str, asset_data: Path = sfpaths.DATA) -> str | None:
    """The vanilla animation folder this creature's root graph renamed to its own."""
    loose = asset_data / "Meshes" / Path(*root_graph_rel.split(BS))
    if not loose.is_file():
        return None
    pat = re.compile(r"<input>\s*<name>(Actors\\[^<]+\\Animations)</name>")
    mine = pat.findall(loose.read_text(encoding="utf-8", errors="replace"))
    theirs = pat.findall(vanilla_root)
    if len(mine) != len(theirs):
        return None
    swapped = [t for m, t in zip(mine, theirs) if m.lower() != t.lower() and m.lower() == anim_path.lower()]
    return swapped[0] if len(swapped) == 1 else None


def rewrite_text(blob: bytes, old: str, new: str, old_key: int, new_key: int) -> bytes:
    out = re.sub(re.escape(old.encode("latin1")), lambda _m: new.encode("latin1"), blob, flags=re.I)
    return out.replace(str(old_key).encode(), str(new_key).encode())


def rewrite_prefixed(blob: bytes, old: str, new: str) -> bytes:
    """Rename `old` to `new` inside strings stored as <u8 length incl. NUL><text><NUL>."""
    needle = re.compile(re.escape(old.encode("latin1")), re.I)
    out = bytearray()
    at = 0
    for m in needle.finditer(blob):
        start = m.start()
        end = blob.index(b"\0", start)
        if blob[start - 1] != end - start + 1:
            raise SystemExit(f"unexpected string layout at {start:#x} (length byte {blob[start - 1]})")
        text = new.encode("latin1") + blob[m.end():end]
        if len(text) + 1 > 0xFF:
            raise SystemExit(f"path too long for the format: {text!r}")
        out += blob[at:start - 1] + bytes([len(text) + 1]) + text
        at = end
    return bytes(out + blob[at:])


def append_files(blob: bytes, folder: Path, anim_path: str) -> bytes:
    """Add the creature's own clips the donor's file list lacks (e.g. the kitten's Sneak_/Swim_ variants).

    AnimationFileData is "3\\n1\\n<key>\\n<count>\\n<path>\\n...": the top-level .af files of `folder` not listed yet
    are appended and the count raised."""
    lines = blob.decode("latin1").split("\n")
    count = int(lines[3])
    if not folder.is_dir():
        return blob
    have = {f.name.lower() for f in folder.glob("*.af")}
    # Entries for donor clips the creature does not ship are dropped (the kitten leaves out additive flinches).
    kept = [ln for ln in lines[4:4 + count] if ln.rsplit(BS, 1)[-1].lower() in have]
    listed = {ln.rsplit(BS, 1)[-1].lower() for ln in kept}
    extra = sorted(f.name for f in folder.glob("*.af") if f.name.lower() not in listed)
    if not extra and len(kept) == count:
        return blob
    body = kept + [f"{anim_path}{BS}{n}" for n in extra]
    out = lines[:3] + [str(len(body))] + body + lines[4 + count:]
    return "\n".join(out).encode("latin1")


def furniture_sets(van: "Vanilla", j: dict, folder: Path, src_tree: Path, triples: list) -> list[str]:
    """Furniture subgraph data for each creature-furniture folder the creature has (2026-12-07).

    The donor race's GeneratedSubgraphData rows map a furniture keyword (AnimFurnSleep, AnimFurnAmbush, ...) to
    Furniture.agx and a clip folder (actors\\<donor>\\animations\\furniture\\<type>). For every such folder the
    creature has under its own Animations\\Furniture, the donor's data set is re-keyed to our folder and the row is
    returned with our path. The race also gets the Furniture.agx link (SRAF 7) the donor race has."""
    donor_race = j["donor"].split(BS)[1].lower() + "race"
    table = f"{ATD}generatedsubgraphdata/{donor_race}.txt"
    if table not in van.names:
        return []
    furn_dir = next((d for d in folder.iterdir() if d.is_dir() and d.name.lower() == "furniture"), None) if folder.is_dir() else None
    if furn_dir is None:
        return []
    mine = {d.name.lower(): d for d in furn_dir.iterdir() if d.is_dir()}
    donor_re = re.compile(re.escape(j["donor"]), re.I)
    rows: list[str] = []
    fgraph = None
    for line in van.read(table).decode("latin1").splitlines()[1:]:
        cols = line.split("\t")
        if len(cols) < 6 or cols[0] != "Furniture":
            continue
        path = cols[5].strip()
        kind = path.rsplit(BS, 1)[-1].lower()
        if kind not in mine or not path.lower().startswith(j["donor"].lower() + BS + "furniture"):
            continue
        keys = van.keys_for(path)
        if len(keys) != 1:
            continue
        own = f"{j['anim']}{BS}{furn_dir.name}{BS}{mine[kind].name}"
        fgraph = van.read(f"{ATD}animationoffsets/{keys[0]}.txt")[4:].split(b"\0", 1)[0].decode("latin1")
        new_key = data_key(own, fgraph)
        for k in KEYED:
            blob = van.read(f"{ATD}{k}/{keys[0]}.txt")
            if k == "animationfiledata":
                blob = rewrite_text(blob, j["donor"], j["anim"], keys[0], new_key)
                blob = append_files(blob, mine[kind], own)
            elif k == "animationoffsets":
                blob = rewrite_prefixed(blob, j["donor"], j["anim"])
            dest = src_tree / "Meshes" / "AnimTextData" / KEYED_OUT[k] / f"{new_key}.txt"
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(blob)
        cols[5] = donor_re.sub(lambda _m: j["anim"], path)
        rows.append("\t".join(cols) + "\r\n")
    if rows and fgraph:
        base = f"{j['donor']}{BS}Furniture"
        keys = van.keys_for(base)
        own = f"{j['anim']}{BS}{furn_dir.name}"
        if len(keys) == 1:
            new_key = data_key(own, fgraph)
            for k in KEYED:
                blob = van.read(f"{ATD}{k}/{keys[0]}.txt")
                if k == "animationfiledata":
                    blob = rewrite_text(blob, j["donor"], j["anim"], keys[0], new_key)
                elif k == "animationoffsets":
                    blob = rewrite_prefixed(blob, j["donor"], j["anim"])
                dest = src_tree / "Meshes" / "AnimTextData" / KEYED_OUT[k] / f"{new_key}.txt"
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(blob)
        triples.append((fgraph, own, 7))
    return rows


def add_subgraph(body: bytes, triples: list[tuple[str, str, int]]) -> tuple[bytes, list[str]] | None:
    """Write the race's graph links (SGNM graph, SAPT clip folder, SRAF role), replacing stale ones."""
    subs = pr._subs(body)
    have = [(_zstr(body[s + 6:e]).lower(), _zstr(body[s2 + 6:e2]).lower())
            for (t, s, e), (t2, s2, e2) in zip(subs, subs[1:]) if t == b"SGNM" and t2 == b"SAPT"]
    want = [(g.lower(), a.lower()) for g, a, _r in triples]
    if have == want:
        return None
    if have:
        # Stale links (the kitten moved from SwimmerA to its own QuadrupedC copy, 2026-12-07): drop and rewrite.
        body = b"".join(body[s:e] for t, s, e in subs if t not in (b"SGNM", b"SAPT", b"SRAF"))
        subs = pr._subs(body)
    at = next((s for t, s, _e in subs if t == b"PTOP"), None)
    if at is None:
        return None
    blob = b"".join(pr._sub(b"SGNM", g.encode("latin1") + b"\0") + pr._sub(b"SAPT", a.encode("latin1") + b"\0")
                    + pr._sub(b"SRAF", struct.pack("<I", r)) for g, a, r in triples)
    notes = [f"SGNM {g} / SAPT {a} / SRAF {r}" for g, a, r in triples]
    if have:
        notes.append(f"(was {', '.join(g for g, _a in have)})")
    return body[:at] + blob + body[at:], notes


OFFSET_REGISTRY = ATD + "animationoffsets/persistantsubgraphinfoandoffsetdata.txt"


def offset_registry(van, archives, own_tables):
    names = set(van.read(OFFSET_REGISTRY).decode("ascii").splitlines())
    for archive in archives:
        for _, name, offset, packed, unpacked in ba2.iter_names(archive, (OFFSET_REGISTRY,)):
            if name.replace(BS, "/").lower() == OFFSET_REGISTRY:
                data = ba2.extract_one(archive, offset, packed, unpacked)
                names.update(data.decode("ascii").splitlines())
    names.update(own_tables)
    names.discard("")
    if any(not re.fullmatch(r"[0-9]+\.txt", name) for name in names):
        raise ValueError("Unexpected persistent offset table name")
    return ("\n".join(sorted(names, key=lambda name: int(name[:-4]))) + "\n").encode("ascii")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--asset-data", type=Path, default=sfpaths.DATA, help="Data tree containing finished actor assets and graphs")
    ap.add_argument("--plan", action="store_true")
    ap.add_argument("--stage", action="store_true")
    ap.add_argument("--source", type=Path, default=sfpaths.DATA / PLUGIN, help="plugin to read and patch (default: installed)")
    ap.add_argument("--only", action="append", default=[], help="race EditorID (repeatable)")
    ap.add_argument("--archive", default=ARCHIVE, help=f"archive to write (default {ARCHIVE!r})")
    ap.add_argument("--no-models", action="store_true", help=f"leave out the Meshes/{MODEL_ROOTS[0]} models")
    ap.add_argument("--offset-archive", type=Path, action="append", default=[],
                    help="also retain the offset registrations from this active profile archive (repeatable)")
    args = ap.parse_args(argv)
    plugin = args.source.name
    if not (args.plan or args.stage):
        ap.error("pick --plan or --stage")

    van = Vanilla()
    vanilla_root = van.read(ROOT_GRAPH).decode("utf-8", "replace")
    known = {m.lower() for m in re.findall(r"<input>\s*<name>(Actors\\[^<]+\\Animations)</name>", vanilla_root)}

    src_tree = sfpaths.STAGE.parent / "Archive" / args.archive[:-4]
    jobs: list[dict] = []
    for race in creature_races(args.source):
        anim = race.get("DNAM", "")
        if not anim or anim.lower() in known or (args.only and race["EDID"] not in args.only):
            continue
        folder = args.asset_data / "Meshes" / Path(*anim.split(BS))
        anims = [f for f in folder.rglob("*") if f.suffix.lower() in ANIM_EXTS] if folder.is_dir() else []
        # The creature's whole Actors\<X> folder is packed: the game takes none of it loose.
        files = sorted(f for f in folder.parent.rglob("*") if f.is_file()) if anims else []
        rig = args.asset_data / "Meshes" / Path(*race.get("NAM5", "x").split(BS))
        skeleton = args.asset_data / "Meshes" / Path(*race.get("ANAM", "x").split(BS))
        donor = donor_of(race.get("NAM6", ""), anim, vanilla_root, args.asset_data)
        keys = van.keys_for(donor) if donor else []
        why = ("no animation files" if not files else "skeleton.rig or skeleton.nif missing" if not (rig.is_file() and skeleton.is_file())
               else "donor not recognised from the root graph" if not donor
               else f"donor {donor} has {len(keys)} data sets (expected 1)" if len(keys) != 1 else "")
        print(f"{race['EDID']}: {anim}  donor {donor or '?'}  {len(anims)} animation file(s), {len(files)} file(s) in its folder"
              + (f"  SKIPPED: {why}" if why else ""))
        if not why:
            jobs.append({"race": race, "anim": anim, "donor": donor, "key": keys[0], "files": files, "rig": rig, "skeleton": skeleton})

    # Races on vanilla clips (the seven former donor-body races) but with their own skeleton under Actors\<X>
    # (Astra's creature-equipment rigs, 2026-12-08): no job above packs that folder, and a loose skeleton does not
    # load, so their CharacterAssets go in as well.
    own_skeletons = []
    packed_dirs = {j["skeleton"].parent for j in jobs}
    for race in creature_races(args.source):
        if args.only and race["EDID"] not in args.only:
            continue
        skel = args.asset_data / "Meshes" / Path(*race.get("ANAM", "x").split(BS))
        if skel.is_file() and skel.parent not in packed_dirs and skel.parent.parent.name.lower() not in VANILLA_ACTOR_DIRS:
            packed_dirs.add(skel.parent)
            own_skeletons.append((race["EDID"], skel))
            print(f"{race['EDID']}: own skeleton {skel.relative_to(args.asset_data)} (vanilla clips) - packed")

    # A creature skeleton without the vanilla scaffold cannot be moved by the engine (2026-12-07: nine creatures
    # shipped with no Havok bodies; PathToReference built paths they never walked). Refuse to pack them.
    # Required: Havok bodies with one on CharacterController. The bumpers and P-CCStability points are not: vanilla
    # HexapodA has neither, FlyerA has no CCStability points.
    unfit = []
    for edid, data in [(j["race"]["EDID"], j["skeleton"].read_bytes()) for j in jobs] + [(e, s.read_bytes()) for e, s in own_skeletons]:
        lacks = [m.decode() for m in (b"bhkPhysicsSystem", b"bhkNPCollisionObject", b"CharacterController") if m not in data]
        if lacks:
            unfit.append(f"{edid}: lacks {', '.join(lacks)}")
    if unfit:
        print("skeleton scaffold missing (run creature_scaffold.py on the bones-only export):\n  " + "\n  ".join(unfit))
        if args.stage:
            return 1

    if not args.stage or not jobs:
        return 0

    if src_tree.exists():
        shutil.rmtree(src_tree)
    edits: dict[str, list[tuple[str, str, int]]] = {}
    for j in jobs:
        graph = van.read(f"{ATD}animationoffsets/{j['key']}.txt")[4:].split(b"\0", 1)[0].decode("latin1")
        loose_graph = args.asset_data / "Meshes" / Path(*j["race"]["NAM6"].split(BS))
        # Own copy of the donor graph (2026-12-07, the kitten's RoboKitten_NonStrafing.agx with sneak / swim
        # prefixes): "<X>_Root.agx" + donor "Creature_NonStrafing.agx" -> "<X>_NonStrafing.agx" beside the root.
        own_graph_file = loose_graph.with_name(loose_graph.stem.removesuffix("_Root") + "_"
                                               + graph.rsplit(BS, 1)[-1].split("_", 1)[-1])
        extra_graphs = []
        if loose_graph.stem != "RoboKitten_Root" and loose_graph.stem.endswith("_Root") and own_graph_file.is_file():
            own_graph = graph.rsplit(BS, 1)[0] + BS + own_graph_file.name
            extra_graphs.append(own_graph_file)
        else:
            own_graph = graph
        kitten_graph = None
        if loose_graph.stem == "RoboKitten_Root":
            import kitten_graph
        new_key = data_key(j["anim"], own_graph)
        folder = args.asset_data / "Meshes" / Path(*j["anim"].split(BS))
        for kind in KEYED:
            blob = van.read(f"{ATD}{kind}/{j['key']}.txt")
            if kind == "animationfiledata":
                blob = rewrite_text(blob, j["donor"], j["anim"], j["key"], new_key)
                blob = append_files(blob, folder, j["anim"])
            elif kind == "animationoffsets":
                # From the creature's own clips (anim_offsets_gen.py, 2026-12-07): root motion, durations, flags
                # and event times of what it really plays. The donor's copy moved it by the donor's distances.
                # Laid out like the donor's own file (template mode: also the clips nested sub-graphs play).
                import anim_offsets_gen
                blob, st = anim_offsets_gen.build_from_template(
                    blob, own_graph, [(j["donor"], j["anim"])], anim_offsets_gen.LooseResolver(args.asset_data / "Meshes"))
                if kitten_graph:
                    # Every tag the kitten graph plays through its own nodes (kitten_graph.ALL_TAGS: the scripted
                    # motions and, since 2026-12-10, the whisker layer's clips). A bank built before the whiskers
                    # has no whisker clips: those tags are then left out, the scripted motions stay mandatory.
                    kitten_tags = list(getattr(kitten_graph, "ALL_TAGS", kitten_graph.MOTION_TAGS))
                    extra, missing = anim_offsets_gen.build(own_graph, j["anim"], folder, j["rig"], kitten_tags)
                    optional = (set(getattr(kitten_graph, "WHISKER_TAGS", ())) | set(getattr(kitten_graph, "VOICE_TAGS", ()))
                                | set(getattr(kitten_graph, "TAIL_READY_TAGS", ())))
                    if missing and set(missing) <= optional:
                        print(f"  {j['race']['EDID']}: no clips for {sorted(missing)} (whisker / voice layer): left out")
                        kitten_tags = [t for t in kitten_tags if t not in missing]
                        extra, missing = anim_offsets_gen.build(own_graph, j["anim"], folder, j["rig"], kitten_tags)
                    if missing:
                        raise ValueError(f"kitten graph names missing motions: {missing}")
                    base = anim_offsets_gen.parse(blob)
                    added = anim_offsets_gen.parse(extra)
                    tags = dict(base["tags"])
                    tags.update(added["tags"])
                    records = {r["path"].lower(): r["raw"] for r in base["records"] + added["records"]}
                    blob = anim_offsets_gen.write(own_graph, list(tags.items()), list(records.values()))
                print(f"  {j['race']['EDID']}: AnimationOffsets from its own clips, {st['computed']} of "
                      f"{st['template']} donor record(s); {len(st['dropped'])} clip(s) it lacks left out")
            dest = src_tree / "Meshes" / "AnimTextData" / KEYED_OUT[kind] / f"{new_key}.txt"
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(blob)
            if kitten_graph:
                # The same table keyed (rig, root graph) as well (2026-12-11): the kitten graph's own nodes (scripted
                # motions, whisker / voice / tail-ready layers) sit in RoboKitten_Root.agx, and with only the
                # (rig, Creature_NonStrafing) table none of their tags ever played (Jaw 0.0 deg under every layer
                # construction; docked nap held a standing pose with State02Index = 14). Unproven until a bot run.
                root_graph = j["race"]["NAM6"]
                root_key = data_key(j["anim"], root_graph)
                if kind == "animationoffsets":
                    root_blob = anim_offsets_gen.write(root_graph, list(tags.items()), list(records.values()))
                else:
                    root_blob = rewrite_text(blob, own_graph, root_graph, new_key, root_key)
                root_dest = dest.with_name(f"{root_key}.txt")
                root_dest.write_bytes(root_blob)
        if own_graph != graph or kitten_graph:
            table_source = r"AnimTextData\Tables\Graphs\Creature_Root.agx" if kitten_graph else graph
            table_target = j["race"]["NAM6"] if kitten_graph else own_graph
            # Per-graph tables, keyed BSCRC32(lower graph path): every vanilla graph a race names as SGNM has an
            # AnimEventInfo and a ClipGeneratorData file. Without them our own graph copy never ran (2026-12-07
            # bot run: kitten graph variables unreadable, engine pathing "moved 0.00 m"; on the vanilla swimmer
            # graph they had read). Copies of the donor's with the graph path renamed.
            for kind, out in (("animeventinfo", "AnimEventInfo"), ("clipgeneratordata", "ClipGeneratorData")):
                blob = van.read(f"{ATD}{kind}/{bscrc(table_source)}.txt")
                if kind == "clipgeneratordata":
                    blob = rewrite_prefixed(blob, table_source, table_target)
                    if kitten_graph:
                        # V4 named generators: speed multiplier 1, flags zero, no end events.
                        ofs = 4 + blob[3]
                        count = struct.unpack_from("<I", blob, ofs)[0]
                        new = [t for t in kitten_tags if t not in anim_offsets_gen.clipgen_tags(blob)]
                        blob = blob[:ofs] + struct.pack("<I", count + len(new)) + blob[ofs + 4:]
                        for tag in new:
                            blob += anim_offsets_gen._s(tag) * 2 + struct.pack("<f", 1.0) + bytes(14)
                        if not set(kitten_tags).issubset(anim_offsets_gen.clipgen_tags(blob)):
                            raise ValueError("kitten generator table is incomplete")
                else:
                    blob = re.sub(re.escape(table_source.encode("latin1")), lambda _m: table_target.encode("latin1"), blob, flags=re.I)
                dest = src_tree / "Meshes" / "AnimTextData" / out / f"{bscrc(table_target)}.txt"
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(blob)
        triples = [(own_graph, j["anim"], 1)]
        rows = furniture_sets(van, j, folder, src_tree, triples)
        if kitten_graph:
            graph_dir = src_tree / "Meshes" / "AnimTextData" / "Tables" / "Graphs"
            graph_dir.mkdir(parents=True, exist_ok=True)
            links = dict.fromkeys(g.rsplit(BS, 1)[-1] for g, _, _ in triples)
            (graph_dir / "RoboKitten_Root_tolink.txt").write_bytes(("\n".join(links) + "\n").encode("ascii"))
        sub = src_tree / "Meshes" / "AnimTextData" / "GeneratedSubgraphData" / f"{j['race']['EDID']}.txt"
        sub.parent.mkdir(parents=True, exist_ok=True)
        sub.write_bytes(SUBGRAPH_HEADER + "".join(rows).encode("latin1"))
        for f in {*j["files"], j["rig"], j["skeleton"], loose_graph, *extra_graphs}:
            dest = src_tree / f.relative_to(args.asset_data)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, dest)
        edits[j["race"]["EDID"]] = triples
        print(f"  {j['race']['EDID']}: data set {new_key} ({own_graph})"
              + (f", {len(rows)} furniture subgraph row(s)" if rows else ""))

    # The Conduit's own grip archetype (AnimArcConduit, conduit_grip_archetype.py): its row table and
    # re-keyed index files. Its offsets tables are deliberately NOT added to the persistent registry: that
    # file is a whole-file override that the RoboKitten archive, "drones - main.ba2" and Dogs N Cats also
    # ship (last loaded wins), and vanilla leaves ~800 of its own offsets tables unlisted (12-14).
    if args.archive == ARCHIVE:
        import conduit_grip_archetype
        print("  grip archetype: " + "; ".join(conduit_grip_archetype.stage_into(src_tree, van)))

    if "Arc_Race_RoboKitten" in edits:
        registry = src_tree / OFFSET_REGISTRY
        own = [p.name for p in registry.parent.glob("*.txt") if p.stem.isdigit()]
        registry.write_bytes(offset_registry(van, args.offset_archive, own))

    for _edid, skel in own_skeletons:
        for f in skel.parent.iterdir():
            if f.is_file():
                dest = src_tree / f.relative_to(args.asset_data)
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(f, dest)

    # The mod's own models go in too. Checked in game 2026-12-04: a loose NIF
    # under Meshes\ArcaneConduit gives no 3D (weapons, hull statics, a
    # console-placed item); the same file inside this archive loads. The
    # .mesh files they name are found loose in Data\geometries.
    import nif_proxy
    models = repointed = unproxied = 0
    weapon_materials: set[str] = set()
    for root in () if args.no_models else MODEL_ROOTS:
        for f in (args.asset_data / "Meshes" / root).rglob("*.nif"):
            dest = src_tree / f.relative_to(args.asset_data)
            dest.parent.mkdir(parents=True, exist_ok=True)
            # A model still naming the exporter's default material (or a dead
            # path) is packed pointing at its own material instead.
            data, own = material_links.repoint(f.read_bytes(), f.stem)
            # The exporter's coarse collision stand-in is flagged visible and was
            # drawn over the model ("crumpled foil"); see nif_proxy.py.
            data, hidden = nif_proxy.hide_proxy(data)
            unproxied += bool(hidden)
            if root == "CombatShields" or f.stem.lower().startswith(("weap_magitech_", "weap_conduit", "fx_chain_")):
                for ref in re.findall(rb"[a-f0-9]{20}\\[a-f0-9]{20}",data):
                    mesh=Path("geometries")/(ref.decode("ascii")+".mesh")
                    (src_tree/mesh).parent.mkdir(parents=True,exist_ok=True)
                    (src_tree/mesh).write_bytes((args.asset_data/mesh).read_bytes())
            dest.write_bytes(data)
            if root == "CombatShields" or f.stem.lower().startswith(("weap_magitech_", "weap_conduit")):
                weapon_materials.update(path.lower() for path in material_links.Nif(data).materials())
            repointed += own is not None
            models += 1
    print(f"  {models} model file(s) from Meshes\\{', '.join(MODEL_ROOTS)}, {repointed} repointed to their own material, "
          f"{unproxied} with the collision stand-in taken out of the scene")

    # Landing-world terrain goes in as well. Each landing WRLD names a surface
    # block (SFBK) whose ANAM is a height file, Data\TERRAIN\<name>.btd. Vanilla
    # ones live in "Starfield - Terrain*.ba2"; the mod's were only ever loose in
    # Data\Terrain, and a teleport-pad arrival on those worlds had a planet and
    # a sky but no ground (bot run pads_20261204-234200). Packed here on the
    # same grounds as the models: the game takes this mod's files from its
    # archive, not loose.
    terrain = 0
    for name in terrain_files(args.source):
        f = sfpaths.DATA / "Terrain" / name
        if f.is_file():
            dest = src_tree / "Terrain" / f.name
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, dest)
            terrain += 1
        else:
            print(f"  !! terrain file missing: {f}")
    print(f"  {terrain} terrain file(s) from Terrain")

    if args.archive == ARCHIVE and not args.no_models:
        # ARC-7 shares the Conduit surfaces. Its weapon model lives in its own archive.
        arc7 = args.asset_data / "ARC7 - Main.ba2"
        if arc7.is_file():
            for _, name, offset, packed, size in ba2.iter_names(arc7, ("meshes/arcaneconduit/arc7.nif",)):
                if name.lower().replace("\\", "/") == "meshes/arcaneconduit/arc7.nif":
                    model = ba2.extract_one(arc7, offset, packed, size)
                    weapon_materials.update(path.lower() for path in material_links.Nif(model).materials())
        print(f"  {stage_weapon_materials(args.asset_data, src_tree, weapon_materials)} weapon material file(s)")

    def edit(sig: bytes, _fid: int, body: bytes):
        if sig != b"RACE":
            return None
        edid = next((_zstr(body[s + 6:e]) for t, s, e in pr._subs(body) if t == b"EDID"), "")
        return add_subgraph(body, edits[edid]) if edid in edits else None

    out, changed = pr.rewrite(args.source.read_bytes(), edit)
    for edid, notes in changed:
        print(f"  {edid}: + " + ", ".join(notes))
    sfpaths.STAGE.mkdir(parents=True, exist_ok=True)
    if changed:
        (sfpaths.STAGE / plugin).write_bytes(out)
        from pforge_gate import finish as _pforge_finish  # PluginForge mends, checks and rewrites the staged file
        _pforge_finish(sfpaths.STAGE / plugin)

    archive2 = sfpaths.GAME_ROOT / "Tools" / "Archive2" / "Archive2.exe"
    dest = sfpaths.STAGE / args.archive
    dest.unlink(missing_ok=True)
    sources = ",".join(str(src_tree / top) for top in ("Meshes", "Materials", "Terrain") if (src_tree / top).is_dir())
    done = subprocess.run([str(archive2), sources, f"-c={dest}", f"-r={src_tree}", "-f=General",
                           "-compression=None"],  # user rule: meshes and the like are never compressed
                          capture_output=True, text=True, check=False)
    if not dest.is_file():
        raise SystemExit(f"Archive2 failed ({done.returncode}): {done.stdout}{done.stderr}")
    import ba2_pack  # vanilla's per-type compression tags (user rule 2026-12-08)
    ba2_pack.repack(dest, dest)
    packed = ba2.iter_names(dest)
    print(f"staged {dest} ({len(packed)} files)" + (f" and {sfpaths.STAGE / plugin}" if changed else ""))
    print(f"install: python tools/install_build.py --only \"{args.archive}\" --apply"
          + (f"\n         python tools/install_build.py --only {plugin} --allow-factory-esm --apply" if changed else ""))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
