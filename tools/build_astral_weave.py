"""Build the optional Astral Weave visual plugin and extract the render triangles for C++."""
from pathlib import Path
import hashlib
import re
import struct
import numpy as np
from nif_collision import NifFile, Node, read_mesh
from sfform import stat, ligh, LIGH_DAT2
from sfplugin import write_flat_plugin, iter_records, validate_plugin, read_tes4

ac = Path(__file__).resolve().parents[1]
data = ac.parent / "Data"
stage = ac.parent / "Build/Weave/astral-surface/Data"
source = ac / "MadScience/plugins/ArcaneConduit/src"


def model(name):
    return NifFile((data / "Meshes/ArcaneConduit" / (name+".nif")).read_bytes())


def geometry():
    # Keep the UV seams, index order and meshlet of the native render shard.
    shard = model("fx_shardball")
    kind, block = shard.blocks[15]
    assert kind == "BSGeometry" and shard.strings[struct.unpack_from("<i",block)[0]] == "Shard_00"
    path = re.search(rb"[a-f0-9]{20}\\[a-f0-9]{20}",block)[0].decode()
    donor = data / "geometries" / (path+".mesh")
    v, f = read_mesh(donor)
    buf = bytearray(donor.read_bytes())
    assert len(buf)==588 and v.shape==(22,3) and f.shape==(16,3)
    assert struct.unpack_from("<II",buf)==(2,48)
    # Quantize the lower ring first. Exact 1:8 taper keeps split quads planar.
    xyz=[]
    for x,y,z in v:
        unit = np.array([x,y])/np.hypot(x,y)
        angle = round(np.arctan2(x,y)*5/(2*np.pi))*2*np.pi/5
        xy = np.rint(np.array([np.sin(angle),np.cos(angle)])*2047).astype(int)
        assert np.dot(xy,unit)>2040
        xyz.append([*(xy if z>1.4 else 8*xy),24576 if z>1.4 else -12288])
    struct.pack_into("<f",buf,104,2.)
    buf[116:248]=np.array(xyz,dtype="<i2").tobytes()
    def bounds(v):
        return (v.max(0)+v.min(0))/2,(v.max(0)-v.min(0))/2
    center,extent=bounds(v)
    assert np.allclose(struct.unpack_from("<6f",buf,len(buf)-24),[*center,*extent],atol=.0002)
    center,extent=bounds(np.asarray(xyz)*2/32767)
    struct.pack_into("<6f",buf,len(buf)-24,*center,*extent)
    digest=hashlib.sha256(buf).hexdigest()
    key=digest[:20]+"\\"+digest[20:40]
    output=stage/"geometries"/(key+".mesh")
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_bytes(buf)
    verts,faces=read_mesh(output)
    unique,indices=np.unique(verts,axis=0,return_inverse=True)
    tri=indices.reshape(-1)[faces]
    assert len(unique)==10
    edges={}
    for i,j,k in tri:
        for a,b in ((i,j),(j,k),(k,i)):
            edges[a,b]=edges.get((a,b),0)+1
        n=np.cross(unique[j]-unique[i],unique[k]-unique[i])
        assert np.linalg.norm(n)>1e-5
        if n@unique[i]<0: n=-n
        assert np.max((unique-unique[i])@n)<1e-10 and n@unique[i]>0
    assert all(count==1 and edges.get((b,a))==1 for (a,b),count in edges.items())
    def rows(items):
        return ",\n".join("\t\t{"+",".join(map(str,row.tolist()))+"}" for row in items)
    header="""// Generated from the staged BSGeometry render buffer by tools/build_astral_weave.py.
#pragma once
#include "WeaveMesh.h"
namespace ARC::WeaveSurface
{
    inline constexpr std::array<WeaveSpatial::Point,10> vertices{{
%s
    }};
    inline constexpr std::array<WeaveMesh::Face,16> faces{{
%s
    }};
}
"""%(rows(unique),rows(tri))
    dest=source/"WeaveGeometry.h"
    if not dest.exists() or dest.read_text()!=header:
        dest.write_text(header,encoding="utf8")
    return key,center,extent


def build():
    key,c,e=geometry()
    records=[]
    for i,(name,material) in enumerate([("Cryonic","fx_cold_spiral"),("Ember","fx_flamelance"),("Crystal","fx_shardball")]):
        nif=model("fx_flamelance")
        root=Node.parse(nif.blocks[0][1])
        root.children=[2]
        nif.blocks[0]=("NiNode",root.encode())
        # Detach the donor's hidden collision shape. No Havok body or native damage.
        donor=model(material)
        shader,extra=donor.blocks[-2:]
        assert shader[0]=="BSLightingShaderProperty" and extra[0]=="NiIntegerExtraData"
        nif.strings[6]=donor.strings[struct.unpack_from("<i",shader[1])[0]]
        nif.blocks[7]=(extra[0],struct.pack("<i",5)+extra[1][4:])
        for slot in (1,2):
            b=bytearray(nif.blocks[slot][1])
            assert b[145:186].count(b"\\")==1
            b[145:186]=key.encode()
            struct.pack_into("<II",b,129,48,22)
            struct.pack_into("<10f",b,76,*c,np.linalg.norm(e),*c,*e)
            nif.blocks[slot]=("BSGeometry",b)
        nif.strings[2]="Weave"+name
        rel="ArcaneConduit\\Weave\\"+name+".nif"
        path=stage/"Meshes"/rel
        path.parent.mkdir(parents=True,exist_ok=True)
        path.write_bytes(nif.encode())
        check=NifFile(path.read_bytes())
        assert Node.parse(check.blocks[0][1]).children==[2] and key.encode() in check.blocks[2][1]
        for _,block in check.blocks[1:3]:
            assert struct.unpack_from("<B4I",block,128)==(1,48,22,64,41)
            assert block[145:186]==key.encode() and block[186:]==bytes(3)
        assert (data/nif.strings[6]).is_file(),nif.strings[6]
        records.append(stat("Arc_Weave_"+name,0xfe000800+i,model=rel))
    lights=[
            ("Glow",2.2,320,6200),("Pulse",3.8,1050,6200),
            ("Coal",1.25,95,1800),("Blaze",3.0,560,2350),
            ("Cinder",1.7,175,1950),("Flare",2.35,340,2150),("Inferno",3.6,840,2550)]
    for i,(name,radius,lumens,temp) in enumerate(lights):
        records.append(ligh("Arc_Weave_"+name,0xfe000803+i,radius=radius,lumens=lumens,
                            temperature=temp,near_clip=.04,period=1.,intensity_amp=0.,movement_amp=0.))
    esm=stage/"AstralWeave.esm"
    write_flat_plugin(esm,masters=["Starfield.esm"],records=records,is_esm=True,small=True,
                      author="MadScience",next_object_id=0x80a,group_order=["LIGH","STAT"])
    assert read_tes4(esm).masters==["Starfield.esm"]
    assert {r.form_id for r in iter_records(esm,{b"STAT",b"LIGH"})}==set(range(0xfe000800,0xfe00080a))
    decoded={r.form_id:LIGH_DAT2.unpack(r.sub(b"DAT2")) for r in iter_records(esm,{b"LIGH"})}
    for i,(name,radius,lumens,temp) in enumerate(lights):
        actual=decoded[0xfe000803+i]
        assert actual["temperature"]==temp and actual["lumens"]==lumens and abs(actual["radius"]-radius)<1e-5, name
    print(validate_plugin(esm))
    print("Verified 3 models, 7 lights, 16 faces",key)


if __name__=="__main__":
    build()
