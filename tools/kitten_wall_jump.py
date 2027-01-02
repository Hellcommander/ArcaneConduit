"""Stage two wall-pounce clips and extend the current Robo Kitten bank in an empty folder.
Pair with [RoboKitten] bShieldWallJumpClips=1 in ArcaneConduit.ini.
"""
import copy
import math
from pathlib import Path
import struct
import sys
import uuid
import xml.etree.ElementTree as ET

import kitten_gaits as gait
import kitten_quadc as qc
import anim_offsets_gen as offsets
import sfpaths

sys.path.insert(0, str(gait.ROOT / "PluginForge"))
from pforge.ba2 import Archive

TAGS = ("ShieldPlant", "ShieldKick")
ANIM = r"Actors\RoboKitten\Animations"
GRAPH = "meshes/animtextdata/tables/graphs/robokitten_root.agx"


def angles(bone, tuck, push):
    # Angles relative to the kitten's rest axes. Face the enemy as the
    # rear legs fold, then extend both hocks and reach with the forepaws.
    if bone == "COM":
        return -.42*tuck + .08*push, 0.
    if bone == "Head":
        return .29*tuck - .12*push, .12*tuck
    if bone.startswith("Tail_"):
        # Fold forward over the haunches and keep the tuck through takeoff.
        curve = (.64, .30, .21, .08)[int(bone[-2:])-1]
        return curve*(tuck+.46*push), -.08*tuck
    if bone.startswith("Leg_"):
        _, leg, joint = bone.split("_")
        if leg.startswith("F"):
            pose = (-.27*tuck - .68*push, -.68*tuck + .05*push, .39*tuck - .18*push)
        else:
            pose = (.51*tuck + .87*push, -.88*tuck + .28*push, .53*tuck - .16*push)
        return pose[int(joint)-1], 0.
    return 0., 0.


def paw_positions(axes, tracks, frame):
    """Reconstruct the decoded paw joints in rig space, in metres."""
    import numpy as np
    from _robo_kitten_walk import rotation, sample
    names, parents, bind, _ = axes
    channels = {name.decode(): ch for name, _, ch in tracks}
    world = {}
    for i, name in enumerate(names):
        ch = channels.get(name, {})
        delta = np.eye(4)
        if ch.get("Rotation"):
            delta[:3, :3] = rotation(sample(ch["Rotation"], frame, True))
        if ch.get("Translation"):
            delta[:3, 3] = sample(ch["Translation"], frame, False)
        local = bind[i] @ delta
        world[i] = world[parents[i]] @ local if parents[i] >= 0 else local
    joints = {leg: world[names.index("Leg_"+leg+"_03")][:3, 3] for leg in ("FL","FR","BL","BR")}
    joints.update({n: world[i][:3, 3] for i,n in enumerate(names) if n.startswith("Tail_")})
    return joints


def author(folder, rig, idle):
    api = qc._api()
    from _robo_kitten_walk import rig_frames
    from _robo_kitten_motion_finish import axis_turn, joint_axes, multiply
    axes = rig_frames(api, rig)
    _, tracks, _ = gait.read_clip(api, rig, idle)
    poses = {}
    for tag in TAGS:
        result = []
        for raw, idx, channels in tracks:
            bone = raw.decode()
            pitch, yaw = joint_axes(axes, bone)
            out = {}
            for kind, keys in channels.items():
                base = keys[0][1]
                if kind != "Rotation" or angles(bone, 1., 1.) == (0., 0.):
                    out[kind] = [(0, base), (6, base)]
                    continue
                out[kind] = []
                for frame in range(7):
                    t = frame/6
                    ease = t*t*(3-2*t)
                    tuck, push = (ease, 0.) if tag == TAGS[0] else (1-ease, math.sin(math.pi*t)**2)
                    p, y = angles(bone, tuck, push)
                    q = multiply(base, multiply(axis_turn(pitch, p), axis_turn(yaw, y)))
                    out[kind].append((frame, q))
            result.append((raw, idx, out))
        dest = folder / (tag.lower()+".af")
        gait.write_clip(api, rig, dest, tag.lower().encode(), result, 6)
        dest.with_suffix(".afx").write_text(
            f"<root>\n  <is_state>1</is_state>\n  <tag>{tag}</tag>\n  <filename>{dest.name}</filename>\n</root>\n")
        _, decoded, last = gait.read_clip(api, rig, dest)
        assert last == 6 and [(n,i) for n,i,_ in decoded] == [(n,i) for n,i,_ in tracks]
        for (_,_,got), (_,_,want) in zip(decoded, result):
            if "Rotation" in want:
                for frame, q in got["Rotation"]:
                    expected = dict(want["Rotation"])[frame]
                    assert abs(sum(a*b for a,b in zip(q,expected))) > .999
        print(tag, len(decoded), "tracks, 6 frame intervals, rotations verified")
        poses[tag] = [paw_positions(axes, decoded, frame) for frame in (0,3,6)]
    rest, _, plant = poses[TAGS[0]]
    contact, extension, finish = poses[TAGS[1]]
    for pose in (plant,extension):
        assert pose["Tail_04"][1] > rest["Tail_04"][1]+.05
        assert min(pose[f"Tail_{i:02}"][1] for i in range(1,5)) > -.14
        for i in range(1,4):
            a,b = f"Tail_{i:02}",f"Tail_{i+1:02}"
            assert abs(math.dist(pose[a],pose[b])-math.dist(rest[a],rest[b])) < .001
    for leg in rest:
        assert math.dist(plant[leg],contact[leg]) < .001
        assert math.dist(rest[leg],finish[leg]) < .001
        if leg.startswith("Tail_"):
            print(leg, [tuple(round(float(v)*1000) for v in pose[leg]) for pose in (rest,plant,extension)])
        elif leg.startswith("B"):
            travel = contact[leg][1]-extension[leg][1]
            assert .075 < travel < .18, (leg, travel)
            print(leg, round(travel*1000,1), "mm of rearward extension")
        else:
            assert plant[leg][2] > rest[leg][2]+.03


def graph_patch(blob):
    root = ET.fromstring(blob)
    nodes = root.findall("node")
    switch, = [n for n in nodes if "KittenMoveSwitch" in [v.text for v in n.findall("property_sheet/row/prop/value")]]
    sheet = switch.findall("property_sheet")[1]
    pins = switch.findall("input")
    assert len(pins) == len(sheet.findall("row")) == 15 and pins[3].findtext("name") == "KittenLeap"
    template = nodes[int(pins[3].findtext("link/node"))-1]
    for index, tag in enumerate(TAGS,15):
        node = copy.deepcopy(template)
        node.find("guid").text = str(uuid.uuid5(uuid.NAMESPACE_URL, "robokitten/motion/"+tag))
        field, = [v for v in node.iter("value") if v.text == "KittenLeap"]
        field.text = tag
        root.insert(list(root).index(root.findall("node")[-1])+1, node)
        pin = copy.deepcopy(pins[-1])
        pin.find("name").text = tag
        pin.find("id").text = str(index+2)
        pin.find("idx").text = str(index)
        pin.find("link/node").text = str(len(root.findall("node")))
        switch.insert(list(switch).index(switch.find("output")), pin)
        row = copy.deepcopy(sheet.findall("row")[-1])
        values = row.findall("prop/value")
        values[0].text, values[3].text = tag, str(index)
        sheet.append(row)
    for pin in switch.findall("input")[15:]:
        dest = root.findall("node")[int(pin.findtext("link/node"))-1]
        assert pin.findtext("name") in [v.text for v in dest.iter("value")]
    assert len(set(n.findtext("guid") for n in root.findall("node"))) == len(nodes)+2
    return ET.tostring(root, short_empty_elements=False)


def build(stage):
    data = sfpaths.DATA.resolve()
    if stage == data or data in stage.parents or (stage.exists() and any(stage.iterdir())):
        raise ValueError("choose an empty staging directory outside Data")
    archive = Archive(data / "ArcaneConduit_RoboKitten - Main.ba2")

    def source(key):
        loose = data / key
        return loose.read_bytes() if loose.is_file() else archive.read(key)

    def save(key, blob):
        path = stage / key
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(blob)

    folder = stage / "meshes/actors/robokitten/animations"
    folder.mkdir(parents=True, exist_ok=True)
    rig = data / "meshes/actors/robokitten/characterassets/skeleton.rig"
    author(folder, rig, rig.parents[1]/"Animations/idle.af")
    save(GRAPH, graph_patch(source(GRAPH)))
    for key in ("5069947338016749869", "5069947339919754779"):
        path = f"meshes/animtextdata/animationoffsets/{key}.txt"
        old = offsets.parse(source(path))
        extra, missing = offsets.build(old["graph"], ANIM, folder, rig, list(TAGS))
        assert not missing
        add = offsets.parse(extra)
        assert not set(TAGS).intersection(dict(old["tags"]))
        records = old["records"] + add["records"]
        blob = offsets.write(old["graph"], old["tags"]+add["tags"], [r["raw"] for r in records])
        assert offsets.parse(blob)["records"] == records
        save(path, blob)
        path = path.replace("animationoffsets", "animationfiledata")
        lines = source(path).decode().splitlines()
        assert lines[2] == key and len(lines)-4 == int(lines[3])
        lines.extend(ANIM+"\\"+t.lower()+".af" for t in TAGS)
        lines[3] = str(len(lines)-4)
        save(path, ("\n".join(lines)+"\n").encode())
    path = "meshes/animtextdata/clipgeneratordata/7141677.txt"
    blob = source(path)
    assert blob.startswith(b"V4\n")
    start = 4+blob[3]
    count, = struct.unpack_from("<I", blob, start)
    result = blob[:start]+struct.pack("<I", count+2)+blob[start+4:]
    for tag in TAGS:
        result += offsets._s(tag)*2+struct.pack("<f",1.)+bytes(14)
    assert offsets.clipgen_tags(result) == offsets.clipgen_tags(blob)+list(TAGS)
    save(path,result)
    print("Verified graph slots 15/16, both offset tables, file lists and generators")


if __name__ == "__main__":
    build(Path(sys.argv[1]).resolve())
