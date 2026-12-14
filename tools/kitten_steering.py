"""Give the kitten's scripted gait switch in-place copies of its native travel clips.

Run after sizing. Keep native Root travel and animation offsets, but remove duplicate body travel.
Standalone invocation stages a patch against the installed Main archive.
"""
from pathlib import Path
import tempfile
import numpy as np
import kitten_gaits as g
import kitten_quadc as qc
import anim_offsets_gen as offsets
import ba2_pack as ba

GRAPH = "meshes/animtextdata/tables/graphs/robokitten_root.agx"
ANIM = g.BASE + "animations/"
PAIRS = (("WalkForward", "SteerStride"), ("RunForward", "SteerBound"))
ARCHIVE = "ArcaneConduit_RoboKitten - Main.ba2"


def native_body(api, rig, files, work):
    """Separate controller travel from the pose inherited by COM.

    The exported rig composes local = bind @ delta. COM is the sole child of
    Root. Transform the travel vector into COM key space before subtracting it.
    Detect previously processed banks so another export cannot double the fix.
    """
    from _robo_kitten_walk import rig_frames, rotation
    names, parents, bind, _ = rig_frames(api, rig)
    ri, ci = names.index("Root"), names.index("COM")
    if [i for i, parent in enumerate(parents) if parent == ri] != [ci]:
        raise ValueError("Kitten Root hierarchy changed; inspect the new body pivot")
    converted = set()
    for key in sorted(files):
        path = Path(key)
        if path.parent.as_posix() != ANIM.rstrip("/") or path.suffix != ".af" or not qc.ground_clip(path.stem):
            continue
        src = work / path.name
        src.write_bytes(files[key])
        title, tracks, last = g.read_clip(api, rig, src)
        channels = {n.decode(): c for n, _, c in tracks}
        root, com = channels["Root"], channels["COM"]
        translations = dict(root["Translation"])
        rotations = dict(root["Rotation"])
        poses = dict(com["Translation"])
        frames = list(range(last + 1))
        if any(sorted(rows) != frames for rows in (translations, rotations, poses)):
            raise ValueError(f"{key}: expected dense ground keys")
        travel = np.array([translations[t] for t in frames]) - translations[0]
        basis = np.array([rotation(rotations[t]) @ bind[ci][:3, :3] for t in frames])
        local = np.array([poses[t] for t in frames])
        def visible(values):
            return np.einsum("ijk,ik->ij", basis, values) + travel
        delta = visible(local)[-1] - visible(local)[0]
        if np.linalg.norm(delta) < 0.015:
            converted.add(path.stem)
            continue
        if np.linalg.norm(delta - travel[-1]) > 0.015:
            raise ValueError(f"{key}: unexpected body drift {delta}")
        target = visible(local) - travel
        corrected = local - np.linalg.solve(basis, travel[..., None])[..., 0]
        com["Translation"] = [(t, tuple(corrected[t])) for t in frames]
        g.write_clip(api, rig, src, title, tracks, last)
        _, decoded, end = g.read_clip(api, rig, src)
        decoded = {n.decode(): c for n, _, c in decoded}
        assert last == end and decoded["Root"] == root
        check = visible(np.array([v for _, v in decoded["COM"]["Translation"]]))
        error = np.max(np.linalg.norm(check - target, axis=1))
        if error > 0.0005:
            raise ValueError(f"{key}: round-trip pose error {error}")
        files[key] = src.read_bytes()
        if path.stem in ("walkforward", "jogforward", "runforward", "sprint"):
            print(f"{path.stem}: root {travel[-1,1]:.5f} m, body seam {np.linalg.norm(delta):.5f} -> {np.linalg.norm(check[-1]-check[0]):.5f} m")
    return converted


def verify_pairs(api, rig, files, work, table):
    """Check decoded motion even when reusing an already corrected archive."""
    from _robo_kitten_walk import rig_frames, rotation
    names, _, bind, _ = rig_frames(api, rig)
    basis = bind[names.index("COM")][:3, :3]
    records = {r["path"].split(chr(92))[-1]: r for r in table["records"]}

    def read(tag):
        clip = work / (tag.lower() + ".af")
        clip.write_bytes(files[ANIM + clip.name])
        _, tracks, last = g.read_clip(api, rig, clip)
        channels = {name.decode(): ch for name, _, ch in tracks}
        root = channels["Root"]
        travel = dict(root["Translation"])
        turns = dict(root["Rotation"])
        com = dict(channels["COM"]["Translation"])
        body = np.array([travel[i] + rotation(turns[i]) @ basis @ com[i]
                         for i in range(last + 1)])
        record = records[tag]
        if abs(record["dur"] - last / g.FPS) > 1e-5:
            raise ValueError(f"{tag}: offsets duration disagrees with clip")
        return body, np.array([travel[i] for i in range(last + 1)]), record

    for native, steer in PAIRS:
        body, root, a = read(native)
        pose, stationary, b = read(steer)
        if (body.shape != pose.shape or not np.allclose(body, pose, atol=0.0005, rtol=0)
                or a["E"] != b["E"]):
            raise ValueError(f"{steer}: body motion or events disagree with {native}")
        if b["T"] or not np.allclose(stationary, 0, atol=0.0001):
            raise ValueError(f"{steer}: scripted movement includes root travel")
        if not a["T"] or not np.allclose(a["T"][-1][1:], root[-1] - root[0], atol=0.0005):
            raise ValueError(f"{native}: offsets disagree with root travel")


def apply(files, work):
    work.mkdir(parents=True, exist_ok=True)
    rig = work / "skeleton.rig"
    rig.write_bytes(files[g.BASE + "characterassets/skeleton.rig"])
    api = qc._api()
    original_gaits = {ANIM + tag.lower() + ".af": files[ANIM + tag.lower() + ".af"] for tag, _ in PAIRS}
    converted = native_body(api, rig, files, work)
    graph = files[GRAPH]
    gen, = [k for k,b in files.items() if "/clipgeneratordata/" in k and b"RoboKitten_Root.agx" in b]
    generator = files[gen]
    key, = [k for k,b in files.items() if "/animationoffsets/" in k and b"RoboKitten_Root.agx" in b]
    table = offsets.parse(files[key])
    listing = key.replace("/animationoffsets/", "/animationfiledata/")
    lines = files[listing].decode("latin1").splitlines()
    assert len(lines) == 4 + int(lines[3])
    tags = table["tags"]
    records = [r["raw"] for r in table["records"]]
    for native, steer in PAIRS:
        if native.lower() in converted and files.get(ANIM + steer.lower()+".af") and steer.encode() in graph:
            # Native COM already cancels Root. Keep the independent in-place clip.
            continue
        if native.lower() in converted:
            raise ValueError("Regenerate scripted gaits from the uncorrected gait bank")
        # Equal-length labels keep V4's counted strings and graph slot indices intact.
        a,b = native.encode(),steer.encode()
        assert len(a) == len(b)
        assert graph.count(a) + graph.count(b) == 3
        assert generator.count(a) + generator.count(b) == 2
        graph = graph.replace(a,b)
        generator = generator.replace(a,b)
        src = work / (native.lower()+".af")
        dst = work / (steer.lower()+".af")
        src.write_bytes(original_gaits[ANIM + src.name])
        title, tracks, last = g.read_clip(api,rig,src)
        root, = [c for name,idx,c in tracks if name == b"Root"]
        keys = root["Translation"]
        distance = keys[-1][1][1] - keys[0][1][1]
        root["Translation"] = [(frame, keys[0][1]) for frame,_ in keys]
        g.write_clip(api,rig,dst,steer.lower().encode(),tracks,last)
        end,check,_ = offsets.root_track(rig,dst)
        assert end == last and all(max(map(abs,xyz)) < 0.0001 for _,xyz in check)
        afx = files[ANIM + src.name + "x"].replace(a,b).replace(a.lower(),b.lower())
        assert b.lower() in afx.lower()
        files[ANIM + dst.name] = dst.read_bytes()
        files[ANIM + dst.name + "x"] = afx
        path = next(path for tag,path in tags if tag==native).rsplit(chr(92),1)[0]+chr(92)+steer
        rec = offsets.clip_record(rig,dst,afx.decode(),path)
        if (steer,path) not in tags:
            tags.append((steer,path))
            records.append(rec)
        else:
            records[next(i for i,r in enumerate(table["records"]) if r["path"]==path)] = rec
        if path+".af" not in lines:
            lines.append(path+".af")
        print(f"{native} {distance:.5f} m -> {steer} 0 m over {last} frames")
    if all(n.lower() in converted for n,_ in PAIRS):
        verify_pairs(api, rig, files, work, table)
        return
    lines[3] = str(len(lines)-4)
    files[listing] = ("\n".join(lines)+"\n").encode("latin1")
    files[key] = offsets.write(table["graph"],tags,records)
    assert len(offsets.parse(files[key])["records"]) == len(records)
    files[GRAPH] = graph
    files[gen] = generator
    verify_pairs(api, rig, files, work, offsets.parse(files[key]))


if __name__ == "__main__":
    data = g.ROOT/"Data"
    out = g.ROOT/"Build"/"Data"
    original = dict(ba.read(data/ARCHIVE))
    files = original.copy()
    with tempfile.TemporaryDirectory(dir=g.ROOT/"Build") as tmp:
        apply(files, Path(tmp))
        packed = Path(tmp)/ARCHIVE
        ba.write(list(files.items()),packed)
        assert dict(ba.read(packed)) == files
        changes = [k for k in files if original.get(k)!=files[k]]
        print("changed members",changes)
        if changes:
            packed.replace(out/ARCHIVE)
        for k in changes:
            if (data/k).exists():
                (out/k).parent.mkdir(parents=True,exist_ok=True)
                (out/k).write_bytes(files[k])
                print("loose",k)
