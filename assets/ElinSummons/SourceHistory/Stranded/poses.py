from pathlib import Path
import bpy,numpy as np
D=Path(__file__).resolve().parent
bpy.ops.wm.read_factory_settings(use_empty=True)
sc=bpy.context.scene
sc.render.fps=24
bpy.ops.import_scene.gltf(filepath=str(D/'Stranded.glb'))
ob=next(o for o in sc.objects if o.type=='MESH')
dg=bpy.context.evaluated_depsgraph_get()
peak=0
for f in range(97):
 sc.frame_set(f)
 ev=ob.evaluated_get(dg)
 xyz=np.empty(len(ev.data.vertices)*3,dtype='f')
 ev.data.vertices.foreach_get('co',xyz)
 xyz=xyz.reshape(-1,3)
 assert np.isfinite(xyz).all()
 if f==0:base=xyz
 else:
  peak=max(peak,float(np.linalg.norm(xyz-prev,axis=1).max()))
 prev=xyz
err=np.linalg.norm(base-xyz,axis=1).max()
print('97 poses, max step and loop error in metres',peak,err)
assert err<.0001 and peak<.11
