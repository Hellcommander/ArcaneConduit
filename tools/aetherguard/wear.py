"""Build the isolated Aetherguard small master and verify native geometry against the rig."""
import json, shutil, struct, subprocess, zlib
from pathlib import Path
import numpy as np
from scipy.spatial import cKDTree
from PIL import Image
from rig import DATA, WORK, GAME, SOURCE, matrices
from armor import PALETTE
from layers import nc,ah
import sf_mesh_weights as weights
import build_aetherguard as kit
import sfform as forms
from sfplugin import iter_records, write_flat_plugin
from texture_pipeline import texconv_exe

SLOT=struct.pack('<Q',1<<23)
FITS=['body','miner','marine','technician']
PARTS=['L_glove','R_glove','L_shoe','R_shoe']
FOLDER=Path('Actors/Human/Mesh/Aetherguard')

def art():
    maps=WORK/'maps'
    maps.mkdir(exist_ok=True)
    textures=Path('Textures/Aetherguard/Aetherguard')
    (DATA/textures).mkdir(parents=True,exist_ok=True)
    y,x=np.indices((1024,1024))
    tile=((y//256)*4+x//256)%len(PALETTE)
    rng=np.random.default_rng(117)
    brush=rng.normal(size=(1024,1))*3
    grain=rng.normal(size=x.shape)
    weave=(tile==4)*np.sin((x+y)*.41)*np.sin((x-y)*.41)
    color=np.array(PALETTE)[tile]+(grain*4+brush+weave*14)[:,:,None]
    rough=np.array([76,119,93,35,195,88])[tile]+grain*4+weave*10
    dy,dx=np.gradient(weave*.42+grain*.022+brush*.003)
    normal=np.stack((128-dx*128,128+dy*128,255+dx*0),axis=-1)
    for name,arr,fmt in [('color',color,'BC7_UNORM_SRGB'),('normal',normal,'BC5_SNORM'),('rough',rough,'BC4_UNORM')]:
        png=maps/('Aetherguard_'+name+'.png')
        Image.fromarray(arr.clip(0,255).astype('uint8')).save(png)
        cmd=[str(texconv_exe()),'-y','-nologo','-dx10','-m','0','-f',fmt,'-o',str(DATA/textures)]
        subprocess.run(cmd+(['-x2bias'] if name=='normal' else [])+[str(png)],check=True)
    src=GAME/'Build/Data/Materials/Actors/RoboKitten/RoboKitten_Body.mat'
    target=Path('Materials/Actors/Aetherguard/Aetherguard.mat')
    text=src.read_text(encoding='utf-8-sig').replace('RoboKitten_Body','Aetherguard').replace('RoboKitten','Aetherguard')
    for i,obj in enumerate(json.loads(text)['Objects']):
        key=obj.get('ID','')
        if key.startswith('res:'):
            crc=zlib.crc32(str(target).lower().encode()+bytes([i]))
            text=text.replace(key,f'res:{crc:08X}:'+key.split(':',2)[2])
    doc=json.loads(text)
    doc['Filename']='MATERIALS'+str(target)[9:]
    for obj in doc['Objects']:
        obj['Components']=[c for c in obj['Components'] if not
            (c['Type']=='BSMaterial::MRTextureFile' and c['Index']==7)]
        for c in obj['Components']:
            if c['Type']=='BSMaterial::EmissiveSettingsComponent':
                c['Data']['Enabled']='false'
            if c['Type']=='BSMaterial::MRTextureFile':
                assert (DATA/Path(c['Data']['FileName']).relative_to('Data')).is_file(),c
    (DATA/target).parent.mkdir(parents=True,exist_ok=True)
    (DATA/target).write_text(json.dumps(doc,indent=2))

def stage(name,rest):
    path=WORK/'export'/(name+'.nif')
    src=np.load(WORK/'armor'/(name+'.npz'))
    meta=json.loads(str(src['meta']))
    nif=nc.NifFile(path.read_bytes())
    assert r'Materials\Actors\Aetherguard\Aetherguard.mat' in nif.strings
    (bones,xf,rel),=ah.shapes(nif)
    assert set(bones)==set(meta['groups'])
    buf=(path.parent/rel).read_bytes()
    buf,_=weights.pad_weights(buf,4)
    s=weights.check(buf)
    sums=np.frombuffer(buf,'<u2',s['n_weights']*2,s['weights_at']+4)[1::2].reshape(-1,4).sum(1)
    assert (sums==65535).all()
    xyz,dom=ah.read_skinned_mesh(buf)
    error=0.
    for i,bone in enumerate(bones):
        r,t,scale=xf[i]
        m=rest[bone]
        pos=(xyz[dom==i]@r.T*scale+t)@m[:3,:3].T+m[:3,3]
        ref=src['vertices'][meta['groups'][bone]]
        error=max(error,cKDTree(pos).query(ref)[0].max(),cKDTree(ref).query(pos)[0].max())
    assert error<.0003,(name,error)
    dest=DATA/'Meshes'/FOLDER/path.name
    dest.parent.mkdir(parents=True,exist_ok=True)
    shutil.copyfile(path,dest)
    (DATA/rel).parent.mkdir(parents=True,exist_ok=True)
    (DATA/rel).write_bytes(buf)
    return dict(error_mm=round(error*1000,4),bones=bones,vertices=len(xyz),fit=meta['fit'],
                socket=meta.get('socket'),axis=meta.get('normal'))

def build():
    rest=matrices()
    stats={}
    records=list(kit.records())
    ids={}
    profiles=json.loads((WORK/'samples/sources.json').read_text())
    fits=FITS+sorted({k[:-2] for k in profiles if k.endswith('_m')}-set(FITS))
    for j,fit in enumerate(fits):
        if fit+'_m' not in profiles:
            continue
        assert fit+'_f' in profiles and j<30,fit
        base=0x810+8*j
        fid=kit.form_id
        addons=[]
        for k,part in enumerate(PARTS):
            def model(sex):
                name=fit+'_'+sex+'_'+part
                stats[name]=stage(name,rest)
                return str(FOLDER/(name+'.nif'))
            male,female=model('m'),model('f')
            addons.append((0,fid(base+k)))
            records.append(forms.arma('Arc_AA_Aetherguard_'+fit+'_'+part,fid(base+k),
                race=forms.RACE_HUMAN,bo64=SLOT,model=male,model_female=female,
                model_1p=male if k<2 else '',model_1p_female=female if k<2 else ''))
        label='Aetherguard | '+fit.title()+' fit'
        editor='Arc_ARMO_Aetherguard_'+fit
        records.append(forms.armo(editor,fid(base+4),race=forms.RACE_HUMAN,flags=0,
            full=label,desc='Gauntlets and overshoes. Equip with either Aetherguard lead.',
            addons=addons,bo64=SLOT,weight=.5,value=400))
        records.append(forms.cobj('co_'+editor,fid(base+5),workbench=kit.WEAPON_BENCH,
            created=fid(base+4),desc=label,components=[(kit.CAELUMITE,1),(kit.ZERO_WIRE,1)]))
        ids[fit]=hex(base+4)
        boots=editor+'_Boots'
        name='Aetherguard | '+fit.title()+' overshoes'
        records.append(forms.armo(boots,fid(base+6),race=forms.RACE_HUMAN,flags=0,
            full=name,desc='Kick with either hand occupied. Upgrade with equipped overshoe cores.',
            addons=addons[2:],bo64=SLOT,weight=.25,value=200))
        records.append(forms.cobj('co_'+boots,fid(base+7),workbench=kit.WEAPON_BENCH,
            created=fid(base+6),desc=name,components=[(kit.CAELUMITE,1),(kit.ZERO_WIRE,1)]))
    plugin=DATA/kit.PLUGIN
    write_flat_plugin(plugin,masters=['Starfield.esm'],records=records,author='ArcaneConduit',
        description='Aetherguard martial arts and fitted guards',is_esm=True,small=True,
        next_object_id=base+8,group_order=['KYWD','ARMA','ARMO','WEAP','COBJ'])
    kit.verify(plugin)
    header=kit.read_tes4(plugin)
    assert header.small and header.masters==['Starfield.esm']
    print(kit.validate_plugin(plugin))
    actual={r.form_id:r for r in iter_records(plugin,{b'KYWD',b'ARMA',b'ARMO',b'WEAP',b'COBJ'})}
    assert len(actual)==len(records)
    for r in actual.values():
        for sub in r.subs:
            if sub.tag in (b'MOD2',b'MOD3',b'MOD4',b'MOD5'):
                assert (DATA/'Meshes'/sub.data.rstrip(b'\0').decode()).is_file()
            if (r.sig,sub.tag) in ((b'ARMO',b'MODL'),(b'COBJ',b'CNAM')):
                assert int.from_bytes(sub.data,'little') in actual
    dst=DATA/kit.MOVES
    dst.mkdir(exist_ok=True,parents=True)
    for p in (SOURCE/'Combat/Movesets').glob('*.aeg'):
        shutil.copyfile(p,dst/p.name)
    shutil.copyfile(kit.STAGE/kit.MOVES/'aetherguard-gear.aeg',dst/'aetherguard-gear.aeg')
    (WORK/'fits.json').write_text(json.dumps(dict(ids=ids,stats=stats),indent=2))
    print(ids,len(stats),'models. Max bind error mm',max(v['error_mm'] for v in stats.values()))
    art()

if __name__=='__main__':
    build()
