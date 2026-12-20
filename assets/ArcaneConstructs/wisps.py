"""Floating Flux companions on the installed FogWisp bind points."""
from metal import plate,pipe,put,tm,np,parts,surface,D,json
from math import sin,cos,pi,tau
from wisp_roster import wisp_names
out=D.parents[2]/'Build/FluxConstruct/Wisps'
bones={k:np.array(v) for k,v in json.loads((out/'wisp_bones.json').read_text()).items()}
palettes=[
 '290e20 672127 b93318 f37619 ffcb43 fff8b0 ff4e16 761d36 ffe877',
 '101633 273984 4867d0 63caff 99fbff f1ffff 7659c6 254d96 d5fbff',
 '100c20 281840 563872 9646b7 c581ff f9caff 4e2476 25132c e6a0ff',
 '172333 6a40c1 e94279 ff8b36 f9df62 fffff2 51e7bf 5ca6f2 b987ff',
 '112c31 125359 337765 a7803c 66dfc8 ffffea c8e475 143d4d f9d177',
 '162239 2b4056 678d99 c98a33 ffcb51 fffddb 65ffff 275270 d5feff']
def gem(g,c,at,r,n=1):
    m=tm.creation.icosphere(subdivisions=n)
    m.vertices*=r
    put(g,c,m.apply_translation(at))
def radial(a):return np.array([cos(a),sin(a),0.])
Z=np.array([0.,0.,1.])
def orbit(g,c,p,r,width,tilt=0):
    m=tm.creation.torus(major_radius=r,minor_radius=width,major_sections=32,minor_sections=6)
    m.apply_transform(tm.transformations.rotation_matrix(tilt,[1,0,0]))
    put(g,c,m.apply_translation(p))
def chain(g,c,points,widths):
    for j in range(len(points)-1):pipe(g,c,points[j],points[j+1],widths[j],widths[j+1],7)
def scanner(name):
    parts.clear()
    R,H='Bell_Root','Bell_Dome'
    O=bones[R]
    # Twin sensor barrels on a ceramic central shell.
    for z,r,h,c in [(-.146,.302,.037,1),(-.064,.372,.078,2),(.023,.396,.036,0),(.112,.35,.06,1)]:
        plate(R,c,O+Z*z,(r,r*.81,h),n=12)
    gem(H,2,O+.141*Z,(.294,.22,.126),2)
    for side in (-1,1):
        eye=O+[.121*side,.204,.033]
        for c,offset,r in [(0,0,.125),(3,.117,.115),(1,.156,.098),(4,.184,.074),(5,.193,.046)]:
            pipe(R,c,eye+[0,offset,0],eye+[0,offset+.038,0],r,r*.993,16)
        for j in range(4):
            pt=O+[side*(.063+.052*j),.231,-.109]
            pipe(R,4,pt,pt+[0,.058,0],.015)
        boom=O+[side*.562,-.01,.016]
        pipe(R,0,O+[side*.24,0,.018],boom,.092,.065)
        for c,r,z in [(2,.207,.026),(0,.171,.036),(4,.141,.041)]:
            orbit(R,c,boom+z*Z,r,.022 if c!=4 else .009)
        gem(R,3,boom,(.06,.06,.068))
        for j in range(3):
            pipe(R,1,boom,boom+.152*radial(j*tau/3),.025,.011)
    for j in range(8):
        b='Tendril_%02d_'%j
        a,m,t=[bones[b+n] for n in ['Root','Mid','Tip']]
        u=a.copy();u[2]=0;u/=np.linalg.norm(u)
        p=O+.258*u-.088*Z
        chain(R,1,[p,p-.063*Z,a],[.048,.037,.027])
        pipe(b+'Root',2,a,m,.036,.029)
        pipe(b+'Mid',0,m,t,.024,.019)
        gem(b+'Tip',4,t,(.028,.028,.036))
    for j,letter in enumerate('ABCD'):
        b='Vent_'+letter+'_'
        mid=bones[b+'02']
        p=O+(mid-O)*.385
        pipe(b+'01',0,p,mid,.034,.021)
        plate(b+'01',3,mid-.043*Z,(.037,.037,.028))
        end=mid+(.117 if j<2 else .048)*Z
        pipe(b+'02',1,mid,end,.018,.014)
        gem(b+'02',4,end,(.023,.023,.031))
    surface(name,'101928 304256 dce7e4 f19135 14eaf1 eaffff abb8c9 204658 ffffff')
    (out/(name+'.json')).write_text(json.dumps(parts,separators=(',',':')))

def familiar(name):
    parts.clear()
    r,h='Bell_Root','Bell_Dome'
    def oval(g,c,p,scale,angle=0):
        mesh=tm.creation.icosphere(subdivisions=2)
        mesh.vertices*=scale
        mesh.apply_transform(tm.transformations.rotation_matrix(angle,[0,1,0]))
        put(g,c,mesh.apply_translation(p))
    oval(r,1,(0,-.076,.576),(.172,.32,.195))
    oval(r,2,(0,.092,.55),(.164,.157,.202))
    oval(h,1,(0,.194,.802),(.253,.203,.215))
    for side in (-1,1):
        def pt(x,y,z):return np.array([side*x,y,z])
        for c,y,w,z in [(1,.177,.114,1.16),(4,.226,.074,1.125)]:
            pipe(h,c,pt(.147,y,.907),pt(.215,y,z),w,.009,12)
        oval(h,2,pt(.095,.305,.76),(.138,.071,.101),side*.25)
        for c,y,width,height in [(0,.366,.063,.078),(5,.38,.049,.064),(0,.397,.016,.049),(6,.417,.011,.014)]:
            oval(h,c,pt(.102 if c!=6 else .115,y,.826 if c!=6 else .854),(width,.024,height),side*.16)
        oval(h,6,pt(.044,.378,.733),(.059,.033,.039))
        for j in range(3):
            pipe(h,6,pt(.078,.393,.74-j*.011),pt(.294,.398,.781-.049*j),.003,.0007,5)
        for y,z in [(.128,.39),(-.229,.427)]:
            oval(r,1,pt(.098,y,z+.033),(.062,.082,.122),-.2*side)
            oval(r,2,pt(.111,y+.035,z-.059),(.066,.089,.047))
        upper='Vent_'+('B' if side>0 else 'A')+'_'
        lower='Vent_'+('C' if side>0 else 'D')+'_'
        for b,z,tilt in [(upper,.693,.536),(lower,.56,-.24)]:
            base=pt(.088,-.14,z)
            for j in range(5):
                end=pt(.56+j*.039 if tilt>0 else .69-j*.066,-.227+j*.012,z+tilt-j*(.108 if tilt>0 else .069))
                v=end-base
                angle=side*np.arctan2(abs(v[0]),v[2])
                oval(b+'01',7 if j%2 else 3,base+.52*v,(.068,.043,np.linalg.norm(v)*.53),angle)
                pipe(b+'01',5,base+[0,.043,0],end+[0,.04,0],.009,.002)
            oval(b+'02',5,pt(.516 if tilt>0 else .633,-.183,z+tilt-.042),(.024,.028,.049),side*.73)
    oval(h,4,(0,.402,.747),(.029,.018,.019))
    plate(h,3,[0,.369,.94],[.031,.029,.057],n=6)
    orbit(r,3,[0,.086,.662],.17,.013)
    gem(r,5,[0,.252,.61],(.041,.036,.062),2)
    # A curling plume and eight individually animated trails of starlight.
    pts=[(0,-.26,.56),(.12,-.424,.57),(.24,-.484,.7),(.27,-.504,.87),(.214,-.483,.966),(.132,-.484,.98)]
    for j,(a,b) in enumerate(zip(pts,pts[1:])):
        pipe(r,1 if j<3 else 2,a,b,.061,.056)
        gem(r,1 if j<3 else 2,b,(.059,)*3,2)
    for i in range(8):
        b='Tendril_%02d_'%i
        for j,k in enumerate(['Root','Mid','Tip']):
            g=b+k
            gem(g,[3,6,5][j],bones[g],(.014-j*.002,.014-j*.002,.028-j*.005))
    surface(name,'0b112b 303969 bcc8ec f6b95a ea8ea3 43fff0 fffff2 6d57b1 9dc1ff')
    (out/(name+'.json')).write_text(json.dumps(parts,separators=(',',':')))

import sys
for i,name in enumerate(wisp_names):
    if name=='FluxFamiliar':
        familiar(name)
        continue
    if '--familiar' in sys.argv:continue
    if name=='FluxScannerDrone':
        scanner(name)
        continue
    parts.clear()
    R,H='Bell_Root','Bell_Dome'
    O=bones[R]
    scout=i>=4
    gem(R,0 if scout else 1,O,[.408,.395,.28],2)
    gem(H,2,O+.136*Z,[.336,.335,.251],2)
    orbit(R,3,O,.401,.029)
    # Single front lens, with an inset iris and glint.
    front=O+radial(pi/2)*.345+.036*Z
    for c,r,y in [(3,.207,0),(0,.177,.04),(4 if i!=5 else 6,.122,.075),(5,.067,.104)]:
        gem(R,c,front+[0,y,0],[r,.063,r],2)
    for j in range(8):
        b='Tendril_%02d_'%j
        anchor,mid,tip=[bones[b+n] for n in ['Root','Mid','Tip']]
        u=anchor.copy();u[2]=0;u/=np.linalg.norm(u)
        start=O+.293*u-.071*Z
        pipe(R,1,start,anchor,.103,.048)
        pipe(b+'Root',3,anchor,mid,.053,.045)
        pipe(b+'Mid',2,mid,tip,.047,.034)
        end=tip+(.076 if scout else .04)*u-Z*(.063 if scout else .143+.062*(j%2))
        pipe(b+'Tip',j+1 if i==3 else 4,tip,end,.051,.005)
        if not scout:gem(b+'Tip',5,tip,[.041]*3)
        # Keep the iris clear across the front arc.
        a=pi/2+.71+j*(tau-1.42)/7 if not scout else j*pi/4
        u=radial(a)
        if i==0:
            chain(H,3,[O+.29*u,O+.379*u+Z*.284,O+.233*u+Z*.466,O+.31*u+Z*(.52+.12*(j%2))],[.112,.093,.048,.004])
        elif i==1:
            chain(R,4,[O+.32*u,O+.586*u+.137*Z,O+.515*u+.216*Z,O+.724*u+.343*Z],[.052,.038,.03,.004])
        elif i==2:
            chain(R,2,[O+.296*u,O+.47*u-.171*Z,O+.433*u-.382*Z,O+.346*u-.509*Z],[.118,.109,.064,.004])
        elif i==3:
            v=O+.453*u+.137*Z
            pipe(H,1+j,v-.257*Z,v,.008,.112,5)
            pipe(H,1+j,v,v+.316*Z,.112,.006,5)
        else:
            plate(R,7 if j%2 else 2,O+.348*u-.037*Z,(.118,.116,.087))
    for j,letter in enumerate('ABCD'):
        b='Vent_'+letter+'_'
        mid=bones[b+'02'];u=radial(-3*pi/4+j*pi/2)
        start=O+.205*u+.139*Z
        pipe(b+'01',2,start,mid,.072,.042)
        end=mid+Z*[.267,.158,.254,.212,.084,.177][i]
        if i==0:
            chain(b+'02',4,[mid,mid+.106*Z+.04*u,end-.035*u],[.104,.066,.004])
        elif i==2:
            chain(b+'02',1,[mid,mid+.231*u+.186*Z,end+.246*u,end+.167*u+.079*Z],[.088,.062,.037,.004])
        elif scout:
            pipe(b+'02',3,mid,end+.161*u,.044,.026)
            gem(b+'02',6,end+.161*u,[.048]*3)
        else:
            pipe(b+'02',5,mid,end,.063,.003)
    if i==0:pipe(H,5,O+.293*Z,O+.817*Z,.155,.004)
    if i in (1,3,5):
        for sign in (-1,1):orbit(H,6 if i==1 else 3,O+.094*Z,.571,.016,sign*(.56 if i!=5 else .268))
    if i==2:orbit(H,3,O+.312*Z,.373,.026,pi/2)
    if scout:
        for s in [-1,1]:
            for k in range(3 if i==5 else 1):
                p=O+[s*.33,-.125,.11-k*.071]
                pipe(R,3 if k==0 else 2,p,p+[s*(.442-k*.057),-.19,.21-k*.084],.088,.008,6)
    assert all(g in bones for g,_,_,_ in parts)
    surface(name,palettes[i])
    (out/(name+'.json')).write_text(json.dumps(parts,separators=(',',':')))
    print(name,len(parts))
