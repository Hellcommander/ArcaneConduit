import bpy
from pathlib import Path
bpy.ops.wm.open_mainfile(filepath=str(Path(__file__).resolve().with_name('ArcaneSummons.blend')))
rig=bpy.data.objects['FluxStoneGolemRig']
for track in rig.animation_data.nla_tracks:
    for other in rig.animation_data.nla_tracks:
        other.mute=other!=track
    for frame in range(1,int(track.strips[0].frame_end)+1):
        bpy.context.scene.frame_set(frame)
        heights=[rig.pose.bones['Foot.'+side].head.z for side in 'RL']
        assert abs(min(heights)-.18)<.0001,(track.name,frame,heights)
        if not track.name.endswith('Walk'):
            assert abs(max(heights)-.18)<.0001,(track.name,frame,heights)
    print(track.name,'foot contact OK')
