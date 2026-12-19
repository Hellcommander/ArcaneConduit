from meshes import *
from meshes import _av_header
from catalog import REG,CAT
from collections import Counter
def check():
    files=set(); totals=Counter()
    def grab(path):
        files.add(path)
        return path.read_bytes()
    tex=json.loads((OUT/'textures.json').read_bytes())
    catalog=json.loads(CAT.read_bytes())
    entries=[]
    for stem,meta in tex.items():
        r=json.loads((OUT/'reports'/(stem+'.json')).read_bytes())
        for group,prefix in [('projectiles','Arc_Proj_Imported_'),('explosions','Arc_Expl_Imported_')]:
            assert prefix+stem in catalog[group]
        raw=grab(STAGE/'Meshes'/ART/(stem+'.nif'))
        doc=NifFile(raw)
        assert doc.encode()==raw and hashlib.sha256(raw).hexdigest()==r['sha256']
        seg=json.loads(grab(STAGE/SEG/(stem+'.flp.json')))['segments']
        names=[s['node'] for s in seg]
        assert names==r['nodes'] and len(set(names))==len(names) and {'Core','Swell_Ring','Shell_00'}<=set(names) and seg[0]['reveal']==names[-1]
        root=doc.blocks[0][1]
        assert struct.unpack_from('<I',root,76)[0]==len(seg)
        count=0
        for j,s in enumerate(seg):
            i=struct.unpack_from('<I',root,80+4*j)[0]
            typ,b=doc.blocks[i]
            assert typ=='BSGeometry' and doc.strings[struct.unpack_from('<I',b)[0]]==s['node']
            assert (b[_av_header(b)[1]]&1)==s.get('hidden',0)
            assert struct.unpack_from('<I',doc.blocks[i+2][1],4)[0]==material_links.material_id(doc.strings[3])
            path=STAGE/'Geometries'/(b[145:186].decode()+'.mesh')
            data=grab(path)
            v,f=read_mesh(path)
            assert np.isfinite(v).all() and f.max()<len(v) and (f.size,len(v))==struct.unpack_from('<II',b,129)
            if not s.get('hidden'): count+=len(f)
            off=40+f.size*2+18*len(v)
            num=struct.unpack_from('<I',data,off+8)[0]
            groups=np.frombuffer(data,'<u4',4*num,off+12).reshape(-1,4)
            boxes=np.frombuffer(data,'<f4',6*num,off+16+16*num).reshape(-1,6)
            assert num and np.isfinite(boxes).all() and groups[:,2].sum()==len(f)
            assert struct.unpack_from('<I',data,off+12+16*num)[0]==num
            totals['nodes']+=1
        assert count==r['triangles']
        totals['triangles']+=count
        mat=grab(STAGE/doc.strings[3])
        assert json.loads(mat)['Filename']==doc.strings[3]
        for k in meta['sizes']:
            p=TEX/(stem+'_'+k+'.dds')
            assert p.name.encode() in mat
            d=grab(p)
            h,w=struct.unpack_from('<II',d,12)
            assert d[:4]==b'DDS ' and struct.unpack_from('<I',d,128)[0]==dict(c=99,n=83,r=80,e=80)[k]
            assert struct.unpack_from('<I',d,28)[0]==max(h,w).bit_length()
            totals['dds']+=1
        totals[r['kind']]+=1
        entries.append(dict(**r,**meta))
    hashes={p.relative_to(STAGE).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(files)}
    dump(REG/'manifest.json',dict(counts=totals,assets=entries))
    dump(OUT/'verified.json',hashes)
    print(totals,len(files))
if __name__=='__main__':check()

