"""Compile AssassinKnifeArts components into SpellDB and portable Spell Grid templates."""
from copy import deepcopy
from pathlib import Path
import json
import re

AC = Path(__file__).resolve().parents[1]
MOD = "AssassinKnifeArts"


def knife_templates(parts=None):
    source = AC / "spells"
    if parts is None:
        parts = json.loads((source / "d2_knife_arts.json").read_bytes())
    if parts["version"] != 1:
        raise ValueError("Unsupported Knife Arts component version")
    effects = json.loads((source / "catalog.json").read_bytes())["archetypes"]
    donors = json.loads((source / "components.json").read_bytes())

    def payload(key):
        rows = []
        for kind, magnitude, area, seconds in parts["payloads"][key]:
            if area or kind not in effects:
                raise ValueError(f"Invalid Knife Arts effect {kind} in {key}")
            rows.append([effects[kind]["edid"], magnitude, seconds])
        if not rows:
            raise ValueError(f"Empty payload {key}")
        return rows

    result = {}
    for uid, row in parts["presets"].items():
        if not re.fullmatch("arendeth_[a-z0-9_]+", uid):
            raise ValueError(uid)
        spec = dict(school=row["school"], material=row["material"], delivery="touch",
                    effects=payload(row["payload"]), mod=[1,0,0,100,100],
                    when=None, payload=None, target="actor")
        pattern = deepcopy(parts["patterns"][row["pattern"]])
        if {"effects","school","material","payload"} & pattern.keys():
            raise ValueError(f"Delivery overrides payload or identity in {uid}")
        spec.update(pattern)
        if "followPayload" in row:
            follow = payload(row["followPayload"])
            spec["payload"] = follow[0] if len(follow) == 1 else follow
        if bool(spec["when"]) != bool(spec["payload"]):
            raise ValueError(f"Incomplete trigger in {uid}")
        if "record" in spec:
            for i, table in [(0,"projectiles"), (4,"explosions"), (7,"projectiles")]:
                key = spec["record"][i]
                if key and key not in donors[table]:
                    raise ValueError(f"Unknown {table} donor {key} in {uid}")
        cell = dict(x=2, y=0, type=1, key="craft:new", preset="d2:"+uid,
                    recipe=[row["name"], [], spec])
        result[uid] = dict(schema="arcane-conduit-template", version=1, id=uid,
            name=row["name"], description=row["description"], author="Arendeth",
            tags=["Arendeth", MOD], width=5, height=5, activeBank=0,
            banks=[dict(index=0, cells=[cell])])
    return result


def dynamic_presets():
    return {cell["preset"]: cell["recipe"] for doc in knife_templates().values()
            for cell in doc["banks"][0]["cells"]}


def stage(mods):
    from import_arendeth_d2 import add, encode, PLUGIN
    source = (mods/MOD/"README.md").read_text("utf8")
    art = AC/"UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art"
    files = {}
    for uid, doc in knife_templates().items():
        if "| "+doc["name"]+" |" not in source:
            raise ValueError(doc["name"])
        template = PLUGIN/"Templates"/(uid+".json")
        if template.exists():
            prior = json.loads(template.read_bytes())
            if (prior["id"] != uid or prior["tags"] != doc["tags"] or
                    prior["banks"][0]["cells"][0].get("preset","d2:"+uid) != "d2:"+uid):
                raise FileExistsError(template)
        files[template] = encode(doc)
        for style,suffix in (("emblem",""),("scene","_detail")):
            png = mods/"SkillPageIcons/dev/art"/style/(uid[9:]+".png")
            data = png.read_bytes()
            if not data.startswith(bytes.fromhex("89504e470d0a1a0a")):
                raise ValueError(png)
            files[art/(uid+suffix+".png")] = data
    for path,data in files.items():
        if path.suffix == ".json" and path.exists() and path.read_bytes() != data:
            path.write_bytes(data)
        else:
            add(path,data)
    print(len(files), "template and art files verified")


if __name__ == "__main__":
    import sys
    stage(Path(sys.argv[1]))
