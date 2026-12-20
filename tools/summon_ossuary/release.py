"""Build and verify the FluxOssuary override from FluxFliers."""
import struct,sys,zipfile,shutil,subprocess,json,zlib
from pathlib import Path
here=Path(__file__).resolve().parent
root=here.parents[2]
sys.path.insert(0,str(here.parent/'summon_anatomy'))
from package import geometry,archive,ba,sw,np,main
sys.path.insert(0,str(root/'ArcaneConduit/assets/ArcaneConstructs'))
wisp_names=['FluxSkeletonWarrior','FluxCrystalSkeleton']
species=wisp_names
base=root/'Build/FluxFliers'
out=root/'Build/FluxOssuary'
tex='FluxSummons - Textures.ba2'
def payloads(data):
    result={}
    mg,v,typ,count,nt=struct.unpack_from('<4sI4sIQ',data)
    assert (mg,v,typ)==(b'BTDX',2,b'DX10')
    p=32
    for i in range(count):
        s,=struct.unpack_from('<H',data,nt)
        k=data[nt+2:nt+2+s].decode().replace('\\','/').lower()
        assert k not in result
        nt+=2+s
        chunks,span,h,w,mips,fmt=struct.unpack_from('<BHHHBB',data,p+13)
        p+=24
        parts=[]
        for j in range(chunks):
            off,packed,raw,lo,hi,marker=struct.unpack_from('<QIIHHI',data,p)
            assert marker==0xbaadf00d and lo<=hi<mips
            block=data[off:off+(packed or raw)]
            block=zlib.decompress(block) if packed else block
            assert len(block)==raw
            parts.append((lo,hi,block))
            p+=span
        parts.sort()
        assert [m for lo,hi,_ in parts for m in range(lo,hi+1)]==list(range(mips))
        result[k]=(h,w,mips,fmt,b''.join(b for _,_,b in parts))
    return result
def build():
    with zipfile.ZipFile(base/'FluxFliers-MO2.zip') as z:files={k:z.read(k) for k in z.namelist()}
    (out/'baseline.ba2').write_bytes(files[tex])
    prev=payloads(files[tex])
    overlay=out/'overlay'
    updated={}
    for p in (out/'Textures/FluxGolemBake').glob('*.dds'):
        rel=p.relative_to(out)
        target=overlay/rel
        target.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(p,target)
        raw=p.read_bytes()
        k=rel.as_posix().lower()
        fmt=struct.unpack_from('<I',raw,128)[0]
        assert fmt==prev[k][3]
        updated[k]=(1024,1024,11,fmt,raw[148:])
    assert len(updated)==6
    for k in prev.keys()-updated.keys():
        target=overlay/k
        target.parent.mkdir(parents=True,exist_ok=True)
        # Use the staged header only. Baseline mip data comes from the input archive.
        header=(base/'overlay'/k).read_bytes()[:148]
        target.write_bytes(header+prev[k][-1])
    paths=[str(overlay/k) for k in sorted(prev)]
    target=out/tex
    target.unlink(missing_ok=True)
    subprocess.run([str(root/'Tools/Archive2/Archive2.exe'),','.join(paths),f'-c={target}',f'-r={overlay}','-f=DDS'],stdout=subprocess.DEVNULL)
    files[tex]=(out/tex).read_bytes()
    actual=payloads(files[tex])
    assert actual==prev|updated,(len(actual),[k for k,v in (prev|updated).items() if actual.get(k)!=v][:10])
    (out/'original.ba2').write_bytes(files[main])
    bank=dict(ba.read(out/'original.ba2'))
    stats={}
    for name in species:
        key,=[k for k in bank if k.endswith('\\'+name.lower()+'_body.nif')]
        old=geometry(bank[key])
        raw=(out/key).read_bytes()
        dst=geometry(raw)
        assert b'BSSkin::Instance' in raw and all(g in raw for g in [b'Head',b'Spine',b'Pelvis',b'L_Hand',b'R_Hand',b'L_Foot',b'R_Foot']) and dst not in bank
        mesh=(out/dst).read_bytes()
        layout=sw.check(mesh)
        nv=layout['n_verts']
        ni=struct.unpack_from('<I',mesh,4)[0]
        assert ni%3==0 and np.frombuffer(mesh,'<u2',ni,8).max()<nv<65536
        ww=np.frombuffer(mesh,'<u2',layout['n_weights']*2,layout['weights_at']+4).reshape(nv,-1,2)[:,:,1]
        assert np.max(abs(ww.sum(1,dtype=int)-65535))<=3
        bank[key]=raw
        assert not any(old[11:-5].encode() in v for k,v in bank.items() if k.endswith('.nif'))
        del bank[old]
        bank[dst]=mesh
        stats[name]=dict(vertices=nv,triangles=ni//3,blended=int(((ww>0).sum(1)>1).sum()))
    print(stats,flush=True)
    ba.write(list(bank.items()),out/main)
    assert not ba.check(out/main) and dict(ba.read(out/main))==bank
    files[main]=(out/main).read_bytes()
    archive(out/'FluxOssuary-MO2.zip',files)
    (out/'SkeletonQA.json').write_text(json.dumps(stats,indent=2))
    src={}
    for p in [*here.glob('*.py'),*out.glob('*.blend'),*out.glob('*.glb'),*out.glob('*.png'),*out.glob('*.json'),base/'FluxFliers-MO2.zip']:
        src[p.relative_to(root).as_posix()]=p.read_bytes()
    for name in species:
        p=root/'ArcaneConduit/assets/ArcaneConstructs'/(name[4:].lower()+'.json')
        src[p.relative_to(root).as_posix()]=p.read_bytes()
    for k in prev.keys()-updated.keys():
        src['Build/FluxFliers/overlay/'+k]=(overlay/k).read_bytes()
    src['OSSUARY.md']=b"""Use FluxOssuary-MO2 in place of FluxFliers. Keep ArcaneConduit enabled and check shared DLL conflicts.
The warrior and crystal skeleton source meshes are in Build/FluxOssuary. Previous flying summons remain unchanged.
Extract this source overlay into the Starfield project checkout. Use the project Python and Blender setup in ANATOMY.md.
In ArcaneConduit/tools/summon_ossuary run maps.py and bones.py with Python, then export.py and preview.py with Blender.
Use Python to run motion_check.py followed by release.py. The shared biped skeleton and animation tracks are unchanged.
Blender uses the OpenGL normals. The DirectX version has the green channel inverted for the game.
"""
    target=out/'FluxOssuary-Source.zip'
    shutil.copyfile(base/'FluxFliers-Source.zip',target)
    with zipfile.ZipFile(target,'a',zipfile.ZIP_DEFLATED) as z:
        for k,data in src.items():
            if k in z.namelist():
                assert data==z.read(k)
            else:z.writestr(k,data)
    with zipfile.ZipFile(target) as z:
        assert len(z.namelist())==len(set(z.namelist()))
        assert z.testzip() is None
        assert all(z.read(k)==v for k,v in src.items())
    print(target.name,target.stat().st_size)
if __name__=='__main__':
    if not __debug__:raise RuntimeError('Enable Python assertions')
    build()
