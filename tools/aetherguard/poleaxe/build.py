"""Stage the Gyre poleaxe as a small master and six independent native surfaces."""
import sys, struct, shutil
from pathlib import Path
import numpy as np
import trimesh as tm

tools=Path(__file__).resolve().parents[2]
sys.path[:0]=[str(tools/'d2_native'),str(tools)]
import meshes as m
import build_aetherguard as ag
from build_weave_skin import encode, string as catalog_name
import magitech_weapons as w
import sfform as sf
import sfplugin as plugin

out=m.ROOT/'Build/GravityPoleaxe'
data=m.STAGE=out/'Data'
model=r'ArcaneConduit\weap_gyre.nif'
name='Gyre | Gravity Poleaxe'
editor='Arc_Weap_GravityPoleaxe'
file=data/'ArcaneConduit-GravityPoleaxe.esm'
steel,grip,flux,gauge=[],[],[],[]
point,crescent=[],[]

def rod(parts,y0,y1,r,x=0):
    parts.append(tm.creation.cylinder(radius=r,segment=[[x,y0,0],[x,y1,0]],sections=16))

def bevel(parts,outline,thickness):
    # Convex points on the cutting rim meet a raised ridge on each cheek.
    rim=np.array([(x,y,0.) for x,y in outline])
    center=rim.mean(axis=0)
    vertices=np.vstack([rim,center+[0,0,thickness],center-[0,0,thickness]])
    parts.append(tm.convex.convex_hull(vertices))

rod(grip,-.46,1.03,.020)
for y in np.arange(-.32,.31,.032):
    rod(grip,y,y+.027,.023)
for y in (-.42,-.36,.32,.39,.67,.79,.93,1.01):
    rod(steel,y-.022,y+.022,.033)
    rod(flux,y-.007,y+.007,.035)
# Moving ember collar, steel ticks every 25%, double collar at the redline.
rod(gauge,.409,.431,.043)
for tick in range(9):
    y=.42+.045*tick
    rod(steel,y-.003,y+.003,.027)
rod(flux,.589,.61,.032)
for x in (-.018,.018):
    rod(flux,.39,.8,.006,x)
rod(steel,.79,1.04,.045)
bevel(point,[(-.048,1.02),(0,1.36),(.048,1.02),(0,.94)],.025)
bevel(flux,[(-.014,1.06),(0,1.24),(.014,1.06),(0,1.02)],.032)
bevel(crescent,[(-.03,.83),(-.26,.77),(-.16,.94),(-.028,.98)],.036)
bevel(steel,[(0,-.56),(-.045,-.44),(0,-.36),(.045,-.44)],.041)
# Swept crescent. A continuous inner spine ties the bevels to the socket.
bevel(crescent,[(0,.84),(.18,.73),(.235,1.04),(0,.98)],.043)
for i in range(14):
    def edge(j,r):
        a=-1.04+1.94*j/14
        return (-.018+r*np.cos(a),.922+r*np.sin(a))
    for part,lo,hi,z in [(crescent,.23,.34,.022),(flux,.252,.269,.028),(flux,.333,.343,.006)]:
        bevel(part,[edge(i,lo),edge(i,hi),edge(i+1,hi),edge(i+1,lo)],z)
for part,radius in [(grip,.077),(flux,.065)]:
    for z in (-1,1):
        stone=tm.creation.icosphere(subdivisions=1,radius=radius)
        stone.apply_scale([1,1,.55])
        stone.apply_translation([.068,.91,z*(.029 if part is grip else .056)])
        part.append(stone)

doc=m.NifFile(m.TEMPLATE)
node,geo,bsx,shader,extra=doc.blocks
doc.blocks=[node,bsx]
children=[]
assets=[]
collision=bytearray(b'WSK1')
scene=tm.Scene()
for key,mat,parts,color in [('GyreSteel','solid',steel,[160,176,205]),('GyreGrip','smoked',grip,[31,22,49]),('GyreFlux','energy',flux,[32,230,255]),('GyreHeat','ember',gauge,[255,102,21]),('GyrePoint','solid',point,[160,176,205]),('GyreEdge','solid',crescent,[160,176,205])]:
    mesh=tm.util.concatenate(parts)
    assert mesh.is_watertight and mesh.is_winding_consistent
    mesh.visual.face_colors=color+[255]
    scene.add_geometry(mesh,node_name=key)
    v=mesh.vertices[mesh.faces.ravel()]
    n=np.repeat(mesh.face_normals,3,axis=0)
    t=m.unit(np.cross(np.eye(3)[np.argmin(abs(n),axis=1)],n))
    uv=np.column_stack([v[:,0]+v[:,2]+.5,v[:,1]*.5+.3])
    path,bounds,indices,count=m.export_geo((v,uv,n,np.c_[t,np.full(len(v),3)]),np.arange(len(v)).reshape(-1,3))
    assets.append(data/"Geometries"/(path+".mesh"))
    if parts is point or parts is crescent:
        # Encode the final game mesh, including meshlet indexing and position quantization.
        raw=encode(assets[-1].read_bytes(),[],[])
        collision.extend(catalog_name('GyreContact'+chr(31)+key)+struct.pack('<I',len(raw))+raw)
    material=rf'Materials\ArcaneConduit\conduit_v3_{mat}.mat'
    if parts is gauge:
        material=r'Materials\ArcaneConduit\fx_ember.mat'
    assert (m.ROOT/'Data'/material).is_file()
    i=len(doc.blocks)
    children.append(i)
    b=bytearray(geo[1])
    def string(value):
        doc.strings.append(value)
        return len(doc.strings)-1
    struct.pack_into('<I',b,0,string(key))
    struct.pack_into('<I',b,8,i+2)
    struct.pack_into('<10f',b,76,*bounds)
    struct.pack_into('<I',b,120,i+1)
    struct.pack_into('<II',b,129,indices,count)
    b[145:186]=path.encode()
    doc.blocks.extend([(geo[0],b),(shader[0],struct.pack('<IIi',string(material),0,-1)),
        (extra[0],struct.pack('<II',4,m.material_links.material_id(material)))])
    print(key,len(mesh.faces),'triangles')
# The donor placed BSXFlags after its geometry. Moving it to block 1
# requires fixing the NiNode extra-data link as well as its child list.
root=bytearray(node[1][:76])
assert struct.unpack_from('<I',root,4)==(1,)
struct.pack_into('<I',root,8,1)
from rotor import append_rotors
assets.append(append_rotors(m,doc,children))
doc.blocks[0]=(node[0],root+struct.pack('<10I',9,*children))

def validate_model(raw):
    parsed=m.NifFile(raw)
    assert parsed.encode()==raw
    blocks=parsed.blocks
    def linked(block,offset,expected):
        i=struct.unpack_from('<I',block,offset)[0]
        assert i<len(blocks) and blocks[i][0]==expected, (i,expected)
        return i
    kind,body=blocks[0]
    assert kind=='NiNode' and struct.unpack_from('<I',body,4)==(1,)
    flags=linked(body,8,'BSXFlags')
    count=struct.unpack_from('<I',body,76)[0]
    assert count==9
    seen={0,flags}
    for slot in range(count):
        i=linked(body,80+slot*4,'BSGeometry')
        shape=blocks[i][1]
        assert struct.unpack_from('<I',shape,4)==(1,)
        seen.update((i,linked(shape,8,'NiIntegerExtraData'),linked(shape,120,'BSLightingShaderProperty')))
    assert len(seen)==len(blocks)==2+3*count
catalog=data/'SFSE/Plugins/ArcaneConduit/MeleeMeshes/Gyre.bin'
catalog.parent.mkdir(parents=True,exist_ok=True)
catalog.write_bytes(collision+bytes(1))
assets.append(catalog)
nif=data/'Meshes'/model
nif.parent.mkdir(exist_ok=True,parents=True)
raw=doc.encode()
validate_model(raw)
nif.write_bytes(raw)
scene.export(out/'Gyre.glb')
weapon=sf.weap(editor,ag.form_id(0x800),full=name,model=model,
    desc='Pair with the left Aetherguard fist and both overshoe cores. Hold Left Alt and tap Auxiliary for the primary spell or hold for Whirlwind. Add Kick for lift. Tap Left Alt again for burning winds.',
    weapon_type=sf.WEAPON_ONEHAND_AXE,equip_type=ag.HANDS['right'],
    damage=34,weight=2.4,value=3400,speed=1.,
    wmel=dict(attack_speed=sf.MELEE_ATTACK_AVERAGE,reach=1.86,stagger=1),
    keywords=w._melee_keywords(ag.ASSOCIATION,1),damage_types=[(w.DMGT_PHYSICAL,1)],
    bids=w.IPDS_MELEE_BLADE,bamt=w.MATT_MELEE_BLOCK_BLADE,innr=w.INNR_COMMON_MELEE)
recipe=sf.cobj('co_'+editor,ag.form_id(0x801),workbench=ag.WEAPON_BENCH,
    created=weapon.form_id,count=1,desc=name,
    components=[(ag.CAELUMITE,2),(ag.ZERO_WIRE,3),(ag.ISOCENTERED_MAGNET,2)])
plugin.write_flat_plugin(file,masters=['Starfield.esm'],records=[weapon,recipe],author='ArcaneConduit',
    description=name,is_esm=True,small=True,next_object_id=0x802,group_order=['WEAP','COBJ'])
print(plugin.validate_plugin(file))
header=plugin.read_tes4(file)
assert header.small and header.masters==['Starfield.esm']
records={r.signature:r for r in plugin.iter_records(file,{b'WEAP',b'COBJ'})}
axe=records[b'WEAP']
assert sf.WGEN.unpack(axe.sub(b'WGEN'))['type']==3
assert axe.sub(b'ETYP')==struct.pack('<I',ag.HANDS['right'])
assert records[b'COBJ'].sub(b'CNAM')==struct.pack('<I',axe.form_id)
dll=Path('SFSE/Plugins/MadScience.dll')
(data/dll).parent.mkdir(parents=True,exist_ok=True)
shutil.copy2(m.ROOT/'Build/Data'/dll,data/dll)
shutil.copy2(Path(__file__).with_name('README.md'),out/'README.md')
import zipfile, subprocess
subprocess.run([sys.executable,Path(__file__).with_name('scripts.py')],check=True)
assets.extend(data/'Scripts'/(name+'.pex') for name in ['arc_gyre','arc_conduitcontroller'])
grid=Path('SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid')
(data/grid).mkdir(exist_ok=True,parents=True)
for name in ['index.html','brew.js','gyre.js','gyre.css']:
    shutil.copy2(tools.parent/'UI'/grid/name,data/grid/name)
    assets.append(data/grid/name)
with zipfile.ZipFile(out/'Gyre.zip','w',compression=zipfile.ZIP_DEFLATED) as package:
    for item in [file,nif,*assets,data/dll,out/'README.md']:
        package.write(item,item.relative_to(out))
with zipfile.ZipFile(out/'Gyre.zip') as package:
    assert package.testzip() is None and len(package.namelist())==18
    print(package.namelist())
