"""Additional articulated rings behind the permanent workshop segment."""
import math

EXTRA=23
PITCH=2.8

def name(i):
    return f'Vertebra_{i:02}'

def skeleton(add,rear,Vector):
    parent='Mid_Core_03'
    for i in range(1,EXTRA+1):
        p=rear+Vector((0.,PITCH*(i-1),0.))
        add(name(i),parent,p,p+Vector((0.,PITCH,0.)),True)
        parent=name(i)

def skin(bpy,make,rear):
    # Overlapping collars close the hinge while turning. Raised dorsal keel,
    # paired swept lateral ridges and a recessed seam on each bone.
    profile=[(-.58,.08),(-.49,.45),(-.28,.68),(.04,.80),(.37,.98),
             (.68,1.),(.98,.97),(1.3,.94),(1.73,.88),(2.1,.83),
             (2.23,.81),(2.32,.72),(2.45,.74),(2.7,.66),(2.94,.47),(3.1,.12)]
    sides=36
    verts=[]
    faces=[]
    groups=[]
    for i in range(1,EXTRA+1):
        start=len(verts)
        r=1.55-.033*(i-1)
        for j,(y,width) in enumerate(profile):
            flare=math.sin(math.pi*j/(len(profile)-1))**2
            for k in range(sides):
                a=k*math.tau/sides
                c,s=math.cos(a),math.sin(a)
                ridge=abs(c)**16
                keel=max(s,0.)**18
                sweep=flare*(ridge+.65*keel)
                verts.append((rear.x+c*r*width*(1+.65*flare*ridge),
                              rear.y+(i-1)*PITCH+y+.47*sweep,
                              rear.z+s*r*width*(.93+.64*flare*keel)))
                if j:
                    u=start+(j-1)*sides+k
                    v=start+(j-1)*sides+(k+1)%sides
                    faces.append((u,u+sides,v+sides,v))
        faces.append(tuple(range(start,start+sides)))
        faces.append(tuple(reversed(range(len(verts)-sides,len(verts)))))
        groups.append((name(i),list(range(start,len(verts)))))
    mesh=bpy.data.meshes.new('Leviathan_Spine')
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    obj=make(mesh.name,mesh)
    for bone,indices in groups:
        obj.vertex_groups.new(name=bone).add(indices,1.,'REPLACE')
    layer=mesh.uv_layers.new()
    for face in mesh.polygons:
        face.use_smooth=len(face.vertices)==4
        seam=any(v%sides==sides-1 for v in face.vertices)
        for idx in face.loop_indices:
            row,k=divmod(mesh.loops[idx].vertex_index%(sides*len(profile)),sides)
            layer.data[idx].uv=(1. if seam and not k else k/sides,row/(len(profile)-1))
    return obj
