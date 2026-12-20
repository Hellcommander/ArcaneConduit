"""Read the staged archives back before making the installable and editable packages."""
from beast_roster import beast_names,beast_routes
import json,re,sys,struct
from pathlib import Path
from roster import names
from wisp_roster import wisp_names,wisp_routes
from zipfile import ZipFile,ZIP_DEFLATED
D=Path(__file__).resolve().parent
root=D.parents[2]
out=root/'Build/FluxSummons'
combined='--combined' in sys.argv
add=root/'Build/FluxConstruct'
data=add/'Combined/Data' if combined else out/'Data'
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
assert len(rec)>=15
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
for model in ['FluxClayGolem','FluxIronGolem','FluxTreant']+(names if combined else []):
    npc,armor,addon=[rec['Arc_'+tag+'_'+model] for tag in ['NPC','ARMO','ARMA']]
    for obj,field,other in [(npc,b'WNAM',armor),(armor,b'MODL',addon),(npc,b'RNAM',rec['Arc_Race_FluxStoneGolem']),(addon,b'RNAM',rec['Arc_Race_FluxStoneGolem'])]:
        assert int.from_bytes(obj.sub(field),'little')==other.form_id
    skin=asset('Arc_ARMA_'+model,'MOD2')
    assert b'BSSkin::Instance' in skin and all(j.encode() in skin for j in joints)
    assert (model+'Surface.mat').lower().encode() in skin.lower()
    assert rig==((add if model in names else out)/model/'Meshes/Actors/FluxStoneGolem/CharacterAssets/skeleton.rig').read_bytes()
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
if combined:
    import numpy as np
    for model in names+wisp_names+beast_names:
        raw=asset('Arc_ARMA_'+model,'MOD2')
        geo,=re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw)
        mesh=files['geometries/'+norm(geo.decode())+'.mesh']
        count=struct.unpack_from('<I',mesh,4)[0]
        indices=np.frombuffer(mesh,'<u2',count,8)
        offset=8+2*count
        scale,_,vertices=struct.unpack_from('<fII',mesh,offset)
        assert count>0 and count%3==0 and indices.max()<vertices
        coords=np.frombuffer(mesh,'<i2',vertices*3,offset+12).reshape(-1,3)*scale/32767
        assert np.isfinite(coords).all() and np.all(np.ptp(coords,axis=0)>.1)
        print(model,vertices,'vertices',count//3,'triangles')
if combined:
    from roster import routes,models
    installed=PluginDocument.load(root/'Data/ArcaneConduit.esm').by_edid()
    routes=routes+wisp_routes+beast_routes
    wisp_rig=root/'Data/Meshes/Actors/FogWisp/CharacterAssets/skeleton.rig'
    tracks_required={k for k in json.loads((add/'Wisps/wisp_bones.json').read_text()) if k.startswith(('Bell_','Tendril_','Vent_')) and not k.endswith('_Ring')}
    assert len(tracks_required)==34
    for filename in ['idle.af','death_forward01.af','firesingle_mouth1.af']:
        clip=wisp_rig.parents[1]/'Animations'/filename
        scene=api._LoadAnimationSceneFromSFBGSFormatC(api._list_to_wchar_arr([str(wisp_rig),str(clip)]),2,False)
        an=api._GetAnimationC(scene,0,False)
        tracks={api._GetAnimBlockBoneNameC(api._GetAnimationBlockC(an,i,False)).decode() for i in range(api._GetAnimationBlockCountC(an))}
        assert tracks_required<=tracks,(filename,tracks_required-tracks)
        print(filename,'covers all 34 wisp joints')
    for name in wisp_names:
        unit,armor,addon=[rec['Arc_'+tag+'_'+name] for tag in ['NPC','ARMO','ARMA']]
        for item,field,ref in [(unit,b'WNAM',armor),(armor,b'MODL',addon),(unit,b'RNAM',rec['Arc_Race_FluxWisp']),(addon,b'RNAM',rec['Arc_Race_FluxWisp'])]:
            assert int.from_bytes(item.sub(field),'little')==ref.form_id
    wisp_rig=root/'Data/Meshes/Actors/Burrowback/CharacterAssets/skeleton.rig'
    tracks_required={part[0] for name in beast_names for part in json.loads((add/'Wisps'/(name+'.json')).read_text())}
    for filename in ['idle.af','walkforward.af','runforward.af','meleeattack_bite01.af','death_forward01.af']:
        clip=wisp_rig.parents[1]/'Animations'/filename
        scene=api._LoadAnimationSceneFromSFBGSFormatC(api._list_to_wchar_arr([str(wisp_rig),str(clip)]),2,False)
        an=api._GetAnimationC(scene,0,False)
        tracks={api._GetAnimBlockBoneNameC(api._GetAnimationBlockC(an,i,False)).decode() for i in range(api._GetAnimationBlockCountC(an))}
        assert tracks_required<=tracks,(filename,tracks_required-tracks)
        print(filename,'covers all weighted beast joints')
    for name in beast_names:
        unit,armor,addon=[rec['Arc_'+tag+'_'+name] for tag in ['NPC','ARMO','ARMA']]
        for item,field,ref in [(unit,b'WNAM',armor),(armor,b'MODL',addon),(unit,b'RNAM',rec['Arc_Race_FluxBeast']),(addon,b'RNAM',rec['Arc_Race_FluxBeast'])]:
            assert int.from_bytes(item.sub(field),'little')==ref.form_id
    for spell,fallback,_,model,_ in routes:
        assert installed['Arc_Spell_Flux'+spell].signature==b'SPEL'
        assert installed['Arc_NPC_'+fallback].signature==b'NPC_'
        assert rec['Arc_NPC_'+model].signature==b'NPC_'
    for model,_,first,_ in models:
        assert rec['Arc_NPC_'+model].form_id==first+2
    print('Verified',len(routes),'spell records, fallback NPCs and companion targets')

if combined:
    import check_textures
    check_textures.verify(data)
