"""Refresh the load model from the same staged actor skeletons as designer_hulls."""
from designer_hulls import ACTOR_FRAME, bodies, families, keys, nc, node_world
from pathlib import Path
import json

catalogue = Path(__file__).resolve().parents[2]/"MadScience/LivingModules.json"
# Additional graft load ratings in kN, independent of the animal's own mass.
ratings = {"Ceratotitan":120, "Biometal Dragon":220, "Horn Ram":95, "Horn Scythe":85,
           "Leviathan":200, "Space Manta":100, "Manta Guardian":155, "Manta Rift":125,
           "Manta Scout":60, "Space Shark":110, "Space Whale":220}


def profile(file, rating):
    nif = nc.NifFile(file.read_bytes())
    world = node_world(nif)
    names = {v[0]: k for k, v in world.items()}
    parent = {names[j]: names[i] for i in names
              for j in nc.Node.parse(nif.blocks[i][1]).children if j in names}
    bones = sorted(k for k in world if k.startswith(("Core_", "Spine_")))
    assert 1 <= len(bones) <= 16
    def pos(k):
        return (ACTOR_FRAME @ world[k][1]).round(4).tolist()
    spine = []
    for i, k in enumerate(bones):
        p = parent[k]
        assert p == "COM" or p in bones[:i]
        spine.append([k, -1 if p == "COM" else bones.index(p), pos(k)])
    sockets = []
    for key in keys:
        k = "Growth_" + key
        axes = (ACTOR_FRAME @ world[k][2]).T.round(5).tolist()
        sockets.append([bones.index(parent[k]), pos(k), axes])
    # Export actual pivots and local rotation axes. NIF nodes have no end
    # marker on the terminal link, so approximate its reach from its neighbour.
    moving = ("Leg_", "Elytra_", "Wing_", "Mid_Fin_", "Fin_", "Flipper_", "Fluke_", "Rear_Fluke_")
    joints = []
    for k in sorted(name for name in world if name.startswith(moving)):
        p = parent[k]
        child = [name for name in world if parent.get(name) == k and name.startswith(moving)]
        assert len(child) <= 1, (k, child)
        if child:
            delta = world[child[0]][1] - world[k][1]
        elif k.startswith("Elytra_"):
            # Covers extend outboard and aft, regardless of the hinge's local Y axis.
            delta = ACTOR_FRAME.T @ [(-2 if k.endswith("_L") else 2), -2.5, 0]
        elif p.startswith(moving):
            delta = world[k][1] - world[p][1]
            if k.startswith("Leg_"):
                delta *= .28
        else:
            delta = world[k][2][:, 1] * 1.25
        joints.append([k, p if p.startswith(moving) else "", pos(k),
                       (ACTOR_FRAME @ world[k][2]).T.round(5).tolist(),
                       (ACTOR_FRAME @ delta).round(4).tolist()])
    assert joints and all(not j[1] or j[1] in [b[0] for b in joints[:i]] for i,j in enumerate(joints))
    mode = ("manta" if "Cephalic_L" in world else "titan" if "Pincer_L" in world
            else "horn" if "Horn" in world else "swim")
    return dict(ratingKN=rating, bones=spine, sockets=sockets, motion=mode, joints=joints)


if __name__ == "__main__":
    data = json.loads(catalogue.read_text(encoding="utf8"))
    rigs = {}
    for file in bodies():
        label = next(f for f in families if f.replace(" ", "").endswith(file.parents[1].name[6:]))
        rigs[label] = profile(file, ratings[label])
    assert set(rigs) == set(families)
    data["skeletons"] = rigs
    def compact(obj):
        return json.dumps(obj, separators=(",", ":"), ensure_ascii=False)
    lines = ['{', '  "version": 1,', '  "modules": [',
             ",\n".join("    "+compact(m) for m in data["modules"]), '  ],', '  "skeletons": {',
             ",\n".join("    "+compact(k)+":"+compact(v) for k,v in rigs.items()), '  }', '}']
    catalogue.write_text("\n".join(lines)+"\n", encoding="utf8")
    print(len(rigs), "species,", sum(len(r["bones"]) for r in rigs.values()), "bones")
