"""Review the decoded high/low Wing Chun counters and two target reactions."""
from preview import (WORK, clips, image, np, Image, label, subprocess, Path, title)

def samples():
    for cue,partner in [('ag_wing_bong_return',None),('ag_wing_pak_return',None),
                        ('ag_turn_small_reap','stumble'),('ag_turn_large_reap','breakfall')]:
        tag='Aetherguard_R_'+cue
        track=np.load(WORK/'motion'/(tag+'.npy'))
        contact=clips[tag]['contact']
        other=None
        if partner:
            other=np.load(WORK/'motion'/('Aetherguard_NPC_R_ag_turn_'+partner+'.npy'))
            # The typical tested spacing, facing each other, separate fixed roots.
            transform=np.diag([-1.,-1.,1.,1.])
            transform[1,3]=.65
            other=transform@other
        count=contact+len(other) if partner else len(track)
        for i in range(count):
            m=track[min(i,len(track)-1)]
            out=Image.new('RGB',(1120,640),'#101722')
            if partner:
                npc=other[max(0,i-contact)]
                pic=image(m,[1,.21,.2],[0,.66,.82],[0,0,1],1120,564,2.07,partner=npc)
                out.paste(pic,(0,55))
            else:
                for j,eye in enumerate([[.41,1,.17],[1,-.28,.18]]):
                    out.paste(image(m,eye,[0,.13,1.21],[0,0,1],560,564,1.24),(560*j,55))
            label(out,28,19,title(tag),24,'#6bf5fd')
            label(out,870,21,'CONTACT' if i==contact else 'FRAME   %02d'%i,17,'#ffb575')
            yield out,(i==contact),cue,i,contact

if __name__=='__main__':
    dest=WORK/'Counters-and-Reaps.mp4'
    sheet=Image.new('RGB',(1120,1280),'#101722')
    with subprocess.Popen(['D:/tools/ShareX/ffmpeg.exe','-loglevel','error','-y','-f','rawvideo',
            '-pix_fmt','rgb24','-s','1120x640','-r','15','-i','-','-an','-c:v','libx264',
            '-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',str(dest)],stdin=subprocess.PIPE) as proc:
        j=0
        for im,hit,cue,i,contact in samples():
            if hit or (cue.startswith('ag_wing') and i==round(contact*.34)) or (
                    cue=='ag_turn_large_reap' and i==contact+20) or (cue=='ag_turn_small_reap' and i==contact+10):
                sheet.paste(im.resize((560,320)),(560*(j%2),320*(j//2)))
                j+=1
            proc.stdin.write(im.tobytes()*(6 if hit else 1))
        proc.stdin.close()
        assert proc.wait()==0 and j==8
    sheet.save(WORK/'Counters-and-Reaps.png')
    print(dest)
