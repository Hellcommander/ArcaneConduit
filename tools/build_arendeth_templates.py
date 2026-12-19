"""Build an MO2 overlay from original template art. Keep source PNGs byte-for-byte."""
from pathlib import Path
import json
import re
from zipfile import ZipFile, ZIP_DEFLATED

ac = Path(__file__).resolve().parents[1]
folder = ac/"UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/templates"
art = folder/"art"
art.mkdir(exist_ok=True)
pool = ac/"assets/ArendethD2"
files = [folder/"main.js"]
for p in sorted((ac/"MadScience/plugins/ArcaneConduit/Templates").glob("arendeth_*.json")):
    row = json.loads(p.read_bytes())
    if row["id"] != p.stem or not re.fullmatch("arendeth_[a-z0-9_]+",p.stem):
        raise ValueError(p)
    name = p.stem.removeprefix("arendeth_")+".png"
    local = pool/row["tags"][1]/"dev"
    icon = next((local/k/name for k in ["icons","icon_art"] if (local/k/name).exists()),None)
    for suffix,style in [("","emblem"),("_detail","scene")]:
        original = icon or pool/"SkillPageIcons/dev/art"/style/name
        data = original.read_bytes()
        if not data.startswith(b"\x89PNG\r\n\x1a\n"):
            raise ValueError(original)
        dest = art/(p.stem+suffix+".png")
        dest.write_bytes(data)
        files.append(dest)

output = ac.parent/"Build/ArendethD2-Template-Art.zip"
with ZipFile(output,"w",ZIP_DEFLATED) as package:
    for p in files:
        package.write(p,p.relative_to(ac/"UI").as_posix())
with ZipFile(output) as package:
    assert package.testzip() is None
    assert len(package.namelist()) == len(files)
print(output,len(files),"files")
