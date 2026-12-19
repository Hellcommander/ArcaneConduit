from pathlib import Path
import sys,struct
G=Path(r'D:\games\Steam\steamapps\common\Starfield')
S=Path(r'D:\games\Ai assisted toolkit\Tools\Shared')
sys.path[:0]=[str(G),str(G/'ArcaneConduit/tools'),str(G/'SFMAG/tools'),str(S)]
from nif_collision import NifFile
import mesh_edit,starfield_mesh,clone_hostofchains_mat,texture_pipeline
D=G/'Data'
def donor(n):
 return NifFile((D/'Meshes/ArcaneConduit'/(n+'.nif')).read_bytes())
sys.path.insert(0,str(G/'SFMAG/tools/vendor/void_sfg_bridge'))
import MeshConverter as mc,material_links,json,numpy as np,trimesh as tm
def convert(p,v,f,uv,n,t):
 d=dict(max_border=1,num_verts=len(v),positions_raw=v.flatten().tolist(),num_indices=f.size,vertex_indices_raw=f.flatten().tolist(),normals=n.tolist(),uv_coords=uv.tolist(),vertex_color=[],vertex_group_names=[],vertex_weights=[],smooth_group=[],tangents=t.tolist())
 r=mc.ExportMeshFromJson(json.dumps(d),str(p),1.,False,False,True)
 assert r,str(r)
 return starfield_mesh.read_mesh(p)
