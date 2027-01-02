"""Review mixed Chain Lunge tracks over a fixed stance and an illustrative blade."""
import subprocess
import numpy as np
from scipy.spatial.transform import Rotation
from PIL import Image
from motion import melee,folder,WORK,blend
from preview import names,parents,bind,image,label,capsule,unit,PALETTE

def decode(tag):
    _,tracks,last=melee.af.read_clip(melee.qc._api(),WORK/'player.rig',folder('player')/(tag.lower()+'.af'))
    frames=[{} for _ in range(last+1)]
    for _,i,channels in tracks:
        for channel,values in channels.items():
            for f,v in values:
                frames[f][i]=np.asarray(v) if channel=='Translation' else Rotation.from_quat(v).as_matrix()
    return frames

def world(tracks):
    m=np.array(bind).copy()
    for i,v in tracks.items():
        if v.ndim==1:
            m[i,:3,3]+=v
        else:
            m[i,:3,:3]=m[i,:3,:3]@v
    for i,p in enumerate(parents):
        if p>=0:
            m[i]=m[p]@m[i]
    return m

def props(m,side,t):
    # Preview geometry only. The engine supplies the other hand's weapon.
    s=1 if side=='R' else -1
    point=lambda bone:m[names.index(bone),:3,3]
    other='L_' if s==1 else 'R_'
    grip=point(other+'Middle')
    edge=unit(np.array([-.46*s,.74,.50]))
    across=unit(np.cross(edge,[0,0,1]))
    copper=[219,154,90]
    hilt=grip+.105*edge
    yield capsule(grip-.14*edge,hilt,.021,.021,[87,65,49])
    yield capsule(hilt-.105*across,hilt+.105*across,.016,.013,copper)
    yield capsule(hilt,hilt+.69*edge,.029,.003,[202,211,226])
    yield capsule(hilt+.016*across,hilt+.63*edge,.008,.002,copper)
    if 2<=t<16:
        origin=point(side+'_Wrist')+[s*.039,0,.025]
        length=(.85 if t==2 else 2.2) if t<13 else (16-t)*.33
        for j,y in enumerate(np.arange(0,length,.064)):
            p=origin+np.array([0,y,.04*y])
            r=np.array([.014,0,0]) if j%2 else np.array([0,0,.014])
            for sign in (-1,1):
                yield capsule(p+r*sign,p+r*sign+[0,.073,.003],.007,.007,PALETTE[3] if j%4==0 else PALETTE[0])
            yield capsule(p-r,p+r,.007,.007,PALETTE[0])
            q=p+[0,.073,.003]
            yield capsule(q-r,q+r,.007,.007,PALETTE[0])

def sequence(side):
    base=decode('Aetherguard_'+side+'_jab_high')[0]
    other='L_' if side=='R' else 'R_'
    base={i:v for i,v in base.items() if names[i] not in ('C_Spine','C_Spine1','C_Spine2','C_Chest')}
    guard=decode('Aetherguard_Free_'+other+'guard_high')[0]
    for i,n in enumerate(names):
        if n in ('C_Spine','C_Spine1','C_Spine2','C_Chest'):
            base[i]=np.eye(3)
        if i in guard:
            base[i]=guard[i]
    chain='Aetherguard_Chain_'+side+'_'
    rows=[('Cast and pull',chain+'chain_lunge',16,3),
          ('Landing jab',chain+'jab_high',4,3),
          ('Body punch','Aetherguard_'+side+'_punch_low_FromMeleeSword',6,4),
          ('Roundhouse','Aetherguard_Boot_'+side+'_kick_high_FromMeleeSword',11,7)]
    prev=None
    for step,(title,tag,limit,highlight) in enumerate(rows):
        for f,overlay in enumerate(decode(tag)[:limit]):
            tracks={**base,**overlay}
            # Approximate the graph blend only when changing to a new layer.
            if step>=2 and f<2:
                for i,b in tracks.items():
                    a=prev[i]
                    u=blend((f+1)/2)
                    if b.ndim==1:
                        tracks[i]=a+(b-a)*u
                    else:
                        tracks[i]=a@Rotation.from_rotvec(u*Rotation.from_matrix(a.T@b).as_rotvec()).as_matrix()
            prev=tracks
            yield world(tracks),title,(f if step==0 else 99),highlight==f

def render():
    sheet=Image.new('RGB',(1280,1440),'#101722')
    dest=WORK/'Chain-Lunge.mp4'
    args=['D:/tools/ShareX/ffmpeg.exe','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24',
          '-s','1280x720','-r','30','-i','-','-an','-c:v','libx264','-crf','16','-pix_fmt','yuv420p',
          '-movflags','+faststart',str(dest)]
    with subprocess.Popen(args,stdin=subprocess.PIPE) as pipe:
        for col,side in enumerate('LR'):
            direction=1 if side=='R' else -1
            lead='Left' if side=='L' else 'Right'
            row=0
            for m,title,t,highlight in sequence(side):
                extras=list(props(m,side,t))
                im=Image.new('RGB',(1280,720),'#101722')
                for j,eye in enumerate(([direction,.42,.12],[-direction,-.52,.16])):
                    im.paste(image(m,eye,[0,.18,.96],[0,0,1],640,602,2.19,extras=extras),(640*j,61))
                label(im,28,16,'AETHERGUARD   /   CHAIN LUNGE',21,'#69dfed')
                label(im,475,14,lead+' gauntlet',23)
                label(im,926,14,title,23,'#ffbd80')
                label(im,28,676,'Decoded motion   /   quarter speed with holds',17)
                label(im,801,676,'Preview only    •    blade and tether guides',17,'#9facbe')
                if highlight:
                    sheet.paste(im.resize((640,360)),(640*col,360*row))
                    row+=1
                pipe.stdin.write(im.tobytes()*(13 if highlight else 4))
            assert row==4
        pipe.stdin.close()
        assert pipe.wait()==0
    sheet.save(WORK/'Chain-Lunge.png')
    print(dest)

if __name__=='__main__':
    render()
