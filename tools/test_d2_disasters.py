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
    fields = set()
    for uid, doc in docs.items():
        if uid == "arendeth_hailstorm":
            continue
        spec = recipes["d2:" + uid][2]
        assert spec["field"] == doc["name"].replace(" ", "")
        assert spec["tune"] == ["v", 100, 100] and spec["delivery"] == "touch"
        assert spec["when"] is None and spec["effects"]
        fields.add(spec["field"])
    assert len(fields) == 8
    assert options("thunderhead")["field"] == "Thunderhead"
    hail = options("hailstorm")
    assert hail["record"][8:] == [1, 0]
    assert hail["target"] == "Hailstorm" and hail["when"][0] == 1
    assert hail["fieldTune"] == ["v",100,100]
    assert hail["payload"] == [["Arc_MGEF_Contact",12,0],["Arc_MGEF_Slow",30,2]]
    assert hail["record"][0].endswith("drd_hail_a") and hail["record"][4].endswith("drd_hail_b")
    assert options("hailstorm")["effects"] != options("thunderhead")["effects"]
    print("9 packed presets, portable recipes and 18 art files verified")


if __name__ == "__main__":
    check()
