"""Compile Druid component presets for SpellDB and the portable grid templates."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MOD = "DruidPoisonDisaster"


def disasters():
    source = ROOT / "spells"
    parts = json.loads((source / "d2_disasters.json").read_bytes())
    effects = json.loads((source / "catalog.json").read_bytes())["archetypes"]
    donors = json.loads((source / "components.json").read_bytes())
    if parts["version"] != 1:
        raise ValueError("Unsupported disaster components")
    result = {}
    for name, (school, material, payload, pattern, desc, *follow) in parts["presets"].items():
        uid = "arendeth_" + name.lower().replace(" ", "_")
        spec = dict(school=school, material=material, delivery="touch", effects=[],
                    mod=[1,0,0,100,100], when=None, payload=None, target="actor")
        spec.update(parts["patterns"][pattern])
        if len(follow) != int("fieldTune" in spec):
            raise ValueError(f"{name} needs one payload per delivery stage")
        for group, dest in zip([payload, *follow], ("effects", "payload")):
            spec[dest] = []
            for key, magnitude, area, seconds in parts["payloads"][group]:
                if area != 0:
                    raise ValueError("Set radius on the delivery component")
                spec[dest].append([effects[key]["edid"], magnitude, seconds])
        if "record" in spec:
            for index, table in [(0,"projectiles"), (4,"explosions"), (7,"projectiles")]:
                donor = spec["record"][index]
                if donor and donor not in donors[table]:
                    raise ValueError(donor)
        cell = dict(x=2, y=0, type=1, key="craft:new", preset="d2:" + uid, recipe=[name, [], spec])
        result[uid] = dict(schema="arcane-conduit-template", version=1, id=uid, name=name,
                           description=desc, author="Arendeth", tags=["Arendeth", MOD],
                           width=5, height=5, activeBank=0, banks=[dict(index=0, cells=[cell])])
    return result


def dynamic_presets():
    return {cell["preset"]: cell["recipe"] for doc in disasters().values()
            for cell in doc["banks"][0]["cells"]}


if __name__ == "__main__":
    from import_arendeth_d2 import PLUGIN, encode, add
    art = "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art"
    for uid, doc in disasters().items():
        path = PLUGIN / "Templates" / (uid + ".json")
        if path.exists():
            old = json.loads(path.read_bytes())
            if old != doc and (old["tags"] != doc["tags"] or old["id"] != uid or
                               old["banks"][0]["cells"][0].get("preset", "d2:" + uid) != "d2:" + uid):
                raise FileExistsError(path)
        for style, suffix in [("emblem",""), ("scene","_detail")]:
            png = ROOT / "assets/ArendethD2/SkillPageIcons/dev/art" / style / (uid[9:] + ".png")
            add(ROOT / art / (uid + suffix + ".png"), png.read_bytes())
        path.write_bytes(encode(doc))
