"""Articulate the four guards on the human bind pose, fitting each layer independently."""
import json
import numpy as np
from rig import WORK, matrices

REST=matrices()
SILVER,STEEL,GOLD,LIGHT,LINER,EDGE=0,1,2,3,4,5
PALETTE=[[193,198,208],[55,59,72],[191,134,82],[82,252,255],[26,29,40],[112,121,138]]
def unit(x):
    return x/np.linalg.norm(x)

def axes(bone):
    return REST[bone][:3,:3]

def origin(bone):
    return REST[bone][:3,3]

class Guard:
    def __init__(self,side,sample):
        self.side=side
        self.prefix=side+'_'
        self.sign=1 if side=='R' else -1
        self.vertices=[]
        self.faces=[]
        self.tiles=[]
        self.groups={}
        self.parts={}
        self.fit={}
        self.points={k[2:]:v@axes(k).T+origin(k) for k,v in sample.items()
                     if k.startswith(self.prefix) and k in REST}

    def zone(self,bone,label,include,start,end,width,depth,basis=None,centre=None):
        self.bone=self.prefix+bone
        self.O=origin(self.bone) if centre is None else centre
        self.R=axes(self.bone) if basis is None else basis
        pieces=[p for k,p in self.points.items() if k in include or
                ('Wrist_Twist' in include and k.startswith('Wrist_Twist'))]
        if not pieces and width<.02:
            # Some space gloves omit the middle joint's dominant weights.
            pieces=[self.points[k] for k in (bone.rstrip('1'),bone+'2') if k in self.points]
        cloud=np.concatenate(pieces or [np.empty((0,3))])
        xyz=(cloud-self.O)@self.R
        # The two adjacent stations must clear every measured surface point
        # between them, even when the new mesh has a different tessellation.
        self.t=np.linspace(start,end,9)
        self.r=[]
        a,b=width,depth
        def radial(chunk):
            y,z=chunk[:,1:].T
            return np.hypot(y/a,z/b)
        for t in self.t:
            band=xyz[abs(xyz[:,0]-t)<=(end-start)/8+.001]
            self.r.append(max(1.15 if a<.02 else .64,radial(band).max(initial=0)))
        band=xyz[(xyz[:,0]>=start)&(xyz[:,0]<=end)]
        assert np.all(radial(band)<=np.interp(band[:,0],self.t,self.r)+1e-6)
        self.sizes=np.array([a,b])
        self.fit[label]=dict(measured=len(band),radii_mm=(np.outer(self.r,self.sizes)*1000).round(2).tolist())
        self.pad=.0028 if a>.02 else .0016

    def xyz(self,t,angle,h):
        y,z=self.sizes*np.interp(t,self.t,self.r)+self.pad+h
        a=np.deg2rad(angle)
        return self.O+self.R@np.array([t,y*np.sin(a),z*np.cos(a)])

    def face(self,ids,tile):
        self.faces.append(ids)
        self.tiles.append(tile)

    def panel(self,name,t,length,angle,span,tile,h=0,th=.003,skew=0,tip=0,cut=.16,n=5,m=3):
        # Solid faceted shells with a stepped bevel on each outline. Faces run
        # along the length and then around the ellipse, keeping the top outward.
        start=len(self.vertices)
        layers=[(0,0,h),(0,0,h+th*.58),(.075,.065,h+th)]
        if tile==LIGHT:
            layers=[(0,0,h),(.06,.12,h+th)]
        rim=[(i,0) for i in range(m)]+[(m,j) for j in range(n)]+[(i,n) for i in range(m,0,-1)]+[(0,j) for j in range(n,0,-1)]
        prev={}
        for layer,(dx,dy,lift) in enumerate(layers):
            ids={}
            for i in range(m+1):
                for j in range(n+1):
                    if layer==1 and len(layers)==3 and (i,j) not in rim:
                        continue
                    v=(2*j/n-1)*(1-dy)
                    u=(2*i/m-1)*(1-dx-cut*max(0,(abs(2*j/n-1)-.65)/.35))
                    f=t+length*.5*u+skew*v+tip*(1-abs(v))
                    ids[i,j]=len(self.vertices)
                    self.vertices.append(self.xyz(f,angle+span*.5*v,lift))
            if layer in (0,len(layers)-1):
                for i in range(m):
                    for j in range(n):
                        quad=[ids[i,j],ids[i+1,j],ids[i+1,j+1],ids[i,j+1]]
                        self.face(quad if layer else quad[::-1],tile)
            if layer:
                for a,b in zip(rim,rim[1:]+rim[:1]):
                    self.face([prev[a],prev[b],ids[b],ids[a]],EDGE if layer==1 and tile==SILVER else tile)
            prev=ids
        end=len(self.vertices)
        self.groups.setdefault(self.bone,[]).extend(range(start,end))
        self.parts[name]=[start,end]

    def rune(self,name,start,end,angle,amp,lift):
        line=[(0,0),(.18,-.8),(.29,.26),(.44,-.15),(.53,1),(.64,.55),(.72,-.61),(.89,-.61),(1,.12)]
        for j,((u,a),(v,b)) in enumerate(zip(line,line[1:])):
            self.panel(name+str(j),start+(end-start)*(u+v)/2,(v-u)*(end-start)+.001,
                       angle+(a+b)*amp/2,3.1,LIGHT,lift,.0012,cut=0,n=1,m=1)
            # Shear each stroke in angular space so the endpoints stay joined.
            i0,i1=self.parts[name+str(j)]
            for i in range(i0,i1):
                dt=(i-i0)%4//2
                self.vertices[i]=self.xyz(start+(end-start)*(v if dt else u),
                    angle+(b if dt else a)*amp+(1.55 if (i-i0)%2 else -1.55),
                    lift+(.0012 if i>=i0+4 else 0))

    def glove(self):
        p=self.panel
        self.zone('Forearm','vambrace',('Forearm','Wrist_Twist'),.038,.237,.048,.047)
        for k,angle in enumerate([0,120,-120]):
            p('Sleeve'+str(k),.138,.194,angle,120,LINER,n=12,m=10,cut=0)
        for k,t in enumerate([.046,.212,.232]):
            p('Cuff'+str(k),t,.015,0,359.8,SILVER if k!=1 else STEEL,.003,.005,cut=0,n=36)
        for s in [-1,1]:
            p('Flank'+str(s),.128,.156,64*s,49,STEEL,.003,.005,skew=.012*s,m=10)
            p('Rail'+str(s),.128,.15,83*s,9,SILVER,.008,.003,m=10)
            self.rune('FlankGlyph'+str(s),.068,.191,60*s,10,.009)
            for j,t in enumerate([.072,.184]):
                p(f'Pin{s}_{j}',t,.008,76*s,8,SILVER,.008,.002,cut=.42,n=4,m=2)
                p(f'PinCore{s}_{j}',t,.004,76*s,4,LINER,.010,.001,cut=.4,n=4,m=2)
            for j,t in enumerate([.085,.093,.101]):
                p(f'Vent{s}_{j}',t,.004,42*s,12,LINER,.011,.001,skew=.003*s,n=3,m=1)
        p('ShieldBed',.128,.159,0,87,EDGE,.004,.006,n=10,m=10)
        if self.side=='L':
            for i in range(3):
                p('Deflection'+str(i),.079+.049*i,.052,0,86-i*5,SILVER,.010,.007,tip=.009,n=10)
                p('Inset'+str(i),.076+.049*i,.032,0,51-i*4,STEEL,.017,.002,tip=.008)
                p('Trace'+str(i),.081+.049*i,.003,0,39-i*4,LIGHT,.019,.001,tip=.008)
        else:
            p('LauncherHousing',.128,.144,0,74,SILVER,.010,.007,n=10,m=8,cut=.29)
            p('LauncherRecess',.128,.119,0,50,LINER,.017,.002,n=10,m=8,cut=.32)
            for j,(rad,tile) in enumerate([(22,EDGE),(18,STEEL),(15,SILVER),(12,LIGHT),(10,LINER)]):
                p('Bore'+str(j),.128,rad*.002,0,rad*1.58,tile,.019+j*.0018,.0021,cut=.40,n=8,m=5)
            for s in [-1,1]:
                p('Hatch'+str(s),.128+s*.041,.039,0,47,EDGE,.029,.004,cut=.3)
                p('HatchLine'+str(s),.128+s*.034,.002,0,33,LIGHT,.033,.001,tip=.004*s,m=1)
            self.socket=self.xyz(.128,0,.03)
            self.normal=self.R[:,2]
        self.zone('Wrist','hand',('Wrist','Cup'),-.005,.084,.045,.029)
        p('BackLiner',.038,.082,0,172,LINER,n=16,m=8)
        p('Dorsal',.039,.075,0,128,STEEL,.003,.004,n=14,m=8)
        for s in [-1,1]:
            p('PalmHeel'+str(s),.035,.057,180+s*24,42,LINER,.001,.005,skew=.006*s)
            p('PalmPad'+str(s),.036,.045,180+s*24,32,STEEL,.006,.002,skew=.006*s)
            p('EdgeWing'+str(s),.038,.067,s*50,19,SILVER,.007,.004,skew=.009*s,m=6)
            p('Spur'+str(s),.024,.026,s*29,25,EDGE,.007,.003,skew=.007*s)
            p('Yoke'+str(s),.055,.031,s*28,11,SILVER,.007,.003,skew=-.008*s)
            p('YokeLight'+str(s),.058,.019,s*18,4,LIGHT,.011,.001,skew=-.005*s,n=2)
        p('WristLip',.004,.016,0,359.6,EDGE,.005,.004,n=36,cut=0)
        self.rune('HandGlyph',.015,.072,0,13,.0085)
        for finger in ['Index','Middle','Ring','Pinky','Thumb']:
            for j in range(2):
                name=finger+('1' if j else '')
                length=np.linalg.norm(origin(self.prefix+finger+str(j+1))-origin(self.prefix+name))
                self.zone(name,name,(name,),-.005,length*.88,.011,.012)
                p(name+'Wrap',length*.38,length*.93,0,288,LINER,th=.0016,n=12)
                p(name+'Socket',length*.34,length*.92,0,129,STEEL,.0016,.002,n=6)
                p(name+'Facet',length*.34,length*.80,0,96,SILVER,.0036,.003,tip=.002,n=6)
                if not j:
                    p(name+'Notch',length*.15,.004,0,55,EDGE,.0066,.001,n=4,m=1)

    def shoe(self):
        foot=self.prefix+'Foot'
        front=axes(foot)[:,0].copy()
        front[2]=0
        front=unit(front)
        up=np.array([0.,0.,1.])
        R=np.column_stack([front,np.cross(up,front),up])
        points=np.concatenate([v for k,v in self.points.items() if k.startswith(('Toe','Foot'))])
        local=(points-origin(foot))@R
        lo,hi=local[:,0].min(),local[:,0].max()
        O=origin(foot)+up*(local[:,2].min()+.061)
        def setup(bone):
            self.zone(bone,'boot',('Toe','Foot'),lo,hi,.075,.073,R,O)
        setup('Foot')
        p=self.panel
        split=(origin(self.prefix+'Toe')-O)@front
        for i,t in enumerate([.013,.094]):
            p('Strap'+str(i),t,.026,0,198,LINER,th=.005,n=22,skew=.013)
            p('Buckle'+str(i),t-.013*self.sign,.038,-self.sign*79,29,SILVER,.005,.005)
            p('Webbing'+str(i),t-.013*self.sign,.023,-self.sign*79,20,STEEL,.010,.002)
        for s in [-1,1]:
            p('Heel'+str(s),lo*.48,-lo*1.03,s*77,49,EDGE,.004,.006,skew=-s*.016,m=6)
            p('Siderail'+str(s),split*.53,split*.98,s*94,13,SILVER,.005,.005,m=8)
        p('HeelArch',lo+.012,.034,0,174,SILVER,.004,.004,n=18)
        p('Vamp',.066,.134,0,50,EDGE,.006,.006,m=10)
        p('Inlay',.067,.121,0,34,STEEL,.012,.002,m=10)
        self.rune('VampGlyph',.016,.121,0,8,.019)
        for s in [-1,1]:
            p('VampEdge'+str(s),.066,.112,20*s,6,SILVER,.013,.003,m=10)
        self.zone('Calf','ankle',('Calf',),.272,.357,.071,.072)
        p('Ankle',.322,.045,0,359.5,LINER,n=36,cut=0)
        p('AnkleTrim',.32,.025,0,359.5,EDGE,.004,.004,n=36,cut=0)
        setup('Toe')
        extent=hi-split
        for s in [-1,1]:
            p('ToeRail'+str(s),split+.49*extent,extent,s*92,18,EDGE,.002,.005,m=6)
        for i,u in enumerate([.10,.80]):
            p('ToeArch'+str(i),split+u*extent,.21*extent,0,193,SILVER,.004,.005,n=22)
        for j,angle in enumerate([-64,-23,23,64]):
            p('ToeRib'+str(j),split+.49*extent,.89*extent,angle,22,STEEL,.004,.007,m=6)
            p('ToeBlade'+str(j),split+.50*extent,.74*extent,angle,15,SILVER,.011,.003,m=6)
        p('ToeRim',hi-.005,.017,0,184,EDGE,.003,.006,n=22)

    def export(self):
        meta=dict(groups=self.groups,parts=self.parts,fit=self.fit)
        if hasattr(self,'socket'):
            meta.update(socket=self.socket.tolist(),normal=self.normal.tolist())
        return dict(vertices=np.array(self.vertices),faces=np.array(self.faces),
                    tiles=np.array(self.tiles),meta=json.dumps(meta))

def build():
    out=WORK/'armor'
    out.mkdir(exist_ok=True)
    topology={}
    for path in sorted((WORK/'samples').glob('*.npz')):
        sample=dict(np.load(path))
        for side in 'LR':
            for piece in ['glove','shoe']:
                guard=Guard(side,sample)
                getattr(guard,piece)()
                mesh=guard.export()
                key=side+'_'+piece
                assert np.array_equal(topology.setdefault(key,mesh['faces']),mesh['faces'])
                assert len(mesh['vertices'])<65535 and np.isfinite(mesh['vertices']).all()
                np.savez_compressed(out/(path.stem+'_'+key+'.npz'),**mesh)
                if path.stem=='body_m':
                    print(key,len(guard.groups),'bones',len(guard.parts),'parts',len(guard.vertices),'vertices')
        print(path.stem,'fit complete')

if __name__=='__main__':
    build()
