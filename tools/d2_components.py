"""Shared component compiler for packed D2R presets and portable Spell Grid cells."""
from copy import deepcopy
from d2_references import CONTENT
import json
from pathlib import Path
import re

AC = Path(__file__).resolve().parents[1]


def compile_templates(parts, mod=None):
    source = AC / "spells"
    if parts["version"] != 1:
        raise ValueError("Unsupported D2R component version")
    effects = json.loads((source / "catalog.json").read_bytes())["archetypes"]
    donors = json.loads((source / "components.json").read_bytes())

    def payload(key):
        rows = []
        for kind, magnitude, area, seconds in parts["payloads"][key]:
            if area or kind not in effects:
                raise ValueError(f"Invalid D2R effect {kind} in {key}")
            rows.append([effects[kind]["edid"], magnitude, seconds])
        if not rows:
            raise ValueError(f"Empty payload {key}")
        return rows

    result = {}
    for uid, row in parts["presets"].items():
        if not re.fullmatch("arendeth_[a-z0-9_]+", uid):
            raise ValueError(uid)
        if (mod or row["source"]) not in CONTENT:
            raise ValueError(f"Unknown source for {uid}")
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
            if len(spec["record"]) != 10:
                raise ValueError(f"Invalid record shape for {uid}")
            for i, table in [(0,"projectiles"), (4,"explosions"), (7,"projectiles")]:
                key = spec["record"][i]
                if key and key not in donors[table]:
                    raise ValueError(f"Unknown {table} donor {key} in {uid}")
        cell = dict(x=2, y=0, type=1, key="craft:new", preset="d2:"+uid,
                    recipe=[row["name"], [], spec])
        result[uid] = dict(schema="arcane-conduit-template", version=1, id=uid,
            name=row["name"], description=row["description"], author="Arendeth",
            tags=["Arendeth", mod or row["source"]], width=5, height=5, activeBank=0,
            banks=[dict(index=0, cells=[cell])])
    return result


def elements(parts=None):
    if parts is None:
        parts = json.loads((AC / "spells/d2_elements.json").read_bytes())
    from d2_cosmic import cosmic
    return compile_templates(cosmic(parts))


def possess():
    return compile_templates(json.loads((AC / "spells/d2_possess.json").read_bytes()))


def possess_presets():
    return {cell["preset"]: cell["recipe"] for doc in possess().values()
            for cell in doc["banks"][0]["cells"]}


def sanguimancy():
    return compile_templates(json.loads((AC / "spells/d2_sanguimancy.json").read_bytes()))


def blood_presets():
    return {cell["preset"]: cell["recipe"] for doc in sanguimancy().values()
            for cell in doc["banks"][0]["cells"]}


def void_magic():
    return compile_templates(json.loads((AC / "spells/d2_void_magic.json").read_bytes()))


def void_magic_presets():
    return {cell["preset"]: cell["recipe"] for doc in void_magic().values()
            for cell in doc["banks"][0]["cells"]}


def chains():
    return compile_templates(json.loads((AC / "spells/d2_chain_magic.json").read_bytes()))


def chain_presets():
    return {cell["preset"]: cell["recipe"] for doc in chains().values()
            for cell in doc["banks"][0]["cells"]}


def rifts(parts=None):
    if parts is None:
        parts = json.loads((AC / "spells/d2_riftcaller.json").read_bytes())
    return compile_templates(parts)


def rift_presets():
    return {cell["preset"]: cell["recipe"] for doc in rifts().values()
            for cell in doc["banks"][0]["cells"]}


def dynamic_presets():
    return {cell["preset"]: cell["recipe"] for doc in elements().values()
            for cell in doc["banks"][0]["cells"]}


if __name__ == "__main__":
    from import_arendeth_d2 import PLUGIN, encode, add
    wind = AC / "assets/ArendethD2/DruidBaromancy/dev/icons_sheet.png"
    add(AC / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art/baromancy.png",wind.read_bytes())
    sheet = AC / "assets/ArendethD2/DruidHydromancy/dev/icons_sheet.png"
    add(AC / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art/hydromancy.png",sheet.read_bytes())
    # Soulash additions share weather mechanics but have no D2R SkillPageIcons entry.
    cinder_ids={uid for uid,row in json.loads((AC/"spells/d2_elements.json").read_bytes())["presets"].items()
                if row["pattern"].startswith("Cst")}
    for uid, doc in (elements() | rifts() | chains() | possess() | void_magic() | sanguimancy()).items():
        path = PLUGIN / "Templates" / (uid + ".json")
        if doc["tags"][1]=="DruidWeatherMagic" and uid not in cinder_ids:
            art = AC / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art"
            for style, suffix in (("emblem",""),("scene","_detail")):
                source = AC / "assets/ArendethD2/SkillPageIcons/dev/art" / style / (uid[9:]+".png")
                add(art / (uid+suffix+".png"), source.read_bytes())
        if not path.exists():
            add(path, encode(doc))
            continue
        old = json.loads(path.read_bytes())
        if any(old[k] != doc[k] for k in ("id","name","tags")):
            raise ValueError(path)
        if old != doc:
            path.write_bytes(encode(doc))
