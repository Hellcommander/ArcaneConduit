"""Stage the two original DruidBaromancy body models outside the regular hd tree."""
import source as src
import meshes

def build():
    root = src.ROOT / "Build/BaroGuardians"
    for module in (src, meshes):
        module.OUT = root
        module.STAGE = root / "Data"
        module.PNG = root / "png"
        module.TEX = module.STAGE / "Textures" / src.ART
    for folder in (src.PNG,src.TEX,root/"reports",src.STAGE/src.SEG,
                   src.STAGE/"Meshes"/src.ART,src.STAGE/"Materials"/src.ART):
        folder.mkdir(exist_ok=True,parents=True)
    mod = "DruidBaromancy"
    stems = set()
    for name in ("brm_airelemental","brm_stormelemental"):
        body = src.D/mod/"bodies/hd/character/enemy"/name
        stem = "d2_body_"+name
        meshes.model(stem,body/"torso_lod0.model","character",mod)
        src.material(stem,"character",[body/(name+"_"+s+".texture") for s in ("alb","nrm","orm")])
        stems.add(stem)
    src.compress(stems)

if __name__ == "__main__":
    build()
