"""Convert local Arendeth D2RMM art to Starfield. Stage only, no changes to game files."""
from pathlib import Path
import hashlib,json,sys,re,struct,subprocess,zlib,os,traceback
import numpy as np
AC=Path(__file__).resolve().parents[2]
ROOT=AC.parent
sys.path.insert(0,str(ROOT))
import sfpaths
sys.path.insert(0,str(AC/"tools"))
from d2_references import allowed, CONTENT, BODIES, BODY_PREFIXES, RETIRED
SHARED=Path(sfpaths.location("aamt_shared"))
sys.path.insert(0,str(SHARED.parent/"DiabloII"))
import GrannyPreview as gp, GrannyMesh, HdTexture, MeshImport
from PIL import Image,ImageOps
D=ROOT.parent/"Diablo II Resurrected/D2RMM Custom 2.0.2/mods"
SOURCE=AC/"assets/ArendethD2"
OUT=ROOT/"Build/ArendethD2Native"
STAGE=OUT/"Data"
PNG=OUT/"png"
ART=Path("ArcaneConduit/ArendethD2")
TEX=STAGE/"Textures"/ART
SEG=Path("SFSE/Plugins/MadScience/Segments")
for folder in [PNG,TEX,STAGE/"Materials"/ART,STAGE/"Meshes"/ART,STAGE/SEG,OUT/"reports"]:folder.mkdir(exist_ok=True,parents=True)
def dump(path,doc):
    path.write_text(json.dumps(doc,indent=2,ensure_ascii=False)+"\n",encoding="utf8")
def assets():
    jobs={}
    for mod in sorted(CONTENT):
        if json.loads((D/mod/"mod.json").read_bytes()).get("author")!="Arendeth":raise ValueError(mod)
        for p in sorted((D/mod/"hd").rglob("*lod0.model")):
            kind=p.relative_to(D/mod/"hd").parts[0]
            name=p.parent.name if kind=="character" else p.stem.removesuffix("_lod0")
            if not allowed(mod,kind,name): continue
            stem="d2_"+{"vfx":"fx_","character":"body_","items":"item_"}[kind]+name.lower()
            assert stem not in jobs and re.fullmatch("[a-z0-9_]+",stem),stem
            jobs[stem]=(p,kind,mod)
    return jobs

def maps(p,mod):
    paths=[D/mod/s.decode()[5:] for s in re.findall(rb"(?i)data[\\/][a-z0-9_/\\. -]+\.texture",p.read_bytes())]
    def find(k):
        return next((x for x in paths if x.stem.lower().endswith("_"+k) and x.is_file()),None)
    alb=find("alb")
    if any(not f.resolve().is_relative_to((D/mod/"hd").resolve()) for f in paths):
        raise ValueError(f"Texture outside HD tree: {p}")
    if alb:
        return alb,find("nrm"),find("orm")
    # The original particle-only shapes rely on externally assigned VFX textures.
    stem=p.stem
    def hd_map(name):
        matches = list((D/mod/"hd").rglob(name+".texture"))
        if len(matches) != 1:
            raise ValueError(f"{mod}: expected one HD map for {name}, found {len(matches)}")
        return matches[0], None, None
    if mod=="QuillRatDruid":
        return hd_map("qr_bramble_skin" if "bramble" in stem else "qr_quill_skin")
    overrides={"akn_cone_star":"akn_star_mask","akn_rain_wake":"akn_rain_code","akn_wake_heavy":"akn_brushed",
        "akn_wake_petal":"akn_feather","akn_wake_rifled":"akn_ring_streak","brm_cell_back":"brm_billow",
        "brm_cell_base":"brm_calmband","brm_cell_front":"brm_galeband","brm_swoosh":"brm_shearwake",
        "brm_vortex_back":"brm_galering","brm_vortex_front":"brm_ring","wb_bowwave":"wb_mudsheet",
        "wb_dustcolumn":"wb_dustpuff","wb_mistcolumn":"wb_mist","wb_mudpool_disc":"wb_mudpool",
        "wb_phantom_boar":"wb_ghost_boar_alb","wb_spurshroud":"wb_bristles","wb_stonetusks_tips":"wb_stone"}
    return hd_map(overrides[stem.removesuffix("_lod0")])

def decode(p):
    if p.suffix==".png":return Image.open(p).convert("RGBA")
    return HdTexture.to_image(p.read_bytes()).convert("RGBA")

def material(stem,kind,paths):
    a,n,r=paths
    img=decode(a)
    rgb=img.convert("RGB")
    if n:
        normal=decode(n)
        # D2R packs tangent X in alpha and positive-up Y in green.
        nx=normal.getchannel("A")
        ny=ImageOps.invert(normal.getchannel("G"))
    else:
        normal=MeshImport.normal_from_albedo(rgb,0.8)
        nx=normal.getchannel("R")
        ny=ImageOps.invert(normal.getchannel("G"))
    rough=decode(r).getchannel("G") if r else rgb.convert("L").point(lambda x:192-x//3)
    layers={"c":rgb,"n":Image.merge("RGB",(nx,ny,Image.new("L",nx.size,255))),"r":rough}
    energy=kind=="vfx"
    if energy:
        alpha=img.getchannel('A')
        if alpha.getextrema()[1]==0:alpha=Image.new('L',img.size,255)
        layers["e"]=alpha.point(lambda v: int(v*.94))
    for k,v in layers.items():
        if min(v.size)<4 or any(x&(x-1) for x in v.size):
            v=v.resize(tuple(max(4,2**round(np.log2(x))) for x in v.size))
        layers[k]=v
        v.save(PNG/(stem+"_"+k+".png"),compress_level=1)
    src=AC/"assets/SpellVisuals/energy.template" if energy else ROOT/"Data/Materials/ArcaneConduit/conduit_v3_solid.mat"
    template=src.read_text(encoding='utf8')
    for i,obj in enumerate(json.loads(template)['Objects']):
        old=obj.get('ID')
        if old:
            key=hashlib.sha256((stem+str(i)).encode()).hexdigest().upper()
            template=template.replace(old,'res:'+':'.join(key[j:j+8] for j in range(0,24,8)))
    for suffix,key in zip(["color","normal","rough","opacity_energy"],"cnre"):
        template=template.replace("conduit_v3_"+suffix+".dds","ArendethD2\\\\"+stem+"_"+key+".dds")
    doc=json.loads(template.replace('conduit_v3',stem))
    filename=Path("Materials")/ART/(stem+".mat")
    doc["Filename"]=str(filename)
    tint=np.array(rgb.resize((1,1)),float).reshape(3)
    tint=np.maximum(.08,tint/max(tint.max(),1))
    for obj in doc["Objects"]:
        for comp in obj.get("Components",[]):
            fields=comp["Data"]
            if "FirstLayerTint" in fields:fields["FirstLayerTint"]["Data"]["Value"]["Data"].update({k:f"{v:.5f}" for k,v in zip("xyz",tint)})
            if "MaterialOverallAlpha" in fields:fields["MaterialOverallAlpha"]="1.0"
    dump(STAGE/filename,doc)
    return {k:list(v.size) for k,v in layers.items()}

def textures(jobs):
    report={}
    for i,(stem,(p,kind,mod)) in enumerate(jobs.items()):
        try:
            paths=maps(p,mod)
            sizes=material(stem,kind,paths)
            report[stem]=dict(sources=[str(f.relative_to(D) if f and f.is_relative_to(D) else f.relative_to(SOURCE)) if f else None for f in paths],sizes=sizes)
        except Exception:
            print(stem,flush=True);traceback.print_exc()
        if i%50==0: print("maps",i,flush=True)
    dump(OUT/"textures.json",report)
    assert len(report)==len(jobs)
def compress(stems=None):
    exe=Path(r"D:\decompilers\DirectXTex\texconv.exe")
    for key,fmt in zip("nrec",["BC5_UNORM","BC4_UNORM","BC4_UNORM","BC7_UNORM_SRGB"]):
        files=[]
        for p in sorted(PNG.glob("*_"+key+".png")):
            dst=TEX/(p.stem+".dds")
            if stems is not None:
                if p.stem[:-2] in stems:
                    files.append(p)
            elif not dst.exists() or p.stat().st_mtime_ns > dst.stat().st_mtime_ns:
                files.append(p)
        for i in range(0,len(files),64):
            print(key,i,len(files),flush=True)
            run=subprocess.run([str(exe),"-nologo","-nogpu","-y","-dx10","-m","0","-f",fmt,*(["-srgb","-bc","q"] if key=="c" else []),"-o",str(TEX),*[p.name for p in files[i:i+64]]],cwd=PNG,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            if run.returncode:raise RuntimeError(run.stdout[-850:])
if __name__=="__main__":
    if "textures" in sys.argv:textures(assets())
    if "dds" in sys.argv:compress()
