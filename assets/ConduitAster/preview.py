import sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'tools'))
"""Render the editable meshes and verify the Aster tip-to-focus motion."""
import numpy as np
from PIL import Image,ImageDraw,ImageFont
from scipy.spatial.transform import Rotation
from conduit_aster import co,D,tm
import json
piv=json.loads((D/'Body.json').read_text())['pivots']
atlas=np.asarray(Image.open(D/'Body_color.png').convert('RGB'))
palette=np.array([list(bytes.fromhex(c)) for c in co.COLORS])
import ctypes,tempfile,subprocess,shutil,os
lib=None
if shutil.which("cl"):
    mode=next((flag for flag in ['orbit','summons','motion'] if '--'+flag in sys.argv),'still')
    work=Path(tempfile.gettempdir())/('aster-render-'+mode)
    work.mkdir(exist_ok=True)
    subprocess.run(['cl','/nologo','/O2','/EHsc','/LD','/std:c++20',str(D/'raster.cpp')],cwd=work,check=True)
    lib=ctypes.CDLL(str(work/'raster.dll'))
    lib.render.restype=None
coords={}
def sample(parts):
    for (_,name,lit),batches in parts.items():
        for v,col in batches:
            if isinstance(col,dict):
                h,w=atlas.shape[:2]
                coords[id(v)]=col['uv']
                uv=col['uv'].mean(1)
                c=atlas[np.clip(((1-uv[:,1])*(h-1)).astype(int),0,h-1),np.clip((uv[:,0]*(w-1)).astype(int),0,w-1)]
            else: c=np.tile(palette[col],(len(v),1))
            yield name,v,c
pieces=list(sample(co.load_body()))+list(sample(co.load(D/'Bloom.glb')))+list(sample(co.load(D/'Braces.glb')))
hub=np.array(piv['Conduit_FluxCore'])
for i in range(8):
    root=np.array(piv['Conduit_Petal'+str(i)])
    tip=np.array(piv['Conduit_Flux'+str(i)])
    a=(i+.5)*np.pi/4
    axis=np.array([np.sin(a),0,-np.cos(a)])
    cap=next(v for name,v,c in pieces if name=='Conduit_Petal'+str(i) and c[0,0]==palette[7,0])
    cap=cap.reshape(-1,3)
    assert np.linalg.norm(root+Rotation.from_rotvec(axis*co.ASTER_TRAVEL).apply((cap.max(0)+cap.min(0))/2-root)-tip)<.0001
    for name,v,c in pieces:
        if name=='Conduit_Flux'+str(i):
            end=v.reshape(-1,3)
            assert np.linalg.norm((end.max(0)+end.min(0))/2-hub)<.0001 or np.min(np.linalg.norm(end-hub,axis=1))<.0015
print('8 open tips coincide with emitters within 0.1 mm, 8 strands converge at',hub)
def view(stage,cam,spin=0,pose=None):
    faces=[];colors=[];uvs=[]
    def ramp(x):
        x=np.clip(x,0,1);return x*x*(3-2*x)
    for name,v,c in pieces:
        if name.startswith("Conduit_AimGlyph") and '--aim' not in sys.argv: continue
        mapping=coords.get(id(v))
        if name.startswith('Conduit_Spark'):
            if pose is None: continue
            i=19+int(name[-1])*4
            x,y,z,size=pose[i:i+4]
            if size<=.01: continue
            v=(v-piv[name])*size+[x,piv[name][1]+y,.06+z]
        elif pose is not None and name in piv:
            a=dy=0.
            scale=1.
            axis='y'
            if name.startswith('Conduit_Dial_'):
                axis='x'
                a=pose[3]*(-1 if name.endswith('L') else 1)
            elif name.startswith('Conduit_Rod_'):
                a=pose[2]
                dy=.0025*pose[9]*np.sin(a+(int(name[-1])-1)*2*np.pi/5)
            elif name=='Conduit_RodRing': a=-pose[2]
            elif name.startswith('Conduit_Ring_0'):
                k=int(name[-1])-1
                dy,a=pose[4+k],pose[6+k]
                scale+=.05*pose[9]
            elif name=='Conduit_FocusLens': dy=pose[8]
            if a or dy or scale!=1.:
                v=Rotation.from_euler(axis,a).apply((v-piv[name]).reshape(-1,3)).reshape(v.shape)*scale+piv[name]+[0,dy,0]
        if name.startswith('Conduit_Petal'):
            a=(int(name[-1])+.5)*np.pi/4
            rot=Rotation.from_rotvec(np.array([np.sin(a),0,-np.cos(a)])*co.ASTER_TRAVEL*(ramp(stage/.6) if pose is None else pose[43+int(name[-1])]))
            center=np.array(piv[name])
            v=rot.apply((v-center).reshape(-1,3)).reshape(v.shape)+center
        if name.startswith('Conduit_Flux'):
            t=ramp((stage-.86)/.14 if name.endswith('Core') else (stage-.6)/.26)
            if pose is not None: t=pose[10 if name.endswith('Core') else 11+int(name[-1])]
            if t==0: continue
            v=(v-piv[name])*t+piv[name]
        if name.startswith(('Conduit_Petal','Conduit_Flux')):
            axis=np.array([0.,0.,.06])
            v=Rotation.from_rotvec([0.,spin,0.]).apply((v-axis).reshape(-1,3)).reshape(v.shape)+axis
        faces.append(v);colors.append(c)
        uvs.append(mapping if mapping is not None else np.full((len(v),3,2),-1.))
    v=np.concatenate(faces); c=np.concatenate(colors).astype(float)
    normal=np.cross(v[:,1]-v[:,0],v[:,2]-v[:,0])
    normal/=np.maximum(1e-9,np.linalg.norm(normal,axis=1,keepdims=True))
    cam=np.array(cam);cam=cam/np.linalg.norm(cam)
    normal[(normal@cam)<0]*=-1
    light=np.clip(.77+.28*(normal@np.array([.48,-.38,.79])),.52,1.05)
    c*=light[:,None]
    right=np.cross([0,0,1],cam);right/=np.linalg.norm(right)
    q=v@np.stack([right,np.cross(right,cam),cam],1)
    xy=q[:,:,:2]
    bounds=xy.reshape(-1,2)
    scale=2950 if '--motion' in sys.argv else min(2320/np.ptp(bounds[:,0]),770/np.ptp(bounds[:,1]))
    middle=(bounds.min(0)+bounds.max(0))/2
    if '--grip' in sys.argv:
        scale=5840
        middle=np.array([0,.238,-.032])@np.stack([right,np.cross(right,cam)],1)
    elif '--orbit' in sys.argv:
        scale=2170
        assert np.all(np.ptp(bounds,axis=0)*scale<[2450,814])
    elif '--motion' in sys.argv:
        middle=np.array([0,.4,.038])@np.stack([right,np.cross(right,cam)],1)
    xy=(xy-middle)*scale+[1240,420]
    if '--aim' in sys.argv:
        # Nominal eye for a magnified alignment check, not game camera calibration.
        depth=.1+co.HAND_Y-q[:,:,2:]
        visible=(depth[:,:,0]>.01).all(axis=1)
        q=q[visible]; c=c[visible]; light=light[visible]
        uvs=[np.concatenate(uvs)[visible]]
        xy=(q[:,:,:2]+[0,co.P_SCOPE_R[2]+co.cs.U_BOTTOM])*5100/depth[visible]+[1240,420]
    if lib:
        q[:,:,:2]=xy
        img=np.full((840,2480,3),[26,32,46],dtype='uint8')
        arrays=[np.ascontiguousarray(a) for a in (q,np.concatenate(uvs),atlas,np.clip(c,0,255),img,light)]
        p=[a.ctypes.data_as(ctypes.c_void_p) for a in arrays]
        lib.render(len(q),p[0],p[1],p[2],atlas.shape[1],atlas.shape[0],p[3],p[4],2480,840,p[5])
        return Image.fromarray(img).resize((1240,420),Image.Resampling.LANCZOS)
    im=Image.new('RGB',(2480,840),(26,32,46))
    draw=ImageDraw.Draw(im)
    c=np.clip(c,0,255).astype('uint8')
    for i in np.argsort(q[:,:,2].mean(1)):
        draw.polygon(xy[i].flatten().tolist(),fill=tuple(c[i]))
    return im.resize((1240,420),Image.Resampling.LANCZOS)
if '--grip' in sys.argv:
    sheet=Image.new('RGB',(1120,420))
    for i,cam in enumerate(([1,0,.02],[1,-.95,.24])):
        sheet.paste(view(0,cam).crop((340,0,900,420)),(560*i,0))
    sheet.save(D/('Grip-before.png' if '--before' in sys.argv else 'Grip.png'))
    sys.exit()
if '--aim' in sys.argv:
    sheet=Image.new('RGB',(1240,420))
    for i in range(2):
        im=view(i,[0.,-1.,0.]).crop((310,0,930,420))
        assert np.all(np.asarray(im)[203:217,303:317]==[26,32,46])
        sheet.paste(im,(620*i,0))
    sheet.save(D/'Sightline.png')
    sys.exit()
if '--orbit' in sys.argv:
    frames=[]
    for t in np.linspace(0,2*np.pi,40,endpoint=False):
        cam=[1.,1.13*np.sin(t),.38+.31*np.cos(t)]
        frames.append(view(1.,cam).resize((992,336),Image.Resampling.LANCZOS))
    frames[0].save(D/'Volume.gif',save_all=True,append_images=frames[1:],loop=0,duration=90,disposal=2)
    sys.exit()
if '--motion' in sys.argv:
    # Linear charge clock, smooth hinge easing, full hold, then release.
    def ease(x):
        t=np.clip(x,0.,1.)
        return t*t*(3-2*t)
    stages=list(np.linspace(0,1,31))+[1.]*8+[.60*(1-ease(t)) for t in np.linspace(0,1,6)]+[0.]*4
    frames=[]
    speed=spin=0.
    if lib:
        import io
        subprocess.run(['cl','/nologo','/O2','/EHsc','/std:c++20',str(D/'sample.cpp')],cwd=work,check=True)
        if '--summons' in sys.argv:
            def poses_for(kind):
                return np.loadtxt(io.StringIO(subprocess.check_output([str(work/'sample.exe'),kind],text=True)))
            for pair in zip(poses_for('creature'),poses_for('turret')):
                sheet=Image.new('RGB',(850,568),(26,32,46))
                for j,pose in enumerate(pair):
                    im=view(pose[0],[1,1.05,.20],pose[1],pose).resize((850,284),Image.Resampling.LANCZOS)
                    sheet.paste(im,(0,j*284))
                    ImageDraw.Draw(sheet).text((16,10+j*284),['CREATURE','TURRET'][j],fill='#eacb94',font=ImageFont.truetype('arial.ttf',17))
                frames.append(sheet)
            frames[0].save(D/'Summons.gif',save_all=True,append_images=frames[1:],loop=0,duration=90,disposal=2)
            sys.exit()
        poses=np.loadtxt(io.StringIO(subprocess.check_output([str(work/'sample.exe')],text=True)))
        for pose in poses:
            frames.append(view(pose[0],[1,.8,.16],pose[1],pose).resize((992,336),Image.Resampling.LANCZOS))
    for t in ([] if lib else stages):
        drive=ease(t/.55)*(1-.85*ease((t-.72)/.28))
        speed+=(drive*(.9+.22*8)-speed)*(1-np.exp(-15*.05))
        spin+=speed*.05
        frames.append(view(t,[1,.8,.16],spin).resize((992,336),Image.Resampling.LANCZOS))
    times=[50]*len(frames)
    times[0]=400
    frames[0].save(D/'Aster.gif',save_all=True,append_images=frames[1:],loop=0,duration=times,disposal=2)
    sys.exit()
if '--depth' in sys.argv:
    sheet=Image.new('RGB',(1240,840))
    sheet.paste(view(0,[.08,0,1]))
    sheet.paste(view(1,[.75,-1,.51]),(0,420))
    sheet.save(D/('Depth-before.png' if '--before' in sys.argv else 'Depth.png'))
    sys.exit()
sheet=Image.new('RGB',(1240,840))
sheet.paste(view(0,[1,.07,.10]))
sheet.paste(view(1,[1,.65,.23]),(0,420))
sheet.save(D/'Aster-poses.png')
