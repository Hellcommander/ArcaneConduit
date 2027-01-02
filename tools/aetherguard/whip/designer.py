"""Apply hand-drawn sections to the keyed Blender objects. Keep all joint origins."""
from pathlib import Path
import bpy, bmesh, math, json, sys
from mathutils import Vector,Matrix
from math import sin,cos,pi,tau
out=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip'
scene=bpy.context.scene
objects=bpy.data.objects
src=json.loads((out/'BeforeDesigner/surfaces.json').read_text())
profile=out/'Trellis2'/'profiles.json'
forms=json.loads(profile.read_text()) if profile.exists() else None
V=Vector
def spin(a): return Matrix.Rotation(a,3,'Y')
def section(rows,n=16):
    # Axial, lateral, height, half-width, half-thickness. Preserve ridgelines.
    return [[V((x+w*cos(tau*k/n),y,z+h*sin(tau*k/n))) for k in range(n)] for y,x,z,w,h in rows]
def tube(points,r,n=7):
    path=[V(p) for p in points]
    rings=[]
    for j,p in enumerate(path):
        tangent=(path[min(j+1,len(path)-1)]-path[max(0,j-1)]).normalized()
        if not j: axis=tangent.orthogonal().normalized()
        axis=(axis-tangent*axis.dot(tangent)).normalized()
        normal=tangent.cross(axis)
        d=r[j] if isinstance(r,list) else r
        rings.append([p+d*(axis*cos(tau*k/n)+normal*sin(tau*k/n)) for k in range(n)])
    return rings
def ring(y,r,w,tilt=0,n=40):
    return [[V(((r+w*cos(a))*cos(t),y+w*sin(a)+tilt*cos(t),(r+w*cos(a))*sin(t)))
        for a in [tau*j/8 for j in range(8)]] for t in [tau*j/n for j in range(n)]]
def insert(rows,rot=0,closed=False):
    base=len(verts); n=len(rows[0])
    for row in rows:
        verts.extend(tuple(spin(rot)@v*.001) for v in row)
    for j in range(len(rows) if closed else len(rows)-1):
        a=base+n*j; b=base+n*((j+1)%len(rows))
        for k in range(n):
            l=(k+1)%n
            faces.append((a+k,b+k,b+l,a+l))
    if not closed:
        faces.extend([tuple(range(base,base+n)),tuple(reversed(range(len(verts)-n,len(verts))))])
def oval(x,y,z,rx,ry,t):
    insert([[V((x+(rx+t*cos(b))*cos(a),y+(ry+t*cos(b))*sin(a),z+t*sin(b))) for b in [tau*k/8 for k in range(8)]] for a in [tau*j/36 for j in range(36)]],closed=True)
def hilt(k):
    if k=='Seg':
        if forms:
            # Counterweight and raised, thumb-sized pommel setting.
            insert(section([(-152,0,0,2,2),(-144,0,0,14,14),(-135,0,0,19,19),(-119,0,0,16,16),(-99,0,0,12,12)],24))
        insert(section([(y,0,0,r,r) for y,r in [(-104,9),(-98,17),(-88,19),(-80,14),(-68,13),(-30,15),(-5,16),(9,18),(28,26),(48,27),(63,21),(77,13),(104,7)]],32))
        # Diagonal raised grip binding, dark recessed socket and bezels.
        for j in range(7):
            insert(ring(-74+10*j,13.6+.39*j,1.35,5,22),closed=True)
        for s in [-1,1]:oval(0,38,24*s,20,22,4)
    if k=='Hilt':
        if forms:
            for a in (0,pi):
                # Forward arch and recurved quillon, with an open window
                # between its fork and the bezel around the hand.
                insert(section([(-14,26,0,.35,.4),(2,29,0,4,3),(19,34,0,6,5),(37,41,0,6,6),(52,49,0,5,5),(60,58,0,3,3),(62,71,0,.4,.35)],6),a)
                insert(section([(35,60,0,.3,.3),(46,49,0,3,3),(60,38,0,6,6),(71,29,0,7,8),(78,20,0,6,5),(91,13,0,.4,.4)],8),a)
                insert(section([(-156,0,0,.4,.4),(-144,15,0,3,3),(-129,19,0,4,6),(-111,15,0,3,4),(-96,10,0,.4,.4)],8),a)
            for y,r,w in [(-116,16,1.4),(-111,14,1.2),(55,45,1.15),(63,45,1.15)]:
                insert(ring(y,r,w,0,56),closed=True)
        for y,r,w in [(-99,15,2),(-82,17,2),(4,19,2),(10,20,1),(72,15,1.6),(96,11,1.2)]:
            insert(ring(y,r,w),closed=True)
        for side in (0,pi):
            # Asymmetric swept guard lobes follow the core's bezel into the throat.
            insert(section([(-24,25,0,.4,.5),(-8,21,0,4,4),(3,19,0,6,8),(16,22,0,9,10),(29,26,0,8,12),(42,29,0,6,11),(58,27,0,7,10),(70,23,0,9,8),(83,20,0,7,6),(96,21,0,4,3),(110,26,0,.4,.4)]),side)
            insert(section([(-103,10,0,2,2),(-96,16,0,5,7),(-88,17,0,4,8),(-76,17,0,1,1)],12),side)
            for face in [-1,1]:
                insert(tube([(1,-10,16*face),(11,7,17*face),(22,21,14*face),(27,38,12*face),(24,53,14*face),(12,63,17*face),(1,83,13*face)],[.4,2.4,3,2,3.8,3,.4]),side)
        for s in (-1,1):
            oval(0,38,s*27,17,18,1.7)
            insert(section([(-18,0,16*s,.6,.4),(4,0,19*s,7,2),(14,0,21*s,12,2),(21,0,23*s,3,1)],10))
    if k=='Core':
        if forms:
            for j in range(20):
                insert(tube([(45,57,-2),(45,61,0),(45,57,2)],.62,6),j*tau/20)
            for a in (0,pi):
                insert(section([(-143,0,16,1,1),(-133,0,17,9,5),(-122,0,16,1,1)],8),a)
        for side in (0,pi):
            insert(section([(23,0,26,1,1),(28,0,26,10,6),(38,0,26,14,10),(48,0,26,10,6),(53,0,26,1,1)],16),side)
            insert(tube([(4,61,19),(8,66,17),(13,74,13),(17,83,8),(18,91,5)],[.4,1.8,2.5,1.5,.3]),side)
        insert(ring(-93,19,1.15),closed=True)
        insert(section([(-112,0,0,.5,.5),(-102,0,0,10,10),(-98,0,0,7,7)],6))
def body(i,k):
    # Pair of recurved shells split along an S-shaped luminous reveal.
    r=[0,22,21.5,21,20,19.8,19,18,17.2,16.8,16][i]
    if forms:
        r*=1.04-.014*i
    if k=='Seam':
        insert(section([(y,0,0,r*f,r*f*.92) for y,f in [(-40,.34),(-34,.52),(-12,.79),(10,.81),(33,.55),(40,.34)]]))
        for y in [-37,37]:insert(ring(y,r*.45,1.45,0,20),closed=True)
    if k in ('Seg','Vein'):
        rows=[]
        # Each line is a sculpted cross-section, twisting around the local Y axis.
        for y,rad,angle,off in [(-39,.41,-1.09,0),(-36,.55,-1.08,-.6),(-30,.74,-1.02,-1.1),(-22,.88,-.92,-1.7),(-15,.97,-.74,-1.8),(-7,1,-.43,-1),(0,1.02,0,0),(7,1,.43,1),(15,.97,.74,1.8),(22,.88,.92,1.7),(30,.74,1.02,1.1),(36,.55,1.08,.6),(39,.41,1.09,0)]:
            half=.045+.22*(1-(y/40)**2)**2
            if k=='Seg':
                profile=[(half,.87),(half+.045,1),(half+.14,1.025),(.72,1),(1.26,.97),(1.72,.945),(2.26,.97),(pi-half-.1,1.02),(pi-half,1),(pi-half,.85),(2.27,.74),(1.57,.67),(.77,.74)]
            else:
                profile=[(-half*.6,.89),(0,.96),(half*.6,.89),(0,.78)]
            if forms:
                # Use the reconstructed shell's varying section. The paired
                # metal lips and inset follow a common curve around the joint.
                idx=len(rows)
                rad=rad*.42+forms['shell'][idx]*.58
                angle*=1.15
                off*=1.65
                if k=='Seg':
                    profile[2]=(half+.14,1.14)
                    profile[7]=(pi-half-.1,1.095)
            rows.append([V((off+sin(a+angle)*rad*r*d,y,cos(a+angle)*rad*r*d)) for a,d in profile])
        for side in (0,pi):insert(rows,side)
    if k=='Edge':
        if forms:
            # Capture the blade's two different swept contours. Rebuild the
            # bevel, spine and secondary facets with regular edge loops.
            rows=[]
            for y,l,h,d in forms['blade']:
                mid=l+.53*(h-l)
                ridge=min(3,.16*(h-l))
                rows.append([V((x,y,z)) for x,z in [(l,0),(l+.14*(h-l),d*.38),(mid-ridge,d),(mid,d*.79),
                    (mid+ridge,d),(h-.1*(h-l),d*.36),(h,0),(h-.1*(h-l),-d*.36),
                    (mid+ridge,-d),(mid,-d*.79),(mid-ridge,-d),(l+.14*(h-l),-d*.38)]])
            insert(rows)
            return
        # Long concave cutting edge, pronounced heel and offset spine.
        insert(section([(-55,58,0,.35,.18),(-45,46,0,3,1.3),(-34,35,0,6,2.4),(-27,26,0,10,3.6),(-21,20,0,13,4),(-11,18,0,15,5.4),(3,17,0,16,6),(13,18,0,15,5),(24,18,0,12,4),(36,16,0,7,2),(49,12,0,.45,.3)],4))
        insert(section([(-34,-8,0,.4,.2),(-8,-16,0,6,4),(9,-19,0,7,4),(27,-23,0,4,2),(39,-29,0,.3,.2)],4))

def head(k):
    if k=='Seg':
        if forms:
            for y,r,t,tilt in [(-29,25,1.2,-7),(-23,25,1.2,-7),(16,47,1.3,9),(24,47,1.3,9)]:
                insert(ring(y,r,t,tilt,56),closed=True)
            for side in (0,pi):
                insert(section([(-39,12,0,2,1),(-19,24,0,4,5),(0,30,0,6,7),(18,31,0,5,7),(38,26,0,4,5),(55,15,0,.5,.4)],8),side)
        for y,r,t,tilt in [(-35,13,2,0),(-20,25,1.15,-5),(1,36,1.4,7),(8,36,1.35,7),(26,27,1.2,-5)]:
            insert(ring(y,r,t,tilt),closed=True)
        for side in (0,pi):
            insert(section([(-47,7,0,.5,.5),(-34,13,0,6,7),(-22,21,0,5,9),(-7,25,0,4,7),(11,24,0,3,4),(28,18,0,.5,.5)],12),side)
    if k=='Core':
        insert(section([(-51,0,0,.2,.2),(-12,0,0,14,14),(4,0,0,19,19),(13,0,0,17,17),(74,0,0,.2,.2)],6))
    if k=='Rune':
        if forms:
            for j in range(24):
                y=20+9*cos(j*tau/24)
                insert(tube([(47,y-2,-2),(47,y+2,0),(47,y-2,2)],.75,6),-j*tau/24)
        # Alternating open diamonds, chevrons and crossed staffs around the halo.
        glyphs=[[[(-2,0),(0,2),(2,0),(0,-2),(-2,0)]],
                [[(-2,-2),(0,0),(2,-2)],[(0,-2),(0,2)]],
                [[(-2,-2),(2,2)],[(2,-2),(-2,2)]],
                [[(-2,1),(0,-2),(2,1)],[(0,-1),(0,2)]]]
        for j in range(28):
            for line in glyphs[j%4]:
                insert(tube([(36,4.5+y,z) for z,y in line],.53,5),j*tau/28)
        for y,r in [(-18,25),(24,27)]:insert(ring(y,r,.7),closed=True)
    if k=='Hook':
        for side in (0,pi):
            insert(section([(-68,51,0,.4,.3),(-54,52,0,4,2),(-38,51,0,8,3),(-24,48,0,9,4),(-9,45,0,7,5),(13,43,0,6,5),(28,38,0,8,6),(39,27,0,10,6),(45,14,0,10,4),(51,2,0,3,3)],6),side)
    if k=='Point':
        insert(section([(-15,0,0,7,7),(24,0,0,14,10),(44,-1,0,20,8),(78,-4,0,13,6),(103,-3,0,7,3),(133,0,0,.4,.22)],4))
        for side in (0,pi):
            insert(section([(3,31,0,.4,.3),(22,25,0,4,2),(37,18,0,6,3),(53,13,0,3,2),(74,8,0,.4,.3)],6),side)
def link():
    if forms:
        # Local Y spans the seats. The transverse axes retain the braid gauge.
        insert(section([(-43,0,0,2.1,2.1),(-26,0,0,2.4,2.4),(0,0,0,1.45,1.45),(26,0,0,2.4,2.4),(43,0,0,2.1,2.1)],8))
        for a in (0,pi):
            insert(tube([(sin(t*.155)*3.6,t,cos(t*.155)*3.6) for t in range(-42,43,3)],.71,6),a)
        return
    insert(section([(-43,0,0,1.5,1.5),(-29,0,0,2,2),(0,0,0,1.2,1.2),(29,0,0,2,2),(43,0,0,1.5,1.5)],8))
    for a in (0,pi):
        insert(tube([(sin(t*.12)*3.2,t,cos(t*.12)*3.2) for t in range(-42,43,6)],.65,5),a)
for row in src:
    k,i=row['kind'],row['index']
    verts,faces=[],[]
    if not i:hilt(k)
    elif k=='Link':link()
    elif i==11:head(k)
    else:body(i,k)
    ob=objects[row['name']]
    mesh=ob.data
    mesh.clear_geometry()
    mesh.from_pydata(verts,[],faces)
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bmesh.ops.recalc_face_normals(bm,faces=list(bm.faces))
    assert all(e.is_manifold for e in bm.edges),ob.name
    assert min(f.calc_area() for f in bm.faces)>1e-11,ob.name
    for f in bm.faces:f.smooth=k not in ('Point','Edge','Hook') and not (k=='Core' and i)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    assert not mesh.validate(),ob.name
    row['vertices']=[tuple(v.co) for v in mesh.vertices]
    row['faces']=[tuple(p.vertices) for p in mesh.polygons]
    assert ob.animation_data and ob.animation_data.action
    assert ob.active_material
# Check the surface names and preserve the original keyed rig.
assert len(src)==59
socket=bpy.data.objects.new('ProjectileNode',None)
scene.collection.objects.link(socket)
socket.parent=objects['Joint.11']
socket.empty_display_size=.009
links=[objects[r['name']] for r in src if r['kind']=='Link']
for marker in sorted(scene.timeline_markers,key=lambda m:m.frame):
    scene.frame_set(marker.frame)
    for ob in links:
        axial=ob.scale.y
        width=max(.78,min(1.08,axial**(-.16)))
        ob.scale=(width,axial,width)
        ob.keyframe_insert('scale',frame=marker.frame)
    s=objects['AW_Point_11'].scale.y
    socket.location=(0,max(.074,.133*s),0)
    socket.keyframe_insert('location',frame=marker.frame)
(out/'designer-surfaces.json').write_text(json.dumps(src,separators=(',',':')))
for name,col,metal,rough,glow in [('Starsteel',(.40,.46,.59),.88,.225,0),('Grip',(.032,.021,.065),.47,.36,0),('Inlay',(.006,.71,.93),.55,.19,1.1),('Arc',(.36,.035,1),.24,.16,1.35),('Edge',(.44,.34,.62),.91,.19,0)]:
    mat=bpy.data.materials[name]
    node=mat.node_tree.nodes.get('Principled BSDF')
    for key,value in [('Base Color',(*col,1)),('Metallic',metal),('Roughness',rough),('Emission Color',(*col,1)),('Emission Strength',glow)]:
        node.inputs[key].default_value=value
    mat.diffuse_color=(*col,1)
scene.frame_set(46)
scene.render.resolution_percentage=100
scene.cycles.samples=5
for ob in scene.objects:
    if ob.type=='LIGHT':ob.data.energy*=.78
scene.render.filepath='//Review/'
scene.render.image_settings.file_format='PNG'
bpy.ops.wm.save_as_mainfile(filepath=str(out/'AdaptiveWhip.blend'))
bpy.ops.export_scene.gltf(filepath=str(out/'Whip.glb'),export_format='GLB',export_animation_mode='SCENE')
sys.path.insert(0,str(Path(__file__).resolve().parent))
from sync_glb import sync
sync(out/'Whip.glb','Adaptive Whip')
for marker in sorted(scene.timeline_markers,key=lambda m:m.frame):
    if '--mesh-only' in sys.argv:break
    if '--inspect' in sys.argv and marker.name not in {'Whip_BladeDeploy','Whip_Flex','Whip_StowedCoil','Whip_BladeTip','Whip_Extend'}: continue
    scene.frame_set(marker.frame)
    scene.render.filepath=str(out/'Review'/(marker.name.removeprefix('Whip_')+'.png'))
    bpy.ops.render.render(write_still=True)

