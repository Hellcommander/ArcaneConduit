"""Offline comparison of the five smooth rigs using the same animated input."""
import sys, struct, subprocess
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
from segments import tools, base, out, dest, root, nc, mesh, surfaces
sys.path.insert(0,str(tools/'aetherguard'))
import preview as pv

def read_parts(stem):
    data=nc.NifFile((dest/mesh/(stem+'.nif')).read_bytes())
    for name,b in surfaces(data).items():
        if name.startswith(('AW_Edge','AW_Hook','AW_Point')): continue
        file=Path('Geometries')/(b[145:186].decode()+'.mesh')
        v,f=nc.read_mesh(dest/file if (dest/file).is_file() else root/'Data'/file)
        seat=3 if name=='Seg_Head' else int(name[-2:])
        role=name.split('_')[1] if name.startswith('AW_') else 'seat'
        if role=='seat' and not stem.endswith('whip'):
            v-=np.array(struct.unpack_from('<3f',b,76))
            if stem.endswith(('rope','nunchaku')):
                v=np.column_stack((-v[:,1],v[:,0],v[:,2]))
            if stem.endswith('nunchaku') and seat+int(name=='Joint_00'):
                seat=1 if name=='Joint_00' else 2
        color={'Link':[66,196,212],'Core':[51,253,254],'Seam':[63,253,255],
               'Vein':[221,163,255],'Rune':[239,193,255]}.get(role,[194,200,232])
        yield seat,role,v,f.ravel(),np.broadcast_to(color,(f.size,3))

def pose(parts,p):
    for i,role,v,f,c in parts:
        at=p[i]
        d=p[i]-p[i-1] if i else p[1]-p[0]
        length=np.linalg.norm(d)
        y=d/length
        x=np.cross(y,[0,0,1] if abs(y[2])<.999 else [1,0,0])
        x/=np.linalg.norm(x)
        z=np.cross(x,y)
        if role=='Link':
            at=at-d*.5
            stretch=length/.086
            radial=np.clip(stretch**(-.16),.78,1.08)
            v=v*[radial,stretch,radial]
        yield np.column_stack(((at+v@np.array([x,y,z]))[f],c))

rows={}
for line in (out/'poses.txt').read_text().splitlines():
    stem,clip,frame,*xyz=line.split()
    group=rows.setdefault((stem,int(clip)),[])
    assert len(group)==int(frame)
    group.append(np.array(xyz,float).reshape(-1,3))
assert len(rows)==10
def camera(p,eye,up,ratio,full):
    points=p.reshape(-1,3)
    if full: points=np.vstack((points,[[x,y,z] for x in [-.47,.47] for y in [-.6,.5] for z in [0,1.92]]))
    eye=np.array(eye)/np.linalg.norm(eye)
    right=np.cross(up,eye)
    right/=np.linalg.norm(right)
    basis=np.array([right,np.cross(eye,right),eye])
    projected=points@basis.T
    w,h,_=np.ptp(projected,axis=0)
    return eye,(projected.min(0)+projected.max(0))*.5@basis,up,max((w+.46)/ratio,h+.46)

ff='D:/tools/ShareX/ffmpeg.exe'
args=[ff,'-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','1280x720','-r','15','-i','-',
      '-an','-c:v','libx264','-crf','16','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'Segmented-weapons.mp4')]
with subprocess.Popen(args,stdin=subprocess.PIPE) as proc:
    for (stem,clip),points in rows.items():
        parts=list(read_parts(stem))
        move='crack' if clip==3 else 'wave'
        frames=np.load(base/'Animations/motion'/f'Aetherguard_R_whip_{move}.npy')
        a=camera(np.array(points),[1,.31,.24],[0,0,1],810/600,True)
        b=camera(np.array(points),[0,0,1],[0,1,0],470/600,False)
        for f,(m,p) in enumerate(zip(frames,points,strict=True)):
            extras=list(pose(parts,p))
            im=Image.new('RGB',(1280,720),'#101722')
            im.paste(pv.image(m,*a[:3],810,600,a[3],extras=extras),(0,62))
            im.paste(pv.image(m,*b[:3],470,600,b[3],extras=extras),(810,62))
            draw=ImageDraw.Draw(im)
            draw.line((810,70,810,650),'#2c3c52',1)
            draw.line((24,654,1256,654),'#2c3c52',2)
            draw.line((24,654,24+1232*(f+1)/len(frames),654),'#6ee5f1',2)
            pv.label(im,24,19,'AETHERGUARD     /     SOLVER STUDY',18,'#73f0ff')
            pv.label(im,406,11,stem.split('_')[-1].title()+'   ·   '+move.title(),27)
            pv.label(im,835,20,'OVERHEAD    /    0.5×',17,'#afbed1')
            pv.label(im,24,674,'Offline simulation    /    240 Hz    /    '+str(len(p))+' joints',18,'#afbed1')
            pv.label(im,836,674,'Grip to tip centre     %.2f m'%np.linalg.norm(p[-1]-p[0]),18,'#73f0ff')
            proc.stdin.write(im.tobytes()*(4 if f==len(frames)-1 else 1))
assert proc.returncode==0
