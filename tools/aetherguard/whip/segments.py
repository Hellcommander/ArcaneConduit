"""Stage the five rigs and build local melee collision catalogs from actual LOD0 meshes."""
from pathlib import Path
import json, struct, sys, zipfile, hashlib, shutil, argparse
import numpy as np
tools=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(tools))
from build_weave_skin import ah, nc, encode, string
root=tools.parents[1]
base=root/'Build/Aetherguard-Whip'
out=root/'Build/AdaptiveSegments'
dest=out/'Data'
folder=Path('SFSE/Plugins/ArcaneConduit/MeleeMeshes')
mesh=Path('Meshes/ArcaneConduit')
families={'chain':(8,.082),'rope':(10,.074),'nunchaku':(3,.125),'flail':(4,.106)}
def label(n,b):
    return n.strings[struct.unpack_from('<I',b)[0]]
def surfaces(n):
    return {label(n,b):b for k,b in n.blocks if k=='BSGeometry'}
def build_rig(kind,reference):
    count,exit_y=families[kind]
    name='weap_magitech_'+kind
    side=Path('SFSE/Plugins/MadScience/Segments')/(name+'.flp.json')
    rel=mesh/(name+'.nif')
    original=root/'Data'
    n=nc.NifFile((original/rel).read_bytes())
    seats=[a['node'] for a in json.loads((original/side).read_bytes())['segments']]
    if kind=='nunchaku': seats=['Seg_00','Joint_00','Seg_01']
    assert len(seats)==count and set(seats)==surfaces(n).keys()
    anchors={label(n,b)[7:]:np.array(struct.unpack_from('<3f',b,16))
             for k,b in n.blocks if k=='NiNode' and label(n,b).startswith('ARC_NP_')}
    assert set(anchors)==set(seats[1:])
    body=nc.Node.parse(n.blocks[0][1])
    for seat in seats:
        b=surfaces(n)[seat]
        pos=np.add(struct.unpack_from('<3f',b,20),struct.unpack_from('<3f',b,76))
        if seat in anchors: assert np.linalg.norm(pos-anchors[seat])<.001
        anchors[seat]=pos
    templates=surfaces(reference)
    def attach(role,i):
        src=templates['AW_'+role+('_11' if role=='Core' else '_01')]
        shape=bytearray(src)
        shader=bytearray(reference.blocks[struct.unpack_from('<I',src,120)[0]][1])
        extra=bytearray(reference.blocks[struct.unpack_from('<I',src,8)[0]][1])
        index=len(n.blocks)
        struct.pack_into('<I',shader,0,n.string(label(reference,shader)))
        struct.pack_into('<I',extra,0,n.string(label(reference,extra)))
        struct.pack_into('<I',shape,0,n.string(f'AW_{role}_{i:02}'))
        struct.pack_into('<I',shape,8,index+2)
        struct.pack_into('<I',shape,120,index+1)
        p=anchors[seats[i]]
        if role=='Link': p=(p+anchors[seats[i-1]])/2
        struct.pack_into('<3f',shape,20,*p)
        if kind in ('rope','nunchaku'):
            struct.pack_into('<9f',shape,32,0,1,0,-1,0,0,0,0,1)
        body.children.append(index)
        n.blocks.extend([('BSGeometry',shape),('BSLightingShaderProperty',shader),('NiIntegerExtraData',extra)])
    for i in range(1,count):
        attach('Link',i)
        attach('Edge',i)
    attach('Core',count-1)
    keep=len(n.blocks)
    token=n.string('sgoKeep')
    n.blocks.append(('NiStringExtraData',struct.pack('<II',token,token)))
    socket=bytearray(nc.IDENTITY_NODE[:60])
    axis=np.array([1,0,0] if kind in ('rope','nunchaku') else [0,1,0])
    struct.pack_into('<3f',socket,8,*(anchors[seats[-1]]+axis*exit_y))
    body.children.append(len(n.blocks))
    n.blocks.append(('NiNode',struct.pack('<IIi',n.string('ProjectileNode'),1,keep)+socket+struct.pack('<iI',-1,0)))
    n.blocks[0]=('NiNode',body.encode())
    raw=n.encode()
    check=nc.NifFile(raw)
    assert check.encode()==raw and len(surfaces(check))==count*3-1
    assert all('ARC_NP_'+key in check.strings for key in seats[1:])
    (dest/rel).write_bytes(raw)
    shutil.copyfile(original/side,dest/side)
    return rel,side

def catalog(entries,output,read=None):
    data={}
    def model(editor,path,roots):
        record={}
        n=nc.NifFile(read(path) if read else path.read_bytes())
        def rigid(b):
            # Read LOD0's length-prefixed geometry, including named meshes.
            # A regex can accidentally bind the first hashed lower LOD.
            offset=141+4*(struct.unpack_from('<I',b,4)[0]-1)
            size=struct.unpack_from('<I',b,offset)[0]
            if not 0<size<=len(b)-offset-4: raise ValueError((path,'invalid mesh path'))
            name=b[offset+4:offset+4+size].decode('utf8').rstrip('\0')
            if not name.lower().endswith('.mesh'): name+='.mesh'
            return [],[],str(Path('Geometries')/name)
        shapes=ah.shapes(n) if ah._blocks(n,'SkinAttach') else [rigid(b) for k,b in n.blocks if k=='BSGeometry']
        labels=[label(n,b) for k,b in n.blocks if k=='BSGeometry']
        if not labels: raise ValueError(path)
        for name,(bones,matrices,file) in zip(labels,shapes,strict=True):
            if editor=='MS_CS770A' and (name=='CS770_Field' or name.startswith('CS770_Wave')): continue
            if not name or not all(bones): raise ValueError((path,name))
            key=editor+'\x1f'+name
            if read:
                blob=read(file)
            else:
                source=next((d/file for d in roots if (d/file).is_file()),None)
                if not source: raise FileNotFoundError(file)
                blob=source.read_bytes()
            raw=encode(blob,bones,matrices)
            if record.setdefault(key,raw)!=raw: raise ValueError('Ambiguous geometry '+key)
        return record
    imported=set()
    for editor,path,roots in entries:
        try:
            record=model(editor,path,roots)
        except (OSError,ValueError,struct.error,AssertionError,nc.CollisionError) as error:
            if not read: raise
            print('Native fallback',editor,path,error)
            continue
        for key,raw in record.items():
            if data.setdefault(key,raw)!=raw: raise ValueError('Ambiguous geometry '+key)
        imported.add(editor)
    if not data: raise ValueError('No matching geometry in this provider')
    output.parent.mkdir(exist_ok=True,parents=True)
    with output.open('wb') as f:
        f.write(b'WSK1')
        for name,raw in sorted(data.items()):
            f.write(string(name)+struct.pack('<I',len(raw))+raw)
        f.write(b'\0')
    print(output.name,len(data),'surfaces',sum(struct.unpack_from('<I',b)[0]//3 for b in data.values()),'triangles')
    return len(imported)

def import_plugin(plugin):
    """Machine-local cache only. Never add other authors' assets to the mod ZIP."""
    sys.path.insert(0,str(root/'PluginForge'))
    from pforge.container import Plugin
    if plugin.stem.lower()=='arcaneconduit': raise ValueError('Use the main build for Arcane Conduit')
    index={}
    for archive in sorted(plugin.parent.glob(plugin.stem+' - Main*.ba2')):
        for _,path,*record in nc.ba2.iter_names(archive,('.nif','.mesh')):
            index[path.replace('\\','/').lower()]=(archive,*record)
    def read(path):
        rel=Path(path)
        if rel.anchor or '..' in rel.parts: raise ValueError(path)
        if (plugin.parent/rel).is_file(): return (plugin.parent/rel).read_bytes()
        row=index.get(rel.as_posix().lower())
        if row: return nc.ba2.extract_one(*row)
        return (root/'Data'/rel).read_bytes()
    entries=[]
    for r in Plugin.load(plugin).records():
        if r.sig!=b'WEAP' or not r.edid or not r.get(b'WMEL'): continue
        general=r.get(b'WGEN') or b''
        if len(general)<4 or struct.unpack_from('<I',general)[0] not in (0,1,2,3,4,5,6,8): continue
        modl=(r.get(b'MODL') or b'').rstrip(b'\0').decode('utf8')
        if not modl.lower().endswith('.nif'): continue
        entries.append((r.edid,Path('Meshes')/modl,None))
    count=catalog(entries,out/'Providers'/folder/(plugin.stem+'.bin'),read)
    print(count,'of',len(entries),'melee weapons')

def package():
    assert 'build ok' in (out/'native.log').read_text()
    paths=set()
    for name,h in json.loads((base/'manifest.json').read_text()).items():
        rel=Path(name)
        source=base/'Data'/rel
        assert hashlib.sha256(source.read_bytes()).hexdigest()==h,name
        if rel==Path('SFSE/Plugins/MadScience.dll'): source=root/'Build/Data'/rel
        (dest/rel).parent.mkdir(exist_ok=True,parents=True)
        shutil.copyfile(source,dest/rel)
        paths.add(rel)
    for source in sorted((root/'ArcaneConduit/docs/Aetherguard-Concepts/Combat/Movesets').iterdir()):
        if source.suffix not in {'.gestures','.combos','.techniques'}: continue
        rel=folder.parent/'Aetherguard/Movesets'/source.name
        shutil.copyfile(source,dest/rel)
        paths.add(rel)
    ref=nc.NifFile((dest/mesh/'weap_magitech_whip.nif').read_bytes())
    for kind in families: paths.update(build_rig(kind,ref))
    entries=[]
    for rel in sorted(paths):
        if rel.suffix.lower()!='.nif': continue
        if rel.parent==mesh:
            key='Arc_Weap_Magitech'+rel.stem.split('_')[-1].capitalize()
        else:
            _,_,side,slot=rel.stem.split('_')
            key='AG_'+side+'_'+slot
        entries.append((key,dest/rel,[dest,root/'Data']))
    entries.append(('MS_CS770A',root/'Data/Meshes/CombatShields/CS770A.nif',[root/'Data']))
    cache=folder/'ArcaneConduit.bin'
    catalog(entries,dest/cache)
    paths.add(cache)
    manifest={p.as_posix():hashlib.sha256((dest/p).read_bytes()).hexdigest() for p in sorted(paths)}
    (out/'manifest.json').write_text(json.dumps(manifest,indent=2))
    package=out/'AdaptiveSegments-MO2.zip'
    with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED,compresslevel=3) as z:
        for p in manifest: z.write(dest/p,p)
    with zipfile.ZipFile(package) as z:
        assert all(hashlib.sha256(z.read(p)).hexdigest()==h for p,h in manifest.items())
    print(len(paths),'verified files',package)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--provider',type=Path,help='JSON with a data root and weapon EditorIDs mapped to NIF paths')
    parser.add_argument('--plugin',type=Path,action='append',help='Local melee ESM, loose files and matching Main BA2s')
    opt=parser.parse_args()
    if opt.plugin:
        for plugin in opt.plugin: import_plugin(plugin)
    elif opt.provider:
        cfg=json.loads(opt.provider.read_text(encoding='utf-8-sig'))
        data=opt.provider.parent/cfg['data']
        if opt.provider.stem.lower()=='arcaneconduit': parser.error('Use a distinct provider filename')
        catalog([(key,data/nif,[data,root/'Data']) for key,models in cfg['weapons'].items()
                 for nif in models],out/'Providers'/folder/opt.provider.with_suffix('.bin').name)
    else:
        package()
