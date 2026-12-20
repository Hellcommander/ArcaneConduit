"""Measure actual skinned soles in each Blender action."""
from pathlib import Path
import sys,bpy,numpy as np
D=Path(__file__).resolve().parent
sys.path.insert(0,str(D))
from roster import names
for name in names:
    stem='Construct' if name=='FluxAnimatedConstruct' else name[4:]
    bpy.ops.wm.open_mainfile(filepath=str(D/(stem+'.blend')))
    ob=bpy.data.objects[name]
    rig=bpy.data.objects[name+'Rig']
    tracks=rig.animation_data.nla_tracks
    assert len(tracks)==5
    soles=[]
    for side in ('R','L'):
        group=ob.vertex_groups['Foot.'+side].index
        soles.append([v.index for v in ob.data.vertices if v.groups[0].group==group])
    xyz=np.empty(len(ob.data.vertices)*3,dtype=np.float32)
    for active in tracks:
        for t in tracks:t.mute=t!=active
        heights=[]
        for frame in range(1,int(active.strips[0].frame_end)+1):
            bpy.context.scene.frame_set(frame)
            evaluated=ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
            evaluated.data.vertices.foreach_get('co',xyz)
            z=xyz[2::3]
            heights.append([float(z[sole].min()) for sole in soles])
        floor=np.array(heights)
        err=np.max(np.abs(floor.min(axis=1) if active.name.endswith('Walk') else floor))
        print(active.name, 'worst contact error mm',round(1000*err,2))
        assert err<.005,(active.name,err)
