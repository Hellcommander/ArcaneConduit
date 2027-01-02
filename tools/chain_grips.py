"""Align the grip geometry to P-Grip without changing link pitch or embedded joints."""
from pathlib import Path
import struct as st, math, re
import nif_collision as nc
base=Path(__file__).resolve().parents[2]
out=base/'Build/ChainRepair/grips'
out.mkdir(parents=True,exist_ok=True)
for stem in ('chain','whip','flail','rope'):
    src=base/'Data/Meshes/ArcaneConduit'/('weap_magitech_'+stem+'.nif')
    doc=nc.NifFile(src.read_bytes())
    root=nc.Node.parse(doc.blocks[0][1])
    def vec(b,off):return st.unpack_from('<3f',b,off)
    def name(b):return doc.strings[st.unpack_from('<I',b)[0]]
    def plus(x,y):return tuple(a+b for a,b in zip(x,y))
    grip=next(b for k,b in doc.blocks if k=='BSGeometry' and name(b)=='Seg_00')
    marker=next(b for k,b in doc.blocks if k=='BSConnectPoint::Parents' and b'P-Grip' in b)
    delta=tuple(x-y for x,y in zip(vec(marker,len(marker)-16),plus(vec(grip,20),vec(grip,76))))
    assert math.dist(delta,(0,0,0))<.65
    positions={}
    for i in root.children:
        k,b=doc.blocks[i]
        off=16+4*st.unpack_from('<I',b,4)[0]
        assert (k=='BSGeometry' and name(b).startswith('Seg_')) or (k=='NiNode' and name(b).startswith('ARC_NP_'))
        t=plus(vec(b,off),delta)
        data=bytearray(b)
        st.pack_into('<3f',data,off,*t)
        doc.blocks[i]=(k,data)
        positions[name(b)]=plus(vec(data,off),vec(b,76)) if k=='BSGeometry' else vec(data,off)
    assert math.dist(positions['Seg_00'],vec(marker,len(marker)-16))<1e-5
    for key,v in positions.items():
        if key.startswith('ARC_NP_'):assert math.dist(positions[key[7:]],v)<1e-5
    result=doc.encode()
    assert nc.NifFile(result).encode()==result
    for key in re.findall(rb'[a-f0-9]{20}\\[a-f0-9]{20}',result):
        assert (base/'Data/geometries'/(key.decode()+'.mesh')).is_file()
    (out/src.name).write_bytes(result)
    print(stem,delta,len(positions),'aligned')
