"""Clustered arcane arrows and capacitor shells. Reuse original D2R UVs and existing Starfield materials."""
import hashlib
import meshes as m
import build_spellart as art

def build():
    out=m.ROOT/"Build/ABFinish"
    stage=out/"Data"
    folder=stage/"Meshes"/m.ART
    for path in (folder,out/"reports"):
        path.mkdir(exist_ok=True,parents=True)
    original=m.STAGE
    m.STAGE=stage
    try:
        for name,stem,copies,radius,scale in (
            ("prism","ab_arrow",3,.065,.86),
            ("capacitor","ab_shell",4,.09,.64)):
            mod="AmazonArcaneBallistics"
            base=m.ROOT/"Data"/"Meshes"/m.ART/("d2_fx_"+stem+".nif")
            nif=m.NifFile(base.read_bytes())
            material=next(k for k in nif.strings if k.lower().endswith(".mat"))
            assert (m.ROOT/"Data"/material).is_file()
            source=m.D/mod/"hd/vfx/meshes"/"ab"/(stem+"_lod0.model")
            v,uv,n,t,f=m.load_model(source,"vfx")
            np=m.np
            v*=scale
            if name!="guard": v[:,2]-=v[:,2].min()
            if len(f)>1500:
                # Weld close vertices on a 3D grid, keep a source UV and basis
                # for each survivor. Cull collapsed and duplicate facets.
                cells=np.rint((v-v.min(0))/np.maximum(np.ptp(v,axis=0),1e-6)*[14,14,12])
                _,ix,remap=np.unique(cells,axis=0,return_index=True,return_inverse=True)
                v,uv,n,t=(x[ix] for x in (v,uv,n,t))
                f=remap.reshape(-1)[f]
                a,b,c=v[f].transpose(1,0,2)
                f=f[np.linalg.norm(np.cross(b-a,c-a),axis=1)>1e-10]
                f=f[np.unique(np.sort(f,axis=1),axis=0,return_index=True)[1]]
                assert len(f)>32
            petals=[]
            for i in range(copies):
                angle=i*2*np.pi/copies
                x,y=np.cos(angle),np.sin(angle)
                rot=np.array([[x,y,0],[-y,x,0],[0,0,1]])
                tangent=t.copy()
                tangent[:,:3]=t[:,:3]@rot
                petals.append(((v+[0,radius,(.035 if name=="prism" else .018)*(i%2)])@rot,uv,n@rot,tangent,f+i*len(v)))
            arrays=[np.vstack(group) for group in zip(*petals)]
            key,bounds,index_count,count=m.export_geo(arrays,arrays[-1])
            # Retain only one visible surface. No breakable nodes for a temporary static.
            node,bsx,geo,shader,extra=nif.blocks[:5]
            assert geo[0]=="BSGeometry" and len(key)==41
            root=bytearray(node[1][:76])+m.struct.pack("<II",1,2)
            surface=bytearray(geo[1])
            m.struct.pack_into("<10f",surface,76,*bounds)
            m.struct.pack_into("<II",surface,129,index_count,count)
            surface[145:186]=key.encode()
            nif.blocks=[(node[0],root),bsx,(geo[0],surface),shader,extra]
            raw=nif.encode()
            assert m.NifFile(raw).encode()==raw
            target=folder/("d2_fx_ab_"+name+".nif")
            target.write_bytes(raw)
            m.dump(out/"reports"/(name+".json"),dict(source=str(source),vertices=count,
                triangles=index_count//3,mesh=key,material=material,sha256=hashlib.sha256(raw).hexdigest()))
            print(name,count,index_count//3)
    finally:
        m.STAGE=original

if __name__=="__main__":
    build()
