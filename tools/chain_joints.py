"""Build jointed link systems from installed link shapes and Starfield's constraint schema. Stage only."""
from pathlib import Path
import struct as st, copy, sys, math, hashlib, json
import nif_collision as nc
from plugin_doc import PluginDocument
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'PluginForge'))
from pforge import audit
live=root/'Data'
feed_only='--feed-only' in sys.argv
out=root/('Build/ChainCoupled/Data' if feed_only else 'Build/ChainJoints/Data')
base=Path('Meshes/ArcaneConduit')
manifest={}
def emit(path,data):
    dest=out/path
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_bytes(data)
    manifest[str(path)]=[hashlib.sha256((live/path).read_bytes()).hexdigest() if (live/path).exists() else None,hashlib.sha256(data).hexdigest()]
def system(n):
    return nc.Tagfile(bytes(next(b for k,b in n.blocks if k=='bhkPhysicsSystem')[4:]))
arc=live/'Starfield - Meshes01.ba2'
entry=next(e for e in nc.ba2.iter_names(arc,('meshes/setdressing/interactivehavok/',)) if e[1].endswith('/ih_ind_ceilingchaina_01.nif'))
t=system(nc.NifFile(nc.ba2.extract_one(arc,*entry[2:])))
def payload(tag,j):
    i,f,o,c=tag.items[j]
    off=tag.data_start+o
    return bytearray(tag.blob[off:off+c*tag.size_of(i)])
assert t.type_name(t.items[12][0])=='hkpRagdollConstraintData'
assert t.type_name(t.items[5][0])=='hknpConstraintCinfo'
assert not any(t.items[12][2]<=x<t.items[12][2]+480 for x in t.patch_offsets)
def build(shapes,points):
    w=nc.TagWriter()
    size=len(points)
    def add(name,data,count=1,flags=16):
        ti=t.type(name)
        assert len(data)==t.size_of(ti)*count,(name,len(data),count)
        return w.add(ti,flags,data,count)
    def ptr(name,item,off,to):w.ptr(t.type(name),item,off,to)
    s=shapes[0]
    assert all(x.sdk==t.sdk and x.patch_offsets=={24,40,56,304,424,556} for x in shapes)
    add('hknpPhysicsSystemData',payload(t,1))
    add('hknpMaterial',payload(s,2),1,32)
    add('hknpMotionProperties',payload(s,3),1,32)
    body='hknpPhysicsSystemData::bodyCinfoWithAttachment'
    add(body,b''.join(payload(x,4) for x in shapes),size,32)
    ci=payload(t,5)[40:]
    assert len(ci)==40
    add('hknpConstraintCinfo',ci*(size-1),size-1,32)
    for j,name in enumerate(['hknpMaterial','hknpMotionProperties',body,'hknpConstraintCinfo']):
        ptr('hkArray<'+name+', hkContainerHeapAllocator>',1,24+j*16,j+2)
    for j,x in enumerate(shapes):
        sphere=add('hknpSphereShape',payload(x,5))
        vertex=add('hkFloat3',payload(x,7),1,32)
        mass=add('hknpRefMassDistribution',payload(x,6))
        ptr('hkRelArray<hkFloat3>',sphere,60,vertex)
        ptr('hkRefPtr<hknpShape>',4,192*j,sphere)
        ptr('hkRefPtr<hknpRefMassDistribution>',4,192*j+120,mass)
    for j,(a,b) in enumerate(zip(points,points[1:])):
        # Both endpoint frames start in the same orientation. The shared
        # pivot lies midway between centers in the two local NiNode spaces.
        atom=payload(t,12)
        for off,sign in [(64,-1),(128,1)]:
            st.pack_into('<16f',atom,off,1,0,0,0,0,1,0,0,0,0,1,0,*[sign*(y-x)*.5 for x,y in zip(a,b)],0)
        joint=add('hkpRagdollConstraintData',atom)
        st.pack_into('<II',w.items[4][2],40*j+8,j+1,j)
        ptr('hkRefPtr<hkpConstraintData>',5,40*j,joint)
    raw=w.build(t.sdk,t.type_section)
    check=nc.Tagfile(raw)
    assert len(check.patch_offsets)==4+size*3+size-1
    assert check.items[4][3]==size and check.items[5][3]==size-1
    for j in range(size):
        q=payload(check,4)
        assert q[j*192+40]==2 and st.unpack_from('<I',q,j*192+16)[0]==520
        for field,src in [(0,5),(120,6)]:
            ref=st.unpack_from('<Q',q,j*192+field)[0]
            assert payload(check,ref)[:60]==payload(shapes[j],src)[:60]
        if not j:continue
        ref,u,v=st.unpack_from('<QII',payload(check,5),40*(j-1))
        assert (u,v)==(j,j-1)
        blob=payload(check,ref)
        pivots=[[p+d for p,d in zip(points[i],st.unpack_from('<3f',blob,o))] for i,o in [(u,112),(v,176)]]
        assert math.dist(*pivots)<1e-5
    return st.pack('<I',len(raw))+raw
def attach(n,nodes,shapes):
    points=[st.unpack_from('<3f',nc.Node.parse(n.blocks[i][1]).middle,8) for i in nodes]
    blob=build(shapes,points)
    sysid=len(n.blocks)+1
    for j,i in enumerate(nodes):
        node=nc.Node.parse(n.blocks[i][1])
        node.collision=len(n.blocks)
        n.blocks[i]=('NiNode',node.encode())
        n.blocks.append(('bhkNPCollisionObject',st.pack('<iHii',i,128,sysid,j)))
        if j==0:n.blocks.append(('bhkPhysicsSystem',blob))
    data=n.encode()
    chk=nc.NifFile(data)
    assert chk.encode()==data and system(chk).blob==blob[4:]
    for j,i in enumerate(nodes):
        idx=nc.Node.parse(chk.blocks[i][1]).collision
        assert st.unpack('<iHii',chk.blocks[idx][1])==(i,128,sysid,j)
    return data
paths=list((live/base).glob('weap_magitech*.nif'))+list((live/base/'ArendethD2').glob('d2_fx_chm_*.nif'))
for path in sorted(paths if not feed_only else []):
    n=nc.NifFile(path.read_bytes())
    shapes=[nc.Tagfile(bytes(b[4:])) for k,b in n.blocks if k=='bhkPhysicsSystem']
    if not shapes:continue
    nodes=[j for j,(k,b) in enumerate(n.blocks) if k=='NiNode' and n.strings[st.unpack_from('<I',b)[0]].startswith('ARC_NP_')]
    if len(shapes)==1 and len(nodes)>1:
        assert shapes[0].items[5][3]==len(nodes)-1
        continue
    assert len(nodes)==len(shapes)>1 and nodes==list(range(len(n.blocks)-3*len(nodes),len(n.blocks),3))
    rootnode=nc.Node.parse(n.blocks[0][1])
    assert rootnode.children[-len(nodes):]==nodes
    parts=[n.blocks[i] for i in nodes]
    del n.blocks[nodes[0]:]
    nodes=list(range(len(n.blocks),len(n.blocks)+len(parts)))
    n.blocks.extend(parts)
    rootnode.children[-len(nodes):]=nodes
    n.blocks[0]=('NiNode',rootnode.encode())
    data=attach(n,nodes,shapes)
    assert [b for k,b in nc.NifFile(data).blocks if k=='BSGeometry']==[b for k,b in n.blocks if k=='BSGeometry']
    emit(path.relative_to(live),data)
    print(path.name,len(nodes),'bodies',len(nodes)-1,'joints')

esm=Path('ArcaneConduit_SpellVisuals.esm')
doc=PluginDocument.load(live/esm)
before={r.form_id:r.encode() for r in doc.iter_records()}
template=doc.by_edid()['Arc_ACTI_ChainLink']
new=[]
jobs=[(6,cm,0xfe000fee-j) for j,cm in enumerate([12,16,22,30,41,55,74,100,135,182,246])]
if feed_only: jobs=[]
jobs.extend((count,12,0xfe000fe0+count-2) for count in range(2,6))
for count,cm,fid in jobs:
    half=(count-1)*.5
    pitch=cm*.01
    n=nc.NifFile((live/base/'fx_chain_physical.nif').read_bytes())
    shape=system(n)
    rootnode=nc.Node.parse(n.blocks[0][1])
    rootnode.collision=-1
    rootnode.children=[]
    geom=n.blocks[2:8]
    del n.blocks[2:]
    for k in range(count):
        idx=len(n.blocks)
        rootnode.children.append(idx)
        node=nc.Node(st.pack('<I',n.string('ARC_Span_'+str(k))),[],st.pack('<iI13f',-1,14,0,(k-half)*pitch,0,1,0,0,0,1,0,0,0,1,1),-1,[idx+1,idx+4])
        n.blocks.append(('NiNode',node.encode()))
        for kind,b in geom:
            piece=bytearray(b)
            if kind=='BSGeometry':
                for off in [8,120]:
                    ref=st.unpack_from('<I',b,off)[0]
                    assert ref in (3,4,6,7)
                    st.pack_into('<I',piece,off,idx+1+ref-2)
            n.blocks.append((kind,piece))
    n.blocks[0]=('NiNode',rootnode.encode())
    path=base/(f'fx_chain_joint_{cm}.nif' if count==6 else f'fx_chain_feed_{count}.nif')
    emit(path,attach(n,rootnode.children,[shape]*count))
    print(path,count,'native bodies',count-1,'verified joints')
    key=f'Arc_ACTI_ChainJoint{cm}' if count==6 else f'Arc_ACTI_ChainFeed{count}'
    if key in doc.by_edid():
        assert doc.by_edid()[key].form_id==fid
        continue
    assert fid not in before
    r=copy.deepcopy(template)
    r.form_id=fid
    r._raw=r._raw_payload=None
    r.set_sub(b'EDID',key.encode()+b'\0')
    r.set_sub(b'MODL',str(path.relative_to('Meshes')).encode()+b'\0')
    extent=pitch*half+.09
    r.set_sub(b'OBND',st.pack('<6f',-.09,-extent,-.09,.09,extent,.09))
    r.sync()
    new.append(r)
if new:
    assert doc.inject_records(new)==len(new)
    doc.sync_hedr()
    doc.save(out/esm)
    after=PluginDocument.load(out/esm)
    records={x.form_id:x.encode() for x in after.iter_records()}
    ids={x.form_id for x in new}
    assert records.keys()==before.keys()|ids and all(records[i]==v for i,v in before.items())
    issues=[x.text for x in audit.run(out/esm) if x.formid in ids or (x.edid or '').startswith(('Arc_ACTI_ChainJoint','Arc_ACTI_ChainFeed'))]
    assert not issues,issues
    emit(esm,(out/esm).read_bytes())
    print(len(before),'original records unchanged,',len(ids),'new jointed span records passed audit')
(out.parent/'manifest.json').write_text(json.dumps(manifest,indent=2))
