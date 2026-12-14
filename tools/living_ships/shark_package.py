"""Verify the delivered streams and zip the review revision."""
import json,zipfile
import numpy as np
from living_rig import OUT,HERE,accessor,read_glb,_tris,render
folder=OUT/'livingships_task1'
spec=json.loads((folder/'scSpaceShark.skeleton.json').read_text())
motion=json.loads((folder/'review_motion.json').read_text())
for stem in ['KittenTether','scSpaceShark_rigged','scSpaceShark_clips']:
    d,b=read_glb(folder/(stem+'.glb'))
    bones=[d['nodes'][j]['name'] for j in d['skins'][0]['joints']]
    ntri=0
    for m in d['meshes']:
        for p in m['primitives']:
            ntri+=d['accessors'][p['indices']]['count']//3
            attr=p['attributes']
            w=accessor(d,b,attr['WEIGHTS_0'])
            j=accessor(d,b,attr['JOINTS_0'])
            assert np.allclose(w.sum(1),1) and j.max()<len(bones)
    print(stem,len(bones),ntri)
    if stem=='KittenTether':
        assert bones==[f'Tether_{i:02}' for i in range(24)] and ntri<=3000
        assert all('bufferView' in im for im in d['images'])
        continue
    assert len(bones)==39
    assert all(x['name'] in {n['name'] for n in d['nodes']} for x in spec['sockets'])
    if stem.endswith('clips'):
        assert {a['name'] for a in d['animations']}==set(motion)
        for a in d['animations']:
            n=motion[a['name']]['frames']
            for sampler in a['samplers']:
                times=accessor(d,b,sampler['input']).flatten()
                assert len(times)==n+1 and np.allclose(times,np.arange(n+1)/30)
        assert any(m.get('alphaMode')=='BLEND' for m in d['materials'])
render(folder,'scSpaceShark',_tris('Meshes/ArcaneConduit/hull_scSpaceShark.nif'),{b['name']:b for b in spec['bones']},spec['sockets'])
path=folder.with_suffix('.zip')
with zipfile.ZipFile(path,'w',zipfile.ZIP_DEFLATED,compresslevel=2) as z:
    for f in folder.iterdir():
        if f.is_file() and f.name!='scSpaceShark_supports.glb':
            z.write(f,folder.name+'/'+f.name)
    for f in ['shark_review.py','shark_maps.py','shark_test.py','crew_deck.py','crew_layout.py','check_cabin.py','shark_package.py','living_rig.py']:
        z.write(HERE/f,folder.name+'/source/'+f)
with zipfile.ZipFile(path) as z: assert z.testzip() is None
print('validated',path.stat().st_size)
