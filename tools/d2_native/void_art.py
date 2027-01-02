"""Convert local WarlockVoidMagic HD assets with AAMT Granny and the native mesh converter."""
import source as src
import meshes
import build_spellart
import hashlib

def build():
    out = src.ROOT / "Build/ChainPlus"
    stage = out / "Data"
    src.OUT = meshes.OUT = out
    src.STAGE = meshes.STAGE = stage
    src.PNG = out / "png"
    src.TEX = stage / "Textures" / src.ART
    for folder in (src.PNG, src.TEX, stage/"Materials"/src.ART, stage/"Meshes"/src.ART,
                   stage/src.SEG, out/"reports"):
        folder.mkdir(exist_ok=True, parents=True)
    mod = "WarlockVoidMagic"
    jobs = {}
    for key in ("collapse","unmake"):
        name = "vdm_" + key
        stem = "d2_fx_" + name
        model = src.D / mod / "hd/vfx/meshes/vdm" / (name+"_lod0.model")
        meshes.model(stem,model,"vfx",mod)
        jobs[stem] = (model,"vfx",mod)
    src.textures(jobs)
    src.compress(set(jobs))
    for stem in jobs:
        for suffix in "nrec":
            assert (src.TEX/(stem+"_"+suffix+".dds")).read_bytes()[:4]==b"DDS "
    live = src.ROOT/"Data"/build_spellart.plugin
    (out/"parent.sha256").write_text(hashlib.sha256(live.read_bytes()).hexdigest())
    build_spellart.build(stage/build_spellart.plugin, stage/"Meshes", void=True)

if __name__ == "__main__":
    build()
