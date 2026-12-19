from shapes import *
src=Path('Pack/Source');src.mkdir(parents=True,exist_ok=True)
prev=Path('Pack/Views');prev.mkdir(exist_ok=True)
def export(i,name,size):
 color=mesh_edit.texture(A[0][0])
 if color is None:raise ValueError('Candidate needs a texture before export')
 color=color.convert('RGB').resize((1024,1024),Image.Resampling.LANCZOS)
 for layer,img in [('color',color),('normal',pbr._normal_from_diffuse(color,.36)),('rough',pbr._roughness_from_diffuse(color,.46))]:
  img.save(src/f'{name}_{layer}.png')
 vs=[];uv=[];ns=[];ts=[]
 for m,c in A:
  v=m.triangles.copy();N=m.face_normals
  q=m.visual.uv[m.faces].copy()
  assert np.isfinite(q).all()
  q[:,:,1]=1-q[:,:,1]
  delta=q[:,1:]-q[:,0:1];e=v[:,1:]-v[:,0:1]
  det=delta[:,0,0]*delta[:,1,1]-delta[:,0,1]*delta[:,1,0]
  U=e[:,0]*delta[:,1,1,None]-e[:,1]*delta[:,0,1,None]
  invalid=(abs(det)<1e-10)|(np.linalg.norm(U,axis=1)<1e-10)
  U[invalid]=np.cross(np.eye(3)[np.argmin(abs(N[invalid]),axis=1)],N[invalid])
  U=unit(U)*np.where(det<0,-1,1)[:,None]
  vs.append(v.reshape(-1,3));uv.append(q.reshape(-1,2));ns.append(N.repeat(3,axis=0));ts.append(np.column_stack([U,np.where(det<0,0,3)]).repeat(3,axis=0))
 A.clear()
 v,uv,n,t=map(np.vstack,[vs,uv,ns,ts]);f=np.arange(len(v)).reshape(-1,3)
 v-=.5*(v.min(0)+v.max(0));v*=size/np.ptp(v,axis=0).max()
 if name in ['fx_groundburst','fx_magnetic_twister','fx_mini_twister','fx_surface_ride']:v[:,2]-=v[:,2].min()
 h=hashlib.sha1(name.encode()+v.tobytes()+uv.tobytes()).hexdigest()
 p=R/'Geometries'/h[:20]/(h[20:]+'.mesh');p.parent.mkdir(parents=True,exist_ok=True)
 info=convert(p,v,f,uv,n,t);assert info.ok and info.triangle_count==len(f) and info.vertex_count==len(v),info
 raw=json.loads(mc.ImportMeshAsJson(str(p)));assert raw['meshlets'] and len(raw['meshlets'])==len(raw['culldata'])
 bmin,bmax=map(np.array,[info.bbox_min,info.bbox_max]);center=(bmin+bmax)/2
 nif=donor('fx_ally');b=nif.blocks[1][1]
 assert len(b)==189 and b[128]==1
 struct.pack_into('<10f',b,76,*center,np.linalg.norm(v-center,axis=1).max()+.0005,*center,*((bmax-bmin)/2+.0002))
 struct.pack_into('<II',b,129,f.size,len(v))
 b[145:186]=(h[:20]+'\\'+h[20:]).encode()
 nif.strings[3]=f'Materials\\ArcaneConduit\\{name}.mat'
 struct.pack_into('<I',nif.blocks[4][1],4,material_links.material_id(nif.strings[3]))
 (folder('Meshes')/(name+'.nif')).write_bytes(nif.encode())
 mat=clone_hostofchains_mat.clone(json.loads(clone_hostofchains_mat.TEMPLATE.read_text()),name)
 (folder('Materials')/(name+'.mat')).write_text(json.dumps(mat,indent=2))
 m=tm.Trimesh(v@rot('x',-pi/2).T,f,process=False,visual=tm.visual.TextureVisuals(uv=uv*[1,-1]+[0,1],image=color))
 m.export(src/(name+'.glb'))
 mesh_edit.preview(m,prev/(name+'.png'),260)
 return dict(stem=name,triangles=len(f),bounds_m=[info.bbox_min,info.bbox_max],geometry=str(p.relative_to(R)))
rows=[]
from fit import replace_if_close
for i,(name,size) in enumerate(build()):
 source=replace_if_close(name,A)
 if not source:
  A.clear()
  continue
 print(name);rows.append(dict(export(i,name,size),geometry_source=source))
if not rows:raise SystemExit('No fitted TRELLIS candidates available')
Path('Pack/assets.json').write_text(json.dumps(rows,indent=2))
for layer,fmt,args in [('color','BC7_UNORM_SRGB',['-srgb','-nogpu']),('normal','BC5_SNORM',['-x2bias']),('rough','BC4_UNORM',[])]:
 subprocess.run([str(texture_pipeline.texconv_exe()),'-y','-nologo','-f',fmt,*args,'-o',str(folder('Textures')),*map(str,src.glob('*_'+layer+'.png'))],check=True)
