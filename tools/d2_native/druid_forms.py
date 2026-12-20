"""Stage six player-form records on the live CK master and skin the original air body."""
import copy, hashlib, json, struct
import numpy as np
from scipy.spatial import cKDTree
import meshes as m
import actor_hitboxes as ah
from plugin_doc import PluginDocument

base=m.ROOT/"Data"
out=m.ROOT/"Build/DruidForms/Data"
thorn=m.ROOT/"Build/Thornblight/GraphBuild/Release/Data"
esm="ArcaneConduit.esm"
body="Actors/ACLivingGale/Mesh/ACLivingGale_Body/ACLivingGale_Body.nif"

def weight_offset(blob):
    o=8+2*struct.unpack_from("<I",blob,4)[0]
    _,wpv,n=struct.unpack_from("<fII",blob,o)
    pos=o+12+n*6
    for _ in range(5):
        pos+=4+4*struct.unpack_from("<I",blob,pos)[0]
    assert struct.unpack_from("<I",blob,pos)[0]==wpv*n
    return o,pos,wpv,n

def skin():
    nif=m.NifFile((base/"Meshes/Actors/FogWisp/Mesh/FogWisp_Body/FogWisp_Body.nif").read_bytes())
    old=(base/ah.mesh_paths(nif)[0]).read_bytes()
    points,_=ah.read_skinned_mesh(old)
    _,at,wpv,num=weight_offset(old)
    assert wpv==8
    weights=np.frombuffer(old,"<u2",num*16,at+4).reshape(num,8,2)
    names=ah._skin_names(nif.blocks[5][1])
    assert weights[:,:,0].max()<len(names)
    arrays=m.load_model(m.D/"DruidBaromancy/bodies/hd/character/enemy/brm_airelemental/torso_lod0.model","character")
    m.STAGE=out
    key,_,indices,count=m.export_geo(arrays,arrays[-1])
    raw=out/"Geometries"/(key+".mesh")
    v,f=m.read_mesh(raw)
    buf=bytearray(raw.read_bytes())
    o,pos,w,n=weight_offset(buf)
    assert w==0 and n==len(v)==count
    # Match normalized surface locations and blend the four closest skin samples.
    mapped=(v-v.min(0))/np.ptp(v,axis=0)*np.ptp(points,axis=0)+points.min(0)
    dist,near=cKDTree(points).query(mapped,k=4)
    scale=1/np.maximum(dist,.001)**2
    influence=np.zeros((n,len(names)))
    np.add.at(influence,(np.arange(n)[:,None,None],weights[near,:,0]),weights[near,:,1]*scale[:,:,None])
    top=np.argsort(-influence)[:,:8]
    values=np.take_along_axis(influence,top,axis=1)
    packed=np.rint(65535*values/values.sum(1)[:,None]).astype(int)
    packed[:,0]+=65535-packed.sum(1)
    assert packed.min()>=0 and packed.max()<=65535
    struct.pack_into("<I",buf,o+4,8)
    buf[pos:pos+4]=struct.pack("<I",8*n)+np.stack([top,packed],axis=2).astype("<u2").tobytes()
    restored,dom=ah.read_skinned_mesh(bytes(buf))
    assert np.allclose(restored,v,atol=.0001) and np.array_equal(dom,top[np.arange(n),packed.argmax(axis=1)])
    digest="d2ac"+hashlib.sha256(buf).hexdigest()[:36]
    key=digest[:20]+"\\"+digest[20:]
    dst=out/"Geometries"/(key+".mesh")
    dst.parent.mkdir(parents=True,exist_ok=True)
    dst.write_bytes(buf)
    kind,geo=nif.blocks[1]
    geo=bytearray(geo)
    assert geo[149:190].decode() in ah.mesh_paths(nif)[0]
    geo[149:190]=key.encode()
    struct.pack_into("<II",geo,133,indices,count)
    nif.blocks[1]=(kind,geo)
    nif.strings[1]="ACLivingGale_Body"
    nif.strings[3]=r"Materials\ArcaneConduit\ArendethD2\d2_body_brm_airelemental.mat"
    nif.blocks[4]=(nif.blocks[4][0],struct.pack("<II",4,m.material_links.material_id(nif.strings[3])))
    # Include the new vertex cloud in each bone's culling sphere.
    kind,data=nif.blocks[7]
    data=bytearray(data)
    for j in range(len(names)):
        selected=v[((top==j)&(packed>0)).any(1)]
        if not len(selected): continue
        off=4+68*j
        rot=np.asarray(struct.unpack_from("<9f",data,off+16)).reshape(3,3)
        local=selected@rot+struct.unpack_from("<3f",data,off+52)
        center=local.mean(0)
        struct.pack_into("<4f",data,off,*center,np.linalg.norm(local-center,axis=1).max()+.002)
    nif.blocks[7]=(kind,data)
    path=out/"Meshes"/body
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_bytes(nif.encode())
    check=m.NifFile(path.read_bytes())
    assert check.encode()==path.read_bytes() and (out/ah.mesh_paths(check)[0]).is_file()
    print("Gale",n,"vertices",len(f),"triangles",len(set(dom)),"dominant bones")
    return [path,dst]

def records():
    doc=PluginDocument.load(base/esm)
    original={r.form_id:r.encode() for r in doc.iter_records()}
    prior=PluginDocument.load(thorn/esm)
    entries={r.form_id:r for r in prior.iter_records()}
    added=[entries[0xFE000FD0+i] for i in range(3)]
    for i,suffix in enumerate(("Race_FogWisp","ARMA_FogWispBody","ARMO_Skin_FogWisp")):
        r=copy.deepcopy(doc.by_edid()["Arc_"+suffix])
        r._raw=r._raw_payload=None
        r.form_id=0xFE000FD8+i
        r.set_sub(b"EDID",(("Arc_Race_ACLivingGale","Arc_ARMA_ACLivingGale","Arc_ARMO_ACLivingGale")[i]+"\0").encode())
        if i!=1:r.set_sub(b"FULL",b"Living Gale\0")
        if i==0:
            r.set_sub(b"DESC",b"Living Gale\0")
            r.set_sub(b"WNAM",struct.pack("<I",0xFE000FDA))
            r.subs[:]=[s for s in r.subs if s.tag not in (b'KWDA',b'KSIZ')]
        else:
            r.set_sub(b"RNAM",struct.pack("<I",0xFE000FD8))
            if i==1:r.set_sub(b"MOD2",body.replace("/","\\").encode()+b"\0")
            else:r.set_sub(b"MODL",struct.pack("<I",0xFE000FD9))
        r.sync()
        added.append(r)
    for r in added:
        if r.form_id in original:
            assert original[r.form_id]==r.encode(),r.editor_id
        else:
            assert r.editor_id not in doc.by_edid()
    fresh=[r for r in added if r.form_id not in original]
    assert doc.inject_records(fresh)==len(fresh)
    doc.sync_hedr()
    doc.save(out/esm)
    saved=PluginDocument.load(out/esm)
    after={r.form_id:r for r in saved.iter_records()}
    assert len(after)==len(original)+len(fresh)
    assert all(after[k].encode()==v for k,v in original.items())
    assert saved.tes4_rec.flags==doc.tes4_rec.flags
    for first in (0xFE000FD0,0xFE000FD8):
        for i,links in enumerate(({b'WNAM':2},{b'RNAM':0},{b'RNAM':0,b'MODL':1})):
            row=after[first+i]
            subs={s.tag:s.data for s in row.subs}
            for tag,offset in links.items(): assert struct.unpack("<I",subs[tag])[0]==first+offset
            for tag in ([b'ANAM',b'NAM5',b'NAM6',b'DNAM',b'SAPT'] if not i else [b'MOD2'] if i==1 else []):
                path=subs[tag].rstrip(b'\0').decode()
                assert any((root/"Meshes"/path).exists() for root in (out,base,thorn)),path
            print(hex(row.form_id),row.editor_id)
    print(len(original),"unchanged",len(fresh),"added")
if __name__=="__main__":
    paths=skin()
    records()
    (out.parent/"assets.json").write_text(json.dumps([f.relative_to(out).as_posix() for f in paths]))
    (out.parent/"base.sha256").write_text(hashlib.sha256((base/esm).read_bytes()).hexdigest())
