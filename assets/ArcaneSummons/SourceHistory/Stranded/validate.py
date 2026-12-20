import numpy as np, json,struct
from pathlib import Path
d=Path('Stranded.glb').read_bytes()
size=struct.unpack_from('<I',d,12)[0]
g=json.loads(d[20:20+size])
def data(i):
 a=g['accessors'][i];v=g['bufferViews'][a['bufferView']]
 dt=np.dtype({5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[a['componentType']])
 n=dict(SCALAR=1,VEC2=2,VEC3=3,VEC4=4)[a['type']]
 values=np.ndarray((a['count'],n),dt,d,28+size+v.get('byteOffset',0)+a.get('byteOffset',0),(v.get('byteStride',n*dt.itemsize),dt.itemsize))
 assert np.isfinite(values).all()
 return values/np.iinfo(dt).max if a.get('normalized') else values
j=g['skins'][0]['joints'];count=0
for p in g['meshes'][0]['primitives']:
 a=p['attributes']
 c=data(a['COLOR_0']);assert 'COLOR_1' not in a and c[:,:3].std()>0
 assert np.allclose(data(a['WEIGHTS_0']).sum(1),1,atol=.0001)
 assert data(a['JOINTS_0']).max()<len(j)
 ix=data(p['indices']);assert ix.max()<len(data(a['POSITION']))
 count+=len(ix)//3
an=g['animations'][0]
motion=set()
for ch in an['channels']:
 s=an['samplers'][ch['sampler']]
 v=data(s['output']);t=data(s['input'])
 if np.ptp(v,axis=0).max()>.0001:
  motion.add(g['nodes'][ch['target']['node']]['name'])
  assert abs(t[-1,0]-t[0,0]-4)<.001,(t[0],t[-1])
  assert np.allclose(v[0],v[-1],atol=.0001)
assert {'Jaw','C_Head','Index2.R','Ring2.L','Chest'}<=motion
assert len(g['images'])==4
print(len(j),'joints',len(motion),'animated',count,'triangles',len(g['images']),'normal maps')

