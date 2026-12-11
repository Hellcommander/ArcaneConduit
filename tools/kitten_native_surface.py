"""Stage the kitten's skinned game mesh with the approved GLB's corner normals and UVs."""
import argparse
import hashlib
import json
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

import numpy as np

import kitten_mk_bake as bake
import anim_textdata
import sfpaths
from smooth_mesh_normals import _pack, _unit
from sf_mesh_weights import check


def authored_corners(art, pos, tris):
    path = art / "creature_rigs/RoboKitten_Body.glb"
    points, src_tris, uv = bake.read_glb(path)
    idx = bake.correspondence(pos, tris, points @ bake.NATIVE_TO_GLB.T, src_tris)
    raw = path.read_bytes()
    size = struct.unpack_from("<I", raw, 12)[0]
    doc = json.loads(raw[20:20+size])
    slot = doc["meshes"][0]["primitives"][0]["attributes"]["NORMAL"]
    acc = doc["accessors"][slot]
    view = doc["bufferViews"][acc["bufferView"]]
    assert acc["componentType"] == 5126 and acc["type"] == "VEC3" and not view.get("byteStride")
    nrm = np.frombuffer(raw, "<f4", 3*acc["count"], 28+size+view.get("byteOffset",0)+acc.get("byteOffset",0))
    return uv[idx], (nrm.reshape(-1,3) @ bake.NATIVE_TO_GLB.T)[idx]


def mesh(art):
    path = sfpaths.DATA / bake.BODY_MESH
    data = path.read_bytes()
    layout = check(data)
    pos, tris, _ = bake.read_mesh(path)
    uv, normals = authored_corners(art, pos, tris)
    n = len(pos)
    prefix = 8 + 2*tris.size
    xyz = np.frombuffer(data, "<i2", 3*n, prefix+12).reshape(n,3)
    sections = []
    at = prefix+12+6*n
    for _ in range(5):
        count = struct.unpack_from("<I",data,at)[0]
        assert count in (0,n)
        sections.append(np.frombuffer(data,"<u4",count,at+4))
        at += 4+4*count
    _, uv2, color, old_normal, old_tangent = sections
    weights = np.frombuffer(data,"<u2",layout["n_weights"]*2,layout["weights_at"]+4).reshape(n,-1).copy()
    # Zero-weight palette entries do not influence the vertex.
    weights[:,::2][weights[:,1::2]==0] = 0
    qnorm = _pack(_unit(normals.reshape(-1,3)),old_normal[tris].ravel())
    p = pos[tris]
    e1,e2 = p[:,1]-p[:,0],p[:,2]-p[:,0]
    du,dv = uv[:,1]-uv[:,0],uv[:,2]-uv[:,0]
    det = du[:,0]*dv[:,1]-du[:,1]*dv[:,0]
    rawt = (e1*dv[:,1,None]-e2*du[:,1,None])*np.sign(det)[:,None]
    # Smooth tangents across corners with the same skin, UV, normal and parity.
    def packed(a):return np.ascontiguousarray(a).reshape(tris.size,-1).view('u1').reshape(tris.size,-1)
    parity = np.sign(det).repeat(3).astype('i1')
    values=[xyz[tris],uv.astype('<f2'),qnorm,weights[tris],parity]
    for stream in (uv2,color):
        if len(stream): values.append(stream[tris])
    keys=np.ascontiguousarray(np.concatenate([packed(v) for v in values],axis=1))
    _, first, remap=np.unique(keys.view(np.dtype((np.void,keys.shape[1]))).ravel(),return_index=True,return_inverse=True)
    remap=remap.ravel()
    # Store by first use, preserving cache locality of the original meshlet-ordered triangles.
    order=np.argsort(first); inverse=np.argsort(order); first=first[order]; faces=inverse[remap].reshape(-1,3)
    original=tris.ravel()[first]; new_count=len(first)
    assert new_count < n and new_count < 65536
    N=normals.reshape(-1,3)[first]; T=np.zeros_like(N)
    np.add.at(T,faces.ravel(),np.repeat(_unit(rawt),3,axis=0))
    T-=N*(N*T).sum(1)[:,None]
    bad=np.linalg.norm(T,axis=1)<1e-7
    if np.any(bad):
        v=N[bad];axis=np.eye(3)[np.argmin(np.abs(v),axis=1)];T[bad]=np.cross(v,axis)
    u32=lambda v:struct.pack('<I',v)
    out=bytearray(data[:8]+faces.astype('<u2').tobytes()+data[prefix:prefix+8]+u32(new_count)+xyz[original].tobytes())
    for stream in (uv.astype('<f2').reshape(-1,2)[first],uv2[original] if len(uv2) else uv2,
                   color[original] if len(color) else color,qnorm[first],_pack(_unit(T),old_tangent[original])):
        out+=u32(len(stream))+stream.tobytes()
    out+=u32(new_count*layout['wpv'])+weights[original].tobytes()
    at=layout['weights_end']
    assert struct.unpack_from('<I',data,at)[0]==0
    clusters=struct.unpack_from('<I',data,at+4)[0]
    groups=np.frombuffer(data,'<u4',clusters*4,at+8).reshape(-1,4)
    end=at+8+16*clusters
    assert struct.unpack_from('<I',data,end)[0]==clusters and end+4+24*clusters==len(data)
    cull=np.frombuffer(data,'u1',clusters*24,end+4).reshape(-1,24)
    groups_out=[]; bounds=[]; vo=io=tri=0
    for j,group in enumerate(groups):
        segment=faces[tri:tri+group[2]];tri+=len(segment)
        while len(segment):
            take=len(segment)
            while len(np.unique(segment[:take]))>96:take-=1
            nv=len(np.unique(segment[:take]))
            groups_out.append((nv,vo,take,io));bounds.append(cull[j])
            vo+=nv;io+=(take*3+3)&~3;segment=segment[take:]
    assert tri==len(tris)
    out+=u32(0)+u32(len(bounds))+np.array(groups_out,'<u4').tobytes()+u32(len(bounds))+np.array(bounds,'u1').tobytes()
    check(out)
    assert np.array_equal(xyz[original][faces],xyz[tris])
    assert np.array_equal(weights[original][faces],weights[tris])
    assert np.array_equal(uv.astype('<f2').reshape(-1,2)[first][faces],uv.astype('<f2'))
    print(f'{len(tris)} triangles: {n} -> {new_count} vertices; {len(data)} -> {len(out)} bytes')
    return bytes(out),n,new_count


def stage(art):
    blob, old_n, new_n = mesh(art)
    old = str(bake.BODY_MESH.with_suffix('')).split('geometries'+chr(92))[-1].encode()
    new = old[:-20]+hashlib.sha256(blob).hexdigest()[:20].encode()
    geo=Path("geometries")/(new.decode()+".mesh")
    target=sfpaths.STAGE/geo
    target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(blob)
    # Start with the native armor palette and attachment data of the actual installed bodies.
    archive=sfpaths.DATA/'ArcaneConduit_RoboKitten - Main.ba2'
    bodydir='meshes/actors/robokitten/mesh/robokitten_body/'
    for _,name,o,p,u in anim_textdata.ba2.iter_names(archive,(bodydir,)):
        if not name.endswith('.nif'):continue
        body=anim_textdata.ba2.extract_one(archive,o,p,u)
        lod = re.search(rb'([\x00-\xff]{4})\x40\x00\x00\x00\x29\x00\x00\x00([0-9a-f]{20}\\[0-9a-f]{20})',body)
        if not lod or lod[2] not in (old,new):raise ValueError(name)
        assert struct.unpack('<I',lod[1])[0] in (old_n,new_n)
        body=body[:lod.start(1)]+struct.pack('<I',new_n)+body[lod.end(1):lod.start(2)]+new+body[lod.end(2):]
        (sfpaths.STAGE/name).write_bytes(body)
    matdir=Path('Materials/Actors/RoboKitten')
    texdir=Path('Textures/RoboKitten/RoboKitten_Body')
    with tempfile.TemporaryDirectory() as tmp:
        src=Path(tmp);dest=sfpaths.STAGE/texdir;dest.mkdir(parents=True,exist_ok=True)
        def convert(path,stem,fmt):
            png=src/(stem+'.png');shutil.copyfile(path,png)
            subprocess.run([str(sfpaths.location('texconv')),'-nologo','-nogpu','-y','-dx10','-f',fmt,'-o',str(dest),str(png)],check=True,stdout=subprocess.DEVNULL)
        for mark in ('','_MkII','_MkIII','_MkIV'):
            stem='RoboKitten_Body'+mark
            source=art/('astra_task2' if mark else 'astra_task1')/('RoboKitten_Body_color'+mark+'.png')
            convert(source,stem+'_color','BC7_UNORM_SRGB')
            rel=matdir/(stem+'.mat')
            mat=json.loads((sfpaths.DATA/rel).read_text(encoding='utf-8-sig'))
            slots=next(o['Components'] for o in mat['Objects'] if any(c['Type']=='BSMaterial::MRTextureFile' for c in o['Components']))
            slots[:]=[c for c in slots if not(c['Index']==2 and c['Type'] in ('BSMaterial::MRTextureFile','BSMaterial::TextureReplacement'))]
            metal='Data\\'+str(texdir/'RoboKitten_Body_metal.dds')
            slots.append({'Data':{'FileName':metal},'Index':2,'Type':'BSMaterial::MRTextureFile','Version':2})
            mat['Summary']['Layer1']['Textures']['Metalness'].update(File=metal,UseReplacement=False)
            (sfpaths.STAGE/rel).write_text(json.dumps(mat,indent='\t'))
        for kind in ('rough','metal'):
            convert(art/'astra_task1'/('RoboKitten_Body_'+kind+'.png'),'RoboKitten_Body_'+kind,'BC4_UNORM')
        shutil.copyfile(sfpaths.DATA/texdir/'RoboKitten_Body_normal.dds',dest/'RoboKitten_Body_normal.dds')
        subprocess.run([str(sfpaths.GAME_ROOT/'Tools/Archive2/Archive2.exe'),str(dest),
                        '-c='+str(src/'textures.ba2'),'-r='+str(sfpaths.STAGE),'-f=DDS'],check=True,stdout=subprocess.DEVNULL)
        shutil.copyfile(src/'textures.ba2',sfpaths.STAGE/'ArcaneConduit_RoboKitten - Textures.ba2')
    return geo

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('art',type=Path)
    print(stage(parser.parse_args().art))

