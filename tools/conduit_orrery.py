"""Orrery Conduit. Author in millimetres, store editable Y-up GLBs in metres.
The normal export reads the GLBs. Only an explicit sculpt regenerates them.
"""
from collections import defaultdict
from math import sin, cos, tau
from pathlib import Path
import hashlib, json, struct, subprocess, tempfile
import numpy as np
import trimesh as tm
from PIL import Image
import conduit_sight as cs
import conduit_tint as tint
from conduit_weapon import add_node
from nif_proxy import hide_proxy
from starfield_mesh import read_mesh
import ba2

SRC = Path(__file__).resolve().parents[1] / 'assets/ConduitOrrery'
DATA, STAGE = cs.sfpaths.DATA, cs.sfpaths.STAGE
SEATS = dict(spine=(0,0,0), barrel=(0,375.6,60), grip=(0,85.2,39.6),
             cell=(0,182,25.56), mag=(0,309.6,25.56), weave=(0,230.4,112.18),
             sights=np.array(cs.P_SCOPE)*1000)
COLORS = ['202532','475567','b68752','d5cbb2','168dff','a34bff','ff6422','e2faff']
PATTERNS = {
    3: 'Pyrolysis Entropy Kinetics Tactics',
    4: 'Bindings Synthetics Clockwork Osmotics',
    5: 'Abyssal Phasics Gravitics Vitalics',
    6: 'Cryonics Hydromancy Atmospherics Celestial',
    8: 'Voltaics Illumination Photonics Runics'}
SCHOOL = {s:n for n,names in PATTERNS.items() for s in names.split()}
assert set(SCHOOL) == set(tint.SCHOOLS)

# Local pivots keep magnitude, heat and corruption effects off the optic sockets.
PIVOTS = dict(Grip=(0,66,-18), GripTap=(0,107,1), GripCollar=(0,78,47),
              Trigger=(0,111,22), FirePlate=(0,99,0), MaterialStrip=(0,250,45),
              Weave=(0,285,64), Lattice=(0,294,94), Cell=(0,181,-21),
              Mag=(0,306,-14), Barrel=(0,406,60), Rails=(0,420,60),
              RodRing=(0,560,60), Ring_01=(0,478,60), Ring_02=(0,660,60),
              Vent_L=(-39,440,30), Vent_R=(39,440,30), IrisPorts=(0,519,30),
              Focus=(0,723,60), FocusLens=(0,745,60))
PIVOTS.update({f'Rod_{i+1:02}':(0,561,60) for i in range(5)})
PIVOTS={'Conduit_'+k:v for k,v in PIVOTS.items()}
for overlay in SRC.glob('*.flp.json'):
    for key in json.loads(overlay.read_text())['nodes']:
        if key.startswith('Conduit_'): assert key in PIVOTS,key

# Body.glb (conduit_body.py, 2026-12-12): the textured TRELLIS art of the new concept, labelled with
# the node names the native controller drives and with its own pivots in Body.json. When present it
# replaces every Orrery part except the sights; PIVOTS and the iris centre come from Body.json.
# Aster uses the same sockets, templates, school irises and material pipeline.
import os
ART = SRC.with_name('ConduitAster') if os.environ.get('ARC_BODY') == 'Aster' else SRC
BODY,BODY_JSON=ART/'Body.glb',ART/'Body.json'
# 12-14: user found the gun "not very clear" with too much see-through; all glass tiers raised.
TIER_OPACITY=dict(solid=1.0,smoked=.65,glass=.55,crystal=.72,energy=.75,enamel=.94)
# Aster petal hinge travel in radians. Must equal AsterMotion::kPetalTravel (SFCoreFixes);
# conduit_aster.py checks the header. The petal sweep check below bounds the whole travel.
ASTER_TRAVEL=1.6
KEEP_ORRERY=('Iron','ScopeRail')
IRIS_CENTER=np.array([0.,754.,60.])
def body_active():
    return BODY.exists() and BODY_JSON.exists()
# Sight rise (user 2026-12-12, "raise sights"): with its own aim data (conduit_zoom.py) the Conduit no
# longer has to keep the Big Bang's sight line. The sights, the scope rail and P-Scope go up by
# SIGHT_RISE metres, and every clearance limit below moves with them.
SIGHT_RISE=0.0
HAND_Y=0.0
if body_active():
    SIGHT_RISE=float(json.loads(BODY_JSON.read_text(encoding='utf-8')).get('sight_rise',0.0))
    if ART!=SRC:
        HAND_Y=float(json.loads(BODY_JSON.read_text(encoding='utf-8')).get('hand_y',0.0))
HAND_SHIFT=np.array([0.,HAND_Y,0.])
P_SCOPE_R=(cs.P_SCOPE[0],cs.P_SCOPE[1],cs.P_SCOPE[2]+SIGHT_RISE)
SEATS['sights']=np.array(P_SCOPE_R)*1000
if body_active():
    _pv=json.loads(BODY_JSON.read_text(encoding='utf-8'))['pivots']
    IRIS_CENTER=np.array(_pv.pop('Conduit_Ring_Iris'))*1000
    PIVOTS={k:tuple(np.array(v)*1000) for k,v in _pv.items() if k.startswith('Conduit_')}

def polar(y,r,a):
    return np.array([r*cos(a),y,60+r*sin(a)])

def sculpt(dest):
    dest.mkdir(exist_ok=True,parents=True)
    pieces = defaultdict(list)
    def put(m,c):
        pieces[(part,node,c)].append(m)
    def rod(a,b,r,c,k=8):
        put(tm.creation.cylinder(radius=r,segment=[a,b],sections=k),c)
    def path(points,r,c,k=6):
        for a,b in zip(points,points[1:]):
            rod(a,b,r,c,k)
    def block(x,y,z,w,l,h,c,bevel=2):
        # Chamfered instrument housings with clipped ends.
        d=np.minimum([w,l,h],bevel*2.0)/2.1
        half=np.array([w,l,h])/2
        p=[np.array([x,y,z])+sign*(half-d*axis)
           for sign in tm.creation.box().vertices*2 for axis in np.eye(3)]
        put(tm.convex.convex_hull(np.array(p)),c)
    def collar(y,r,t,w,c,k=32):
        m=tm.creation.annulus(r-t,r,height=w,sections=k)
        m.apply_transform(tm.transformations.rotation_matrix(tau/4,[1,0,0]))
        put(m.apply_translation([0,y,60]),c)
    def jewel(a,b,r,c,k=6):
        a,b=np.array(a),np.array(b)
        m=tm.creation.cylinder(radius=r,segment=[a*.77+b*.23,a*.23+b*.77],sections=k)
        put(tm.convex.convex_hull(np.vstack([m.vertices,a,b])),c)
    def save(name):
        scene=tm.Scene()
        for (slot,label,finish),parts in pieces.items():
            obj=tm.util.concatenate(parts)
            obj.vertices=obj.vertices[:,[0,2,1]]*[.001,.001,-.001]
            obj.visual=tm.visual.ColorVisuals(mesh=obj,vertex_colors=list(bytes.fromhex(COLORS[finish]))+[255])
            key=f'{slot}__{label}__{finish}'
            scene.add_geometry(obj,geom_name=key,node_name=key)
        scene.export(dest/name)
        pieces.clear()

    part,node='grip','Conduit_Grip'
    # Rear hand frame and insulated ribbing.
    rod((0,46,-85),(0,86,51),24,0,10)
    for j in range(8):
        p=np.array([0,47+j*4,-79+j*13])
        rod(p,p+[0,1.6,5],25,1 if j%3 else 2,10)
    block(0,47,-88,54,59,15,1,5)
    path([(0,56,-54),(0,119,-49),(0,132,31)],5,2)
    node='Conduit_Trigger'
    path([(0,110,22),(0,109,0),(0,101,-12)],4,1)
    node='Conduit_FirePlate'
    block(0,102,1,16,6,18,4)
    node='Conduit_GripTap'
    path([(0,82,12),(0,93,17),(0,107,16)],2,5)
    node='Conduit_GripCollar'
    block(0,78,47,61,62,36,1,6)
    part,node='spine','Chassis'
    block(0,222,47,57,307,54,0,7)
    block(0,186,76,52,213,29,1,6)
    block(0,313,81,42,129,29,1,4)
    block(0,224,26,62,297,17,2,4)
    for side in (-1,1):
        for j in range(3):
            x=side*(22+7*j)
            z=85-16*j
            rod((x,70,z),(x,199,z),9,4+j,12)
            for y,w in [(67,12),(92,4),(124,5),(156,5),(186,14)]:
                rod((x,y,z),(x,y+w,z),11,2 if w<10 else 0,10)
        for j in range(5):
            y=212+32*j
            block(side*32,y,59,10,27,63,1,4)
            rod((side*35,y,55),(side*41,y,55),13,2,6)
            jewel((side*43,y,32),(side*43,y,86+j%2*9),9,[5,6,4,7,5][j])
            for i in range(j+1):
                block(side*39,y-8+i*4,89,5,2,3,3,.6)
    # Recessed rear charge gauges, visible to the player with either optic.
    for s in (-1,1):
        for j in range(3):
            x,z=s*(22+7*j),85-16*j
            for y,r,c in [(65,9,2),(63,7.6,0),(62,5.2,[4,5,6][j]),(61,2.6,1)]:
                rod((x,y,z),(x,y+2.1,z),r,c,12)
        path([(s*11,68,91),(s*11,59,80),(s*11,59,52),(s*26,65,34),
              (s*36,100,30),(s*36,181,30)],3,1)
        # Lower structural yoke, separated from the energy windings.
        path([(s*36,316,16),(s*36,375,6),(s*27,418,9),(s*19,470,17)],7,1,8)
        path([(s*41,316,15),(s*41,376,7),(s*32,418,10),(s*24,468,17)],2,2)
        for y in (330,348,366):
            rod((s*35,y,12),(s*41,y,11),4,2)
        for j in range(3):
            block(s*7,58,62+j*5,4,2,2,4+j,.4)
    block(0,63,72,24,11,40,0,4)
    jewel((0,56,59),(0,56,88),4,7)
    block(0,63,37,51,22,21,1,6)
    for j in range(5):
        block(0,52,31+3*j,25-j*3,2,1.2,0,.3)
    part,node='cell','Conduit_Cell'
    for x in [-18,18]:
        rod((x,181,-66),(x,181,24),17,1,10)
        for z in [-61,-49,-37,-25,-13,-1]:
            rod((x,181,z),(x,181,z+5),18,4 if x<0 else 5,10)
    block(0,181,-69,75,43,15,2,4)
    part,node='mag','Conduit_Mag'
    block(0,306,-14,71,110,77,0,9)
    block(0,306,-55,76,117,15,1,5)
    for s in (-1,1):
        block(s*35,303,-14,8,95,48,1,3)
        for j in range(7):
            block(s*40,264+13*j,-13,4,7,31,6 if j<4 else 2,1)
    part,node='weave','Conduit_Lattice'
    node='Conduit_Weave'
    for side in (-1,1):
        for j in range(5):
            block(side*40,212+32*j,41,6,16,4,4+j%4,1)
    node='Conduit_Lattice'
    for y in [222,251,280,309,338,367]:
        block(0,y,94,46,12,9,2,2)
    part,node='spine','ScopeRail'
    v,f=cs.rail()
    put(tm.Trimesh(v*1000,f),0)
    part,node='sights','Iron'
    v,f=cs.sights()
    put(tm.Trimesh(v*1000+SEATS['sights'],f),0)
    for s in [-1,1]:
        block(s*7.5,271,126,2,1.6,2,7,.4)
    block(0,597,121,2.1,1.4,3.5,7,.3)
    part,node='barrel','Conduit_Barrel'
    # Four independent collars around the projection chamber.
    for j in range(4):
        for i in range(12):
            a=(i+.5*(j%2))*tau/12
            rod(polar(382+j*14,38,a),polar(382+j*14,42,a),3,4+j if i%3==0 else 2)
    for s in [-1,1]:
        for y in (392,420):
            for x,r,c in [(39,13,0),(42,11,2),(44,8,1),(45,5,7)]:
                rod((s*x,y,60),(s*(x+3),y,60),r,c,8)
    for y,w,r in [(385,25,42),(404,9,45),(421,19,39),(438,5,41)]:
        collar(y,r,12,w,2 if w<10 else 1,16)
    # Isolated exposure paths from the rear bank into the chamber.
    for i in range(4):
        s=1 if i%2 else -1
        z=35 if i<2 else 74
        node='Conduit_MaterialStrip'
        part='spine'
        path([(s*33,175,z),(s*54,205,z),(s*55,348,z),(s*34,377,z)],3.6,4+i,10)
        for y in [216,274,336]:
            rod((s*55,y,z),(s*55,y+6,z),5,2,10)
        part,node='barrel','Conduit_Rails'
        path([(s*34,377,z),(s*36,406,z),(s*23,447,z),(s*12,467,60)],3.5,4+i,10)
    for side in (-1,1):
        node='Conduit_Vent_L' if side<0 else 'Conduit_Vent_R'
        for j in range(3):
            x=side*(32+6*j)
            rod((x,420,37),(x,455,23),5,1,6)
            rod((x,454,23),(x,457,22),3,6,6)
    node='Conduit_IrisPorts'
    for side in (-1,1):
        for j in range(3):
            rod((side*26,500+j*9,36),(side*35,506+j*9,28),4,2,6)
            rod((side*34,505+j*9,29),(side*37,509+j*9,26),3,6,6)
    node='Conduit_RodRing'
    jewel((0,410,60),(0,706,60),13,7,8)
    for j in range(4):
        path([polar(439+i*9,16+4*sin(i*tau/13),j*tau/4+i*tau/22)
              for i in range(29)],2.8,4+j)
    for j in range(5):
        node=f'Conduit_Rod_{j+1:02}'
        a=j*tau/5
        jewel(polar(455,27,a),polar(677,27,a),3,2)
        for y in [495,584,651]:
            rod(polar(y,27,a),polar(y+8,27,a),3.5,4+j%4,6)
    node='Conduit_RodRing'
    for y in [466,548,635,673]:
        collar(y,23,3,5,2,12)
    node='Suspension'
    for j,y in enumerate([478,538,600,660,709]):
        node={0:'Conduit_Ring_01',3:'Conduit_Ring_02'}.get(j,'Suspension')
        r=[39,47,41,40,38][j]
        collar(y,r,5,10,1,32)
        collar(y-5,r+1,3,2,2)
        collar(y+5,r+1,3,2,2)
        collar(y,r+1,2,3,4+j%4)
        for i in range(8):
            a=tau*(i+j*.33)/8
            rod(polar(y,r-6,a),polar(y,r+2,a),4,2,6)
    # Suspended diamond circuits with asymmetric spurs and broken orbits.
    node='Conduit_Ring_Sigils'
    for j,y in enumerate([505,568,630,686]):
        for i in range(8):
            a=tau*(i+.5*j)/8
            path([polar(y+dy,35,a+da) for dy,da in
                  [(-9,0),(0,.145),(9,0),(0,-.145),(-9,0),(-9,-.35),(-4,-.42)]],1,4+(i+j)%4,4)
    node='Conduit_Focus'
    for i in range(12):
        a=tau*i/12
        rod(polar(704,30,a),polar(730,32,a),4,2 if i%2 else 1)
    collar(723,33,10,15,0,12)
    collar(731,34,5,4,2,12)
    collar(736,26,4,5,7,16)
    # Tangential hinges. The native controller folds these outer vanes over the iris.
    for j in range(8):
        node=f'Conduit_Petal{j}'
        a=tau*(j+.5)/8
        rod(polar(729,33,a-.18),polar(729,33,a+.18),4,2)
        jewel(polar(729,33,a),polar(769,34,a),5,1,5)
        rod(polar(738,38,a),polar(757,38,a),1.5,2,5)
    node='Conduit_FocusLens'
    collar(745,18,4,6,7,12)
    jewel((0,731,60),(0,759,60),9,4)
    save('Orrery.glb')
    for n in PATTERNS:
        node='Iris'
        for j in range(n):
            a=tau*j/n+tau/4
            b=a+tau/n
            col={3:6,4:4,5:5,6:7,8:4}[n]
            jewel(polar(732,23,a),polar(781,39,a),7,2,5)
            path([polar(737,20,a),polar(765,28,a+.13),polar(780,36,a)],2,col)
            rod(polar(773,33,a),polar(773,33,b),1.45,col,5)
            jewel(polar(739,19,a),polar(771,15,a),4,1)
        save(f'Iris{n}.glb')

def finishes():
    """Eight UV strips with a common microfinish. Keep the atlas independent of the old gun."""
    out={}
    base=json.loads((SRC/'templates/weap_conduit.mat').read_text())
    for name,lit in [('orrery',False),('orrery_flux',True)]:
        doc=tint.make_material(base,name,(1,1,1))
        for obj in doc['Objects']:
            for comp in obj.get('Components',[]):
                if comp['Type'].endswith('LayeredEmissivityComponent'):
                    comp['Data'].update(Enabled=str(lit).lower(),LuminousEmittance='6')
                if comp['Type'].endswith('TextureReplacement') and comp['Index']==4:
                    comp['Data']['Color']['Data']['Value']['Data'].update(
                        dict.fromkeys('xyz','0.08' if lit else '0.68'))
        text=json.dumps(doc,indent=2).replace(tint.tint_mat_name(name),name).replace('weap_conduit_', 'orrery_')
        out[f'materials/arcaneconduit/{name}.mat']=text.encode()
    y,x=np.indices((512,1024))
    strip=x//128
    grain=np.random.default_rng(112).normal(size=x.shape)
    brushed=grain*2+np.sin(x*.8)*2+np.sin(x*.23)*2
    hot=1+.32*np.exp(-((x%128-64)/17)**2)
    colors=np.array([list(bytes.fromhex(h)) for h in COLORS])[strip]
    albedo=colors*np.where(strip>=4,hot,1)[...,None]+brushed[...,None]
    rough=np.array([164,117,91,133,60,57,63,42])[strip]+brushed*2
    normal=np.stack([128+brushed*.65,128+grain,255+0*x],axis=-1)
    with tempfile.TemporaryDirectory() as tmp:
        for kind,img,fmt in [('color',albedo,'BC7_UNORM_SRGB'),('normal',normal,'BC5_UNORM'),('rough',rough,'BC4_UNORM')]:
            path=Path(tmp)/f'orrery_{kind}.png'
            Image.fromarray(np.clip(img,0,255).astype('uint8')).save(path)
            subprocess.run([str(cs.sfpaths.location('texconv')),'-nologo','-y','-dx10','-nogpu','-f',fmt,
                            '-o',tmp,str(path)],check=True,capture_output=True)
            out['textures/arcaneconduit/'+path.stem+'.dds']=path.with_suffix('.dds').read_bytes()
    if body_active():
        out.update(body_finishes(base))
    return out

tint_mod=tint

def body_finishes(base):
    """One material per glass tier over the projected atlas (conduit_v3_<tier>.mat).

    Solid is the 1LayerStandard template. The see-through tiers use Starfield's glass shader: shader
    route Effect, shader model 1LayerEffectGlass, effect settings with IsGlass and an overall alpha,
    an opacity map in texture slots 2 and 19, edge falloff (more opaque at grazing angles). The first
    build (2026-12-12) used the standard shader with HasOpacity and drew every tier solid. Smoked is
    frosted (blurs what is behind), as is enamel (Aster body shell, 82%); only energy glows."""
    out={}
    # Enamel and crystal were washed out pale in game (run conduit_look_20261214-114824): a near-white
    # backlight tint at scale .9 plus frosting of a bright room. They now take a dark tint and weak backlight.
    tint=dict(smoked=(.55,.6,.75),glass=(.45,.7,1.0),crystal=(.25,.5,1.0),energy=(.55,.45,1.0),enamel=(.06,.1,.28))
    backlight=dict(enamel=.25,crystal=.5)
    for tier,alpha in TIER_OPACITY.items():
        name='conduit_v3_'+tier
        doc=tint_mod.make_material(base,name,(.16,.45,1.0))
        root=next(o for o in doc['Objects'] if 'ID' not in o)
        for obj in doc['Objects']:
            comps=obj.get('Components',[])
            for comp in comps:
                if comp['Type'].endswith('LayeredEmissivityComponent'):
                    comp['Data'].update(Enabled=str(tier=='energy').lower(),LuminousEmittance='12')
                if comp['Type'].endswith('TextureReplacement') and comp['Index'] in (2,19) and alpha<1:
                    comp['Data']['Enabled']='false'
            if alpha<1 and any(c['Type'].endswith('MRTextureFile') for c in comps):
                for idx in (2,19):
                    comps.append({'Data':{'FileName':f'Data\\Textures\\ArcaneConduit\\conduit_v3_opacity_{tier}.dds'},
                                  'Index':idx,'Type':'BSMaterial::MRTextureFile'})
        if alpha<1:
            col=lambda rgb:{'Data':{'Value':{'Data':dict(w='1.000000',**{k:f'{v:.6f}' for k,v in zip('xyz',rgb)}),
                                             'Type':'XMFLOAT4'}},'Type':'BSMaterial::Color'}
            root['Components'][:]=[c for c in root['Components'] if not c['Type'].endswith(
                ('ShaderRouteComponent','ShaderModelComponent','EffectSettingsComponent','OpacityComponent',
                 'LayeredEdgeFalloffComponent','AlphaSettingsComponent'))]
            root['Components']+=[
                {'Data':{'Route':'Effect'},'Index':0,'Type':'BSMaterial::ShaderRouteComponent'},
                {'Data':{'FileName':'1LayerEffectGlass'},'Index':0,'Type':'BSMaterial::ShaderModelComponent'},
                {'Data':{'BackLightingEnable':'true','BackLightingTintColor':col(tint[tier]),
                         'BacklightingScale':f'{backlight.get(tier,.9):.6f}','BacklightingSharpness':'24.000000',
                         'FalloffStartAngle':'0.500000','FalloffStartOpacity':f'{alpha*.8:.6f}',
                         'FalloffStopAngle':'70.000000','FalloffStopOpacity':f'{min(.96,alpha+.35):.6f}',
                         'Frosting':str(tier in ('smoked','enamel')).lower(),'FrostingBlurBias':'-2.000000',
                         'FrostingUnblurredBackgroundAlphaBlend':'0.999000','IsGlass':'true',
                         'MaterialOverallAlpha':f'{alpha:.6f}','ReceiveDirectionalShadows':'true',
                         'ReceiveNonDirectionalShadows':'true','UseFallOff':'true'},
                 'Index':0,'Type':'BSMaterial::EffectSettingsComponent'},
                {'Data':{'SpecularOpacityOverride':'1.000000'},'Index':0,'Type':'BSMaterial::OpacityComponent'},
                {'Data':{'FalloffStartAngles':{'Data':['0.800000','0.000000','0.000000'],'ElementType':'float','Type':'<collection>'},
                         'FalloffStartOpacities':{'Data':[f'{alpha*100:.6f}','0.000000','0.000000'],'ElementType':'float','Type':'<collection>'},
                         'FalloffStopAngles':{'Data':['70.000000','0.000000','0.000000'],'ElementType':'float','Type':'<collection>'},
                         'FalloffStopOpacities':{'Data':[f'{min(96,alpha*100+35):.6f}','0.000000','0.000000'],'ElementType':'float','Type':'<collection>'}},
                 'Index':0,'Type':'BSMaterial::LayeredEdgeFalloffComponent'}]
        text=json.dumps(doc,indent=2).replace(tint_mod.tint_mat_name(name),name).replace('weap_conduit_','conduit_v3_')
        out[f'materials/arcaneconduit/{name}.mat']=text.encode()
    color=Image.open(ART/'Body_color.png').convert('RGB')
    rough=Image.open(ART/'Body_rough.png').convert('L') if (ART/'Body_rough.png').exists() else Image.new('L',color.size,150)
    maps=[('color',color,'BC7_UNORM_SRGB'),('normal',Image.new('RGB',(64,64),(128,128,255)),'BC5_UNORM'),
          ('rough',rough,'BC4_UNORM')]
    maps+=[('opacity_'+t,Image.new('L',(16,16),int(a*255)),'BC4_UNORM') for t,a in TIER_OPACITY.items() if a<1]
    with tempfile.TemporaryDirectory() as tmp:
        for kind,img,fmt in maps:
            path=Path(tmp)/f'conduit_v3_{kind}.png'
            img.save(path)
            # The paintings are sRGB already: without -srgb texconv reads them as linear and lifts every
            # dark value (navy 40 -> ~110), the washed-out look of run conduit_look_20261212-100708.
            srgb=['-srgb'] if fmt.endswith('_SRGB') else []
            subprocess.run([str(cs.sfpaths.location('texconv')),'-nologo','-y','-dx10','-nogpu','-f',fmt,*srgb,
                            '-o',tmp,str(path)],check=True,capture_output=True)
            out['textures/arcaneconduit/'+path.stem+'.dds']=path.with_suffix('.dds').read_bytes()
    return out

def load(path):
    scene=tm.load_scene(path,process=False)
    groups=defaultdict(list)
    for key in sorted(scene.graph.nodes_geometry):
        slot,label,color=key.split('__')
        mat,geom=scene.graph[key]
        m=scene.geometry[geom].copy().apply_transform(mat)
        verts=m.vertices[:,[0,2,1]]*[1,-1,1]
        if SIGHT_RISE and label in KEEP_ORRERY:
            if label=='ScopeRail':
                # Stretch the rail upward from its foot so it still meets the body.
                z0=verts[:,2].min()
                verts=verts.copy(); verts[:,2]=z0+(verts[:,2]-z0)*((cs.P_SCOPE[2]+SIGHT_RISE-z0)/(cs.P_SCOPE[2]-z0))
            else:
                verts=verts+[0,0,SIGHT_RISE]
        if slot!='sights' and verts[:,2].max()>(.11561 if label=='ScopeRail' else .110)+SIGHT_RISE:
            raise ValueError('Sight clearance exceeded by '+key)
        groups[slot,label,int(color)>=4].append((verts[m.faces],int(color)))
    return groups

def load_body():
    """Body.glb groups keyed (slot, label, material) with per-corner UVs and smooth normals."""
    scene=tm.load_scene(BODY,process=False)
    groups=defaultdict(list)
    for key in sorted(scene.graph.nodes_geometry):
        slot,label,tier=key.split('__')
        mat,geom=scene.graph[key]
        m=scene.geometry[geom].copy().apply_transform(mat)
        verts=m.vertices[:,[0,2,1]]*[1,-1,1]
        nrm=np.asarray(m.vertex_normals)[:,[0,2,1]]*[1,-1,1]
        if verts[:,2].max()>.110+SIGHT_RISE:
            raise ValueError('Sight clearance exceeded by '+key)
        faces=np.asarray(m.faces)
        groups[slot,label,'conduit_v3_'+tier].append(
            (verts[faces],dict(uv=np.asarray(m.visual.uv)[faces],n=nrm[faces])))
    return groups

def chunks(parts,limit=20000):
    """Split a part list so no baked shape passes the 65535-corner limit of a .mesh."""
    out,cur,n=[],[],0
    for v,c in parts:
        for s in range(0,len(v),limit):
            vv=v[s:s+limit]
            cc=c if not isinstance(c,dict) else {k:x[s:s+limit] for k,x in c.items()}
            if n+len(vv)>limit and cur:
                out.append(cur); cur,n=[],0
            cur.append((vv,cc)); n+=len(vv)
    return out+[cur] if cur else out

def packed(v,w):
    q=np.rint((np.clip(v,-1,1)+1)*511.5).astype('<u4')
    return (q[:,0]|(q[:,1]<<10)|(q[:,2]<<20)|np.uint32(w<<30)).tobytes()

def bake(parts,pivot):
    # Flat-shaded facets. Split every corner, then 32 triangles per v2 meshlet.
    triangles=np.concatenate([v for v,c in parts])-pivot
    tex=isinstance(parts[0][1],dict)
    colors=np.concatenate([np.full(len(v),0 if tex else c) for v,c in parts])
    if tex:
        uvc=np.concatenate([c['uv'] for v,c in parts])
        nrm=np.concatenate([c['n'] for v,c in parts])
    scale=max(.125,float(np.max(np.abs(triangles)))*1.001)
    q=np.rint(triangles*32767/scale).astype('<i2')
    tri=q.astype(float)*(scale/32767)
    a,b=tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]
    n=np.cross(a,b)
    good=np.linalg.norm(n,axis=1)>1e-12
    n,a,b,q,colors=n[good],a[good],b[good],q[good],colors[good]
    if tex:
        uvc,nrm=uvc[good],nrm[good]
    n/=np.linalg.norm(n,axis=1)[:,None]
    t=a/np.linalg.norm(a,axis=1)[:,None]
    v=tri[good].reshape(-1,3)
    count=len(v)
    if not 0<count<65536: raise ValueError(count)
    uv=np.empty((count//3,3,2))
    uv[:,:,0]=(colors[:,None]+[.17,.83,.5])/8
    uv[:,:,1]=[.1,.1,.9]
    corner_n=n.repeat(3,0)
    if tex:
        # trimesh UVs are OpenGL (v up); the game's are DirectX (v down).
        uv=np.stack([uvc[...,0],1-uvc[...,1]],-1)
        cn=nrm.reshape(-1,3)
        ln=np.linalg.norm(cn,axis=1)
        corner_n=np.where(ln[:,None]>1e-9,cn/np.maximum(ln,1e-9)[:,None],n.repeat(3,0))
    u=lambda x:struct.pack('<I',x)
    data=(u(2)+u(count)+np.arange(count,dtype='<u2').tobytes()+struct.pack('<fII',scale,0,count)
          +q.tobytes()+u(count)+uv.astype('<f2').tobytes()+u(0)+u(0)
          +u(count)+packed(corner_n,1)+u(count)+packed(t.repeat(3,0),3)+u(0)+u(0))
    records,boxes=[],[]
    for j in range(0,count,96):
        pts=v[j:j+96]
        records.append(struct.pack('<4I',len(pts),j,len(pts)//3,j))
        mid=(pts.min(0)+pts.max(0))/2
        boxes.append(struct.pack('<6f',*mid,*(pts.max(0)-mid+.00001)))
    data+=u(len(records))+b''.join(records)+u(len(boxes))+b''.join(boxes)
    h=hashlib.sha256(data).hexdigest()
    return '0aa0c0de'+h[:12]+chr(92)+h[12:32],data,v

def build():
    out=finishes()
    groups=load(SRC/'Orrery.glb')
    if body_active():
        groups={k:v for k,v in groups.items() if k[1] in KEEP_ORRERY}
        groups.update(load_body())
        if ART != SRC:
            groups={k:v for k,v in groups.items() if k[1] not in ('ScopeRail','Iron')}
            groups.update(load(ART/'Braces.glb'))
            groups.update(load(ART/'Bloom.glb'))
    shift=(IRIS_CENTER-[0,754,60])/1000
    irises={}
    for sides in PATTERNS:
        iris=load(SRC/f'Iris{sides}.glb')
        irises[sides]=[(v+shift,c) for v,c in sum(iris.values(),[])]
    for slot,seat in SEATS.items():
        name='weap_conduit'+('' if slot=='spine' else '_'+slot)
        src=name if slot!='sights' else 'weap_conduit_cell'
        f=cs.NifFile((SRC/f'templates/{src}.nif').read_bytes())
        if slot=='spine':
            sockets=dict(cs.read_parents(f),**{'P-Scope':list(P_SCOPE_R)})
            cs.set_sockets(f,'C-Spine',{k:list(np.array(v)+HAND_SHIFT) for k,v in sockets.items()})
            # Only shift root children. Subassemblies already inherit the
            # offset from their sockets, including the complete bloom rig.
            if HAND_Y:
                for idx,(kind,buf) in enumerate(f.blocks):
                    if kind!='NiNode' or f.strings[struct.unpack_from('<I',buf)[0]]!='ProjectileNode':continue
                    copy=bytearray(buf)
                    start=16+4*struct.unpack_from('<I',buf,4)[0]
                    struct.pack_into('<3f',copy,start,*(np.array(struct.unpack_from('<3f',buf,start))+HAND_SHIFT))
                    f.blocks[idx]=(kind,copy)
        if slot=='sights':
            cs.rename_root(f,name)
            cs.set_sockets(f,'C-Scope',{})
        i,_,template=next(x for x in cs.geometry_blocks(f) if x[1]=='geometry_0')
        shader=f.blocks[struct.unpack_from('<i',template,tint.GEO_SHADER_AT)[0]][1]
        root=cs.Node.parse(f.blocks[0][1])
        root.children.remove(i)
        f.blocks[0]=(f.blocks[0][0],root.encode())
        # Retain the template's shader and ID blocks on the first render shape.
        first=True
        def emit(label,parts,lit,pivot,parent=0,hidden=False):
            nonlocal first
            path,data,v=bake(parts,np.array(pivot)/1000)
            out['geometries/'+path.replace(chr(92),'/')+'.mesh']=data
            g=bytearray(template)
            at=cs.mesh_slots_at(g)
            assert at==128 and len(g)==189
            struct.pack_into('<I',g,0,f.string(label))
            if hidden: g[16]|=1
            translation=(np.array(pivot)-seat)/1000 if not parent else [0]*3
            if slot=='spine' and not parent: translation=translation+HAND_SHIFT
            struct.pack_into('<3f',g,20,*translation)
            mid=(v.min(0)+v.max(0))/2
            half=v.max(0)-mid+.00001
            struct.pack_into('<10f',g,76,*mid,np.linalg.norm(half),*mid,*half)
            struct.pack_into('<II',g,at+1,len(v),len(v))
            g[at+17:at+58]=path.encode()
            material=tint.MAT_DIR+(lit if isinstance(lit,str) else ('orrery_flux' if lit else 'orrery'))+'.mat'
            midx=struct.unpack_from('<i',g,8)[0] if first else len(f.blocks)
            sid=struct.unpack_from('<i',g,120)[0] if first else midx+1
            sh=bytearray(shader)
            struct.pack_into('<i',sh,0,f.string(material))
            extra=('NiIntegerExtraData',bytearray(struct.pack('<iI',f.string('MaterialID'),tint.material_id(material))))
            if first:
                f.blocks[midx]=extra
                f.blocks[sid]=('BSLightingShaderProperty',sh)
                f.blocks[i]=('BSGeometry',g)
                idx=i
                first=False
            else:
                struct.pack_into('<i',g,8,midx)
                struct.pack_into('<i',g,120,sid)
                f.blocks.extend([extra,('BSLightingShaderProperty',sh),('BSGeometry',g)])
                idx=len(f.blocks)-1
            node=cs.Node.parse(f.blocks[parent][1])
            node.children.append(idx)
            f.blocks[parent]=(f.blocks[parent][0],node.encode())
        parents={}
        for (piece,label,lit),parts in groups.items():
            if piece!=slot: continue
            pivot=(0,596,60) if label=='Conduit_Ring_Sigils' else seat
            if label.startswith('Conduit_Petal'):
                pivot=polar(729,33,tau*(int(label[-1])+.5)/8)
            if label.startswith('Conduit_AimGlyph'):
                pivot=np.array([0.,274. if label.endswith('Rear') else 600.,(P_SCOPE_R[2]+cs.U_BOTTOM)*1000])
                for k,part in enumerate(chunks(parts)):
                    emit(label+suffix(lit,k),part,lit,pivot,hidden=True)
                continue
            if label in PIVOTS:
                pivot=np.array(PIVOTS[label])
                if label not in parents:
                    add_node(f,label,list((pivot-seat)/1000))
                    parents[label]=len(f.blocks)-1
                    if label=='Conduit_IrisPorts' or label.startswith('Conduit_Flux'):
                        f.blocks[-1][1][16]|=1
                for k,part in enumerate(chunks(parts)):
                    emit(label[8:]+suffix(lit,k),part,lit,pivot,parents[label])
            else:
                for k,part in enumerate(chunks(parts)):
                    emit(label+suffix(lit,k),part,lit,pivot)
        assert not first
        if slot=='barrel':
            # ConduitVisuals expands the parent about the mouth and toggles its school children.
            center=IRIS_CENTER
            add_node(f,'Conduit_Ring_Iris',list((center-seat)/1000))
            parent=len(f.blocks)-1
            emit('geometry_0',irises[4],True,center,parent)
            for school,sides in SCHOOL.items():
                emit('Tint_'+school,irises[sides],True,center,parent,True)
        raw,_=hide_proxy(f.encode())
        out['meshes/arcaneconduit/'+name+'.nif']=raw
    return out


def suffix(lit,k):
    base=('_'+lit.rsplit('_',1)[1]) if isinstance(lit,str) else ('_Light' if lit else '_Metal')
    return base+(str(k) if k else '')


def archive_index(path):
    return {row[1].lower().replace(chr(92),'/'):row[2:5] for row in ba2.iter_names(path)}

def envelope(label,v):
    """Conservative maximum Z for the motion ranges in ConduitVisuals.cpp."""
    if label.startswith('Conduit_Flux'):
        # Fully extended rays terminate at the petal tip. Their high point
        # is bounded by that hinge's swept envelope, checked separately.
        return float(np.linalg.norm(v[:,[0,2]] + np.array(PIVOTS[label])[[0,2]]/1000 - [0,.060],axis=1).max()+.060-PIVOTS[label][2]/1000)
    if label.startswith('Conduit_Petal'):
        a=tau*(int(label[13])+.5)/8
        if ART != SRC:
            # Bound every axial spin angle. Evaluate radial extrema over
            # the complete hinge sweep, including the stationary point.
            r=v[:,0]*cos(a)+v[:,2]*sin(a)
            side=v[:,2]*cos(a)-v[:,0]*sin(a)
            T=ASTER_TRAVEL
            t=np.clip(np.arctan2(v[:,1],r),0.,T)
            radius=np.maximum.reduce([r,r*cos(T)+v[:,1]*sin(T),r*np.cos(t)+v[:,1]*np.sin(t)])
            return float(np.hypot(.016+radius,side).max()+.060-PIVOTS[label][2]/1000)
        # Positive rotation about the tangent. Bound the full sweep on either side.
        return max(float(v[:,2].max()*cos(t)+abs(v[:,1]).max()*sin(t)+
                   abs(v[:,0]).max()*(1-cos(t))) for t in np.linspace(0,.38,40))
    if label in ('Conduit_Ring_01', 'Conduit_Ring_02'):
        # Both views twist the rings around local Y. Bound every angle.
        return np.linalg.norm(v[:,[0,2]],axis=1).max()*1.21
    if label.startswith('Conduit_Rod'):
        return np.linalg.norm(v[:,[0,2]],axis=1).max()*1.09
    factor={'Conduit_Ring_01':1.21,'Conduit_Ring_02':1.21,'Conduit_Ring_Iris':1.22,
            'Conduit_Ring_Sigils_Light':1.22,'Conduit_Lattice':1.08,
            'Conduit_Focus':1.08,'Conduit_FocusLens':1.08,
            'Conduit_MaterialStrip':1.02,'Conduit_Grip':1.02}.get(label,
            1.2 if label.startswith('Conduit_Vent') or label=='Conduit_IrisPorts'
            else 1.12 if label in PIVOTS else 1)
    return max(0,v[:,2].max())*factor

def verify(root):
    arc=root/cs.ARCHIVE
    idx=archive_index(arc)
    paths=set()
    present=set()
    highest=(-1, None)
    for slot in SEATS:
        key='meshes/arcaneconduit/weap_conduit'+('' if slot=='spine' else '_'+slot)+'.nif'
        raw=(root/key).read_bytes()
        assert ba2.extract_one(arc,*idx[key])==raw,key
        f=cs.NifFile(raw)
        present.update(f.strings)
        parents={child:(f.strings[struct.unpack_from('<i',b)[0]],struct.unpack_from('<f',b,28)[0])
                 for t,b in f.blocks if t=='NiNode' for child in cs.Node.parse(b).children}
        assert all(i in parents for i,name,_ in cs.geometry_blocks(f) if not name.startswith('collision'))
        if slot=='spine':
            assert np.allclose(cs.read_parents(f)['P-Scope'],P_SCOPE_R+HAND_SHIFT)
            if HAND_Y:
                sockets=cs.read_parents(f)
                for part in ('Barrel','Grip','Cell','Weave','Mag'):
                    assert np.allclose(sockets['P-'+part],np.array(SEATS[part.lower()])/1000+HAND_SHIFT,atol=1e-6),part
                marker=next(cs.Node.parse(b) for t,b in f.blocks if t=='NiNode' and
                            f.strings[struct.unpack_from('<I',b)[0]]=='ProjectileNode')
                assert np.allclose(struct.unpack_from('<3f',marker.middle,8),np.array(sockets['P-Barrel'])+[0,.4104,0],atol=1e-6)
                for i,name,g in cs.geometry_blocks(f):
                    if name.startswith('Chassis'): assert np.allclose(struct.unpack_from('<3f',g,20),HAND_SHIFT)
            assert 'ProjectileNode' in f.strings
        if slot=='sights': assert b'C-Scope' in raw
        if slot=='sights' and ART!=SRC:
            shapes={name for _,name,_ in cs.geometry_blocks(f) if not name.startswith('collision')}
            assert shapes=={'Conduit_AimGlyphRear_Light','Conduit_AimGlyphFront_Light',
                            'Prism_Metal','Prism_Light'},shapes
        if slot=='barrel':
            assert np.allclose(cs.read_parents(f)['P-ProjectileNode'],[0,.4104,0])
            assert 'Conduit_Ring_Iris' in f.strings
            assert all(any(s.startswith(f'Conduit_Petal{j}') for s in f.strings) for j in range(8))
            assert 'Conduit_RodRing' in f.strings
            assert {s[5:] for s in f.strings if s.startswith('Tint_')}==set(SCHOOL)
        for i,name,g in cs.geometry_blocks(f):
            if name.startswith('collision'):
                assert g[16]&1
                continue
            assert bool(g[16]&1)==name.startswith(('Tint_','Conduit_AimGlyph'))
            at=cs.mesh_slots_at(g)
            rel='geometries/'+g[at+17:at+58].decode().replace(chr(92),'/')+'.mesh'
            paths.add(rel)
            mesh=read_mesh(root/rel)
            assert mesh.ok and (3*mesh.triangle_count,mesh.vertex_count)==struct.unpack_from('<II',g,at+1),rel
            shader=f.blocks[struct.unpack_from('<i',g,120)[0]][1]
            mat=f.strings[struct.unpack_from('<i',shader)[0]]
            assert (root/mat).exists(),mat
            assert tint.material_id(mat)==struct.unpack_from('<I',f.blocks[struct.unpack_from('<i',g,8)[0]][1],4)[0]
            parent,dz=parents[i]
            if slot=='sights' and ART!=SRC:
                pts=cs.conduit_slim.Mesh((root/rel).read_bytes()).positions()
                if name.startswith('Conduit_AimGlyph'):
                    y=.274 if 'Rear' in name else .600
                    assert np.allclose(struct.unpack_from('<3f',g,20),
                                       [0,y-P_SCOPE_R[1],cs.U_BOTTOM],atol=1e-6)
                    assert np.hypot(pts[:,0],pts[:,2]).min()>.0034,name
                else:
                    assert pts[:,2].max()+P_SCOPE_R[2]<.116,name
            if slot!='sights' and not name.startswith('ScopeRail'):
                pts=cs.conduit_slim.Mesh((root/rel).read_bytes()).positions()
                label=name if name.startswith('Conduit_') else parent
                high=SEATS[slot][2]/1000+dz+struct.unpack_from('<f',g,28)[0]+envelope(label,pts)
                assert high<=.11562+SIGHT_RISE,(label,high)
                highest=max(highest,(high,label))
    print('Upper bound on animated body', highest, 'notch clearance mm',round(1000*(P_SCOPE_R[2]+cs.U_BOTTOM-highest[0]),2))
    assert not PIVOTS.keys()-present,PIVOTS.keys()-present
    print(f'Validated {len(SEATS)} NIFs, {len(paths)} unique meshes, {len(SCHOOL)} schools and archive parity.')

def stage(command):
    if command=='check':
        verify(STAGE)
        return 0
    if command=='cut':
        for src in SRC.glob('*.glb'):
            print(src.name,len(load(src)),'render groups')
        return 0
    out=finishes() if command=='textures' else build()
    if command!='textures':
        arc=DATA/cs.ARCHIVE
        idx=archive_index(arc)
        models={k:v for k,v in out.items() if k.endswith('.nif')}
        out[cs.ARCHIVE]=cs.ba2_rebuild(arc,{k:v for k,v in models.items() if k in idx},
                                        {k:v for k,v in models.items() if k not in idx})
    if command=='files':
        print(*out,sep=chr(10))
        return 0
    pending=STAGE/cs.ARCHIVE
    if command=='export' and pending.exists() and pending.read_bytes() not in (arc.read_bytes(),out[cs.ARCHIVE]):
        # A re-export may replace our own previous staging, never unrelated edits.
        if not models.keys() <= archive_index(pending).keys() or cs.ba2_rebuild(pending,models,{})!=out[cs.ARCHIVE]:
            raise RuntimeError('Another Main archive is staged. Merge or install it first.')
    for key,raw in out.items():
        path=STAGE/key
        path.parent.mkdir(exist_ok=True,parents=True)
        path.write_bytes(raw)
    if command=='export': verify(STAGE)
    return 0

if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser()
    parser.add_argument('--sculpt',type=Path,required=True,help='New directory for regenerated master GLBs')
    target=parser.parse_args().sculpt
    if target.exists(): parser.error('Choose a new directory to preserve hand edits')
    sculpt(target)

