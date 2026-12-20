"""Layered survey-suit projection in the existing Flux humanoid bind pose."""
from metal import plate,pipe,finish,put,tm,np,parts,bones
from math import pi,sin,cos
def slice_body(group,p,profile):
    for i,((z,w,r),(Z,W,R)) in enumerate(zip(profile,profile[1:])):
        for j in range(3):
            t=(j+.5)/3
            c=5 if (i*3+j)%7==1 else 3 if j==0 else 2
            plate(group,c,np.array(p)+[0,0,z+(Z-z)*t],(w+(W-w)*t,r+(R-r)*t,(Z-z)*.147),n=16)
def oval(g,c,p,r):
    m=tm.creation.icosphere(subdivisions=2);m.vertices*=r
    put(g,c,m.apply_translation(p))
def band(g,start,end,r,t):
    v=end-start
    for j in range(8):
        f=j/8
        pipe(g,5 if j==6 else 3 if j%3==0 else 1,start+f*v,start+(f+.112)*v,r+f*(t-r),r+(f+.112)*(t-r),12)
P,B,H='Pelvis','Spine','Head'
slice_body(P,(0,.03,0),[(.858,.201,.136),(.99,.355,.216),(1.093,.33,.22)])
slice_body(B,(0,0,0),[(1.062,.316,.21),(1.232,.286,.186),(1.408,.347,.217),(1.605,.473,.241),(1.744,.411,.203),(1.812,.219,.142)])
plate(B,0,(0,.234,1.446),(.289,.142,.362))
for i in range(6):plate(B,4,(0,.359,1.224+.086*i),(.208,.031,.018))
for z,r in [(1.743,.269),(1.791,.25),(1.837,.223)]:
    plate(B,4,(0,-.132,z),(r,.223,.034),n=20)
slice_body(H,(0,-.179,0),[(1.801,.147,.152),(1.906,.237,.237),(2.065,.26,.248),(2.195,.199,.189),(2.263,.081,.091)])
oval(H,0,(0,-.337,2.041),(.239,.155,.166))
for i in range(5):
    z=1.964+i*.039
    for j in range(12):
        a=-1.24+j*.207;b=a+.212
        def point(u):return (.235*sin(u),-.343-.156*cos(u)+.019*abs(i-2),z)
        pipe(H,5 if i==3 else 3,point(a),point(b),.009)
for s,side in [(-1,'.R'),(1,'.L')]:
    a,f,h,t,k,o=[name+side for name in ('Arm','Forearm','Hand','Thigh','Shin','Foot')]
    for g,n,r,q in [(a,f,.149,.092),(f,h,.118,.069),(t,k,.159,.102),(k,o,.127,.093)]:
        start,end=[np.array(bones[x][0]) for x in (g,n)]
        band(g,start,end,r,q)
        oval(g,1,start,(r,r,r))
    for j in range(3):
        plate(a,4 if j==1 else 2,(s*.548,-.033,1.611+j*.057),(.182-.018*j,.184-.019*j,.036),s*.31,12)
    plate(k,3,(s*.325,-.193,.573),(.106,.058,.112))
    plate(o,0,(s*.352,-.071,.054),(.139,.218,.054))
    plate(o,4,(s*.352,-.071,.099),(.141,.219,.018))
    oval(o,2,(s*.352,-.064,.136),(.136,.216,.112))
    palm=np.array(bones[h][0])+[0,-.049,-.067]
    oval(h,2,palm,(.105,.081,.117))
    for j in range(4):
        p=palm+[s*(j-1.5)*.044,-.036,-.039]
        q=p+[0,-.049,-.091]
        pipe(h,4,p,q,.026,.022)
        pipe(h,3,q,q+[0,.023,-.057],.023,.014)
    pipe(h,3,palm,palm+[-s*.141,-.064,-.038],.037,.02)
    pipe(H,4,(s*.213,-.165,2.033),(s*.285,-.165,2.033),.086,.065)
    pipe(B,1,(s*.126,-.214,1.376),(s*.334,-.168,1.725),.049)
plate(B,0,(0,-.224,1.553),(.145,.047,.097))
for i in range(3):plate(B,5,((i-1)*.069,-.269,1.543),(.021,.018,.034))
finish('FluxHolographicDecoy','living-armor-objs-C-896-2048','061738 103b76 1267a5 19a4cf 6ce8ff e0ffff 33618a 376db7 94d8ff','holographicdecoy.json')
