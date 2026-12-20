"""Exercise packed components, portable fallbacks, remixing and validation."""
import json
from copy import deepcopy
from pathlib import Path
import sys

import spell_db
from d2_components import AC, elements, dynamic_presets


def check(folder):
    db, _ = spell_db.read_pack(folder / "spells.acdb", workers=2)
    recipes = db["dynamicPresets"]
    assert recipes == json.loads((folder / "spells.db.json").read_bytes())["dynamicPresets"]
    assert len(elements()) == 9
    for uid, doc in elements().items():
        cell = doc["banks"][0]["cells"][0]
        assert cell["key"] == "craft:new" and cell["recipe"][1] == []
        assert recipes["d2:" + uid] == cell["recipe"]
        assert doc == json.loads((spell_db.PLUGIN_DIR / "Templates" / (uid + ".json")).read_bytes())
    parts = json.loads((AC / "spells/d2_elements.json").read_bytes())
    for uid, field in [('crystal_shards','CrystalShards'),('jagged_earth','JaggedEarth'),
                       ('diamond_dust','DiamondDust'),('lightning_rod','LightningRod'),
                       ('sheet_lightning','SheetLightning')]:
        opts = recipes['d2:arendeth_'+uid][2]
        assert opts['field']==field and opts['tune']==['v',100,100]
    ice = recipes['d2:arendeth_black_ice'][2]
    assert ice['target']=='BlackIce' and ice['payload']==ice['effects'][0]
    assert ice['when'][0]==1 and ice['record'][5]==0 and ice['fieldTune']==['v',100,100]
    remix = deepcopy(parts)
    remix["presets"]["arendeth_gale_burst"].update(payload="chill", school="Cryonics")
    recipe = elements(remix)["arendeth_gale_burst"]["banks"][0]["cells"][0]["recipe"]
    assert recipe[2]["effects"] == recipes["d2:arendeth_black_ice"][2]["effects"]
    assert recipe[2]["shape"] == "Pulse" and recipe[2]["school"] == "Cryonics"
    assert recipes["d2:arendeth_gale_burst"][2]["school"] == "Atmospherics"
    for key, value in [("record", ["invalid"] * 10), ("school", "Cryonics"), ("effects", [])]:
        bad = deepcopy(parts)
        bad["patterns"]["flask"][key] = value
        try:
            elements(bad)
        except ValueError:
            continue
        raise AssertionError(key)
    print(len(recipes), "packed presets, nine portable templates, remix and rejection checks passed")
    return [recipes[k] for k in dynamic_presets()] + [recipe]


if __name__ == "__main__":
    rows = check(Path(sys.argv[1]))
    if len(sys.argv) == 3:
        Path(sys.argv[2]).write_text(json.dumps(rows), encoding="utf8")
