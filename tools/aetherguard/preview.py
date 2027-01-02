"""Render the decoded player AF tracks and rigged meshes. Requires moderngl and ffmpeg."""
from pathlib import Path
import sys, json, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from rig import WORK,load
from armor import PALETTE,unit
sys.path.insert(0,str(WORK/'preview-lib'))
import moderngl as gl

names,parents,bind,rest=load()
rest=np.array(rest)
clips=json.loads((WORK/'player-clips.json').read_text())
ctx=gl.create_standalone_context()
prog=ctx.program(vertex_shader="""#version 330
uniform mat4 vp;
in vec3 point;
in vec3 col;
out vec3 xyz;
out vec3 color;
void main(){
    xyz=point; color=col;
    gl_Position=vp*vec4(point,1);
}""",fragment_shader="""#version 330
in vec3 xyz;
in vec3 color;
uniform vec3 eye;
out vec4 frag;
void main(){
    vec3 n=normalize(cross(dFdx(xyz),dFdy(xyz)));
    if(dot(n,eye)<0) n=-n;
    vec3 sun=normalize(vec3(-.3,.55,.9));
    vec3 h=normalize(sun+eye);
    float key=max(0,dot(n,sun));
    float rim=pow(1.-abs(dot(n,eye)),3.);
    float glint=pow(max(0,dot(n,h)),25.);
    vec3 shade=color*(.46+.62*key)+vec3(.21,.3,.39)*rim+vec3(.32)*glint;
    if(color.g>.95 && color.r<.5) shade=color;
    frag=vec4(shade,1);
}""")
ctx.enable(gl.DEPTH_TEST)
base=[68,82,102]
dark=[35,45,62]
mesh={}
for piece in ['L_glove','R_glove','L_shoe','R_shoe']:
    src=np.load(WORK/'armor'/('body_m_'+piece+'.npz'))
    index=np.empty(len(src['vertices']),int)
    for n,ids in json.loads(str(src['meta']))['groups'].items():
        index[ids]=names.index(n)
    faces=src['faces'][:,[0,1,2,0,2,3]].reshape(-1)
    mesh[piece]=(src['vertices'],index,faces,np.repeat(np.array(PALETTE)[src['tiles']],6,axis=0))
theta=np.arange(17)*2*np.pi/16
def capsule(a,b,r1,r2,color):
    x=unit(b-a)
    y=unit(np.cross(x,[0,0,1] if abs(x[2])<.9 else [1,0,0]))
    z=np.cross(x,y)
    circle=np.outer(np.cos(theta),y)+np.outer(np.sin(theta),z)
    loops=np.array([a-x*r1*.6+circle*.02*r1,a+circle*r1,b+circle*r2,b+x*r2*.6+circle*.02*r2])
    ids=np.arange(3)[:,None]*17+np.arange(16)
    points=loops.reshape(-1,3)[(ids[:,:,None]+[0,1,17,1,18,17]).ravel()]
    return np.column_stack((points,np.broadcast_to(color,points.shape)))
def draw(m,parts,receiver=False,extras=()):
    geo=list(extras)
    tint=[173,111,72] if receiver else base
    trim=[87,55,45] if receiver else dark
    def pt(k):
        return m[names.index(k),:3,3]
    def limb(a,b,u,v,c=tint):
        geo.append(capsule(a,b,u,v,c))
    def offset(k,x,y,z):
        i=names.index(k)
        return pt(k)+m[i,:3,:3]@rest[i,:3,:3].T@np.array([x,y,z])
    if not parts:
        limb(offset('C_Hips',0,0,-.08),offset('C_Chest',0,0,.13),.141,.188,trim)
        limb(offset('C_Chest',0,0,.03),pt('C_Neck'),.166,.133)
        limb(pt('C_Neck'),pt('C_Head'),.062,.063,trim)
        def head(x,y,z): return offset('C_Head',x,y,z)
        limb(head(0,0,.025),head(0,0,.132),.087,.103)
        limb(head(0,.075,.09),head(0,.078,.112),.058,.058,trim)
        limb(head(-.048,.129,.105),head(.048,.129,.105),.006,.006,[255,185,102] if receiver else PALETTE[3])
        for s in ['L_','R_']:
            for a,b,u,v in [('Biceps','Forearm',.068,.046),('Forearm','Wrist',.044,.027),
                            ('Thigh','Calf',.091,.059),('Calf','Foot',.065,.041)]:
                limb(pt(s+a),pt(s+b),u,v)
            limb(pt(s+'Wrist'),pt(s+'Middle'),.032,.035,dark)
            for f in ['Index','Middle','Ring','Pinky','Thumb']:
                k=s+f
                limb(pt(k),pt(k+'1'),.011,.009,dark)
                limb(pt(k+'1'),pt(k+'2')+m[names.index(k+'2'),:3,0]*.018,.01,.008,dark)
            limb(offset(s+'Foot',0,0,-.035),offset(s+'Toe',0,.053,.024),.059,.043,trim)
    trans=m@np.linalg.inv(rest)
    for key,(vs,idx,faces,c) in mesh.items():
        if receiver:
            break
        if parts and key not in parts:
            continue
        verts=np.einsum('ijk,ik->ij',trans[idx,:3,:3],vs)+trans[idx,:3,3]
        geo.append(np.column_stack((verts[faces],c)))
    data=np.concatenate(geo).astype('f')
    data[:,3:]/=255
    buf=ctx.buffer(data)
    vao=ctx.vertex_array(prog,[(buf,'3f 3f','point','col')])
    vao.render()
    vao.release()
    buf.release()
def image(m,eye,focus,up,width,height,span,parts=None,partner=None,extras=()):
    eye=unit(np.array(eye))
    right=unit(np.cross(up,eye))
    top=np.cross(eye,right)
    mat=np.eye(4)
    mat[:3,:3]=np.array([right*2/span*height/width,top*2/span,-eye*.32])
    mat[:3,3]=-mat[:3,:3]@focus
    prog['vp'].write(mat.T.astype('f').tobytes())
    prog['eye'].value=tuple(eye)
    fbo=ctx.simple_framebuffer((width*2,height*2))
    fbo.use()
    fbo.clear(.062,.09,.134)
    draw(m,parts,extras=extras)
    if partner is not None:
        draw(partner,None,True)
    img=Image.frombytes('RGB',fbo.size,fbo.read()).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    fbo.release()
    return img.resize((width,height),Image.Resampling.LANCZOS)
def label(im,x,y,msg,size,color='#e1edf6'):
    ImageDraw.Draw(im).text((x,y),msg,font=ImageFont.truetype('C:/Windows/Fonts/segoeuib.ttf',size),fill=color)
def details():
    out=Image.new('RGB',(1440,960))
    for j,key in enumerate(mesh):
        hand='glove' in key
        R=rest[names.index(key[:2]+('Forearm' if hand else 'Foot')),:3,:3]
        centre=mesh[key][0].mean(0)
        eye=R@np.array([.4,-.65,1]) if hand else np.array([.85,1,.64])
        up=R[:,1] if hand else [0.,0.,1.]
        im=image(rest,eye,centre,up,720,480,.345 if hand else .39,[key])
        label(im,30,20,['01    LEFT    /    DEFLECTION','02    RIGHT    /    LAUNCHER','03    LEFT    /    OVERLAY','04    RIGHT    /    OVERLAY'][j],17,'#69dfed')
        out.paste(im,(j%2*720,j//2*480))
    out.save(WORK/'Details.png')
def title(tag):
    cue=tag.split('_',2)[2]
    if not cue.startswith('ag_'):
        return cue.replace('_',' ').title()
    _,style,move=cue.split('_',2)
    styles={'tai':'Tai Chi','jow':'Jow Ga','hap':'Hapkido','mma':'MMA','tkd':'Taekwondo',
            'turn':'Turning Gate','gate':'Iron Gate','wing':'Wing Chun',
            'thai':'Muay Thai','karate':'Kyokushin'}
    return styles.get(style,style.title())+'   /   '+move.replace('_',' ').title()

def contact_sheet():
    groups=[
        ('tai',['cloud_hands','single_whip','golden_rooster']),
        ('hap',['rolling_block','downward_blade','side_thrust']),
        ('jow',['level_elbow','level_chop','ping_choi']),
        ('mma',['outer_thigh','head_round','rib_hook']),
        ('turn',['turning_draw','knee_wheel','large_reap']),
    ]
    sheet=Image.new('RGB',(1320,5*376),'#101722')
    for row,(style,actions) in enumerate(groups):
        for col,action in enumerate(actions):
            tag=f'Aetherguard_R_ag_{style}_{action}'
            frame=np.load(WORK/'motion'/(tag+'.npy'))[clips[tag]['contact']]
            x,y=440*col,376*row
            view=[1,-.42,.16] if action in ('single_whip','side_thrust','knee_wheel','ping_choi','golden_rooster','head_round') else [.78,1,.18]
            sheet.paste(image(frame,view,[0,.1,.86],[0,0,1],440,333,2.03),(x,y+36))
            label(sheet,x+18,y+12,title(tag),18,'#6bf5fd')
    sheet.save(WORK/'Manual-Techniques.png')

def shot(tag,m):
    out=Image.new('RGB',(1280,720),'#101722')
    for i,view in enumerate([[.72,1,.2],[1,-.36,.16]]):
        out.paste(image(m,view,[0,.12,.85],[0,0,1],640,650,2.05),(640*i,52))
    label(out,30,17,'AETHERGUARD    /    MOTION STUDY',20,'#6bf5fd')
    label(out,488,12,title(tag),24)
    return out
def movie(new_only=False,tkd=False):
    ff=Path('D:/tools/ShareX/ffmpeg.exe')
    dest=WORK/('Manual-Techniques.mp4' if new_only else 'Martial-Arts.mp4')
    if tkd:
        dest=WORK/'Taekwondo.mp4'
    args=[str(ff),'-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgb24','-s','1280x720','-r','15','-i','-',
          '-an','-c:v','libx264','-crf','17','-pix_fmt','yuv420p','-movflags','+faststart',str(dest)]
    tags=review_tags(new_only)
    if tkd:
        tags=[t for t in tags if '_ag_tkd_' in t]
    with subprocess.Popen(args,stdin=subprocess.PIPE) as pipe:
        for tag in tags:
            frames=np.load(WORK/'motion'/(tag+'.npy'))
            for i,m in enumerate(frames):
                if clips[tag]['kind']=='guard' and i>0:
                    continue
                im=shot(tag,m)
                if i==clips[tag]['contact']:
                    label(im,1040,20,'GUARD' if clips[tag]['kind']=='guard' else 'EXTENSION',16,'#6bf5fd')
                    pipe.stdin.write(im.tobytes()*(15 if clips[tag]['kind']=='guard' else 4))
                pipe.stdin.write(im.tobytes())
        pipe.stdin.close()
        assert pipe.wait()==0
    add_chapters(ff,dest,tags)
    print(dest)

def review_tags(new_only):
    include=('ag_hap_', 'ag_jow_', 'ag_mma_', 'ag_turn_',
             'ag_tai_cloud_hands','ag_tai_single_whip','ag_tai_golden_rooster')
    return sorted((k for k in clips if '_R_' in k and
                  (not new_only or k.split('_',2)[2].startswith(include))),
                  key=lambda k:'ag_tai' not in k)

def add_chapters(ff,dest,tags):
    # Stream copy the review movie so each move is directly seekable by name.
    chapters=[';FFMETADATA1']
    start=0
    for tag in tags:
        end=start+(16 if clips[tag]['kind']=='guard' else clips[tag]['last']+5)
        chapters.extend(['[CHAPTER]','TIMEBASE=1/15',f'START={start}',f'END={end}','title='+title(tag)])
        start=end
    temp=dest.with_suffix('.chapters.mp4')
    subprocess.run([str(ff),'-loglevel','error','-y','-i',str(dest),'-f','ffmetadata','-i','-',
                    '-map','0:v','-map_chapters','1','-c','copy','-movflags','+faststart',str(temp)],
                   input=('\n'.join(chapters)+'\n').encode(),check=True)
    temp.replace(dest)
if __name__=='__main__':
    contact_sheet()
    details()
    sheet=Image.new('RGB',(1280,1080))
    for i,name in enumerate(['ag_tai_ward_off','ag_tai_push','ag_tai_heel_kick','ag_tai_low_lotus','ag_thai_high_round','ag_karate_oi_jodan']):
        tag='Aetherguard_R_'+name
        m=np.load(WORK/'motion'/(tag+'.npy'))[clips[tag]['contact']]
        sheet.paste(shot(tag,m).resize((640,360)),(640*(i%2),360*(i//2)))
    sheet.save(WORK/'Contact.png')
    if '--movie' in sys.argv:
        movie()
    if '--new' in sys.argv:
        movie(new_only=True)
    if '--taekwondo' in sys.argv:
        movie(tkd=True)
