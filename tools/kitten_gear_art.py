"""Build gear maps and merge the optional shapes into the kitten before size baking.
Standalone for an already packed, native-scale body: python kitten_gear_art.py JOB BASE_MOD OUT_MOD
"""
from pathlib import Path
import json, re, shutil, struct, subprocess, sys, zlib
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT/'SFMAG/tools'),str(ROOT)]
from kitten_part_merge import BODY_DIR, merge
import ba2_pack, material_links, nif_collision
from texture_pipeline import texconv_exe

STEM = 'RoboKitten_Gear'
MAT = Path('Materials/Actors/RoboKitten')
TEX = Path('Textures/RoboKitten')/STEM
PATTERN = rb'[a-f0-9]{20}\\[a-f0-9]{20}'

def maps():
    # Sixteen padded 256px finishes. Use the same seam field for colour, relief and gloss.
    y,x = np.indices((1024,1024))
    tile = (y//256)*4+x//256
    x,y = x%256,y%256
    palette = np.array([[170,170,162],[38,51,65],[169,87,45],[57,172,190],
                        [25,33,39],[128,150,164],[239,63,54],[255,177,53],
                        [61,155,116],[46,44,49],[212,221,68],[198,210,224],
                        [100,240,152],[88,75,135],[132,88,60],[32,71,106]])
    grain = np.random.default_rng(183).normal(0,1,tile.shape)
    dist = np.minimum.reduce((x,y,255-x,255-y))
    seam = np.exp(-((dist-32)/2.2)**2)
    grip = (tile==4)*np.sin((x+y)*.34)*np.sin((x-y)*.34)
    brush = np.isin(tile,[2,5])*np.sin(y*2.7+.4*np.sin(x*.03))
    ticks = ((x>46)&(x<99)&(y>40)&(y<51)&((x+y)%15<9)&(tile==0))
    wear = np.exp(-((dist-27)/2)**2)*np.clip(grain+.5,0,2)
    patina = sum(np.sin(x/a+y/b)*np.cos(y/a-x/b) for a,b in ((23,17),(8,19),(6,5),(3,11)))
    dirt = np.clip((54-dist+patina*9)/25,0,1)
    scratch = ((x*3+y*7+tile*53)%173<3)&(patina>0.65)
    color = palette[tile]+(grain*8+brush*5+grip*10-49*seam+wear*25+patina*7-dirt*32+scratch*40)[...,None]
    color[ticks] = [55,85,98]
    rough = np.array([98,141,75,46,207,81,105,68,110,127,89,61,55,93,113,97])[tile]+grain*6+dirt*23+seam*43+brush*9
    dy,dx = np.gradient(.03*grain+.33*grip+.04*brush-.78*seam)
    normal = np.stack((128-dx*124,128+dy*124,255+dx*0),axis=-1)
    return [('color',color,'BC7_UNORM_SRGB',99),('normal',normal,'BC5_SNORM',84),('rough',rough,'BC4_UNORM',80)]

def surfaces(job, stage):
    src = job/'gear/maps'
    src.mkdir(parents=True,exist_ok=True)
    dest=stage/TEX
    dest.mkdir(parents=True,exist_ok=True)
    for name,arr,fmt,dxgi in maps():
        png=src/f'{STEM}_{name}.png'
        if not png.exists():   # painted source overrides survive an export
            Image.fromarray(arr.clip(0,255).astype('uint8')).save(png)
        cmd=[str(texconv_exe()),'-y','-nologo','-dx10','-m','0','-f',fmt,'-o',str(dest)]
        if name=='normal':
            cmd+=['-x2bias']
        subprocess.run(cmd+[str(png)],check=True)
        dds=(dest/png.with_suffix('.dds').name).read_bytes()
        assert struct.unpack_from('<I',dds,128)[0]==dxgi and struct.unpack_from('<I',dds,28)[0]>1
    rel=MAT/(STEM+'.mat')
    doc=json.loads((stage/MAT/'RoboKitten_Body.mat').read_text(encoding='utf-8-sig'))
    data=json.dumps(doc).replace('RoboKitten_Body',STEM)
    for i,o in enumerate(doc['Objects']):
        key=o.get('ID','')
        if key.startswith('res:'):
            crc=zlib.crc32(str(rel).lower().encode()+bytes([i]))
            data=data.replace(key,f'res:{crc:08X}:'+key.split(':',2)[2])
    doc=json.loads(data)
    doc['Filename']='MATERIALS'+str(rel)[9:]
    for obj in doc['Objects']:
        obj['Components']=[c for c in obj['Components'] if not
            (c['Type']=='BSMaterial::MRTextureFile' and c['Index']==7)]
        for c in obj['Components']:
            if c['Type']=='BSMaterial::EmissiveSettingsComponent':
                c['Data']['Enabled']='false'
            if c['Type']=='BSMaterial::MRTextureFile':
                assert (stage/Path(c['Data']['FileName']).relative_to('Data')).is_file(),c
    (stage/rel).write_text(json.dumps(doc,indent='\t'),encoding='utf8')

def read_part(job):
    path=job/'gear'/BODY_DIR/(STEM+'.nif')
    blob=path.read_bytes()
    geo={}
    for ref in re.findall(PATTERN,blob):
        key='geometries/'+ref.decode().replace(chr(92),'/')+'.mesh'
        data=(path.parent/key).read_bytes()
        count=struct.unpack_from('<I',data,4)[0]
        at=8+count*2
        scale,w,n=struct.unpack_from('<fII',data,at)
        assert count and count%3==0 and max(np.frombuffer(data,'<u2',count,8))<n and w
        at+=12+n*6
        for _ in range(5):
            at+=4+4*struct.unpack_from('<I',data,at)[0]
        weights=np.frombuffer(data,'<u2',2*w*n,at+4).reshape(n,w,2)
        assert np.all(weights[:,:,1].sum(1)==65535)
        # Match the body's four influence slots, including rigid pieces.
        if w<4:
            wide=np.zeros((n,4,2),dtype='<u2')
            wide[:,:w]=weights
            head=8+count*2+4
            data=(data[:head]+struct.pack('<I',4)+data[head+4:at]+struct.pack('<I',4*n)
                  +wide.tobytes()+data[at+4+4*n*w:])
        geo[key]=data
    assert len(geo)==98
    return blob,geo

def combine(body,part):
    merged,names=merge(body,part)
    assert set(names)=={f'RKG_{i:02}' for i in range(98)}
    nif=nif_collision.NifFile(merged)
    for kind,b in nif.blocks:
        if kind=='BSGeometry' and nif.strings[struct.unpack_from('<I',b)[0]] in names:
            assert b[20]&1
    ids={struct.unpack_from('<I',b,4)[0] for t,b in nif.blocks if t=='NiIntegerExtraData'}
    assert ids=={material_links.material_id(s) for s in material_links.Nif(merged).materials()}
    return merged

def stage_gear(job,stage):
    part,geo=read_part(job)
    surfaces(job,stage)
    for key,data in geo.items():
        path=stage/key
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_bytes(data)
    bodies=list((stage/BODY_DIR).glob('RoboKitten_Body*.nif'))
    assert bodies
    for body in bodies:
        body.write_bytes(combine(body.read_bytes(),part))
    print('Gear added to',len(bodies),'body models')

def packed(job,base,out):
    part,geo=read_part(job)
    shutil.copytree(base,out,dirs_exist_ok=True)
    surfaces(job,out)
    archive=next(out.glob('*Main.ba2'))
    entries=dict(ba2_pack.read(archive))
    changed=[]
    for key,data in list(entries.items()):
        rel=key.lower().replace(chr(92),'/')
        if rel.startswith(BODY_DIR+'robokitten_body') and rel.endswith('.nif'):
            entries[key]=combine(data,part)
            if (out/rel).is_file():
                (out/rel).write_bytes(entries[key])
            changed.append(rel)
    assert changed
    entries.update(geo)
    ba2_pack.write(list(entries.items()),archive)
    assert not ba2_pack.check(archive) and dict(ba2_pack.read(archive))==entries
    tex=next(out.glob('*Textures.ba2'))
    tex.unlink()
    subprocess.run([str(ROOT/'Tools/Archive2/Archive2.exe'),str(out/'Textures'),f'-c={tex}',f'-r={out}','-f=DDS'],check=True)
    assert tex.is_file()
    print('Verified',len(geo),'gear meshes in',changed)

if __name__=='__main__':
    packed(*(Path(s).resolve() for s in sys.argv[1:]))

