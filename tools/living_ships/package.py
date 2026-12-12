"""Validate GLBs and prepare task archives and optional encounter placement notes."""
import json,zipfile
import numpy as np
from scipy.ndimage import maximum_filter,minimum_filter
import living_rig as rig
from living_rig import OUT,HERE,SPEC,accessor,read_glb,group

def encounter(job,info):
    # Design data only. DSE linked refs belong to an optional game-side patch.
    deck=SPEC[job]['interior']['main_deck']
    base,roof,origin=rig.floors(rig._tris('Meshes/ArcaneConduit/hull_'+job+'.nif'),deck)
    X,Y=(np.indices(base.shape)+origin[:,None,None])*.1
    maxi=maximum_filter(np.nan_to_num(base,nan=1000),9)
    mini=minimum_filter(np.nan_to_num(base,nan=-1000),9)
    clear=(maxi-mini<.15)&(minimum_filter(np.nan_to_num(roof,nan=-1000),9)-maxi>2.2)
    for a in info['sockets']:
        if not a['name'].startswith('Mount_'): continue
        x,y,z=a['pos']
        w,h=a.get('pad_m',[1,1])
        front=1.7 if 'Dock' in a['name'] else 1
        clear &= ~((abs(X-x)<w/2+.8)&(Y>y-h/2-.8)&(Y<y+front+.8))
    if job=='scBiometalDragon':
        clear &= (abs(X)>2)&(Y<15)&(base<-7)
    if not clear.any(): return None
    score=abs(X-np.mean(deck['x_range']))+abs(Y-np.mean(deck['y_range']))+5*(maxi-mini)
    i=np.unravel_index(np.argmin(np.where(clear,score,np.inf)),clear.shape)
    return dict(hull=job,scene_A_candidate_xyz_m=[X[i],Y[i],maxi[i]+.02],
                relief_m=maxi[i]-mini[i],headroom_m=roof[i]-maxi[i])

def validate(job):
    path=OUT/f'livingships_task{group(job)}'
    info=json.loads((path/(job+'.skeleton.json')).read_text())
    d,raw=read_glb(path/(job+'_rigged.glb'))
    orig,buf=read_glb(rig.he.JOBS/job/'input/model.glb')
    p=d['meshes'][0]['primitives'][0]
    a=p['attributes']
    old=orig['meshes'][0]['primitives'][0]
    assert np.array_equal(accessor(d,raw,p['indices']),accessor(orig,buf,old['indices']))
    assert np.array_equal(accessor(d,raw,a['TEXCOORD_0']),accessor(orig,buf,old['attributes']['TEXCOORD_0']))
    J=accessor(d,raw,a['JOINTS_0'])
    W=accessor(d,raw,a['WEIGHTS_0'])
    assert np.isfinite(W).all() and W.min()>=0 and np.allclose(W.sum(1),1)
    assert len(W)==orig['accessors'][old['attributes']['POSITION']]['count']
    skin=d['skins'][0]
    assert J.max()<len(skin['joints'])
    inv=accessor(d,raw,skin['inverseBindMatrices']).reshape(-1,4,4)
    world={}
    for i,n in enumerate(d['nodes']):
        if not i: continue
        world[i]=world.get(i,0)+np.array(n['translation'])
        for child in n.get('children',[]): world[child]=world[i]
    assert np.max(abs(inv[:,3,:3]+np.array([world[i] for i in skin['joints']])))<1e-4
    assert not info['unplaced'],job
    sockets={}
    for a in info['sockets']:
        key=a['name']
        assert a['connect_point']=='P-'+key and key not in sockets
        sockets[key]=np.array(a['pos'])
        if 'floor_check' in a: assert a['parent'] in info['core_bones']
    if 'Mount_KittenPerch_Cockpit' in sockets:
        assert np.linalg.norm(sockets['Mount_KittenPerch_Cockpit']-sockets['Mount_PilotSeat'])<=1.5
    for label in ['top','side']: assert (path/(job+'_'+label+'.png')).is_file()
    return info,sockets

def package():
    results={}
    layouts=[]
    links={}
    for job in SPEC:
        info,sockets=validate(job)
        if job in ('scSpaceShark','scBiometalDragon','scFaunaResearch','scFaunaSentinel','scSpaceWhale','scSpaceMantaGuardian'):
            layout=encounter(job,info)
            if layout: layouts.append(layout)
        results[job]=dict(vertices=info['vertices'],joints=len(info['bones']),sockets=len(sockets),deferred=info.get('deferred_until_deck',[]))
        if group(job)==3: links[job]=sockets
    anchor=np.zeros(3)
    assembly={}
    for job in ('scBiometalDragon','scBiometalDragonSegment','scBiometalDragonTail'):
        offset=anchor-links[job].get('Link_Front',np.zeros(3))
        assembly[job]=offset.tolist()
        if 'Link_Rear' in links[job]: anchor=offset+links[job]['Link_Rear']
    (OUT/'livingships_task3/dragon_offsets_game_m.json').write_text(json.dumps(assembly,indent=2))
    (OUT/'livingships_task1/encounter_candidates.json').write_text(json.dumps(dict(
        purpose='Optional Dynamic Scenes Engine authoring candidates. Not loadable DSE records.',
        scenario='First boarding after rescue. One stranded civilian in a safe pocket. No waves. Clear the scene before ownership.',
        frame='Hull-local game metres. Verify navmesh, existing props and trigger conditions in the interior cell.',
        optional_dependency='Venworks-DynamicScenesEngine.esm',verified_version='1.0.2.0',
        encounter_keyword='DSE_EncounterType_Story_Ship',
        manager_base='DSE_Manager_ActivatorOnEnter',
        marker_to_manager_links=[
            dict(base='DSE_Marker_Center',keyword='DSE_LinkedRef_Marker_Center',location_type='DSE_LocRefType_Marker_Center'),
            dict(base=None,keyword='DSE_LinkedRef_Marker_Map',location_type='DSE_LocRefType_Marker_Map'),
            dict(base='DSE_Marker_SceneA_Minions',keyword='DSE_LinkedRef_Marker_SceneA_Minions',location_type='DSE_LocRefType_SceneA_Minions')],
        placements=layouts),indent=2))
    (OUT/'validation.json').write_text(json.dumps(results,indent=2))
    print(len(results),sum(r['vertices'] for r in results.values()),sum(r['sockets'] for r in results.values()),layouts,flush=True)
    for i in range(1,6):
        folder=OUT/f'livingships_task{i}'
        path=folder.with_suffix('.zip')
        with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED,compresslevel=1) as z:
            for f in folder.iterdir():
                if f.is_file(): z.write(f,folder.name+'/'+f.name)
            z.write(HERE/'README.md',folder.name+'/README.md')
            if i==1:
                for f in ['living_rig.py','batch.py','blender_check.py','package.py']:
                    z.write(HERE/f,folder.name+'/source/'+f)
                z.write(OUT/'validation.json',folder.name+'/validation.json')
        with zipfile.ZipFile(path) as z: assert z.testzip() is None
        print(path.name,path.stat().st_size,flush=True)

if __name__=='__main__': package()
