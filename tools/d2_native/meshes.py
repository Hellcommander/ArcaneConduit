"""Write supported external Starfield mesh v2, BSGeometry and native FLP sidecars."""
from source import *
sys.path.insert(0,str(AC/"assets/spell_meshes/original_jobs"))
from base import NifFile, donor, material_links, convert, mc, tm
from nif_collision import read_mesh
from nif_proxy import _av_header
import math
TEMPLATE=(ROOT/"Data/Meshes/ArcaneConduit/fx_ally.nif").read_bytes()
def unit(x):
    return x/np.maximum(1e-12,np.linalg.norm(x,axis=1)[:,None])

def load_model(p,kind):
    g=gp.granny.load(str(p))
    entries=gp._root_refs(g)("Meshes")
    groups=gp.load_meshes(str(p))
    assert len(entries)==len(groups)
    arrays=[];faces=[];offset=0
    for entry,(_,v,f) in zip(entries,groups):
        m=GrannyMesh.Mesh(g,*entry)
        uv=m._column("TextureCoordinates0",4,"<f2").astype(float)
        normals=m._column("Normal",4,np.int8)[:,:3].astype(float)
        tangent=m._column("Tangent",4,np.int8).astype(float)
        assert np.isfinite(uv).all() and len(v)==len(uv)
        arrays.append(np.column_stack([v,uv,normals,tangent]))
        faces.append(f+offset);offset+=len(v)
    x=np.vstack(arrays);f=np.vstack(faces)
    v=x[:,:3];uv=x[:,3:5];n=x[:,5:8];t=x[:,8:11]
    # D2R +Y up, -Y forward for some missiles. Starfield Z up, +Y forward.
    v-= (v.min(0)+v.max(0))*0.5
    axis=int(np.argmax(np.ptp(v,axis=0)))
    rot=np.array([[1,0,0],[0,0,1],[0,-1,0]])
    if kind=='vfx' and re.search('seed|shard|needle|bolt|arrow|dart|javelin|missile|spear|lance|quill|knife|dagger|splinter|knife|spine',p.stem):
        rot=[np.array([[0,1,0],[-1,0,0],[0,0,1]]),np.diag([-1,-1,1]),np.array([[1,0,0],[0,0,-1],[0,1,0]])][axis]
    v=v@rot;n=n@rot;t=t@rot
    size={"vfx":0.82,"character":1.75,"items":0.48}[kind]
    v*=size/np.ptp(v,axis=0).max()
    if kind=="character":v[:,2]-=v[:,2].min()
    a,b,c=v[f].transpose(1,0,2)
    cross=np.cross(b-a,c-a)
    keep=np.linalg.norm(cross,axis=1)>1e-12
    f=f[keep];cross=cross[keep]
    if not len(f):raise ValueError("no faces")
    n=unit(n)
    bad=np.linalg.norm(n,axis=1)<0.25
    if np.any(bad):
        fallback=np.zeros_like(v)
        for column in f.T:np.add.at(fallback,column,cross)
        n[bad]=unit(fallback[bad])
        n[np.linalg.norm(n,axis=1)<0.25]=[0,0,1]
    t=t-n*np.sum(t*n,axis=1)[:,None]
    bad=np.linalg.norm(t,axis=1)<0.01
    t[bad]=np.cross(np.eye(3)[np.argmin(abs(n[bad]),axis=1)],n[bad])
    t=np.column_stack([unit(t),np.where(x[:,11]<0,0,3)])
    return v,uv,n,t,f

def medium(stem):
    for name,terms in [('water','hyd_|flood|water|mistcolumn'),('ember','fire|ember|magma|flame|molten|hell|burn|solar|comet|ctk_'),('slush','cold|cryo|frost|hail|ice|snow|glaci'),('gel','slime|poison|acid|acd_|venom|blood|spore|toad|larva|sgm_|sludge'),('plasma','arc_|shock|storm|bolt|lightning|thunder|electr|spark|ab_|wm_'),('mist','wind|vortex|cyclone|cloud|brm_|gale|dust|twister|fog|rv_'),('iron','em_|rock|spike|stone|boulder|chain|armor|metal|blade|knife|sword|axe|akn_|chm_')]:
        if re.search(terms,stem):return name
    return 'prismatic_solvent'

def parts(v,f):
    # Partition the source surface once. Keep the innermost section and
    # distribute peripheral facets in contiguous angular sectors around it.
    xyz=v[f].mean(axis=1)
    span=np.ptp(v,axis=0)
    o=(v.max(0)+v.min(0))*.5
    q=(xyz-o)/np.maximum(span,1e-5)
    axes=np.argsort(span)
    dist=np.linalg.norm(q,axis=1)
    order=np.argsort(dist,kind='stable')
    cut=max(1,len(f)//3)
    yield "Core",f[order[:cut]]
    rim=order[cut:]
    if len(rim):
        angle=np.arctan2(q[rim,axes[-2]],q[rim,axes[-1]])
        rim=rim[np.argsort(angle,kind='stable')]
        sections=min(len(rim),max(3,min(7,len(f)//200)))
        for i,idx in enumerate(np.array_split(rim,sections)):
            yield ("Swell_Ring" if i==0 else "Shell_%02d"%(i-1)),f[idx]

def vessel(v):
    # Closed ellipsoid, revealed only when the core breaks.
    sphere=tm.creation.icosphere(subdivisions=1)
    u=sphere.vertices.copy()
    radii=np.maximum(0.012,np.ptp(v,axis=0)*.158)
    pos=(v.max(0)+v.min(0))*.5+u*radii
    norm=unit(u/radii)
    t=unit(np.cross(np.eye(3)[np.argmin(abs(norm),axis=1)],norm))
    return pos,.5+u[:,:2]*.29,norm,np.column_stack([t,np.full(len(t),3)]),sphere.faces.copy()

def export_geo(arrays,faces):
    ix,inv=np.unique(faces.ravel(),return_inverse=True)
    f=inv.reshape(-1,3)
    v,uv,n,t=[a[ix] for a in arrays[:4]]
    assert len(ix)<65536 and all(np.isfinite(a).all() for a in [v,uv,n,t])
    h='d2ac'+hashlib.sha256(b''.join(a.astype('<f4').tobytes() for a in [v,uv,n,t,f])).hexdigest()[:36]
    key=h[:20]+'\\'+h[20:]
    path=STAGE/'Geometries'/(key+'.mesh')
    path.parent.mkdir(parents=True,exist_ok=True)
    if not path.is_file():
        info=convert(path,v,f,uv,n,t)
        assert info.ok and info.triangle_count==len(f) and info.vertex_count==len(v),info
    points,idx=read_mesh(path)
    assert len(idx)==len(f) and len(points)==len(v) and idx.max()<len(points)
    assert np.max(abs(points.min(0)-v.min(0)))<.001 and np.max(abs(points.max(0)-v.max(0)))<.001
    low,high=points.min(0),points.max(0);center=(low+high)*.5
    bounds=(*center,np.linalg.norm(points-center,axis=1).max()+.0005,*center,*((high-low)*.5+.0002))
    return key,bounds,idx.size,len(points)

def model(stem,p,kind,mod):
    arrays=load_model(p,kind)
    v,uv,n,t,f=arrays
    sections = parts(v, f)
    chain = stem.startswith("d2_fx_chm_") and mod == "BarbarianChainMagic"
    if chain:
        from chain_forge import detail, inner_core, tune
        arrays, sections = detail(stem[10:], arrays)
        v,uv,n,t,f = arrays
    mat=medium(stem)
    nif=NifFile(TEMPLATE)
    node,geo,bsx,shader,extra=nif.blocks
    nif.strings[3]=str(Path('Materials')/ART/(stem+'.mat'))
    mid=material_links.material_id(nif.strings[3])
    nif.blocks=[node,bsx]
    children=[];segments=[]
    internal="Internal_"+mat.title().replace('_','')
    def add(name,arr,fs,hidden=False):
        key,bounds,index_count,count=export_geo(arr,fs)
        i=len(nif.blocks);children.append(i)
        b=bytearray(geo[1])
        struct.pack_into('<I',b,0,len(nif.strings));nif.strings.append(name)
        struct.pack_into('<I',b,8,i+2)
        struct.pack_into('<10f',b,76,*bounds)
        struct.pack_into('<I',b,120,i+1)
        struct.pack_into('<II',b,129,index_count,count)
        b[145:186]=key.encode()
        if hidden:b[_av_header(b)[1]]|=1
        nif.blocks.extend([(geo[0],b),shader,(extra[0],struct.pack('<II',4,mid))])
        record=dict(id=stem+'_'+name.lower(),node=name,mat=mat,group='hull',hp=8,leak=mat,impulse=2.5)
        record['break']='detach'
        if name=='Core':record.update(hp=24,crack=.55,drip=.75,swell=.15,absorb=mat,reveal=internal)
        if name=='Swell_Ring':record.update(group='ring',swell=.26,axis='all',absorb=mat)
        if hidden:record.update(group='core',hidden=1,compress=.3,hp=12,radius=22,**{'break':'hide'})
        if chain: tune(record)
        segments.append(record)
    for name,fs in sections:
        for i,chunk in enumerate(np.array_split(fs,math.ceil(len(fs)/21000))):
            add(name if not i else name+'_%02d'%i,arrays,chunk)
    inside=inner_core(arrays,sections[0][1]) if chain else vessel(v)
    add(internal,inside,inside[-1],True)
    root=bytearray(node[1][:76])
    struct.pack_into('<I',root,8,1)
    root+=struct.pack('<I',len(children))+struct.pack('<%dI'%len(children),*children)
    nif.blocks[0]=(node[0],root)
    raw=nif.encode();doc=NifFile(raw)
    assert doc.encode()==raw
    assert len(children)==len(set(r['node'] for r in segments))
    (STAGE/'Meshes'/ART/(stem+'.nif')).write_bytes(raw)
    dump(STAGE/SEG/(stem+'.flp.json'),dict(segments=segments))
    dump(OUT/'reports'/(stem+'.json'),dict(stem=stem,kind=kind,source=p.relative_to(D).as_posix(),mod=mod,triangles=len(f),nodes=[s['node'] for s in segments],bounds=[v.min(0).tolist(),v.max(0).tolist()],sha256=hashlib.sha256(raw).hexdigest()))

if __name__=='__main__':
    jobs=assets()
    errors=[]
    for i,(stem,args) in enumerate(jobs.items()):
        if len(sys.argv)>1 and stem not in sys.argv:continue
        if len(sys.argv)==1 and (OUT/'reports'/(stem+'.json')).exists():continue
        try:model(stem,*args)
        except Exception:
            print(stem,flush=True);traceback.print_exc();errors.append(stem)
            if len(errors)>5:break
        if i%25==0:print(i,stem,flush=True)
    print("errors",errors)
    if errors:sys.exit(1)
