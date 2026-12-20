"""Two articulated construct skins on the stone animation rig."""
import sculpt as sc
from sculpt import D,tm,np,Image,json,link,put
refs=D/'references.json'
if (src:=D.parent/'ImportedSpellSources/UnityBases/actors.json').exists():
    rows=json.loads(refs.read_text())
    rows.update({k:v for k,v in json.loads(src.read_text()).items() if k.startswith('golem-steel-objs-')})
    refs.write_text(json.dumps(rows,indent=2))
skins={}
for iron in [False,True]:
    name='FluxIronGolem' if iron else 'FluxClayGolem'
    sc.start(name,'golem-steel' if iron else 'golem-stone')
    sc.bones.update(sc.models['FluxStoneGolem']['bones'])
    skins[name]=sc.models[name]
    colors=('121821 333e4c 90603c f7a84e 74828e ffe697 55616b 252f38 a1aab0' if iron else
            '281c21 603427 a65232 22807a e9b16b 96fff0 bd6440 703323 dc905f').split()
    atlas=sc.img.copy()
    for i,c in enumerate(colors):
        tile=atlas[i//3*256:i//3*256+256,i%3*256:i%3*256+256]
        tile[:]=tile/tile.mean((0,1))*np.array(list(bytes.fromhex(c)))
    Image.fromarray(atlas.clip(0,255).astype('uint8')).save(D/(name.replace('Flux','Arcane',1)+'Atlas.png'))
    def shell(b,c,x,y,z,w,d,h,tilt=0):
        contour=[(.75,-1),(1,-.74),(1,.64),(.73,1)] if iron else [(.49,-1),(.73,-.84),(.95,-.49),(1,0),(.94,.52),(.73,.85),(.43,1)]
        m=tm.creation.revolve([(0,-1),*contour,(0,1)],sections=8 if iron else 24)
        m.vertices*=(w,d,h)
        m.apply_transform(tm.transformations.rotation_matrix(tilt,(0,1,0)))
        put(m.apply_translation((x,y,z)),b,c)
    def disc(b,c,x,y,z,r,depth=.04):
        link(b,c,(x,y,z),(x,y-depth,z),r,n=12 if iron else 28)
    B='Spine';H='Head'
    shell('Pelvis',7,0,.04,.99,.39,.27,.19)
    shell('Pelvis',2,0,.04,1.055,.41,.29,.068)
    shell(B,1,0,.01,1.31,.245 if iron else .37,.28,.33)
    for i in range(3):
        shell(B,4 if i==0 else 6,0,0,1.16+.107*i,(.256 if iron else .364)+i*.018,.30,.056)
    shell(B,6,0,0,1.602,.55,.37,.244 if iron else .315)
    disc(B,2,0,-.31,1.56,.217,.091)
    disc(B,0,0,-.4,1.56,.174)
    if iron:
        for i in range(9):
            a=i*2*np.pi/9
            disc(B,3,.12*np.cos(a),-.429,1.56+.12*np.sin(a),.021)
        disc(B,5,0,-.433,1.56,.072)
    else:
        curve=[(.013*a*np.cos(a),-.444,1.56+.013*a*np.sin(a)) for a in np.linspace(0,11,55)]
        for p,q in zip(curve,curve[1:]):link(B,5,p,q,.016,n=8)
    shell(H,7,0,-.218,1.97,.219,.23,.223)
    shell(H,0,0,-.335,1.976,.196,.173,.10)
    shell(H,6,0,-.252,2.104,.236,.265,.125)
    shell(H,4,0,-.273,2.046,.243,.267,.025)
    shell(H,2,0,-.30,1.864,.18,.195,.071)
    if not iron:
        shell(H,3,0,-.225,2.215,.163,.167,.035)
        shell(H,4,0,-.225,2.26,.06,.06,.046)
    for s,suf in [(-1,'.R'),(1,'.L')]:
        a,f,h,t,k,o=[b+suf for b in ['Arm','Forearm','Hand','Thigh','Shin','Foot']]
        shell(H,5,s*.084,-.494,1.983,.058,.022,.023,-s*.24)
        shell(B,4 if iron else 8,s*.315,-.225,1.68,.232,.128,.117,-s*.32)
        shell(a,1,s*.68,-.071,1.42,.156,.169,.313,-s*.4)
        shell(a,6,s*.62,0,1.681,.31,.313,.242 if iron else .311,s*.26)
        shell(a,4,s*.63,0,1.624,.329,.327,.034,s*.26)
        disc(a,2,s*.63,-.27,1.732,.089,.065)
        disc(a,0 if iron else 3,s*.63,-.33,1.732,.054)
        if iron:
            for j in [-1,1]:
                link(a,8,(s*.645+j*.068,-.20,1.27),(s*.617+j*.068,-.202,1.52),.035)
        shell(f,0,s*.774,-.136,1.20,.179,.182,.18)
        for i in range(3):
            shell(f,6 if i!=1 else 2,s*.8,-.346+i*.078,.862+i*.124,.215+i*.012,.229,.134)
        shell(f,3,s*.8,-.357,.825,.219,.236,.028)
        shell(h,1,s*.81,-.41,.685,.214,.211,.19)
        for j in range(4):
            shell(h,6,s*(.664+.098*j),-.543,.61+.016*abs(j-1),.056,.112,.131)
        shell(h,4,s*.634,-.49,.726,.073,.124,.095)
        shell(t,1,s*.29,-.02,.79,.167,.182,.304,-s*.21)
        shell(t,6,s*.30,-.051,.756,.185,.208,.156,-s*.21)
        shell(k,7,s*.332,-.107,.565,.18,.186,.18)
        shell(k,6,s*.352,.012,.367,.168,.184,.237)
        shell(k,2,s*.352,.012,.235,.189,.197,.052)
        disc(k,4,s*.333,-.218,.573,.144,.089)
        disc(k,3,s*.333,-.30,.573,.078)
        shell(o,1,s*.352,-.108,.116,.202,.312,.116)
        for j in [-1,0,1]:
            shell(o,6,s*.352+.125*j,-.315+.024*abs(j),.089,.072,.143,.089)
(D/'variants.json').write_text(json.dumps(skins,separators=(',',':')))
