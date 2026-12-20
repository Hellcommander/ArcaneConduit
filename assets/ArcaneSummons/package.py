"""Read the staged archives back before making the installable and editable packages."""
import json,re,sys,struct
from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxSummons'
data=out/'Data'
native=root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src'
sys.path[:0]=[str(root/'ArcaneConduit/tools'),str(root/'SFMAG/tools')]
import ba2_pack,anim_offsets_gen as g
from plugin_doc import PluginDocument
from xml.etree import ElementTree as ET
dll=root/'Build/Data/SFSE/Plugins/MadScience.dll'
for marker in [b'Arc_NPC_FluxStoneGolem',b'Arc_Hazd_FluxSentryBody',b'Arc_NPC_FluxClayGolem',b'Arc_NPC_FluxIronGolem',b'Arc_NPC_FluxTreant']:
    assert marker in dll.read_bytes()
plugin=data/'FluxSummons.esm'
rec=PluginDocument.load(plugin).by_edid()
assert len(rec)==15
for who,field,other in [('NPC','RNAM','Race'),('Race','WNAM','ARMO'),('ARMO','MODL','ARMA'),('ARMA','RNAM','Race')]:
    assert int.from_bytes(rec['Arc_'+who+'_FluxStoneGolem'].sub(field.encode()),'little')==rec['Arc_'+other+'_FluxStoneGolem'].form_id
main=data/'FluxSummons - Main.ba2'
textures=data/'FluxSummons - Textures.ba2'
norm=lambda name:str(name).replace('\\','/').lower()
files={norm(k):v for k,v in ba2_pack.read(main)}
def asset(who,field):
    key='meshes/'+norm(rec[who].sub(field.encode()).rstrip(b'\0').decode())
    return files[key]
body=asset('Arc_ARMA_FluxStoneGolem','MOD2')
skeleton=asset('Arc_Race_FluxStoneGolem','ANAM')
rig=asset('Arc_Race_FluxStoneGolem','NAM5')
assert b'bhkPhysicsSystem' in skeleton and b'CharacterController' in skeleton
assert b'BSSkin::Instance' in body
assert b'FluxStoneGolem' in asset('Arc_Race_FluxStoneGolem','NAM6')
assert b'FluxTurret_2' in asset('Arc_Hazd_FluxSentryBody','MODL')
joints=['Spine','Head','Pelvis']+[s+'_'+b for s in 'LR' for b in ['Thigh','Shin','Foot','Arm','Forearm','Hand']]
for j in joints:
    assert all(j.encode() in x for x in [rig,body,skeleton]),j
for model in ['FluxClayGolem','FluxIronGolem','FluxTreant']:
    npc,armor,addon=[rec['Arc_'+tag+'_'+model] for tag in ['NPC','ARMO','ARMA']]
    for obj,field,other in [(npc,b'WNAM',armor),(armor,b'MODL',addon),(npc,b'RNAM',rec['Arc_Race_FluxStoneGolem']),(addon,b'RNAM',rec['Arc_Race_FluxStoneGolem'])]:
        assert int.from_bytes(obj.sub(field),'little')==other.form_id
    skin=asset('Arc_ARMA_'+model,'MOD2')
    assert b'BSSkin::Instance' in skin and all(j.encode() in skin for j in joints)
    assert (model+'Surface.mat').lower().encode() in skin.lower()
    assert rig==(out/model/'Meshes/Actors/FluxStoneGolem/CharacterAssets/skeleton.rig').read_bytes()
api=g.api()
base=out/'Actor'
rigfile=next(base.rglob('skeleton.rig'))
mapping=json.loads((base/'mapping.json').read_text())
for key in set(mapping.values()):
    p=base/'Bank'/(key+'.af')
    scene=api._LoadAnimationSceneFromSFBGSFormatC(api._list_to_wchar_arr([str(rigfile),str(p)]),2,False)
    an=api._GetAnimationC(scene,0,False)
    tracks={api._GetAnimBlockBoneNameC(api._GetAnimationBlockC(an,i,False)).decode() for i in range(api._GetAnimationBlockCountC(an))}
    assert len(tracks)==20 and set(joints)<=tracks,key
lines=next(v for k,v in files.items() if '/animationfiledata/' in k).decode().splitlines()
assert len(lines)-4==int(lines[3])==len(mapping)
for path in lines[4:]:
    k='meshes/'+norm(path)
    assert files[k]==(base/'Bank'/(mapping[Path(path).name]+'.af')).read_bytes()
    evt=ET.fromstring(files[k+'x'])
    last=g.root_track(rigfile,data/k)[0]
    # Negative AFX frames count back from the clip end (GetUpEnd uses -9).
    assert all(-last<=int(f.text)<=last for f in evt.iter('frame')),k
for k,raw in files.items():
    if k.endswith('.nif'):
        for geo in re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw):
            assert 'geometries/'+norm(geo.decode())+'.mesh' in files
        for mat in re.findall(rb'Materials\\[a-zA-Z_0-9\\]+\.mat',raw,re.I):
            assert norm(mat.decode()) in files
print('Verified',len(mapping),'animation slots,',len(set(mapping.values())),'motions,',len(joints),'weighted bones')
# Always include the additional actors when rebuilding the public packages.
import subprocess
actors=D.parent/'ArcaneConstructs'
combined=root/'Build/FluxConstruct/Combined/Data'
for script in ('route.py','stage.py','pack.py','verify_base.py','scenarios.py','source_package.py'):
    args=['--combined'] if script=='verify_base.py' else []
    subprocess.run([sys.executable,'-B',str(actors/script),*args],check=True)
plugin,main,textures=[combined/p.name for p in (plugin,main,textures)]
for name in ('MO2','Source'):
    dest=out/f'FluxSummons-{name}.zip'
    temp=dest.with_suffix('.partial')
    with ZipFile(temp,'w',ZIP_DEFLATED,compresslevel=3) as z:
        if name=='MO2':
            for p in [main,textures,plugin]:z.write(p,p.name)
            z.write(root/'Build/Data/Scripts/arc_summonactor.pex','Scripts/arc_summonactor.pex')
            z.write(dll,'SFSE/Plugins/MadScience.dll')
        else:
            with ZipFile(root/'Build/FluxConstruct/FluxSummons-Actors-Source.zip') as extra:
                for key in extra.namelist():z.writestr(key,extra.read(key))
            for p in sorted(D.iterdir()):
                if p.is_file():z.write(p,p.relative_to(root))
            psc=root/'ArcaneConduit/Papyrus/Source/arc_summonactor.psc'
            z.write(psc,psc.relative_to(root))
            for fn in ('VmBridge.cpp','SummonMotion.h','Device.cpp','ImportedSpellRuntime.cpp','SummonActors.h'):
                p=native/fn
                z.write(p,p.relative_to(root))
            for p in (base/'mapping.json',base/'StarfieldGolem.blend'):
                z.write(p,p.relative_to(root))
    with ZipFile(temp) as z:
        assert z.testzip() is None
        assert len(z.namelist())==len(set(z.namelist()))
        if name=='MO2':
            assert z.read('SFSE/Plugins/MadScience.dll')==dll.read_bytes()
            for p in (main,textures,plugin):assert z.read(p.name)==p.read_bytes()
    temp.replace(dest)
    print(dest,dest.stat().st_size)
