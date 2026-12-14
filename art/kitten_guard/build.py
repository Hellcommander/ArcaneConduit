"""Run Blender -b -P ArcaneConduit/art/kitten_guard/build.py from Starfield."""
import sys, math, shutil
from pathlib import Path
import bpy
import numpy as np
here = Path(__file__).resolve().parent
root = here.parents[2]
sys.path.insert(0,str(root/'ArcaneConduit/tools/blender'))
import _robo_kitten_gear as gear
import _robo_kitten_gear_trellis as fit
src = root/'SFMAG/dist/jobs/robo_kitten_v3b'
job = root/'Build/RoboKitten-OpenGuard'
cache = job/'gear/trellis'
cache.mkdir(parents=True,exist_ok=True)
for rel in ('rig/robo_kitten.blend','input/textures_baked/RoboKitten_Body_color.png'):
    (job/rel).parent.mkdir(parents=True,exist_ok=True)
    shutil.copy2(src/rel,job/rel)
for f in (src/'gear/trellis').glob('*.png'):
    shutil.copy2(f,cache/f.name)
# Angular sectors run from left to right about the forward (+Y) leg surface.
# Leave the rear arc empty at every height. Four nested contours round each lip.
def guard():
    verts, faces, swatches = [], [], []
    def band(start,end,n,low,high,inner,outer,paint,scallop=0):
        base=len(verts)
        for j in range(n+1):
            a=math.radians(start+(end-start)*j/n)
            z=scallop*(math.cos(4*a)-1)/2
            bevel=min(.013,(outer-inner)*.28,(high-low)*.23)
            rim=bevel if j in (0,n) else 0
            for r,h in [(inner,low+bevel),(inner+bevel,low),(outer-bevel,low),
                        (outer-rim,low+bevel),(outer-rim,high-bevel),(outer-bevel,high),
                        (inner+bevel,high),(inner,high-bevel)]:
                verts.append((r*math.sin(a),r*math.cos(a),h+z))
        def tri(a,b,c):
            faces.append((a,b,c))
            swatches.append(paint)
        for j in range(n):
            for k in range(8):
                a=base+j*8+k
                b=base+j*8+(k+1)%8
                tri(a,b,b+8)
                tri(a,b+8,a+8)
        for k in range(1,7):
            tri(base,base+k,base+k+1)
            t=base+n*8
            tri(t,t+k+1,t+k)
    band(-111,111,14,-.39,.46,.418,.474,0,.09)
    band(-108,108,12,-.30,-.235,.469,.481,1,.09)
    for i in range(3):
        z=-.19+i*.23
        span=54-5*i
        band(-span,span,6,z,z+.217,.465,.505+i*.006,0,.045)
    for side in (-1,1):
        a=side*78
        band(a-15,a+15,2,-.11,.095,.47,.489,2)
        band(a-10,a+10,2,-.055,.04,.486,.498,3)
    mesh=bpy.data.meshes.new('Open ceramic guard')
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    import bmesh
    bm=bmesh.new()
    bm.from_mesh(mesh)
    assert all(e.is_manifold for e in bm.edges)
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    uv=mesh.uv_layers.new(name='CleanUV')
    for p,idx in zip(mesh.polygons,swatches):
        for loop in p.loop_indices:
            v=mesh.loops[loop].vertex_index
            x,y=.055+.14*((v//8)%2),.16+.68*(v%2)
            uv.data[loop].uv=(idx*.25+x,y)
    for kind,colors in {'color':[(.85,.79,.69),(.98,.18,.055),(.042,.056,.07),(.02,.87,.83)],
                        'rough':[(.33,)*3,(.38,)*3,(.51,)*3,(.2,)*3],
                        'normal':[(.5,.5,1)]*4}.items():
        img=bpy.data.images.new('guard_'+kind,512,512,alpha=False)
        if kind!='color': img.colorspace_settings.name='Non-Color'
        buf=np.ones((512,512,4),dtype=np.float32)
        for i,c in enumerate(colors): buf[:,128*i:128*(i+1),:3]=c
        img.pixels.foreach_set(buf.ravel())
        img.filepath_raw=str(cache/f'guard_{kind}.png')
        img.file_format='PNG'
        img.save()
    return bpy.data.objects.new('OpenGuard',mesh)

gear.bootstrap()
bpy.ops.wm.open_mainfile(filepath=str(src/'gear/RoboKitten_Gear.blend'))
body=bpy.data.objects['RoboKitten_Body']
arm=body.find_armature()
parent=bpy.data.objects['RoboKitten_Gear']
mat=bpy.data.objects['RKG_00'].data.materials[0]
fit.FAMILY=dict(fit.FAMILY,guard=('Open guard',(9,),'ring'))
fit.FAM_OF[9]='guard'
# The fitter consumes only the selected shape. Reuse baked maps for all other families.
fit.prepare_family=lambda fam,path: guard() if fam=='guard' else bpy.data.objects.new('Unused',None)
# v3b has an extended right forepaw. The ankle bone there ends well behind
# the visible paw, so use the measured skin centres and slopes in millimetres.
from mathutils import Vector
def guard_fit(i,part,body,arm,*unused):
    assert i==9
    rows=[((-88,6,43),(0,-.4,1),(54,60,24)),
          ((81,116,43),(0,-.75,1),(61,62,24)),
          ((-58,-132,43),(.3,-.55,1),(48,57,22)),
          ((96,-106,43),(-.2,-.6,1),(48,62,22))]
    for bone,(centre,axis,size) in zip(fit.LEG_BONES,rows):
        frame=fit._frame(Vector(axis),Vector((0,1,0)))
        yield fit._place(frame,Vector(size)*.001,Vector(centre)*.001),.001,{bone[:-2]+n for n in ('01','02','03')}
fit.placements=guard_fit
fit.build_parts(job,arm,body,parent,mat,gear.design(),gear.LABELS,gear.MAT,{9})
obj=bpy.data.objects['RKG_09']
obj['source']='open_guard'
gear.texture(mat,job/'gear/maps/RoboKitten_Gear_color.png')
bpy.ops.wm.save_as_mainfile(filepath=str(job/'gear/RoboKitten_Gear.blend'))
gear.build(job,True)

from _render import render_turntable
body=bpy.data.objects["RoboKitten_Body"]
preview=bpy.data.materials.new("Shell preview")
gear.texture(preview,job/"input/textures_baked/RoboKitten_Body_color.png")
body.data.materials[0]=preview
for o in bpy.data.objects["RoboKitten_Gear"].children:
    o.hide_render=o.name!="RKG_09"
render_turntable([body,bpy.data.objects["RKG_09"]],job,"Guard",angles=(148,),size=900,samples=8)

