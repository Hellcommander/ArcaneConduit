"""Trace world assets using the packed models that win in the game."""
from routes import root,out,ini,entries,inputs,PluginDocument
from material_links import Nif,material_id
import ba2_pack as ba
import struct,collections,hashlib,json,re,csv
def norm(name):return name.lower().replace('\\','/').removeprefix('data/')
def texture_names(path):
    with path.open('rb') as f:
        magic,ver,kind,count,offset=struct.unpack('<4sI4sIQ',f.read(24))
        assert magic==b'BTDX' and kind==b'DX10'
        f.seek(offset)
        for i in range(count):
            yield norm(f.read(struct.unpack('<H',f.read(2))[0]).decode('latin1'))
def audit():
    records,_,_=inputs()
    records.update(PluginDocument.load(out/'World/ArcaneConduit_SpellVisuals.esm').by_edid())
    files={}
    textures=set()
    for folder,stem in [(root/'Data','ArcaneConduit'),(out/'Packed','ArcaneConduit_SpellVisuals')]:
        files.update({norm(k):v for k,v in ba.read(folder/(stem+' - Main.ba2'))})
        textures.update(texture_names(folder/(stem+' - Textures.ba2')))
    lines=(out/'World'/ini.relative_to(root/'Data')).read_bytes().splitlines()
    report=[]
    systems=set()
    import psfx_decode as pd,psfx_encode as pe
    from casting import cast_path,jobs
    for job in jobs():
        shader=records['Arc_EFSH_Cast_'+job['id']]
        path=cast_path(job['tag'])
        assert shader.signature==b'EFSH' and pe.ptcl_paths(pd.decode_blob(shader.sub(b'PTCL'))[0])==[path]
        assert path not in systems and files[norm(path)].startswith(b'BETH')
        systems.add(path)
    print(len(systems),'cast systems resolved')
    for _,key,h in entries(lines):
        path=norm('meshes/'+records[h].sub(b'MODL').rstrip(b'\0').decode())
        b=files[path]
        nif=Nif(b)
        mat,=nif.materials()
        assert struct.pack('<I',material_id(mat)) in b,key
        name=norm(mat)
        source=next((p/name for p in [out/'Data',root/'Data'] if (p/name).is_file()),None)
        data=json.loads(source.read_bytes() if source else files[name])
        maps=[norm(c['Data']['FileName']) for o in data['Objects'] for c in o.get('Components',[]) if c['Type'].endswith('MRTextureFile') and c['Data'].get('FileName')]
        geoms=re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',b)
        assert geoms,key
        geomhash=hashlib.sha256()
        for g in geoms:
            geom='geometries/'+norm(g.decode())+'.mesh'
            m=files.get(geom)
            if m is None:m=(root/'Data'/geom).read_bytes()
            n=struct.unpack_from('<I',m,4)[0]
            start=20+2*n
            nv=struct.unpack_from('<I',m,start-4)[0]
            geomhash.update(m[start:start+nv*6])
        particles=re.findall(rb'(?i)particles[^\x00]*?\.psfx',records[h].sub(b'PTCL') or b'')
        assert len(particles)==2,key
        for p in particles:
            asset=norm(p.decode())
            assert asset not in systems and files[asset].startswith(b'BETH'),key
            systems.add(asset)
        report.append([key,h,path,geomhash.hexdigest(),name,'|'.join(norm(p.decode()) for p in particles),'|'.join(maps),'|'.join(m for m in maps if m not in textures)])
    with (out/'world-audit.csv').open('w',newline='') as f:
        w=csv.writer(f)
        w.writerow(['Spell','Hazard','Model','Position hash','Material','Particle','Textures','Absent from texture archives'])
        w.writerows(report)
    print(len(report),'rows', [len(set(col)) for col in zip(*report)])
    print('missing',sum(bool(x[-1]) for x in report),'no maps',sum(not x[-2] for x in report))
    print([(x[0],x[-1][:90]) for x in report if x[-1]][:4])
    assert all(len(set(col))==len(report) for col in list(zip(*report))[:5])
    assert all(x[-2] and not x[-1] for x in report)
if __name__=='__main__':audit()
