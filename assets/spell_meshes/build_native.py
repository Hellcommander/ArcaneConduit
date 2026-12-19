"""Build original spell art in isolation. Uses the installed routing tables read-only."""
from pathlib import Path
import sys, re, json, struct, hashlib, zlib, subprocess
from PIL import Image
P = Path(__file__).resolve().parent
sys.path.insert(0, str(P/'original_jobs'))
from base import G, D, convert, donor, NifFile, texture_pipeline, material_links, np, tm, mc
from nif_collision import read_mesh
from plugin_doc import PluginDocument
import ba2_pack

OUT = G/'Build/SpellMeshClean'
stage = OUT/'Data'
art = 'ArcaneConduit'
png = OUT/'png'
png.mkdir(exist_ok=True, parents=True)
refs = json.loads((P/'original_jobs/references.json').read_text())
mapping = dict(zip('arcane_anchor_swing flail_core spectral_needle chain_link electric_charge groundburst arcing_bolt magnetic_twister mini_twister reflect_energy shadow_vortex shrinkwarp storm catch_projectile surface_ride_board'.split(),
                   'fx_anchor_swing fx_flail_core proj_spectral_needle fx_chain_link fx_electric_charge fx_groundburst proj_arcing_bolt fx_magnetic_twister fx_mini_twister fx_reflect_energy fx_shadow_vortex fx_shrinkwarp fx_storm fx_catch_projectile fx_surface_ride'.split()))
assert set(mapping.values()) == {r['stem'] for r in refs}
mapping.update({name:'fx_'+name for name in ('end_hook','repair_corrupted','repair_mutated','repair_rupture')})
def save(rel, data):
    f = stage/rel
    f.parent.mkdir(parents=True,exist_ok=True)
    f.write_bytes(data)

def unit(a):
    return a / np.maximum(np.linalg.norm(a,axis=1,keepdims=True),1e-14)

def packed_vertices(path):
    """Read this exporter's unskinned V2 layout, including tangent handedness."""
    data = path.read_bytes()
    version,size = struct.unpack_from('<II',data)
    scale,weights,count = struct.unpack_from('<fII',data,8+size*2)
    assert version==2 and scale>0 and weights==0
    indices = np.frombuffer(data,'<u2',size,8).reshape(-1,3)
    offset = 20+size*2
    streams = [np.frombuffer(data,'u1',count*6,offset).reshape(count,6)]
    offset += count*6
    for length in (count,0,0,count,count):
        assert struct.unpack_from('<I',data,offset)[0]==length
        offset += 4
        if length:
            streams.append(np.frombuffer(data,'u1',length*4,offset).reshape(length,4))
            offset += length*4
    return np.hstack(streams),indices

def compact(path):
    # Preserve triangle order, meshlet boundaries and culling data. Only
    # identical packed attributes may share an index across UV/hard seams.
    rows,indices = packed_vertices(path)
    unique,inv = np.unique(rows,axis=0,return_inverse=True)
    if len(unique)==len(rows):
        return path,len(rows)
    faces = inv.reshape(-1)[indices].astype('<u2')
    data = path.read_bytes()
    header = 8+indices.nbytes
    tail = bytearray(data[header+12+rows.nbytes+20:])
    weights,lods,num = struct.unpack_from('<3I',tail)
    assert weights==lods==0 and num
    groups = np.frombuffer(tail,'<u4',4*num,12).reshape(-1,4)
    start = offset = 0
    for group in groups:
        count,base,size,tri = map(int,group)
        assert count==3*size and base==tri==3*start
        used = len(np.unique(faces[start:start+size]))
        group[:2] = used,offset
        offset += used
        start += size
    assert start==len(faces)
    output = bytearray(data[:8])+faces.tobytes()+data[header:header+8]
    for lo,hi in ((0,6),(6,10),(0,0),(0,0),(10,14),(14,18)):
        output += struct.pack('<I',len(unique) if hi else 0)
        output += unique[:,lo:hi].tobytes()
    output += tail
    h = hashlib.sha1(b'ConduitArt2'+output).hexdigest()
    dest = path.parents[1]/h[:20]/(h[20:]+'.mesh')
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_bytes(output)
    result,idx = packed_vertices(dest)
    assert np.array_equal(result[idx],rows[indices])
    path.unlink()
    return dest,len(result)

def geometry(m):
    # Starfield is Z-up. UVs from trimesh use a lower-left origin.
    tri = m.triangles.copy()
    uv = m.visual.uv[m.faces].copy()
    uv[:,:,1] = 1-uv[:,:,1]
    e = tri[:,1:]-tri[:,0:1]
    normal = np.cross(e[:,0],e[:,1])
    good = np.linalg.norm(normal,axis=1)>1e-11
    normal = unit(normal[good])
    uv, tri, e = uv[good],tri[good],e[good]
    delta = uv[:,1:]-uv[:,0:1]
    det = delta[:,0,0]*delta[:,1,1]-delta[:,0,1]*delta[:,1,0]
    u = e[:,0]*delta[:,1,1,None]-e[:,1]*delta[:,0,1,None]
    bad = (np.abs(det)<1e-10)|(np.linalg.norm(u,axis=1)<1e-10)
    u[bad] = np.cross(np.eye(3)[np.argmin(abs(normal[bad]),axis=1)],normal[bad])
    u = unit(u)*np.where(det<0,-1,1)[:,None]
    t = np.column_stack([u,np.where(det<0,0,3)]).repeat(3,axis=0)
    v,uv,n = tri.reshape(-1,3),uv.reshape(-1,2),normal.repeat(3,axis=0)
    assert len(v) and len(v)<65536 and all(np.isfinite(x).all() for x in (v,uv,n,t))
    faces = np.arange(len(v)).reshape(-1,3)
    h = hashlib.sha1(b'ConduitArt1'+b''.join(x.astype('<f4').tobytes() for x in (v,uv,n,t))).hexdigest()
    key = h[:20]+'\\'+h[20:]
    f = stage/'Geometries'/(key+'.mesh')
    f.parent.mkdir(parents=True,exist_ok=True)
    info = convert(f,v,faces,uv,n,t)
    assert info.ok and info.triangle_count==len(faces) and info.vertex_count==len(v),info
    f,count = compact(f)
    key = str(f.relative_to(stage/'Geometries').with_suffix(''))
    raw = json.loads(mc.ImportMeshAsJson(str(f)))
    assert raw['meshlets'] and len(raw['meshlets'])==len(raw['culldata'])
    points,idx = read_mesh(f)
    assert len(points)==count and len(idx)==len(faces) and idx.max()<len(points) and np.isfinite(points).all()
    assert np.max(np.abs(points.min(0)-v.min(0)))<.001
    assert np.max(np.abs(points.max(0)-v.max(0)))<.001
    low,high=points.min(0),points.max(0)
    center=(low+high)/2
    radius=np.linalg.norm(points-center,axis=1).max()+.0005
    return key,(*center,radius,*center,*((high-low)/2+.0002)),faces.size,count

def model(src,stem):
    scene=tm.load(P/src/(src+'.glb'),process=False,force='scene')
    nif=donor('fx_ally')
    node,geo,bsx,shader,extra=nif.blocks
    assert [x[0] for x in nif.blocks]==['NiNode','BSGeometry','BSXFlags','BSLightingShaderProperty','NiIntegerExtraData']
    assert len(geo[1])==189 and len(node[1])==84
    nif.strings[3]=str(Path('Materials')/art/'Original'/(stem+'.mat'))
    mid=material_links.material_id(nif.strings[3])
    child_ids=[]
    nif.blocks=[node,bsx]
    for name in sorted(scene.graph.nodes_geometry):
        matrix,mesh=scene.graph[name]
        m=scene.geometry[mesh].copy()
        m.apply_transform(tm.transformations.rotation_matrix(np.pi/2,[1,0,0])@matrix)
        key,bounds,index_count,count=geometry(m)
        i=len(nif.blocks)
        child_ids.append(i)
        b=bytearray(geo[1])
        struct.pack_into('<I',b,0,len(nif.strings))
        nif.strings.append(name)
        struct.pack_into('<I',b,8,i+2)
        struct.pack_into('<10f',b,76,*bounds)
        struct.pack_into('<I',b,120,i+1)
        struct.pack_into('<II',b,129,index_count,count)
        b[145:186]=key.encode()
        nif.blocks.extend([(geo[0],b),shader,(extra[0],struct.pack('<II',4,mid))])
    root=bytearray(node[1][:76])
    struct.pack_into('<I',root,8,1)
    root+=struct.pack('<I',len(child_ids))+struct.pack('<%dI'%len(child_ids),*child_ids)
    nif.blocks[0]=(node[0],root)
    raw=nif.encode()
    parsed=NifFile(raw)
    assert parsed.encode()==raw and len(parsed.blocks)==2+3*len(child_ids)
    for i in child_ids:
        b=parsed.blocks[i][1]
        assert parsed.strings[struct.unpack_from('<I',b)[0]] in scene.graph.nodes_geometry
        assert struct.unpack_from('<I',b,120)[0]==i+1
        assert struct.unpack_from('<I',b,8)[0]==i+2
        assert (stage/'Geometries'/(b[145:186].decode()+'.mesh')).is_file()
    save(Path('Meshes')/art/(stem+'.nif'),raw)
    return raw,scene

formats={'c':('BC7_UNORM_SRGB',99),'n':('BC5_UNORM',83),'e':('BC4_UNORM',80),'r':('BC4_UNORM',80)}
def material(src,stem):
    import PIL.ImageOps
    def image(layer):
        return Image.open(P/src/f'{src}_{layer}.png').convert('RGB')
    color,normal,emission=map(image,['baseColor','normal','emissive'])
    # The energy material takes an opacity mask. Keep non-emissive metal visible.
    mask=emission.convert('L')
    tint=np.array(emission.resize((32,32)),float).mean((0,1))
    tint=np.maximum(.1,tint/max(tint.max(),1))
    green=PIL.ImageOps.invert(normal.getchannel('G'))
    normal.putalpha(255)
    normal=Image.merge('RGB',(normal.getchannel('R'),green,normal.getchannel('B')))
    layers={'c':color,'n':normal,'e':mask.point(lambda x:150+x*.41),'r':mask.point(lambda x:136-x*.3)}
    for k,v in layers.items():
        v.save(png/f'{stem}_{k}.png')
    template=(P.parent/'SpellVisuals/energy.template').read_text()
    for i,obj in enumerate(json.loads(template)['Objects']):
        old=obj.get('ID')
        if old:
            template=template.replace(old,'res:%08X:'%zlib.crc32(('original_'+stem).encode()+bytes([i]))+':'.join(old.split(':')[2:]))
    for layer,k in zip(['color','normal','rough','opacity_energy'],'cnre'):
        template=template.replace('conduit_v3_'+layer+'.dds','Original\\\\'+stem+'_'+k+'.dds')
    data=json.loads(template.replace('conduit_v3',stem))
    filename=Path('Materials')/art/'Original'/(stem+'.mat')
    data['Filename']=str(filename)
    for obj in data['Objects']:
        for comp in obj.get('Components',[]):
            fields=comp['Data']
            if 'FirstLayerTint' in fields:
                fields['FirstLayerTint']['Data']['Value']['Data'].update({k:f'{v:.5f}' for k,v in zip('xyz',tint)})
            if 'MaterialOverallAlpha' in fields:
                fields['MaterialOverallAlpha']='0.60' if 'twister' in stem or 'vortex' in stem else '0.91'
    save(filename,json.dumps(data,indent=2).encode())

def textures():
    target=stage/'Textures'/art/'Original'
    target.mkdir(exist_ok=True,parents=True)
    for src,stem in mapping.items():
        material(src,stem)
    for k,(fmt,dxgi) in formats.items():
        names=[f'{s}_{k}' for s in mapping.values()]
        with (OUT/f'tex-{k}.log').open('w') as log:
            subprocess.run([str(texture_pipeline.texconv_exe()),'-nologo','-nogpu','-y','-dx10','-m','0','-f',fmt,*(['-srgb','-bc','q'] if k=='c' else []),'-o',str(target),*[s+'.png' for s in names]],cwd=png,stdout=log,stderr=subprocess.STDOUT,check=True)
        for name in names:
            b=(target/(name+'.dds')).read_bytes()
            assert b[:4]==b'DDS ' and struct.unpack_from('<I',b,128)[0]==dxgi
            assert struct.unpack_from('<I',b,28)[0]==max(struct.unpack_from('<II',b,12)).bit_length()
        print('verified',k,len(names),flush=True)

def routes():
    packed={k.lower().replace('\\','/'):v for k,v in ba2_pack.read(D/'ArcaneConduit_SpellVisuals - Main.ba2')}
    records=PluginDocument.load(D/'ArcaneConduit_SpellVisuals.esm').by_edid()
    ini=(D/'SFSE/Plugins/ArcaneConduit_BoltLooks.ini').read_text(encoding='utf-8-sig')
    spells=(D/'SFSE/Plugins/ArcaneConduit.ini').read_text(encoding='utf-8-sig')
    manifest={}
    def route(stem,path,edid,world=False):
        assert re.fullmatch(r'ArcaneConduit\\Runes\\[hs][0-9a-f]{12}\.nif',path)
        rel=Path('Meshes')/path
        assert rel.as_posix() not in manifest
        old=packed[rel.as_posix().lower()]
        assert old==(G/'Build/SpellVisuals/Data'/rel).read_bytes(),path
        nif=NifFile((stage/'Meshes'/art/(stem+'.nif')).read_bytes())
        scale=1.
        if not world:
            # Match the packed round envelope, independent of flight tuning.
            radius=struct.unpack_from('<f',NifFile(old).blocks[1][1],88)[0]
            points=np.vstack([read_mesh(stage/'Geometries'/(b[145:186].decode()+'.mesh'))[0]
                              for t,b in nif.blocks if t=='BSGeometry'])
            rotation=np.eye(3)
            if stem=='proj_spectral_needle':
                rotation=np.array([[1,0,0],[0,0,1],[0,-1,0]])
            points=points@rotation.T
            center=(points.min(0)+points.max(0))/2
            scale=radius/np.linalg.norm(points-center,axis=1).max()
            assert .01<scale<8
            for t,b in nif.blocks:
                if t=='BSGeometry':
                    struct.pack_into('<13f',b,20,*(-scale*center),*rotation.flatten(),scale)
        save(rel,nif.encode())
        manifest[rel.as_posix()]={'editorID':edid,'model':stem,'scale':float(scale),
                                'packed_sha256':hashlib.sha256(old).hexdigest()}
    for ref in refs:
        if not ref['catalog_id']:
            continue
        edid='Arc_Spell_'+ref['catalog_id']
        path,=re.findall('^'+edid+r'=([^|]+)\|',ini,re.M)
        route(ref['stem'],path,edid)
        if ref['stem'] in ('fx_flail_core','fx_mini_twister'):
            haz,=re.findall('^.*?='+edid+r'\|[^|]*\|([^|]+)\|',spells,re.M)
            rec=records[haz]
            assert rec.signature==b'HAZD'
            route(ref['stem'],rec.sub(b'MODL').rstrip(b'\0').decode(),haz,True)
    assert len(manifest)==14
    (OUT/'routes.json').write_text(json.dumps(manifest,indent=2))

def verify(folder):
    ids=set()
    for stem in mapping.values():
        mat=folder/'Materials'/art/'Original'/(stem+'.mat')
        data=json.loads(mat.read_text())
        for obj in data['Objects']:
            if 'ID' in obj:
                assert obj['ID'] not in ids
                ids.add(obj['ID'])
        for k in formats:
            tex=Path('Textures')/art/'Original'/f'{stem}_{k}.dds'
            assert (folder/tex).is_file() and str(tex) in mat.read_text().replace('\\\\','\\')
    for f in (stage/'Meshes').rglob('*.nif'):
        nif=NifFile((folder/f.relative_to(stage)).read_bytes())
        node=nif.blocks[0][1]
        num=struct.unpack_from('<I',node,76)[0]
        assert num and len(nif.blocks)==2+3*num
        assert (folder/nif.strings[3]).is_file()
        for i in struct.unpack_from(f'<{num}I',node,80):
            assert [t for t,b in nif.blocks[i:i+3]]==['BSGeometry','BSLightingShaderProperty','NiIntegerExtraData']
            b=nif.blocks[i][1]
            assert struct.unpack_from('<I',nif.blocks[i+2][1],4)[0]==material_links.material_id(nif.strings[3])
            mesh=folder/'Geometries'/(b[145:186].decode()+'.mesh')
            pts,faces=read_mesh(mesh)
            assert struct.unpack_from('<II',b,129)==(faces.size,len(pts))
            center=np.array(struct.unpack_from('<3f',b,76))
            assert np.linalg.norm(pts-center,axis=1).max()<=struct.unpack_from('<f',b,88)[0]+1e-6
    files={f.relative_to(stage).as_posix():hashlib.sha256(f.read_bytes()).hexdigest() for f in stage.rglob('*') if f.is_file()}
    for n,h in files.items():
        assert hashlib.sha256((folder/n).read_bytes()).hexdigest()==h,n
    (OUT/'files.json').write_text(json.dumps(files,indent=2))
    print('Verified',len(files),'files in',folder)

if __name__=='__main__':
    if not __debug__:
        raise RuntimeError('Requires assertions enabled')
    if '--verify-live' in sys.argv:
        verify(D)
    else:
        if '--routes-only' not in sys.argv:
            for src,stem in mapping.items():
                model(src,stem)
            if '--reuse-textures' in sys.argv:
                previous = G/'Build/SpellMeshIntegration'
                for name,digest in json.loads((previous/'files.json').read_text()).items():
                    if name.startswith(('Materials/','Textures/')):
                        data=(previous/'Data'/name).read_bytes()
                        assert hashlib.sha256(data).hexdigest()==digest
                        save(name,data)
            else:
                textures()
        routes()
        verify(stage)

