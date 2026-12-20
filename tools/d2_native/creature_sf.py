"""Build native Starfield creature assets from the verified creature_glb intermediates."""
import os, sys, json, struct, subprocess, re, shutil, argparse
from pathlib import Path
import numpy as np
from source import ROOT, sfpaths
import Gltf

HERE = Path(__file__).resolve().parent
BUILD = ROOT/'Build/Thornblight'
PROFILES = {'qr_thornbear':('ACThornbear',2.6,180,'bone_5'),
            'qr_spikecoat':('ACSpikecoat',1.25,0,'bone_4')}


def normalize(src, dst, length, animated):
    # Bake the source's uniform root scale into child offsets. Blender otherwise
    # imports a miniature skeleton and compensates with a pose scale of 10.
    f = Gltf.File(str(src))
    doc = f.doc
    raw = bytearray(f.buffer(0))
    def write(index, data):
        view = doc['bufferViews'][doc['accessors'][index]['bufferView']]
        start = view.get('byteOffset',0)
        blob = np.asarray(data,dtype='<f4').tobytes()
        assert len(blob)==view['byteLength']
        raw[start:start+len(blob)] = blob
    root, = doc['scenes'][0]['nodes'][1:]
    factor = doc['nodes'][root]['scale'][0]
    np.testing.assert_allclose(doc['nodes'][root]['scale'],factor,rtol=1e-5)
    scale = length/factor
    doc['nodes'][root]['scale'] = [1.,1.,1.]
    for i in doc['skins'][0]['joints']:
        node = doc['nodes'][i]
        node['translation'] = (np.array(node['translation'])*(scale if i==root else length)).tolist()
    bind = doc['skins'][0]['inverseBindMatrices']
    inv = f.accessor(bind).copy().reshape(-1,4,4)
    inv[:,:3,:3] *= factor
    inv[:,3,:3] *= length
    write(bind,inv)
    pos = doc['meshes'][0]['primitives'][0]['attributes']['POSITION']
    vertices = f.accessor(pos)*scale
    write(pos,vertices)
    doc['accessors'][pos].update(min=vertices.min(0).tolist(),max=vertices.max(0).tolist())
    if not animated:
        doc.pop('animations')
    for clip in doc.get('animations',[]):
        for channel in clip['channels']:
            target = channel['target']
            idx = clip['samplers'][channel['sampler']]['output']
            if target['path']=='translation':
                write(idx,f.accessor(idx)*(scale if target['node']==root else length))
            elif target['path']=='scale' and target['node']==root:
                write(idx,f.accessor(idx)/factor)
    text = json.dumps(doc,separators=(',',':')).encode()
    text += b' '*(-len(text)%4)
    dst.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(text)+len(raw),len(text),b'JSON')+
                    text+struct.pack('<I4s',len(raw),b'BIN\0')+raw)


def export(source,work):
    actor,length,angle,head = PROFILES[source]
    folder = work/'Input'
    folder.mkdir(parents=True,exist_ok=True)
    for lod in range(5):
        filename = f'{source}_lod{lod}.glb'
        normalize(BUILD/'Converted'/filename,folder/filename,length,lod==0)
    env = os.environ.copy()
    roaming = Path.home()/'AppData/Roaming'
    if (roaming/'Blender Foundation').exists():
        env['APPDATA'] = str(roaming)
    with (work/'worker.log').open('w') as log:
        subprocess.run([sfpaths.location('blender'),'-b','--factory-startup','--python-exit-code','1',
                        '-P',HERE/'sf_actor_worker.py','--',work,actor,source,'1',str(angle)],
                       stdout=log,stderr=subprocess.STDOUT,env=env,check=True)

def assemble(source,work):
    sys.path.insert(0,str(HERE.parent))
    import summon_creature_stage as stage
    import kitten_part_merge
    actor,length,angle,head = PROFILES[source]
    base = work/'Actor'
    data = work/'Data'
    rel = Path('Meshes/Actors')/actor
    rig = base/rel/'CharacterAssets/skeleton.rig'
    report = json.loads((work/'export.json').read_text())
    def put(path,blob):
        target = data/path
        target.parent.mkdir(parents=True,exist_ok=True)
        target.write_bytes(blob)
    skel,_ = stage.scaffold.build((base/'skeleton_bones.nif').read_bytes(),head=head,
                                  van=stage.scaffold.vanilla_skeleton())
    skel,aligned = stage.align_skeleton_to_rig(skel,rig)
    print('Skeleton alignment',aligned,flush=True)
    if aligned['max_pos_error_m']>.0001:
        raise ValueError('Skeleton and rig differ')
    report['alignment'] = aligned
    put(rig.relative_to(base),rig.read_bytes())
    body = rel/'Mesh'/f'{actor}_Body'
    for lod in range(5):
        parts = sorted((base/body/f'lod{lod}').glob('*.nif'))
        raw = parts[0].read_bytes()
        for p in parts[1:]:
            raw,_ = kitten_part_merge.merge(raw,p.read_bytes())
        raw,skin = stage.skin_from_skeleton(raw,skel)
        assert skin['shapes']==len(parts)
        geos = re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',raw)
        assert len(geos)==len(parts)
        triangles = 0
        for geo in geos:
            path = Path('geometries')/(geo.decode()+'.mesh')
            v,f = stage.nc.read_mesh(base/path)
            assert f.max()<len(v) and np.isfinite(v).all()
            blob = (base/path).read_bytes()
            assert struct.unpack_from('<I',blob,12+f.size*2)[0] > 0
            triangles += len(f)
            put(path,blob)
        print('LOD',lod,len(parts),triangles,flush=True)
        assert triangles==report['lods'][str(lod)]
        suffix = f'_LOD{lod}' if lod else ''
        put(body/f'{actor}_Body{suffix}.nif',raw)
        if lod==0:
            full = raw
    skel,hit = stage.ah.build(skel,[full],stage.ah.Assets([base]))
    report['bounds'] = hit.get('mesh')
    put(rel/'CharacterAssets/skeleton.nif',skel)
    stem = 'd2_body_'+source
    mat = Path('Materials/ArcaneConduit/ArendethD2')/(stem+'.mat')
    assert str(mat).lower().encode() in full.lower()
    put(mat,(ROOT/'Data'/mat).read_bytes())
    for key in 'cnr':
        tex = Path('Textures/ArcaneConduit/ArendethD2')/(stem+'_'+key+'.dds')
        put(tex,(ROOT/'Data'/tex).read_bytes())
    expected = set(Gltf.load_model(str(work/'Input'/f'{source}_lod4.glb')).joint_names)
    api = stage.offsets.api()
    report['tracks'] = {}
    for clip,(frames,travel) in report['clips'].items():
        af = work/'Bank'/(clip+'.af')
        last,trans,rot = stage.offsets.root_track(rig,af)
        if abs(last-frames)>1:
            raise ValueError((clip,last,frames))
        if travel:
            print(clip,trans[-1],travel)
            if abs(trans[-1][1][1]-travel)>.002:
                raise ValueError(f'{clip}: root travel mismatch')
        scene = api._LoadAnimationSceneFromSFBGSFormatC(api._list_to_wchar_arr([str(rig),str(af)]),2,False)
        animation = api._GetAnimationC(scene,0,False)
        blocks = [api._GetAnimationBlockC(animation,i,False)
                  for i in range(api._GetAnimationBlockCountC(animation))]
        keys = {api._GetAnimBlockBoneNameC(block).decode():api._GetRotationSqSizeC(block)
                for block in blocks}

        if expected-keys.keys():
            raise ValueError((clip,expected-keys.keys()))
        moving = sum(n.startswith('qr_quill_') and count>2 for n,count in keys.items())
        if source=='qr_thornbear' and clip=='attack2' and moving!=24:
            raise ValueError(f'Only {moving} animated quills')
        report['tracks'][clip] = dict(bones=len(keys),animatedQuills=moving)
        put(rel/'Animations'/af.name,af.read_bytes())
    (work/'verified.json').write_text(json.dumps(report,indent=2))
    print(actor,len(report['clips']),'native clips',report['bounds'])


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',help='Authored creature directory or converted profile name')
    parser.add_argument('--assemble',action='store_true',help='Reuse an existing Blender export')
    args = parser.parse_args()
    folder = Path(args.source)
    args.source = folder.name
    if args.source not in PROFILES:
        parser.error('Available body profiles: '+', '.join(PROFILES))
    if folder.is_dir() and not args.assemble:
        subprocess.run([sys.executable,HERE/'creature_glb.py',folder.resolve()],check=True)
    work = BUILD/'Native'/PROFILES[args.source][0]
    if not args.assemble:
        export(args.source,work)
    assemble(args.source,work)

