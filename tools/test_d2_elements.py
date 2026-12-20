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
    assert len(elements()) == 96
    thorn = [doc for doc in elements().values() if doc["tags"][1]=="QuillRatDruid"]
    assert len(thorn)==22
    for doc in thorn:
        assert recipes["d2:"+doc["id"]][2]["field"]=="Thorn"+doc["name"].replace(" ","")
    wind = [doc for doc in elements().values() if doc["tags"][1]=="DruidBaromancy"]
    assert len(wind)==29
    for doc in wind:
        spec=recipes["d2:"+doc["id"]][2]
        assert spec["field"]=="Baro"+doc["name"].replace(" ","")
        assert spec["effects"][0][0]==("Arc_MGEF_Arc" if doc["name"]=="Summon Storm Elemental" else "Arc_MGEF_Contact")
    for uid, doc in elements().items():
        cell = doc["banks"][0]["cells"][0]
        assert cell["key"] == "craft:new" and cell["recipe"][1] == []
        assert recipes["d2:" + uid] == cell["recipe"]
        assert doc == json.loads((spell_db.PLUGIN_DIR / "Templates" / (uid + ".json")).read_bytes())
    parts = json.loads((AC / "spells/d2_elements.json").read_bytes())
    for uid, field in [('crystal_shards','CrystalShards'),('jagged_earth','JaggedEarth'),
                       ('diamond_dust','DiamondDust'),('lightning_rod','LightningRod'),
                       ('sheet_lightning','SheetLightning'),('rainfront','Rainfront'),
                       ('freezing_fog','FreezingFog'),('high_sun','HighSun'),
                       ('solar_flare','SolarFlare'),('flash_freeze','WeatherFlashFreeze'),
                       ('storm_cell','StormCell'),('sun_dog','SunDog'),('heatstroke','Heatstroke'),
                       ('whiteout','Whiteout'),('breaking_weather','BreakingWeather'),
                       ('weatherwise','Weatherwise'),('eye_of_the_tempest','EyeOfTheTempest'),
                       ('rain_shadow','RainShadow'),('heart_of_the_tempest','HeartOfTheTempest')]:
        opts = recipes['d2:arendeth_'+uid][2]
        assert opts['field']==field and opts['tune']==['v',100,100]
    water = [doc for doc in elements().values() if doc["tags"][1]=="DruidHydromancy"]
    assert len(water)==22
    for doc in water:
        opts=recipes["d2:"+doc["id"]][2]
        assert all(e[0] in {"Arc_MGEF_Contact","Arc_MGEF_Slow","Arc_MGEF_Dazzle"} for e in opts["effects"])
        assert opts["field"]=="Hydro"+doc["name"].replace(" ","") and opts["effects"]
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
    print(len(recipes), "packed presets,",len(elements()),"portable templates, remix and rejection checks passed")
    return [recipes[k] for k in dynamic_presets()] + [recipe]


if __name__ == "__main__":
    rows = check(Path(sys.argv[1]))
    if len(sys.argv) == 3:
        Path(sys.argv[2]).write_text(json.dumps(rows), encoding="utf8")
