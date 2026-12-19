"""Stage voxel patterns for knife WEAP records from local mod directories."""
import argparse, hashlib, json, mmap, re, struct, zlib
from pathlib import Path, PurePosixPath
import numpy as np
import voxel_knives as vk

REGISTRY = Path('SFSE/Plugins/ArcaneConduit/knife_patterns.json')
def normalized(path):
    path = path.lower().replace('\\','/').removeprefix('meshes/')
    if not path.endswith('.nif') or ':' in path or any(x in ('','.','..') for x in path.split('/')):
        raise ValueError('invalid model path')
    return path

def allowed(editor, path):
    name = (editor+' '+PurePosixPath(path).stem).lower()
    if re.search('sword|katana|wakizashi|cutlass|saber|sabre|cleaver|machete|hatchet|axe|hammer|spear|rifle|pistol|shotgun|grenade|launcher|bow|gun|carbine|revolver|sniper|smg|turret|mine|scabbard|sheath|noclutter|researchui|display|dummy|unarmed|club|staff|baton|tomahawk|shuriken|knuckles|pickaxe|chainsaw|boomerang|dart|crossbow',name):
        return False
    return bool(re.search('dagger|knife|knives|tanto',name))

def weapons(plugin):
    with plugin.open('rb') as f, mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
        def walk(i,end,inside=False):
            while i+24<=end:
                tag,size,flags=struct.unpack_from('<4sII',m,i)
                stop=i+size+(0 if tag==b'GRUP' else 24)
                if stop<=i or stop>end: raise ValueError('invalid record size')
                if tag==b'GRUP':
                    if inside or m[i+8:i+12]==b'WEAP':
                        yield from walk(i+24,stop,True)
                elif tag==b'WEAP' and not flags&0x20:
                    data=m[i+24:stop]
                    if flags&0x40000: data=zlib.decompress(data[4:])
                    j=0
                    fields={}
                    while j+6<=len(data):
                        key,n=struct.unpack_from('<4sH',data,j)
                        j+=6
                        if key==b'XXXX':
                            n,key=struct.unpack_from('<I4s',data,j)
                            j+=10
                        if key in (b'EDID',b'MODL'):
                            fields[key]=data[j:j+n].split(b'\0')[0].decode('utf8','replace')
                        j+=n
                    editor=fields.get(b'EDID','')
                    path=fields.get(b'MODL','')
                    if path and allowed(editor,path):
                        yield editor,normalized(path)
                i=stop
        yield from walk(0,len(m))

def assets(roots,paths):
    # Inputs are ordered low to high priority. Loose assets override archives.
    found={}
    for root in roots:
        for archive in sorted(root.glob('*.ba2')):
            with archive.open('rb') as f:
                if f.read(12)[8:]!=b'GNRL': continue
            for _,name,*addr in vk.ba2.iter_names(archive):
                key=name.lower().replace('\\','/')
                if key in paths: found[key]=(archive,addr)
    for key in paths:
        for root in reversed(roots):
            file=root/key
            if file.is_file():
                found[key]=(file,None)
                break
    return {key:vk.ba2.extract_one(file,*addr) if addr else file.read_bytes()
            for key,(file,addr) in found.items()}

def parts(buf):
    doc=vk.m.NifFile(buf)
    seen=set()
    def visit(idx,world):
        if idx in seen or not 0<=idx<len(doc.blocks):return
        seen.add(idx)
        kind,body=doc.blocks[idx]
        if not (kind.endswith('Node') or kind=='BSGeometry'):return
        name,pos=vk.m._av_header(body)
        label=doc.strings[name].lower() if 0<=name<len(doc.strings) else ''
        if struct.unpack_from('<I',body,pos)[0]&1 or re.search('collision|scabbard|sheath|bladeeffect|trailfx',label): return
        v=np.array(struct.unpack_from('<13f',body,pos+4))
        local=np.eye(4)
        local[:3,3]=v[:3]
        local[:3,:3]=v[3:12].reshape(3,3)*v[-1]
        world=world@local
        if kind=='BSGeometry':
            size=struct.unpack_from('<I',body,pos+125)[0]
            if size>len(body)-pos-129:raise ValueError('unsupported geometry '+label)
            link=body[pos+129:pos+129+size].decode().lower().replace('\\','/').removeprefix('geometries/')
            if not link or ':' in link or any(i in ('','.','..') for i in link.split('/')):
                raise ValueError('invalid geometry path')
            yield 'geometries/'+link.removesuffix('.mesh')+'.mesh',world
        else:
            count=struct.unpack_from('<I',body,pos+60)[0]
            if count>len(doc.blocks):raise ValueError('invalid child count')
            for child in struct.unpack_from('<%di'%count,body,pos+64):yield from visit(child,world)
    return list(visit(0,np.eye(4)))

def assemble(nodes,geometry):
    chunks=[]
    for file,transform in nodes:
        buf=geometry[file]
        n=struct.unpack_from('<I',buf,4)[0]
        f=np.frombuffer(buf,'<u2',n,8).astype(int).reshape(-1,3)
        scale,_,nv=struct.unpack_from('<fII',buf,8+2*n)
        v=np.frombuffer(buf,'<i2',3*nv,20+2*n).reshape(-1,3)*(scale/32767.)
        if not len(f): continue
        if f.max()>=nv:raise ValueError('invalid indices')
        chunks.append(vk.trimesh.Trimesh(v,f,process=False).apply_transform(transform))
    if not chunks:raise ValueError('no visible geometry')
    mesh=vk.trimesh.util.concatenate(chunks)
    # Put the longest axis along flight, and the thin edge along X for voxel erosion.
    order=np.argsort(mesh.extents)
    rotation=np.eye(4)
    rotation[:3,:3]=np.eye(3)[order]
    rotation[0,:3]*=np.linalg.det(rotation[:3,:3])
    mesh.apply_transform(rotation)
    if not np.isfinite(mesh.vertices).all() or mesh.extents[2]<=0:raise ValueError('invalid bounds')
    return mesh

def build(roots):
    candidates={}
    for root in roots:
        if not root.is_dir():raise FileNotFoundError(root)
        for plugin in sorted(root.iterdir()):
            if plugin.suffix.lower() not in ('.esm','.esp','.esl') or plugin.name.lower()=='starfield.esm':continue
            for editor,path in weapons(plugin):
                candidates[path]=(plugin.name,editor)
    nifs=assets(roots,{'meshes/'+path for path in candidates})
    shapes={}
    for path in candidates:
        try: shapes[path]=parts(nifs['meshes/'+path])
        except (KeyError,ValueError,IndexError,struct.error) as error:print('Skip',path,error)
    geometry=assets(roots,{file for nodes in shapes.values() for file,_ in nodes}) if shapes else {}
    rows=[]
    for path,nodes in sorted(shapes.items()):
        key='mod_'+hashlib.sha256(path.encode()).hexdigest()[:24]
        plugin,editor=candidates[path]
        try:
            row=vk.bake(key,assemble(nodes,geometry))
        except (ValueError,KeyError,AssertionError,IndexError,struct.error) as error:
            print('Skip',path,type(error).__name__,error)
            continue
        label=re.sub(r'(?<=[a-z])(?=[A-Z])',' ',editor or PurePosixPath(path).stem).replace('_',' ')
        row.update(path=path,plugin=plugin,editor=editor,label=label+' ('+Path(plugin).stem+')')
        rows.append(row)
        print(editor,row['wall'],row['cavity'],flush=True)
    dest=vk.OUT/REGISTRY
    dest.parent.mkdir(parents=True,exist_ok=True)
    vk.m.dump(dest,rows)
    print(len(rows),'patterns staged in',dest)
    return rows

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('roots',nargs='+',type=Path,help='Unpacked mod roots or merged Data, low to high priority')
    build(parser.parse_args().roots)
