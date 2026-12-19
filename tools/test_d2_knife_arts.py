"""Check the compiled Knife Arts component set and its portable fallbacks."""
import json
from pathlib import Path
import sys
from copy import deepcopy
import spell_db
from d2_knife_arts import AC, knife_templates, dynamic_presets


def check(folder):
    packed, _ = spell_db.read_pack(folder / "spells.acdb", workers=2)
    readable = json.loads((folder / "spells.db.json").read_bytes())
    recipes = packed["dynamicPresets"]
    assert recipes == readable["dynamicPresets"]
    assert len(dynamic_presets()) == 9
    for uid, doc in knife_templates().items():
        cell = doc["banks"][0]["cells"][0]
        assert cell["key"] == "craft:new" and cell["preset"] == "d2:" + uid
        assert recipes[cell["preset"]] == cell["recipe"]
        template = spell_db.PLUGIN_DIR / "Templates" / (uid + ".json")
        assert json.loads(template.read_bytes()) == doc
    parts = json.loads((AC / "spells/d2_knife_arts.json").read_bytes())
    edited = deepcopy(parts)
    item = edited["presets"]["arendeth_skewer"]
    item.update(school="Cryonics", payload="stagger")
    remix = knife_templates(edited)["arendeth_skewer"]["banks"][0]["cells"][0]["recipe"]
    assert remix[2]["school"] == "Cryonics"
    assert remix[2]["effects"] == recipes["d2:arendeth_staggering_throw"][2]["effects"]
    assert remix[2]["behavior"] == ["Flight","Pierce"]
    assert recipes["d2:arendeth_skewer"][2]["school"] == "Kinetics"
    for index in (0,4,7):
        bad = deepcopy(parts)
        bad["patterns"]["splinter_blade"]["record"][index] = "missing_knife"
        try:
            knife_templates(bad)
        except ValueError as exc:
            assert "missing_knife" in str(exc)
        else:
            raise AssertionError(f"Accepted invalid donor in record slot {index}")
    print("Nine packed recipes match the readable DB and portable templates. Remix and donor rejection passed.")
    return [recipes[k] for k in dynamic_presets()] + [remix]


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else spell_db.OUT_DIR)
