"""Verify the packed and portable versions of the Druid spells agree."""
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import spell_db
from d2_disasters import ROOT, disasters


def check():
    db = spell_db.build_db(spell_db.legacy_ini_path())
    with TemporaryDirectory() as tmp:
        path = Path(tmp) / "spells.acdb"
        spell_db.write_pack(db, path)
        packed, _ = spell_db.read_pack(path, workers=2)
    recipes = packed["dynamicPresets"]
    docs = disasters()
    assert len(docs) == 9
    assert {"arendeth_hailstorm", "arendeth_flash_flood", "arendeth_wildfire"} <= docs.keys()
    art = ROOT / "UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art"
    for uid, doc in docs.items():
        template = spell_db.PLUGIN_DIR / "Templates" / (uid + ".json")
        assert json.loads(template.read_bytes()) == doc
        cell = doc["banks"][0]["cells"][0]
        assert cell["key"] == "craft:new" and cell["preset"] == "d2:" + uid
        assert recipes[cell["preset"]] == cell["recipe"]
        for style, suffix in [("emblem", ""), ("scene", "_detail")]:
            png = ROOT / "assets/ArendethD2/SkillPageIcons/dev/art" / style / (uid[9:] + ".png")
            assert (art / (uid + suffix + ".png")).read_bytes() == png.read_bytes()
    def options(name):
        return recipes["d2:arendeth_" + name][2]
    assert options("deluge")["effects"] == options("flash_flood")["effects"]
    assert options("deluge")["shape"] != options("flash_flood")["shape"]
    assert options("hailstorm")["field"] == options("thunderhead")["field"] == "Storm"
    assert options("hailstorm")["effects"] != options("thunderhead")["effects"]
    print("9 packed presets, portable recipes and 18 art files verified")


if __name__ == "__main__":
    check()
