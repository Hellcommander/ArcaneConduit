"""Blender background export of the deformed triangles used for CRCC."""
import bpy,json,numpy as np
from pathlib import Path
D=Path(__file__).resolve().parent
out=D.parents[2]/'Build/FluxConstruct/Samples'
out.mkdir(exist_ok=True)
samples={'Walk':[1,7,13,19],'Attack':[2,5,7,10],'Cast':[3,6,9,13],'Hit':[5,8],'Idle':[1]}
other=D.parent/'ArcaneSummons'
for file in [other/(s+'.blend') for s in ('ArcaneSummons','Treant','Variants')]+sorted(D.glob('*.blend')):
    # Starfield-only spell bodies have no separate Flux PCC slot.
    if file.stem in ('FireElemental','SpiritGuide','EchoSpirit','HolographicDecoy'):continue
    bpy.ops.wm.open_mainfile(filepath=str(file),load_ui=False,use_scripts=False)
    for obj in list(bpy.context.scene.objects):
        if obj.type!='MESH' or not obj.parent or obj.parent.type!='ARMATURE':continue
        name=obj.name
        arm=obj.parent
        tracks=arm.animation_data.nla_tracks
        src=next(v for p in file.parent.glob('*.json') if p.stem in ('tree','geometry','variants',file.stem.lower()) for k,v in json.loads(p.read_text()).items() if k==name)
        tiles=np.repeat([p[1] for p in src['parts']],[len(p[3]) for p in src['parts']])
        tri=np.array([tuple(p.vertices) for p in obj.data.polygons],np.int32)
        assert len(tri)==len(tiles)
        poses=[]
        for clip,frames in samples.items():
            for track in tracks:track.mute=not track.name.endswith(clip)
            assert sum(not t.mute for t in tracks)==1
            for frame in frames:
                bpy.context.scene.frame_set(frame)
                if name=='FluxTurret':
                    # Lift one skid during each passing pose and pitch the head on recoil.
                    if clip=='Walk':
                        for sign in (-1,1):
                            arm.pose.bones['Runner'+str(sign)].location.z=.043*max(0,sign*np.cos((frame-1)*np.pi/12))
                    if clip=='Attack':
                        arm.pose.bones['Crown'].rotation_euler.x=-.22*np.sin((frame-1)*np.pi/12)**2
                    bpy.context.view_layer.update()
                mesh=obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
                xyz=np.empty((len(mesh.vertices),3),np.float32)
                mesh.vertices.foreach_get('co',xyz.ravel())
                poses.append(xyz)
        img=next(n.image for n in obj.data.materials[0].node_tree.nodes if n.type=='TEX_IMAGE')
        pixels=np.empty(img.size[0]*img.size[1]*4,np.float32)
        img.pixels.foreach_get(pixels)
        rgb=pixels.reshape(768,768,4)[::-1,:,:3].reshape(3,256,3,256,3).mean(axis=(1,3)).reshape(9,3)
        print(name,src['reference'],rgb.max())
        np.savez(out/(name+'.npz'),xyz=poses,tri=tri,rgb=rgb[tiles]*255,key=src['reference'])

