"""Check live or staged Ballistics presets and emit inputs for SpellCraftDecodeTest."""
import json
import sys
from pathlib import Path
from d2_components import AC, elements
from spell_db import read_pack

def check(plugin):
    presets=read_pack(plugin/"SpellDB/spells.acdb",workers=2)[0]["dynamicPresets"]
    donors=json.loads((plugin/"SpellDB/components.json").read_bytes())["projectiles"]
    rows=[]
    for uid,doc in elements().items():
        if not uid.startswith("arendeth_ab_"):
            continue
        direct=doc["banks"][0]["cells"][0]["recipe"]
        assert presets["d2:"+uid]==direct
        assert json.loads((plugin/"Templates"/(uid+".json")).read_bytes())==doc
        shot=json.loads((plugin/"Templates"/(uid.replace("arendeth_","projectile_")+".json")).read_bytes())
        carrier=shot["banks"][0]["cells"][0]["recipe"]
        opts=carrier[2]
        assert opts["target"]==direct[2]["field"] and opts["record"][0] in donors
        fx=opts["payload"]
        split=[fx] if isinstance(fx[0],str) else fx
        hit=opts["effects"][0]
        assert hit==split[0]
        assert [[hit[0],hit[1]*2,hit[2]],*split[1:]]==direct[2]["effects"]
        rows.extend((direct,carrier))
    assert len(rows)==56
    return rows

if __name__=="__main__":
    rows=check(Path(sys.argv[1]))
    Path(sys.argv[2]).write_text(json.dumps(rows),encoding="utf8")
    print("Checked 56 Ballistics recipes")
