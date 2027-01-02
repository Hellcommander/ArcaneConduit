"""Author independent native NP systems beside the visible links. Stage only."""
import math
import struct
from pathlib import Path
import creature_collision as cc

nc = cc.nc
PREFIX = "ARC_NP_"


def verify(blob, radius, mass):
    tf = nc.Tagfile(blob)
    base, count = cc._item(tf, "hknpSphereShape")
    assert count == 1 and abs(struct.unpack_from("<f", blob, base+32)[0]-radius)<1e-6
    name = "hknpPhysicsSystemData::bodyCinfoWithAttachment"
    base, count = cc._item(tf, name)
    ti = next(i for i, *_ in tf.items[1:] if tf.type_name(i)==name)
    def field(key, fmt):
        return struct.unpack_from("<"+fmt, blob, base+tf.field(ti,key).offset)
    assert count == 1 and field("motionType","B")== (2,)
    assert field("collisionFilterInfo","I")== (520,)
    assert field("position","3f")== (0,0,0)
    assert abs(field("mass","f")[0]-mass)<1e-6


def stage(path, dest, donor):
    nif = nc.NifFile(path.read_bytes())
    root = nc.Node.parse(nif.blocks[0][1])
    # Allow regeneration from our installed output. Only trim our own append-only triples.
    prefix = next((i for i,s in enumerate(nif.strings) if s.startswith(PREFIX)),None)
    if prefix is not None:
        assert all(s.startswith(PREFIX) for s in nif.strings[prefix:])
        n = len(nif.strings)-prefix
        first = len(nif.blocks)-3*n
        assert root.children[-n:]==list(range(first,len(nif.blocks),3))
        for i in root.children[-n:]:
            assert [k for k,b in nif.blocks[i:i+3]]==["NiNode","bhkNPCollisionObject","bhkPhysicsSystem"]
            assert struct.unpack_from("<I",nif.blocks[i][1])[0]==prefix+(i-first)//3
        del root.children[-n:], nif.blocks[first:], nif.strings[prefix:]
    assert not any(t.startswith("bhk") for t,_ in nif.blocks)
    links = {}
    for i in root.children:
        k,b = nif.blocks[i]
        if k!="BSGeometry":
            continue
        name = nif.strings[struct.unpack_from("<I",b)[0]]
        if not name.startswith(("Links_", "Seg_", "Joint_")) or name=="Seg_00":
            continue
        assert struct.unpack_from("<13f",b,20)==(0,0,0,1,0,0,0,1,0,0,0,1,1)
        x,y,z,r = struct.unpack_from("<4f",b,76)
        assert 0<r<1 and name not in links
        links[name] = ((x,y,z),r)
    if not links:
        return 0
    start = len(nif.blocks)
    for name,(pos,r) in links.items():
        spacing = min((math.dist(pos,p) for key,(p,*_) in links.items() if key!=name),default=.1)
        radius = min(r*.47, spacing*.40, .061 if name=="Seg_Head" else .035)
        assert .002<radius<.1,(path,name,radius)
        mass = min(.25,max(.008, 2000*radius**3))
        idx = len(nif.blocks)
        node = nc.Node(struct.pack("<I",nif.string(PREFIX+name)),[],
                       struct.pack("<iI13f",-1,14,*pos,1,0,0,0,1,0,0,0,1,1),-1,[])
        nif.blocks.append(("NiNode",node.encode()))
        root.children.append(idx)
        cc.attach(nif,idx,cc.sphere_system(donor,radius,mass))
        links[name]=(pos,r,radius,mass)
    nif.blocks[0]=("NiNode",root.encode())
    out=nc.NifFile(nif.encode())
    assert out.encode()==nif.encode()
    for i,(name,(pos,_,radius,mass)) in enumerate(links.items()):
        idx=start+3*i
        node=nc.Node.parse(out.blocks[idx][1])
        assert node.collision==idx+1 and struct.unpack_from("<3f",node.middle,8)==pos
        assert out.strings[struct.unpack("<I",node.head)[0]]==PREFIX+name
        assert struct.unpack("<iHii",out.blocks[idx+1][1])==(idx,128,idx+2,0)
        verify(bytes(out.blocks[idx+2][1][4:]),radius,mass)
    dest.parent.mkdir(parents=True,exist_ok=True)
    dest.write_bytes(out.encode())
    print(path.name,len(links))
    return len(links)


if __name__=="__main__":
    base=Path("Data/Meshes/ArcaneConduit")
    dest=Path("Build/ChainBodies/Data")
    donor=next(bytes(b[4:]) for t,b in cc._donor().blocks if t=="bhkPhysicsSystem" and b"hknpSphereShape" in b)
    paths=[base/f"weap_magitech_{w}.nif" for w in ("chain","flail","nunchaku","rope","whip")]
    paths+=sorted((base/"ArendethD2").glob("d2_fx_chm_*.nif"))
    print("Validated dynamic bodies:",sum(stage(p,dest/p.relative_to("Data"),donor) for p in paths))
