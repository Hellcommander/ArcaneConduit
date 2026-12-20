"""Build standalone Flux mounts and beast gait revision from Sculpt and installed ArcaneConduit."""
from pathlib import Path
from dataclasses import replace
from zipfile import ZipFile, ZIP_DEFLATED
import json, re, sys, struct, math
import numpy as np
from scipy.spatial.transform import Rotation as R

root = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(root / p) for p in ('SFMAG/tools','SFMAG/tools/blender')]
import anim_textdata as at, anim_offsets_gen as off, kitten_gaits as gait, ba2_pack as ba
from _robo_kitten_walk import rig_frames, rotation, sample
from nif_collision import NifFile, Node, IDENTITY_NODE
from plugin_doc import PluginDocument
from sfplugin import validate_plugin, validate_ck_load_safety

w = root/'Build/FluxConstruct'
out = root/'Build/FluxGaits'
out.mkdir(exist_ok=True)
main = 'FluxSummons - Main.ba2'
esm = 'FluxSummons.esm'
api = off.api()

def nodes(n):
    ids, parents = {}, {}
    for i,(t,b) in enumerate(n.blocks):
        if t != 'NiNode': continue
        ids[n.strings[struct.unpack_from('<i',b)[0]]] = i
        for c in Node.parse(b).children: parents[c] = i
    def world(i):
        mid = Node.parse(n.blocks[i][1]).middle
        m = np.eye(4)
        m[:3,:3] = np.array(struct.unpack_from('<9f',mid,20)).reshape(3,3)*struct.unpack_from('<f',mid,56)[0]
        m[:3,3] = struct.unpack_from('<3f',mid,8)
        return world(parents[i])@m if i in parents else m
    return ids,parents,world

def seat(raw, joint, xyz):
    n = NifFile(raw)
    ids,_,pose = nodes(n)
    assert 'Mount_Seat' not in ids and 'MagicCast' in ids
    parent = ids[joint]
    local = np.linalg.inv(pose(parent)) @ np.r_[xyz,1.]
    mid = bytearray(IDENTITY_NODE)
    struct.pack_into('<3f',mid,8,*local[:3])
    keep = len(n.blocks)
    n.blocks.append(('NiStringExtraData',bytearray(struct.pack('<II',*[n.string('sgoKeep')]*2))))
    node = Node(struct.pack('<i',n.string('Mount_Seat')),[keep],bytes(mid),-1,[])
    host = Node.parse(n.blocks[parent][1])
    host.children.append(len(n.blocks))
    n.blocks[parent] = ('NiNode',host.encode())
    n.blocks.append(('NiNode',node.encode()))
    result = n.encode()
    check,parents,world = nodes(NifFile(result))
    assert parents[check['Mount_Seat']] == parent and set(check)==set(ids)|{'Mount_Seat'}
    assert np.allclose(world(check['Mount_Seat'])[:3,3],xyz,atol=1e-5)
    return result

def fk(frames,tracks,last):
    names,parents,bind,_ = frames
    mats = []
    for i,(name,_,ch) in enumerate(tracks):
        assert name.decode()==names[i]
        delta = np.tile(np.eye(4),(last+1,1,1))
        for f in range(last+1):
            delta[f,:3,:3] = rotation(sample(ch['Rotation'],f,True))
            delta[f,:3,3] = sample(ch['Translation'],f,False)
        local = bind[i] @ delta
        mats.append(mats[parents[i]] @ local if parents[i]>=0 else local)
    return np.array(mats)

def norm(x):
    return np.linalg.norm(x)

def align(a,b):
    a,b = a/norm(a),b/norm(b)
    return R.from_quat(np.r_[np.cross(a,b),1+np.dot(a,b)]).as_matrix()

def change_clip(kind,path,rig,frames):
    title,tracks,n = gait.read_clip(api,rig,path)
    names,parents,bind,rest = frames
    orig = fk(frames,tracks,n)
    moving = path.stem in ('walkforward','walkbackward','jogforward','runforward')
    edits,contacts = {},[]
    def setrot(i,f,m):
        edits.setdefault(i,[]).append((f,R.from_matrix(m).as_quat()))
    if moving:
        # Lock each near-ground interval in world space. Extend across the cycle
        # boundary by the clip's actual root travel, never a guessed stride.
        travel = orig[names.index('Root'),-1,:3,3]-orig[names.index('Root'),0,:3,3]
        for leg in ('FL','FR','BL','BR'):
            a,b,c = [names.index('Leg_'+leg+'_0'+str(i)) for i in (1,2,3)]
            foot = orig[c,:,:3,3]
            z = foot[:n,2]
            low = z.min()
            down = z < low + .055
            contacts.append((c,down & np.roll(down,-1)))
            for f in range(n+1):
                hip,knee,paw = [orig[j,f,:3,3] for j in (a,b,c)]
                height = max(0,paw[2]-low)
                goal = paw.copy()
                if height < .15:
                    def at_frame(j): return foot[j%n]+travel*(j//n)
                    left=right=f
                    while left>f-n//2 and at_frame(left-1)[2]<low+.15: left-=1
                    while right<f+n//2 and at_frame(right+1)[2]<low+.15: right+=1
                    anchor = min(range(left,right+1),key=lambda j:at_frame(j)[2])
                    delta = at_frame(anchor)-paw
                    u = np.clip((height-.055)/.095,0,1)
                    goal += delta*min(1,.36/max(norm(delta),1e-8))*(1-u*u*(3-2*u))
                u = np.clip((height-.055)/.29,0,1)
                swing = u*u*(3-2*u)
                goal[2] += (.095,.035,.14)[kind]*swing
                goal[0] += (1 if leg[1]=='L' else -1)*(-.035,.082,.045)[kind]*swing
                # Two-link IK in the original bend plane, preserving paw pitch.
                l1,l2 = norm(knee-hip),norm(paw-knee)
                axis = (goal-hip)/norm(goal-hip)
                reach = np.clip(norm(goal-hip),abs(l1-l2)+1e-5,l1+l2-1e-5)
                pole = knee-hip-axis*np.dot(knee-hip,axis)
                along = (reach**2+l1**2-l2**2)/(2*reach)
                bend = hip+along*axis+math.sqrt(max(0,l1*l1-along*along))*pole/norm(pole)
                wa = align(knee-hip,bend-hip)@orig[a,f,:3,:3]
                wb = align(paw-knee,hip+reach*axis-bend)@orig[b,f,:3,:3]
                for j,prior,target in [(a,orig[parents[a],f,:3,:3],wa),(b,wa,wb),(c,wb,orig[c,f,:3,:3])]:
                    setrot(j,f,bind[j][:3,:3].T@prior.T@target)
    for joint in ['Head','Neck','Tail_01','Tail_02','Tail_03','Tail_04']:
        i = names.index(joint)
        basis = rest[i][:3,:3]
        for f in range(n+1):
            t = 2*math.pi*f/n
            if joint.startswith('Tail'):
                lag = int(joint[-1])*(.52,.36,.72)[kind]
                amt = (6,2,8)[kind]*(1 if moving else .65)
                angles = [amt*.45*math.sin(2*t-lag),0,amt*math.sin(t-lag)]
            else:
                amp = (2.1,3.8,2.8)[kind]*(1 if joint=='Neck' else -.62)
                angles = [amp*math.sin(2*t),amp*.6*math.sin(t),(1.7 if moving else 6)*math.sin(t)*(1 if joint=='Head' else .5)]
            env = math.sin(t/2)**2 if not moving else 1
            delta = R.from_euler('xyz',np.array(angles)*env,degrees=True).as_matrix()
            old = rotation(sample(tracks[i][2]['Rotation'],f,True))
            setrot(i,f,basis.T@delta@basis@old)
    for i,rows in edits.items():
        for j in range(1,len(rows)):
            if np.dot(rows[j-1][1],rows[j][1])<0: rows[j]=(j,-rows[j][1])
        tracks[i][2]['Rotation'] = rows
    gait.write_clip(api,rig,path,title,tracks,n)
    _,decoded,last = gait.read_clip(api,rig,path)
    now = fk(frames,decoded,last)
    assert n==last and np.isfinite(now).all()
    for joint in ['Root','COM']:
        i=names.index(joint)
        assert np.allclose(now[i],orig[i],atol=.0003)
    def slip(arr):
        samples = [np.linalg.norm(np.diff(arr[i,:,:3,3],axis=0)[mask],axis=1) for i,mask in contacts]
        return round(float(np.mean(np.concatenate(samples)))*1000,2)
    return dict(frames=n+1,contact_mm_before=slip(orig),contact_mm_after=slip(now)) if moving else dict(frames=n+1)

def pack(name,files):
    path=out/name
    with ZipFile(path,'w',ZIP_DEFLATED) as z:
        for k,v in files.items(): z.writestr(k,v)
    with ZipFile(path) as z:
        assert len(z.namelist())==len(files) and all(z.read(k)==v for k,v in files.items())
    print(path,path.stat().st_size,flush=True)

def build():
    with ZipFile(w/'FluxSculpt-MO2.zip') as z: files={k:z.read(k) for k in z.namelist()}
    assert all(tag in files['SFSE/Plugins/MadScience.dll'] for tag in (b'CreatureMount',b'Mount_Seat'))
    source=out/'base.ba2'
    source.write_bytes(files[main])
    bank={k.replace('/','\\').lower():v for k,v in ba.read(source)}
    base={k.replace('/','\\').lower():v for k,v in ba.read(root/'Data/ArcaneConduit - Main.ba2')}
    plugin=out/esm
    plugin.write_bytes(files[esm])
    doc=PluginDocument.load(plugin)
    records=doc.by_edid()
    beast=records['Arc_Race_FluxBeast']
    original=beast.payload
    checked={'motion':{},'seats':{},'routes':{}}
    def mount(folder,parent,xyz,raw=None):
        k=f'meshes\\actors\\{folder}\\characterassets\\skeleton.nif'.lower()
        bank[k]=seat(raw or bank[k],parent,xyz)
        checked['seats'][k]=dict(joint=parent,position=xyz)
    mount('FluxStoneGolem','Spine',[0,-.16,1.64])
    mount('FluxAir','Bell_Root',[0,.05,1.03])
    ground=bank.pop(r'meshes\actors\fluxground\characterassets\skeleton.nif')
    oldfolder=r'Actors\Burrowback\Animations'
    tables='meshes\\animtextdata\\'
    templates={}
    for k,v in base.items():
        if k.startswith(tables+'animationfiledata\\') and oldfolder.lower().encode() in v.lower():
            key=Path(k).stem
            prefix=v.decode().splitlines()[4].rsplit('\\',1)[0]
            graph=off.parse(base[tables+'animationoffsets\\'+key+'.txt'])['graph']
            assert str(at.data_key(prefix,graph))==key
            templates[key]=(prefix,graph)
    assert len(templates)==7
    def fid(x): return struct.pack('<I',x)
    races=[('FluxSilverWolf','FluxWolf01',beast.form_id,2.47),
           ('FluxGrizzlyBear','FluxBear01',0xfe000886,3.16),
           ('FluxEmberDrake','FluxDrake1',0xfe000887,2.77)]
    for kind,(actor,folder,rid,height) in enumerate(races):
        edid='Arc_Race_'+actor if kind else 'Arc_Race_FluxBeast'
        armor=records['Arc_ARMO_'+actor]
        fields={b'EDID':edid.encode()+b'\0',b'WNAM':fid(armor.form_id),b'FULL':armor.sub(b'FULL')}
        payload=b''.join(at.pr._sub(t,fields[t]) if t in fields else original[i:j] for t,i,j in at.pr._subs(original))
        assert len(folder)==len('Burrowback')==len('FluxGround')
        payload=re.sub(b'burrowback|fluxground',folder.encode(),payload,flags=re.I)
        rec=replace(beast,form_id=rid,payload=payload,_raw=None,_raw_payload=None,_subs=None)
        if kind:
            assert all(v.form_id!=rid for v in doc.iter_records())
            assert doc.inject_records([rec])==1
        else:
            group=doc.top(b'RACE')
            group.children[group.children.index(beast)]=rec
        for tag in ['ARMA','ARMO','NPC']:
            item=records['Arc_'+tag+'_'+actor]
            assert item.sub(b'RNAM')==fid(beast.form_id)
            item.set_sub(b'RNAM',fid(rid))
        mount(folder,'Spine_02',[0,.8,height],ground)
        def rename(data): return re.sub(rb'burrowback',folder.encode(),data,flags=re.I)
        oldsub=tables+'generatedsubgraphdata\\arc_race_burrowback.txt'
        bank[tables+'generatedsubgraphdata\\'+edid.lower()+'.txt']=rename(base[oldsub])
        graphkey=tables+'tables\\graphs\\burrowback_root.agx'
        bank[graphkey.replace('burrowback',folder.lower())]=rename(base[graphkey])
        meshes=out/'Meshes'
        rig=meshes/rec.sub(b'NAM5')[:-1].decode()
        rig.parent.mkdir(exist_ok=True,parents=True)
        rig.write_bytes(base[r'meshes\actors\burrowback\characterassets\skeleton.rig'])
        bank[str(rig.relative_to(out)).lower()]=rig.read_bytes()
        frames=rig_frames(api,rig)
        results=checked['motion'][actor]={}
        for key,raw in base.items():
            if not key.startswith('meshes\\'+oldfolder.lower()+'\\') or not key.endswith(('.af','.afx')):continue
            dest=key.replace('burrowback',folder.lower())
            p=out/dest
            p.parent.mkdir(exist_ok=True,parents=True)
            p.write_bytes(raw)
            if p.suffix=='.af' and p.parent.name=='animations' and p.stem in (
                    'walkforward','walkbackward','jogforward','runforward','idle','ready_idle','relaxed_idle'):
                results[p.stem]=change_clip(kind,p,rig,frames)
                print(actor,p.stem,results[p.stem],flush=True)
            bank[dest]=p.read_bytes()
        assert len(results)==7
        for key,(prefix,graph) in templates.items():
            newprefix=rename(prefix.encode()).decode()
            newkey=str(at.data_key(newprefix,graph))
            for t in at.KEYED:
                oldkey=tables+t+'\\'+key+'.txt'
                dst=tables+t+'\\'+newkey+'.txt'
                assert dst not in bank
                raw=base[oldkey]
                if t=='animationoffsets':
                    raw,stats=off.build_from_template(raw,graph,[(prefix,newprefix)],off.LooseResolver(meshes))
                    assert not stats['dropped'],stats
                else:
                    raw=rename(raw).replace(key.encode(),newkey.encode())
                    if t=='dynamicidledata':
                        raw=raw.replace(b'QuadrupedC',folder.encode())
                bank[dst]=raw
    doc.sync_hedr()
    doc.save(plugin)
    assert not validate_plugin(plugin)[1:],validate_plugin(plugin)
    assert validate_ck_load_safety(plugin)[0].startswith('[ck-load-safety OK')
    files[esm]=plugin.read_bytes()
    ba.write(list(bank.items()),out/main)
    assert dict(ba.read(out/main))==bank
    files[main]=(out/main).read_bytes()
    saved=PluginDocument.load(plugin).by_edid()
    race_map={x.form_id:x for x in saved.values() if x.signature==b'RACE'}
    with ZipFile(w/'FluxSculpt-Source.zip') as z:
        src={k:z.read(k) for k in z.namelist()}
    for row in json.loads(src['SummonCoverage.json']):
        if row.get('command'):continue
        actor=row['companion']
        npc=saved['Arc_NPC_'+actor]
        race=race_map[int.from_bytes(npc.sub(b'RNAM'),'little')]
        skeleton='meshes\\'+race.sub(b'ANAM')[:-1].decode().lower()
        assert skeleton in checked['seats']
        assert 'Mount_Seat' in nodes(NifFile(bank[skeleton]))[0]
        checked['routes'][row['spell']]=actor
    assert len(checked['routes'])==40 and len(set(checked['routes'].values()))==31
    for actor,folder,rid,height in races:
        rec=race_map[rid]
        for tag in ('ARMA','ARMO','NPC'):
            assert saved['Arc_'+tag+'_'+actor].sub(b'RNAM')==fid(rid)
        for tag in [b'NAM5',b'NAM6',b'ANAM']:
            assert 'meshes\\'+rec.sub(tag)[:-1].decode().lower() in bank
        assert rec.sub(b'DNAM')==rec.sub(b'SAPT')
        assert rec.sub(b'WNAM')==saved['Arc_NPC_'+actor].sub(b'WNAM')
        for k,v in bank.items():
            if 'animationfiledata\\' in k and folder.lower().encode() in v.lower():
                lines=v.decode().splitlines()
                assert len(lines[4:])==int(lines[3])
                for clip in lines[4:]: assert 'meshes\\'+clip.lower() in bank,clip
        for stats in checked['motion'][actor].values():
            if 'contact_mm_after' in stats: assert stats['contact_mm_after'] < stats['contact_mm_before']
    report=out/'MountGaits.json'
    report.write_text(json.dumps(checked,indent=2))
    pack('FluxMounts-MO2.zip',files)
    src['ArcaneConduit/tools/summon_gaits.py']=Path(__file__).read_bytes()
    src['Build/FluxGaits/MountGaits.json']=report.read_bytes()
    for name in ['FluxSculpt-MO2.zip','FluxRebound-MO2.zip']:
        src['Build/FluxConstruct/'+name]=(w/name).read_bytes()
    src['MOUNTS.md']=b"""Install FluxMounts-MO2 as a replacement for Sculpt in a test profile. Keep ArcaneConduit enabled.
The bundled shared MadScience DLL includes CreatureMount. Preserve local configuration and check DLL conflicts.
Activate a living summon with E. Jump to dismount. Test on a fresh summon and check riding and dismissal before saving.
The 40 Flux companion routes have seats. The fallback wildlife used without FluxSummons.esm is unchanged.
The wolf retains race 87C. Bear and drake use new local races 886 and 887. The animation rigs retain compatible
Burrowback joint layouts. Each has private clips, graph root, skeleton and motion tables. The caster seals remain.
Rebuild in the Starfield project checkout with the matching Data/ArcaneConduit - Main.ba2 installed.
Run python ArcaneConduit/tools/summon_gaits.py after extracting this overlay at project root.
SCULPT.md covers the prior mesh step. MountGaits.json gives rig-space seat positions and mean 3D paw motion
in mm per frame over consecutive samples within 55 mm of each paw's lowest position. This is an offline proxy.
"""
    pack('FluxMounts-Source.zip',src)

if __name__=='__main__':
    if not __debug__: raise RuntimeError('Run with assertions enabled')
    build()

