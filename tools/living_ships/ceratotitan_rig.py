"""Ceratotitan bind-pose anatomy. Coordinates use forward +Y, in metres."""
import math
from mathutils import Vector

def legs():
    for label,sign in [('L',-1),('R',1)]:
        for i,(y,sweep) in enumerate([(0.,2.0),(-4.1,0.),(-7.6,-2.2)],1):
            yield f'Leg_{label}_{i}_',[
                (sign*3.34,y,-.45),(sign*5.45,y+sweep*.6,.40),
                (sign*6.70,y+sweep,-3.65),(sign*6.24,y+sweep-.12,-4.77)]

def configure(spec):
    bones={b['name']:b for b in spec['bones']}
    def joint(name,parent,pos):
        x,y,z=pos
        bones[name]=dict(name=name,parent=parent,head=pos,tail=[x,y+.45,z])
    joint('Core_01','COM',(0,0,0))
    joint('Core_02','Core_01',(0,-2,.1))
    joint('Core_03','Core_02',(0,-5,.1))
    joint('Head','Core_01',(0,1.55,-.95))
    joint('Horn','Head',(0,2,-.9))
    for side,sign in [('L',-1),('R',1)]:
        joint('Pincer_'+side,'Head',(sign*2.65,1.6,-.85))
        joint('Mandible_'+side,'Head',(sign*1.85,2.2,-.8))
        joint('Elytra_'+side,'Core_03',(sign*.6,-3.0,2.05))
        joint('Organ_Lung_'+side,'Core_02',(sign*2.9,-4.5,-.45))
    for prefix,chain in legs():
        for i,point in enumerate(chain[:-1],1):
            joint(prefix+f'{i:02}','Core_03' if i==1 else prefix+f'{i-1:02}',point)
    spec['bones']=list(bones.values())

def smooth(a,b,v):
    t=max(0.,min(1.,(v-a)/(b-a)))
    return t*t*(3-2*t)

def weight_body(o,lift):
    # Separate the inner hooks and outer pincers, blending across their roots.
    o.vertex_groups.clear()
    groups={}
    for v in o.data.vertices:
        x,y,z=-v.co.x,-v.co.y,v.co.z-lift
        side='L' if x<0 else 'R'
        lateral=abs(x)
        weights={}
        def split(name,amount):
            for key in weights: weights[key]*=1.-amount
            weights[name]=amount
        if y>0:
            weights['Core_01']=1.
            split('Head',smooth(.95,2.55,y))
            if y>1.5:
                outer=smooth(2.65,3.85,lateral) if y<9 else 1.
                flex=smooth(1.55,4.,y)
                split('Mandible_'+side,flex*(1-outer))
                split('Pincer_'+side,flex*outer)
            else:
                split('Horn',smooth(.6,1.5,y)*smooth(.1,1.1,z))
        else:
            weights['Core_02']=1.
            split('Core_03',smooth(1.,4.,-y))
            if z>0:
                split('Elytra_'+side,smooth(.3,1.9,z)*smooth(.1,1.25,lateral)*smooth(1.,4.,-y))
            elif lateral>2.75:
                split('Organ_Lung_'+side,.65*smooth(2.75,3.65,lateral)*smooth(0.,2.,-y))
            else:
                split('Organ_Heart',.25*smooth(1.25,0.,lateral)*smooth(-2.,-3.1,z))
        for name,w in weights.items():
            if w<.0001:continue
            if name not in groups:groups[name]=o.vertex_groups.new(name=name)
            groups[name].add([v.index],w,'REPLACE')

def make_legs(bpy,make,place):
    # Overlap the plates around each hinge. The distal plate curves to a hooked tip.
    verts,faces,groups=[],[],{}
    rings=16
    for prefix,chain in legs():
        for j,(a,b) in enumerate(zip(chain,chain[1:])):
            p,q=Vector(a),Vector(b)
            tangent=(q-p).normalized()
            u=tangent.cross(Vector((0,1,0))).normalized()
            v=tangent.cross(u)
            start=len(verts)
            radius=(.65,.49,.32)[j]
            for step in range(17):
                t=step/16.
                center=p.lerp(q,t)+tangent*(-.17*(1-t)+(.12 if j<2 else 0)*t)
                center+=u*math.sin(math.pi*t)*(.19 if j<2 else .12)
                r=radius*(1.-.38*t)*(.9+.1*math.cos(6*math.pi*t))
                if j==2:r*=1.-.96*t*t
                if step in (0,16):r*=.65
                for k in range(rings):
                    theta=math.tau*k/rings
                    scale=1+.12*math.cos(3*theta)
                    verts.append(tuple(place(center+scale*r*(u*math.cos(theta)+.76*v*math.sin(theta)))))
                    if step:
                        base=start+(step-1)*rings
                        n=(k+1)%rings
                        faces.append((base+k,base+n,base+n+rings,base+k+rings))
            faces.extend([tuple(reversed(range(start,start+rings))),tuple(range(len(verts)-rings,len(verts)))])
            groups[prefix+f'{j+1:02}']=list(range(start,len(verts)))
    mesh=bpy.data.meshes.new('Ceratotitan_Legs')
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    obj=make(mesh.name,mesh)
    for name,ids in groups.items():obj.vertex_groups.new(name=name).add(ids,1,'REPLACE')
    layer=mesh.uv_layers.new()
    for poly in mesh.polygons:
        poly.use_smooth=len(poly.vertices)==4
        for i in poly.loop_indices:
            x,y,z=mesh.vertices[mesh.loops[i].vertex_index].co
            layer.data[i].uv=(x*.18+y*.07,z*.24+y*.12)
    return obj
