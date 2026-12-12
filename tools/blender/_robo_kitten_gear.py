"""Dock equipment authoring source. Blender -b -P ArcaneConduit/tools/blender/_robo_kitten_gear.py -- JOB [--edited].
Build after fitting the body. --edited exports the saved gear scene with manual changes.
The source collection stays separate so the body decimator never consumes optional parts.
"""
import sys, math, struct
from pathlib import Path
import bpy
from mathutils import Vector, Euler

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
# Lives in ArcaneConduit (public); the kitten's Blender helpers (_bootstrap, _creature_rig, _render,
# _robo_kitten) stay in the local SFMAG checkout, which is never published.
SFMAG_BLENDER = ROOT/"SFMAG/tools/blender"
sys.path[:0] = [str(HERE), str(SFMAG_BLENDER), str(SFMAG_BLENDER.parent), str(ROOT/"ArcaneConduit/tools")]
from _bootstrap import bootstrap

LABELS = ("Claws", "Serrated Edge", "Whisper Edge", "Collar", "Capacitor", "Repair Nanites",
          "Barding", "Reactive Plating", "Insulated Lining", "Paw Guards", "Sprint Servos",
          "Silent Pads", "Pack", "Cargo Panniers", "Field Charger") + tuple(
          f"{slot} Mk {tier}" for slot in ("Plating","Blades","Servos","Optics","Core") for tier in ("II","III","IV"))
LABELS += ("Tail blade","Tail laser","Tail flamer","Tail siphon","Articulated tail cuffs",
           "Alloyed steel","Corroding","High carbon","Irradiated","Stainless","Venomous",
           "Alloy","Ergonomic","Experimental alloy","Force extruded","Lightweight","Weighted",
           "Speed","Damage","Climbing talons","Contact leech")
LABELS += ("Magnetic paws","Gecko traction","Inertial stabilizer","Gravity compensator",
           "Phase field generator","Adaptive camouflage","Medical pack","Resource scanner",
           "Salvage module","Conduit amplifier","Holographic decoy","Environmental regulator","Tail stabilizer",
           "Explorer","Specter","Bastion","Arcane Conduit","Civilian",
           "Jacket","Dress collar","Scarf","Boots","Ear covers","Mini backpack",
           "Reinforced polymer","Titanium alloy","Ceramic composite","Reactive metamaterial",
           "Adaptive nanocomposite","Conduit-infused alloy","Quantum phase",
           "Sensor visor","Cheek plates","Ear guards","Belly armor","Joint guards","Rider saddle",
           "Left shield","Right recon","Calibrated","Refined","Advanced","Superior",
           "Left shoulder mount","Right shoulder mount","Landing springs","Limb armor")
assert len(LABELS)==98
# Atlas tiles: ceramic, graphite, copper, aqua, grip, nickel, medical, amber.
MAT = r"Materials\Actors\RoboKitten\RoboKitten_Gear.mat"

class Part:
    def __init__(self):
        self.vertices, self.faces, self.tiles, self.weights = [], [], [], {}
        self.boxes = []   # (bone, first vertex, vertex count): placement source for the TRELLIS fit

    def shell(self, bone, center, size, tile, rot=(0,0,0), sides=0, taper=1):
        # Bevelled rectangular extrusions or turned housings. Local +Z is the cap.
        outline = [(math.cos(i*math.tau/sides), math.sin(i*math.tau/sides)) for i in range(sides)] if sides else [
            (-.75,-1),(.75,-1),(1,-.75),(1,.75),(.75,1),(-.75,1),(-1,.75),(-1,-.75)]
        n = len(outline)
        start = len(self.vertices)
        matrix = Euler(tuple(map(math.radians, rot))).to_matrix()
        for z,r in ((-1,1),(.66,1), (1,.85)):
            k = r*(1+(taper-1)*(z+1)/2)
            for x,y in outline:
                local = Vector((x*k*size[0], y*k*size[1], z*size[2]))*.5
                self.vertices.append((Vector(center)+matrix@local)*.001)
        self.weights.setdefault(bone,[]).extend(range(start,len(self.vertices)))
        self.boxes.append((bone,start,len(self.vertices)-start))
        self.faces.append(tuple(reversed(range(start,start+n))))
        for j in (start,start+n):
            for i in range(n):
                a,b = j+i,j+(i+1)%n
                self.faces.append((a,b,b+n,a+n))
        self.faces.append(tuple(range(start+2*n,start+3*n)))
        self.tiles.extend([tile]*(2*n+2))

    def finish(self, i, arm, root, material):
        name = f"RKG_{i:02}"
        mesh = bpy.data.meshes.new(LABELS[i])
        mesh.from_pydata(self.vertices,[],self.faces)
        mesh.update()
        obj = bpy.data.objects.new(name,mesh)
        bpy.context.scene.collection.objects.link(obj)
        obj.parent = root
        obj["upgrade"] = LABELS[i]
        obj["Material_Path"] = MAT
        obj.modifiers.new("Armature","ARMATURE").object = arm
        for bone,indices in self.weights.items():
            assert bone in arm.data.bones, bone
            obj.vertex_groups.new(name=bone).add(indices,1,"REPLACE")
        mesh.materials.append(material)
        uv = mesh.uv_layers.new(name="UVMap")
        for face,tile in zip(mesh.polygons,self.tiles):
            # Face-local projection keeps each island inside its padded atlas tile.
            axis = (self.vertices[face.vertices[1]]-self.vertices[face.vertices[0]]).normalized()
            up = face.normal.cross(axis)
            xy = [(axis.dot(self.vertices[v]),up.dot(self.vertices[v])) for v in face.vertices]
            x,y = zip(*xy)
            for li,(u,v) in zip(face.loop_indices,xy):
                uv.data[li].uv = ((tile%4+.08+.84*(u-min(x))/(max(x)-min(x)))/4,
                                  1-(tile//4+.08+.84*(v-min(y))/(max(y)-min(y)))/4)
        return obj

def design():
    parts = [Part() for _ in LABELS]
    def add(i,*args):
        parts[i].shell(*args)
    # Bind-pose toe beds in millimetres. BL's toes are weighted to 02 on the fitted mesh.
    feet = [('Leg_FL_03',-99,52,30),('Leg_FR_03',80,145,39),
            ('Leg_BL_02',-70,-85,27),('Leg_BR_03',106,-52,26)]
    for b,x,y,z in feet:
        sign = 1 if x>0 else -1
        width = 34 if 'Leg_F' in b else 27
        add(9,b,(x,y,z-3),(width*1.65,27,10),0)
        for d in (-1,1):
            add(9,b,(x+d*width*.83,y,z*.55),(9,26,z*.73),1,(0,d*17,0))
        add(9,b,(x,y+4,z+2),(21,5,3),3)
        add(10,b,(x+sign*width,y,z*.56),(20,20,9),2,(0,sign*90,0),10)
        add(10,b,(x+sign*(width+5),y,z*.56),(11,11,3),7,(0,sign*90,0),8)
        add(11,b,(x,y,3),(width*2+3,36,7),4)
        for a in (-1,0,1):
            add(11,b,(x+a*width*.6,y+16,6),(width*.54,12,9),4)
            add(22+a,b,(x+a*9,y-7,z+2),(6,10,4),[2,5,3][a+1])
        if 'Leg_F' in b:
            for a in (-1,0,1):
                u=x+a*17
                add(0,b,(u,y+19,15),(13,12,24),5,(-104,0,-a*10),6,.16)
                add(1,b,(u,y+26,16),(6,6,12),2,(-70,0,-a*10),5,.12)
                add(2,b,(u,y+18,20),(10,17,6),4,(-12,0,-a*10))
                add(19+a,b,(u,y+10,23),(12,14,6),[2,3,7][a+1],(-12,0,0))
                # Blade finish, knuckle chassis and tuning inserts are independently selectable.
                for j,tile in enumerate((5,8,9,10,11,12)):
                    add(35+j,b,(u,y+24,13),(11,11,20+j%3*2),tile,(-107,0,-a*10),5+j%3,.18)
                for j,tile in enumerate((5,4,13,2,0,9)):
                    add(41+j,b,(u,y+8,17),(15,11+j,10+j),tile,(-12,0,0),6+j)
                add(47,b,(u,y+16,25),(4,10,3),3,(-18,0,-14))
                add(48,b,(u,y+15,25),(10,7,4),6,(-18,0,0))
                add(49,b,(u,y+30,10),(7,7,18),11,(-144,0,0),6,.1)
                add(50,b,(u,y+20,24),(6,15,4),12,(-23,0,0))
    # The fitted tip and its optical axis follow Tail_04. Leave the sensor ring at Z=245 clear.
    b='Tail_04'
    axis=(-121,0,6)
    for j in range(4):
        add(30+j,b,(0,-73,279),(32,32,16),1,axis,10)
        add(30+j,b,(-1,-66,275),(34,34,4),[5,3,2,12][j],axis,10)
    for d in (-1,1):
        add(30,b,(d*10,-53,265),(10,24,42),11,(-121,d*17,6),5,.12)
        add(30,b,(d*13,-61,271),(4,7,21),2,axis,6,.6)
        add(32,b,(d*14,-55,268),(6,15,27),2,axis,6,.75)
        add(33,b,(d*14,-54,266),(8,13,35),13,(-121,d*12,6),6,.4)
        add(33,b,(d*11,-41,257),(6,8,13),12,axis,6,.25)
    add(31,b,(-2,-53,267),(25,25,31),5,axis,12,.72)
    add(31,b,(-4,-40,255),(19,19,6),1,axis,12)
    add(31,b,(-4,-37,253),(13,13,4),3,axis,12)
    add(32,b,(-2,-54,266),(24,24,28),9,axis,10,1.17)
    add(32,b,(-4,-41,256),(31,31,6),2,axis,10)
    add(32,b,(-4,-38,254),(23,23,4),1,axis,10)
    add(32,b,(-4,-36,253),(12,12,3),7,axis,10)
    add(33,b,(-2,-53,266),(21,21,32),1,axis,8,.5)
    for j in range(3):
        add(33,b,(-2,-60+j*6,271-j*4),(25-j*2,25-j*2,3),12,axis,10)
    for bone,pos,angle,r in [('Tail_01',(1,-144,184),-38,47),
                             ('Tail_02',(-2,-153,218),-4,43),
                             ('Tail_03',(-1,-122,273),-60,40)]:
        add(34,bone,pos,(r,r,10),1,(angle,0,0),12)
        add(34,bone,pos,(r+2,r+2,4),2,(angle,0,0),12)
    # Ribbed gorget with a front clasp, capacitor cells or a medical cross.
    b='Neck'
    for j in range(16):
        t=j*math.tau/16
        add(3,b,(61*math.sin(t),95,137+57*math.cos(t)),(25,16,8),1 if j%2 else 2,(0,j*22.5,0))
    add(3,b,(0,93,195),(32,21,8),0)
    for a in (-1,1):
        add(4,b,(a*8,93,201),(12,12,20),3,(90,0,0),8)
    for size in [(22,7,4),(7,17,4)]:
        add(5,b,(0,93,201),size,6)
    for d in (-1,1):
        b='Spine_02'
        for j in range(3):
            y=15+j*21
            add(6,b,(d*46,y,145+j*5),(11,25,42),0,(12,d*34,0))
            add(7,b,(d*53,y,146+j*5),(8,18,27),5,(12,d*34,0))
            add(8,b,(d*57,y,130+j*5),(9,19,15),4,(12,d*34,0))
            add(15+j,b,(d*25,y+14,156+j*6),(17,19,9),[5,2,3][j],(12,d*24,0))
        b='Spine_01'
        add(12,b,(d*41,-43,155),(13,37,37),1,(0,d*27,0))
        add(13,b,(d*60,-47,136),(35,53,54),0)
        add(13,b,(d*61,-47,160),(37,55,11),1)
        add(13,b,(d*79,-47,142),(5,13,26),2)
        add(13,b,(d*82,-47,139),(3,16,9),1)
        for y in (-65,-29):
            add(13,b,(d*78,y,129),(4,5,27),1)
            add(13,b,(d*81,y,140),(5,5,3),5,(0,d*90,0),6)
        for j in (-1,0,1):
            add(14,b,(d*55,-44+j*12,157),(11,11,38),3,(0,d*32,0),8)
        b='Head'
        add(24,b,(d*30,152,157),(27,20,9),1,(0,d*18,-d*16))
        add(25,b,(d*30,162,157),(20,4,4),3,(0,d*18,-d*16))
        add(26,b,(d*46,146,150),(14,14,21),2,(-90,0,-d*30),10)
        add(26,b,(d*52,156,150),(10,10,4),3,(-90,0,-d*30),10)
    b='Spine_01'
    add(12,b,(0,-44,181),(82,42,16),1,(-23,0,0))
    add(12,b,(0,-44,189),(70,36,9),0,(-23,0,0))
    for x in (-20,0,20):
        add(12,b,(x,-44,194),(8,30,4),2,(-23,0,0))
    for j in range(3):
        add(27+j,'Spine_02',(0,20,160+j*4),(36-j*9,36-j*9,7),[1,2,3][j],(0,0,22.5),8)
    # Optional shells and utility fittings. Independent moving pieces use the body's deformation bones.
    for b,x,y,z in feet:
        d=1 if x>0 else -1
        for a in (-1,1):
            add(51,b,(x+a*14,y,4),(23,32,8),9)
            add(51,b,(x+a*14,y+14,6),(18,6,8),3)
        for j in range(4):
            add(52,b,(x,y-14+j*10,3),(52,7,7),8,(0,0,(-1)**j*6))
        add(72,b,(x,y,16),(64,40,32),15,(0,0,0),8)
        add(72,b,(x,y,28),(66,41,9),14,(0,0,0),8)
        for j in range(3):
            add(96,b,(x+d*30,y,8+j*6),(15,15,5),[1,7,1][j],(0,0,0),8)
    for d in (-1,1):
        side='L' if d<0 else 'R'
        b='Leg_F'+side+'_01'
        add(86,b,(d*77,24,84),(35,35,14),1,(0,d*90,0),10)
        add(86,b,(d*84,24,84),(26,26,8),5,(0,d*90,0),10)
        add(97,b,(d*70,33,99),(20,39,50),5,(16,d*21,0))
        add(97,b,(d*78,33,102),(9,15,37),2,(16,d*21,0))
        lower='Leg_FL_02' if d<0 else 'Leg_FR_03'
        add(97,lower,(d*98,6 if d<0 else 112,39),(14,24,35),1,(0,d*12,0))
        b='Leg_B'+side+'_01'
        add(97,b,(d*69,-103,113),(17,41,45),5,(0,d*14,0))
        add(53,b,(d*78,-101,111),(30,30,10),1,(0,d*90,0),10)
        add(53,b,(d*84,-101,111),(17,17,5),3,(0,d*90,0),8)
        b='Ear_'+side
        x,y,z=((-69,106,178) if d<0 else (82,99,181))
        add(73,b,(x,y,z),(55,42,54),15,(0,d*20,0),8,.4)
        add(73,b,(x,y,z-16),(52,46,11),14,(0,d*20,0),8)
        add(84,b,(x+d*9,y+6,z),(15,26,52),5,(0,d*23,0),6,.44)
        b='Head'
        add(82,b,(d*32,162,135),(52,8,12),15,(0,d*7,-d*16))
        add(82,b,(d*32,166,134),(44,4,3),3,(0,d*7,-d*16))
        add(83,b,(d*59,146,110),(17,32,35),0,(0,d*15,-d*24))
        b='Spine_02'
        add(94 if d<0 else 95,b,(d*51,48,147),(16,33,21),1,(0,d*17,0))
        # Mixable trim families occupy distinct shoulder, rib and dorsal channels.
        for j in range(3):
            add(64,b,(d*49,19+j*20,145+j*5),(11,19,35),0,(12,d*33,0))
            add(65,b,(d*54,16+j*21,141+j*5),(9,20,27),9,(12,d*28,0),6,.52)
            add(66,b,(d*60,15+j*22,134+j*6),(17,24,43),5,(8,d*20,0))
            add(67,b,(d*56,19+j*20,147+j*5),(9,12,35),13,(12,d*36,0))
            add(67,b,(d*61,19+j*20,150+j*5),(4,4,32),3,(12,d*36,0))
            add(56,b,(d*58,20+j*20,123+j*6),(8,18,16),15,(0,d*15,0),6)
        add(68,b,(d*48,32,140),(14,72,17),14,(12,d*22,0))
        add(69,b,(d*50,28,120),(18,79,79),15,(11,d*8,0))
        add(69,b,(d*59,28,119),(5,77,8),14,(11,d*8,0))
        # Material progression is a selectable inlay, independent of the chassis marks.
        for j,tile in enumerate((4,5,0,8,13,3,12)):
            add(75+j,b,(d*36,54,162),(21,48,10),tile,(12,d*31,0),6+j)
            add(75+j,b,(d*39,54,167),(5+j,28,4),1 if j<4 else 11,(12,d*31,0))
        for j in range(4):
            add(90+j,'Neck',(d*(10+8*j),94,193-j*3),(5,13,5),[5,2,3,7][j],(0,d*22,0))
    for j in range(12):
        t=j*math.tau/12
        for i,y,depth,tile in [(70,86,9,14),(71,76,18,6)]:
            add(i,'Neck',(63*math.sin(t),y,134+56*math.cos(t)),(34,depth,9),tile,(0,j*30,0))
    add(70,'Neck',(0,87,75),(17,12,21),7,(0,0,0),8)
    add(71,'Neck',(-55,49,125),(16,68,21),6,(28,0,12))
    for j in range(4):
        add(85,'Spine_01' if j<2 else 'Spine_02',(0,-35+j*23,61),(67,22,13),9 if j%2 else 5)
    b='Spine_01'
    add(74,b,(0,-46,188),(60,45,32),14,(-19,0,0))
    add(74,b,(0,-42,203),(60,31,9),15,(-19,0,0))
    add(87,b,(0,-42,183),(80,58,14),14,(-18,0,0))
    for y in (-66,-19):
        add(87,b,(0,y,203 if y< -30 else 184),(74,10,22),9,(-18,0,0))
    for j in range(3):
        add(63,'Tail_01',(0,-142,173+j*6),(54-j*3,48-j*3,5),[1,7,1][j],(-38,0,0),12)
    # Left and right equipment rails. Each device has its own housing and functional detail.
    for i,d,tile in [(54,-1,13),(55,1,3),(57,-1,0),(58,1,7),(59,1,5),(60,-1,12),
                     (61,1,13),(62,-1,8),(88,-1,3),(89,1,5)]:
        y=-47 if i in (54,57,59,62) else 44
        b='Spine_01' if y<0 else 'Spine_02'
        x=d*59
        add(i,b,(x,y,150),(24,36,32),1)
        add(i,b,(x+d*12,y,150),(28,28,8),tile,(0,d*90,0),6+i%6)
        if i==57:
            for u,v in [(21,6),(6,21)]:
                add(i,b,(x-17,y,150),(3,u,v),6)
        elif i in (58,89):
            add(i,b,(x,y,172),(12,12,29),5,(0,0,0),8)
            add(i,b,(x,y,186),(21,21,9),tile,(0,0,0),8)
            add(i,b,(x,y+10,186),(9,9,5),3,(-90,0,0),8)
        elif i in (59,62):
            for j in (-1,0,1):
                add(i,b,(x+d*17,y+j*7,150),(4,4,21),2 if i==59 else 9,(15,0,0))
        else:
            add(i,b,(x+d*17,y,150),(19,19,5),9,(0,d*90,0),8)
            add(i,b,(x+d*20,y,150),(11,11,5),tile,(0,d*90,0),8)
            if i==61:
                add(i,b,(x,y,170),(19,19,11),3,(0,0,0),6,.36)
    return parts

def texture(mat,path):
    mat.use_nodes=True
    nodes=mat.node_tree.nodes
    shader=nodes.get('Principled BSDF')
    for old in [n for n in nodes if n.type=='TEX_IMAGE']:   # a rebuilt atlas replaces the last one
        nodes.remove(old)
    tex=nodes.new('ShaderNodeTexImage')
    tex.image=bpy.data.images.load(str(path))
    tex.image.pack()
    tex.location=(-400,300)
    mat.node_tree.links.new(tex.outputs['Color'],shader.inputs['Base Color'])

def build(job, edited=False):
    from _creature_rig import _addon
    import nif_collision as nc
    bootstrap()
    out = job/'gear'
    out.mkdir(exist_ok=True)
    scene = out/'RoboKitten_Gear.blend'
    bpy.ops.wm.open_mainfile(filepath=str(scene if edited else job/'rig/robo_kitten.blend'))
    arm = bpy.data.objects['RoboKitten_Body'].find_armature()
    import _robo_kitten_gear_trellis as trellis
    # Real meshes once every family has its TRELLIS GLB (ArcaneConduit/tools/kitten_gear_trellis.py);
    # --boxes keeps the bevelled-box placeholders.
    use_trellis = '--boxes' not in sys.argv and trellis.available()
    def fit(root, mat, only=None):
        trellis.build_parts(job, arm, bpy.data.objects['RoboKitten_Body'], root, mat, design(), LABELS, MAT, only)
        texture(mat, out/'maps/RoboKitten_Gear_color.png')
    if not edited and scene.exists() and '--regenerate' not in sys.argv:
        # Reuse the authored pieces while taking the latest skeleton and body.
        with bpy.data.libraries.load(str(scene),link=False) as (src,dst):
            dst.objects=[n for n in src.objects if n.startswith('RKG_') or n=='RoboKitten_Gear']
        for obj in dst.objects:
            bpy.context.scene.collection.objects.link(obj)
            for mod in obj.modifiers:
                if mod.type=='ARMATURE':
                    mod.object=arm
        root=bpy.data.objects['RoboKitten_Gear']
        mat=bpy.data.objects['RKG_00'].data.materials[0]
        if use_trellis:
            # Box placeholders become TRELLIS parts; TRELLIS parts already in the scene (maybe hand edited) stay.
            boxes={i for i in range(len(LABELS))
                   if (bpy.data.objects.get(f"RKG_{i:02}") or {}).get('source')!='trellis'}
            if boxes:
                fit(root,mat,boxes)
                # The pieces were appended (local copies): drop the stale library entry, or Blender refuses
                # to overwrite the file it came from. The gear scene is the editable source.
                for lib in [l for l in bpy.data.libraries if Path(bpy.path.abspath(l.filepath)).resolve()==scene.resolve()]:
                    bpy.data.libraries.remove(lib)
                bpy.ops.wm.save_as_mainfile(filepath=str(scene))
        for i,part in enumerate(design()):
            if not bpy.data.objects.get(f"RKG_{i:02}"):
                part.finish(i,arm,root,mat)
    elif not edited:
        root = bpy.data.objects.new('RoboKitten_Gear',None)
        bpy.context.scene.collection.objects.link(root)
        mat = bpy.data.materials.get(MAT) or bpy.data.materials.new(MAT)
        atlas=out/'maps/RoboKitten_Gear_color.png'
        if atlas.is_file():
            texture(mat,atlas)
        if use_trellis:
            fit(root,mat)
        else:
            for i,part in enumerate(design()):
                part.finish(i,arm,root,mat)
        bpy.ops.wm.save_as_mainfile(filepath=str(scene))
    root = bpy.data.objects['RoboKitten_Gear']
    _,rig = _addon()
    rig.utils_blender.PluginAssetsFolderPath = lambda: str(out)
    rig.RegisterSkeleton("ratswarm",rig.CreateArmatureDict(arm,[]),overwrite=True)
    bpy.ops.object.select_all(action='DESELECT')
    for obj in [root,*root.children]:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=root
    dest = out/'Meshes/Actors/RoboKitten/Mesh/RoboKitten_Body/RoboKitten_Gear.nif'
    dest.parent.mkdir(parents=True,exist_ok=True)
    result=bpy.ops.export_scene.custom_nif(filepath=str(dest), max_border=0.0,
        export_sf_mesh_hash_result=True,use_internal_geom_data=False,WEIGHTS=True)
    assert 'FINISHED' in result
    nif=nc.NifFile(dest.read_bytes())
    names=set()
    for kind,blob in nif.blocks:
        if kind=='BSGeometry':
            names.add(nif.strings[struct.unpack_from('<i',blob)[0]])
            assert struct.unpack_from('<I',blob,4)[0]==2
            blob[20] |= 1
    assert names=={f'RKG_{i:02}' for i in range(len(LABELS))},names
    dest.write_bytes(nif.encode())
    print('Weight sums fixed on',trellis.fix_weight_sums(dest),'vertices')
    print('Exported',len(names),'optional shapes to',dest)
    if '--preview' in sys.argv:
        from _render import render_turntable
        body=bpy.data.objects['RoboKitten_Body']
        preview=bpy.data.materials.new("Shell preview")
        texture(preview,job/'input/textures_baked/RoboKitten_Body_color.png')
        body.data.materials[0]=preview
        for label,show,angles in [('equipped',(30,34,35,41,47),(135,315)),('alternate',(33,34,40,43,48),(230,)),
                                  ('laser',(31,34,38,45,47),(115,)),('flamer',(32,34,36,46,48),(245,)),
                                  ('explorer',(31,34,38,45,47,51,53,57,58,63,64,76,82,84,86,97),(148,)),
                                  ('civilian',(69,71,72,73,74),(250,))]:
            hide=(2,5,8,11,14) if label in ('equipped','laser') else (1,4,7,10,13)
            for obj in root.children:
                i=int(obj.name[4:])
                obj.hide_render=i in hide or (i>=30 and i not in show)
                if label=='civilian':
                    obj.hide_render=i not in show
                elif label=='explorer' and i in (6,7,12,13,14):
                    obj.hide_render=True
            render_turntable([body,*root.children],out,label,angles=angles,size=720,samples=8)
    return str(dest)

if __name__=='__main__':
    args=sys.argv[sys.argv.index('--')+1:]
    build(Path(args[0]).resolve(),'--edited' in args)

