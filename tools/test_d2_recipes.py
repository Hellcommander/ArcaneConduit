"""Run from ArcaneConduit with the local D2RMM mods folder as argument."""
import json
from pathlib import Path
import re
import sys
from d2_references import CONTENT, REFERENCE, allowed
from d2_disasters import disasters
from d2_knife_arts import AC, knife_templates
from import_arendeth_d2 import templates, PLUGIN

def check(mods):
    checklist = (AC/"docs/TODO_D2R_Conversions.md").read_text("utf8")
    rows = re.findall(r"\*\*(\w+)\*\* \(([^)]*)\)", checklist)
    assert len(rows) == 41 and {k for k,v in rows} == CONTENT | REFERENCE
    for mod, version in rows:
        meta = json.loads((mods/mod/"mod.json").read_bytes())
        assert meta["author"] == "Arendeth" and meta["version"] == version, mod
    for mod, good, bad in [
        ("DruidGiantRaven","rv_raven_ai","rv_giant_raven"),
        ("DruidWildBoar","wb_wild_boar","pig"),
        ("QuillRatDruid","qr_thornbear","qr_quill_bear")]:
        assert allowed(mod,"character",good) and not allowed(mod,"character",bad)
    assert not allowed("DualThrow","vfx","dummy")
    assert not allowed("SaveFormatExtended","character","dummy")
    docs = templates(CONTENT|REFERENCE,[PLUGIN])
    assert {docs[uid]["name"] for uid in disasters()} == {
        "Flash Flood", "Wildfire", "Hailstorm", "Deluge", "Earthquake", "Tremor",
        "Rockfall", "Thunderhead", "Landslide"}
    assert all(docs[uid]["tags"] == ["Arendeth", "DruidPoisonDisaster"] for uid in disasters())
    assert len(knife_templates()) == 9
    rain = docs["arendeth_steel_rain"]["banks"][0]["cells"][0]["recipe"][2]
    assert rain["target"] == "SteelRain" and rain["when"][0] == 1
    assert rain["record"][0].endswith("_akn_rain_knife")
    wake = docs["arendeth_razor_wake"]["banks"][0]["cells"][0]["recipe"][2]
    assert wake["behavior"] == ["Saw","Pierce","Caltrops"]
    assert wake["when"] is None and wake["payload"] is None and "fieldTune" not in wake
    for uid,doc in docs.items():
        assert json.loads((PLUGIN/"Templates"/(uid+".json")).read_bytes()) == doc,uid
    art = AC/"UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates/art"
    for uid in knife_templates():
        for style,suffix in (("emblem",""),("scene","_detail")):
            assert (art/(uid+suffix+".png")).read_bytes() == (
                mods/"SkillPageIcons/dev/art"/style/(uid[9:]+".png")).read_bytes()
    print("41 source versions, body restrictions,",len(docs),"templates, 18 art files verified")

if __name__ == "__main__":
    check(Path(sys.argv[1]))
