"""Preview decoded Aetherguard AF skeletons with the native portable driver and Designer meshes."""
from pathlib import Path
import json,sys,subprocess
import numpy as np
from PIL import Image
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import preview as pv
out=Path(__file__).resolve().parents[4]/'Build/Aetherguard-Whip'
cache=out/'Animations'
moves=['cut','slash','crack','wave','hook','reap']
titles=['Jointed Cut','Uncoiling Slash','Whip Crack','Serpent Wave','Sky Lash','Crescent Reap']
clips=[np.load(cache/'motion'/('Aetherguard_R_whip_'+m+'.npy')) for m in moves]
clips.extend([clips[3],clips[5]])
moves.extend(['wave','reap'])
titles.extend(['Wave   /   deploy blades','Reap   /   fold blades'])
switch={7:6,8:16}
times=json.loads((cache/'player-clips.json').read_text())
grips=out/'grips.txt'
with grips.open('w') as stream:
    for i,frames in enumerate(clips,1):
        for f,m in enumerate(frames):
            wrist=m[pv.names.index('R_Wrist'),:3,3]
            finger=m[pv.names.index('R_Middle'),:3,3]
            # Estimate the attachment axis from relative wrist rotation.
            k=pv.names.index('R_Wrist')
            axis=m[k,:3,:3]@frames[0,k,:3,:3].T@np.array([.32,.85,.42])
            print(i,[1,2,3,4,5,6,4,6][i-1],f,int(switch.get(i)==f),*(wrist*.22+finger*.78),*axis,file=stream)
subprocess.run([out/'motion_check.exe',grips,out/'paths.txt'],check=True)
samples=np.loadtxt(out/'paths.txt')
colors=dict(solid=[190,195,234],smoked=[42,38,61],enamel=[227,179,255],energy=[25,251,255],crystal=[181,95,255])
parts=[]
for obj in json.loads((out/'designer-surfaces.json').read_text()):
    v=np.array(obj['vertices'])
    faces=np.array(obj['faces']).ravel()
    parts.append((obj['index'],obj['kind'],v,faces,np.broadcast_to(colors[obj['material']],(len(faces),3))))
def unit(d):
    return d/max(1e-8,np.linalg.norm(d))
def weapon(move,row):
    nodes=row[3:-3].reshape(12,4)
    p=nodes[:,:3]
    result=[]
    for i,k,v,faces,c in parts:
        center=p[i]
        axis=p[min(i+1,11)]-p[max(i-1,0)]
        scale=1.
        if k=='Edge': scale=nodes[i,3]
        if k=='Hook' and move!=5: continue
        if k=='Point' and move in [3,5]: continue
        if k=='Link':
            axis=p[i]-p[i-1]
            center=(p[i]+p[i-1])*.5
            scale=np.linalg.norm(axis)/.086
        if scale<.001: continue
        y=unit(axis)
        x=unit(np.cross(y,row[-3:] if k=='Edge' else [0,0,1]))
        z=np.cross(x,y)
        verts=center+(v*scale)@np.array([x,y,z])
        result.append(np.column_stack((verts[faces],c)))
    return result

# Half speed lets the viewer see each 30 Hz animation sample.
ff='D:/tools/ShareX/ffmpeg.exe'
args=[ff,'-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','1280x720','-r','15','-i','-',
      '-an','-c:v','libx264','-crf','16','-pix_fmt','yuv420p','-movflags','+faststart',str(out/'Combat.mp4')]
sheet=Image.new('RGB',(1440,1440),'#101722')
with subprocess.Popen(args,stdin=subprocess.PIPE) as proc:
    for i,frames in enumerate(clips,1):
        rows=samples[samples[:,0]==i]
        assert len(rows)==len(frames)
        pts=rows[:,3:-3].reshape(-1,12,4)
        if i==6:
            for phase,direction in [(1,-1),(2,1)]:
                path=pts[rows[:,2]==phase,-1,:3]
                print('Pass',phase,'min/max',path.min(0),path.max(0),flush=True)
                assert direction*path[0,0]<0<direction*path[-1,0]
                assert np.ptp(path[:,0])>3*np.ptp(path[:,2])
        if i==7: assert pts[11,10,3]>.99 and pts[-1,10,3]<.01
        if i==8: assert not np.any(rows[:,2]==2) and pts[22,1,3]<.01
        hit=times['Aetherguard_R_whip_'+moves[i-1]]['contact']
        for f,(m,row) in enumerate(zip(frames,rows)):
            extras=weapon(i,row)
            im=Image.new('RGB',(1280,720),'#101722')
            im.paste(pv.image(m,[.87,.48,.34],[0,.81,1.07],[0,0,1],810,626,2.87,extras=extras),(0,54))
            im.paste(pv.image(m,[0,0,1],[0,.84,1.0],[0,1,0],470,570,4.36,extras=extras),(810,82))
            title=titles[i-1]
            pv.label(im,24,15,'AETHERGUARD   /   %02d'%i,19,'#73f0ff')
            pv.label(im,266,9,title,27)
            pv.label(im,833,18,'OVERHEAD    /    0.5×',18,'#95a9c1')
            phase=int(row[2])
            if i in switch and f>=switch[i]:
                pv.label(im,830,55,'SHIFT   /   '+('BLADED' if i==7 else 'SMOOTH'),16,'#e4afff')
            color=['#a1b4c7','#7ce9fd','#e4afff'][phase]
            pv.label(im,24,670,['WIND-UP' if f<hit else 'RECOVERY','STRIKE','RETURN SLASH'][phase],18,color)
            pv.label(im,818,670,'Decoded player rig  ·  Simulated whip',16,'#95a9c1')
            if f==(24 if i==8 else hit):
                tile=pv.image(m,[.87,.48,.34],[0,.81,1.06],[0,0,1],720,360,2.82,extras=extras)
                pv.label(tile,20,14,title,19,'#73f0ff')
                sheet.paste(tile,((i-1)%2*720,(i-1)//2*360))
            proc.stdin.write(im.tobytes()*(4 if f==len(frames)-1 else 1))
assert proc.returncode==0
sheet.save(out/'Combat.png')
print('Rendered',len(samples),'decoded AF samples')

