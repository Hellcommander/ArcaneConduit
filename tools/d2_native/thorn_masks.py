"""Map original D2R quill mask alpha to Starfield emission. Preserve hull opacity."""
from pathlib import Path
import json,subprocess,struct
from PIL import Image

root=Path(__file__).resolve().parents[3]
source=root.parent/"Diablo II Resurrected/D2RMM Custom 2.0.2/mods/QuillRatDruid/dev/art"
out=root/"Build/HailPass/ThornInstall/Data"
art=Path("ArcaneConduit/ArendethD2")
tex=out/"Textures"/art
tex.mkdir(parents=True,exist_ok=True)
for body,mask,gradient in [
    ("bear_spike","venom_streak","venom"), ("bramble","spore_specks","spore"),
    ("quill_shard","splinter_streak","dust"), ("spikecoat_dart","tracer_streak","venom")]:
    stem="d2_fx_qr_"+body
    rel=Path("Materials")/art/(stem+".mat")
    doc=json.loads((root/"Data"/rel).read_bytes())
    asset="qr_"+mask
    subprocess.run([r"D:\decompilers\DirectXTex\texconv.exe","-nologo","-nogpu","-y","-dx10","-m","0",
                    "-f","BC4_UNORM","--swizzle","aaaa","-o",str(tex),str(source/(asset+".png"))],check=True)
    path=tex/(asset+".dds")
    assert struct.unpack_from("<I",path.read_bytes(),128)[0]==80
    grad=Image.open(source/("qr_"+gradient+"_gradient.png")).convert("RGBA")
    colors=[grad.getpixel((x,y)) for y in range(grad.height) for x in range(grad.width)]
    tint=[sum(c[i]*c[3] for c in colors)/sum(c[3] for c in colors) for i in range(3)]
    slots=[]
    for obj in doc["Objects"]:
        for c in obj.get("Components",[]):
            data=c["Data"]
            if "FirstLayerTint" in data:
                data["FirstLayerTint"]["Data"]["Value"]["Data"].update({k:f"{v/max(tint):.5f}" for k,v in zip("xyz",tint)})
            if c["Type"]=="BSMaterial::MRTextureFile" and c.get("Index") in [2,19]:
                slots.append(c["Index"])
                if c["Index"]==19:
                    data["FileName"]=str(Path("Data/Textures")/art/path.name)
                else: assert data["FileName"].endswith(stem+"_e.dds")
    assert sorted(slots)==[2,19]
    (out/rel).parent.mkdir(parents=True,exist_ok=True)
    (out/rel).write_text(json.dumps(doc,indent=2)+"\n",encoding="utf8")
    nif=(root/"Data/Meshes"/art/(stem+".nif")).read_bytes()
    flp=json.loads((root/"Data/SFSE/Plugins/MadScience/Segments"/(stem+".flp.json")).read_bytes())
    for part in flp["segments"]:assert part["node"].encode() in nif,(stem,part["node"])
    print(stem,len(flp["segments"]),"FLP nodes checked")
