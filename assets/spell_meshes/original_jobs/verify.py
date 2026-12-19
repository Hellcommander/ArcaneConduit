from shapes import *
from nif_collision import read_mesh
ids=set()
for item in json.loads(Path('Pack/assets.json').read_text()):
 s=item['stem']; p=R/item['geometry'];v,f=read_mesh(p)
 info=starfield_mesh.read_mesh(p)
 assert info.ok and len(f)==item['triangles'] and f.max()<len(v)
 area=tm.triangles.area(v[f]);assert np.all(area>0),s
 nif=NifFile((folder('Meshes')/(s+'.nif')).read_bytes())
 b=nif.blocks[1][1]
 assert struct.unpack_from('<II',b,129)==(f.size,len(v))
 assert R/'Geometries'/(b[145:186].decode()+'.mesh')==p
 assert material_links.material_id(nif.strings[3])==struct.unpack_from('<I',nif.blocks[4][1],4)[0]
 center=np.array(struct.unpack_from('<3f',b,76));radius=struct.unpack_from('<f',b,88)[0]
 assert np.linalg.norm(v-center,axis=1).max()<=radius
 mat=json.loads((R/nif.strings[3]).read_text())
 for obj in mat['Objects']:
  if 'ID' in obj:
   assert obj['ID'] not in ids;ids.add(obj['ID'])
 for layer,fmt in [('color',99),('normal',84),('rough',80)]:
  path=folder('Textures')/(s+'_'+layer+'.dds')
  assert str(path.relative_to('Pack')) in str(mat).replace(chr(92)*2,chr(92))
  x=path.read_bytes()
  assert x[:4]==b'DDS ' and {b'BC5S':84,b'BC4U':80,b'DX10':struct.unpack_from('<I',x,128)[0]}[x[84:88]]==fmt and struct.unpack_from('<I',x,28)[0]==max(struct.unpack_from('<II',x,12)).bit_length()
 m=mesh_edit.load(Path('Pack/Source')/(s+'.glb'))
 assert len(m.faces)==len(f)
 from scipy.spatial import cKDTree
 assert cKDTree(v).query(m.vertices@rot('x',pi/2).T)[0].max()<.0004,s
 assert not (D/'Meshes/ArcaneConduit'/(s+'.nif')).exists()
 print(s,len(f),'OK')
assert len(list(R.rglob('*.mesh')))==len(json.loads(Path('Pack/assets.json').read_text()))
