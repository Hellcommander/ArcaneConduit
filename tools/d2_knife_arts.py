"""Compile AssassinKnifeArts components into SpellDB and portable Spell Grid templates."""
from d2_components import compile_templates
from pathlib import Path
import json

AC = Path(__file__).resolve().parents[1]
MOD = "AssassinKnifeArts"


def knife_templates(parts=None):
    source = AC / "spells"
    if parts is None:
        parts = json.loads((source / "d2_knife_arts.json").read_bytes())
    return compile_templates(parts, MOD)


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
