"""Author distinct resource IDs and DDS maps for the ship's own membrane."""
from pathlib import Path
import sys,subprocess,json,zlib,tempfile
from PIL import Image
root=next(p for p in Path(__file__).resolve().parents if (p/'sfpaths.py').is_file())
sys.path.insert(0,str(root))
import sfpaths
stage=sfpaths.STAGE
art=root/'ArcaneConduit/art/living_ships/scSpaceShark'
tex=stage/'Textures/ArcaneConduit/LivingShips'
tex.mkdir(parents=True,exist_ok=True)
mat=stage/'Materials/ArcaneConduit/LivingShips/SharkFilm.mat'
mat.parent.mkdir(parents=True,exist_ok=True)
template=stage/'Materials/ArcaneConduit/conduit_v3_glass.mat'
if not template.exists(): template=sfpaths.DATA/template.relative_to(stage)
doc=json.loads(template.read_text(encoding='utf-8-sig'))
mapping={}
for i,obj in enumerate(doc['Objects']):
    key=obj.get('ID','')
    if key.startswith('res:'):
        mapping[key]='res:%08X:'%zlib.crc32(b'living_shark_film'+bytes([i]))+':'.join(key.split(':')[2:])
def convert(x):
    if isinstance(x,dict):
        return {k:('0.450000' if k=='MaterialOverallAlpha' else convert(v)) for k,v in x.items()}
    if isinstance(x,list):return [convert(v) for v in x]
    if isinstance(x,str):
        if x in mapping:return mapping[x]
        if x.endswith('.dds'):
            return x.replace('conduit_v3_', 'LivingShips\\SharkFilm_').replace('opacity_glass','opacity')
        return x.replace('conduit_v3','SharkFilm')
    return x
doc=convert(doc)
doc['Filename']=str(mat.relative_to(stage))
with tempfile.TemporaryDirectory() as folder:
    for name,fmt in [('color','BC7_UNORM_SRGB'),('normal','BC5_UNORM'),('rough','BC4_UNORM'),('opacity','BC4_UNORM')]:
        p=Path(folder)/('SharkFilm_'+name+'.png')
        if name=='normal': im=Image.new('RGB',(512,512),(128,128,255))
        else:
            im=Image.open(art/('scSpaceShark_KittenPod_'+name+'.png')).convert('RGB')
            if name=='opacity': im=im.point(lambda v:min(255,2.15*v))
        im.save(p)
        subprocess.run([str(sfpaths.location('texconv')),'-y','-f',fmt,'-o',str(tex),str(p)],check=True)
        assert (tex/p.with_suffix('.dds').name).exists()
mat.write_text(json.dumps(doc,indent=2))
print(mat)

cord=(stage/'Materials/ArcaneConduit/hull_scSpaceShark.mat').read_text(encoding='utf-8-sig')
for i,obj in enumerate(json.loads(cord)['Objects']):
    k=obj.get('ID','')
    if k.startswith('res:'):
        cord=cord.replace(k,'res:%08X:'%zlib.crc32(b'kitten_cord'+bytes([i]))+':'.join(k.split(':')[2:]))
cord=cord.replace('hull_scSpaceShark_color.dds',r'LivingShips\\KittenTether_color.dds')
doc=json.loads(cord)
doc['Filename']=r'Materials\ArcaneConduit\LivingShips\KittenCord.mat'
subprocess.run([str(sfpaths.location('texconv')),'-y','-f','BC7_UNORM_SRGB','-o',str(tex),str(art/'KittenTether_color.png')],check=True)
(mat.parent/'KittenCord.mat').write_text(json.dumps(doc,indent=2))
