"""Check all Riftcaller delivery components in a staged Data directory."""
import json
from pathlib import Path
import sys
import spell_db
from d2_components import rifts, rift_presets


def check(data):
    plugins = data / "SFSE/Plugins"
    base = plugins / "ArcaneConduit"
    db = base / "SpellDB"
    packed, _ = spell_db.read_pack(db / "spells.acdb", workers=2)
    presets = packed["dynamicPresets"]
    assert presets == json.loads((db / "spells.db.json").read_bytes())["dynamicPresets"]
    imports = json.loads((plugins / "OSFUI/views/arendeth.arcane-conduit/grid/catalog.json").read_bytes())["imports"]
    group = {row["name"]:row["recipe"] for row in imports["D2R / WarlockRiftcaller"]}
    expected = {"Rift Bolt":"RiftSeed", "Event Horizon":"EventHorizon",
                "Spatial Compression":"SpatialCompression", "Reality Fracture":"TemporalFracture",
                "Dimensional Collapse":"RiftCollapse", "Rift Pair":"RiftPair"}
    assert group.keys() == expected.keys()
    for uid, doc in rifts().items():
        assert doc == json.loads((base / "Templates" / (uid + ".json")).read_bytes())
        cell, = doc["banks"][0]["cells"]
        assert cell["key"] == "craft:new" and cell["preset"] == "d2:" + uid
        recipe = presets[cell["preset"]]
        assert recipe == cell["recipe"] and recipe[1] == []
        opts = recipe[2]
        assert opts == group[doc["name"]]
        if doc["name"] == "Rift Pair":
            assert opts["shape"] == "RiftPair" and opts["when"] is None
        else:
            assert opts["field"] == expected[doc["name"]] and opts["tune"] == ["v",100,100]
        assert opts["when"] is None and opts["payload"] is None and opts["effects"]
        assert not ({"behavior","flight","record","fieldTune"} & opts.keys())
        if doc["name"] in ("Rift Pair", "Event Horizon"):
            assert opts["passives"] == ["Horizon"]
    for key, recipe in presets.items():
        if key.startswith("d2:"):
            doc = json.loads((base / "Templates" / (key[3:] + ".json")).read_bytes())
            assert doc["banks"][0]["cells"][0]["recipe"] == recipe
    print("Riftcaller grid, pack and templates match.", len(presets), "dynamic presets checked.")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
    if len(sys.argv) > 2:
        Path(sys.argv[2]).write_text(json.dumps(list(rift_presets().values())), encoding="utf8")
