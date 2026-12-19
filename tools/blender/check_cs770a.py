"""Headless validation of the baked CS-770A target and shield relative to the left arm."""
import bpy
from mathutils.bvhtree import BVHTree
from mathutils import Vector
scene=bpy.context.scene
arm=bpy.data.objects['CS770A_Left']
hand=bpy.data.objects['L_Wrist']
socket=bpy.data.objects['WeaponLeft']
mesh=[bpy.data.objects['plate'+str(i)] for i in range(4)]
trees=[BVHTree.FromPolygons([v.co for v in o.data.vertices],[p.vertices[:] for p in o.data.polygons]) for o in mesh]
min_gap=1.
worst=0.
for frame in range(scene.frame_end+1):
    scene.frame_set(frame)
    elbow=arm.pose.bones['L_Forearm'].head.copy()
    wrist=arm.pose.bones['L_Forearm'].tail.copy()
    reach=(wrist-hand.matrix_world.translation).length
    worst=max(worst,reach)
    for step in range(11):
        sample=socket.matrix_world.inverted() @ elbow.lerp(wrist,step*.1)
        dist=min(tree.find_nearest(sample)[3] for tree in trees)
        min_gap=min(min_gap,dist)
    if frame in [0,16,37,68]:
        print('frame',frame,'wrist',tuple(round(v,3) for v in wrist),'elbow',tuple(round(v,3) for v in elbow))
print('worst wrist error mm',round(worst*1000,2),'minimum forearm centerline clearance to plate mm',round(min_gap*1000,2))
assert worst<.004 and min_gap>.05

