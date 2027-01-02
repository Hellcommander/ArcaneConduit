"""Check the staged living ship node, model, script and plugin contracts."""
import struct
import re
import json
from pathlib import Path
import numpy as np
from scipy.spatial.transform import Rotation
from growth import ART, STAGE, SKELETON, NAMES, SKINS, nc, node_world, tissue, bodies, surface, fit, first_hits
from sfplugin import iter_records, validate_plugin

def check_nodes(path):
    n=nc.NifFile(path.read_bytes())
    world=node_world(n)
    root=nc.Node.parse(n.blocks[0][1])
    blocks=[n.blocks[i][1] for i in root.extra if n.blocks[i][0]=='BSConnectPoint::Parents']
    assert len(blocks)==1,path
    data=blocks[0]
    cursor=8
    names=set()
    for _ in range(struct.unpack_from('<I',data,4)[0]):
        labels=[]
        for _ in range(2):
            size=struct.unpack_from('<I',data,cursor)[0]
            cursor+=4
            labels.append(bytes(data[cursor:cursor+size]).decode('latin1'))
            cursor+=size
        parent,point=labels
        values=struct.unpack_from('<8f',data,cursor)
        cursor+=32
        if not point.startswith('P-Growth_'):
            continue
        name=point[2:]
        assert name not in names
        names.add(name)
        _,pos,rot=world[name]
        _,offset,basis=world[parent] if parent else (0,np.zeros(3),np.eye(3))
        assert np.allclose(offset+basis@values[4:7],pos,atol=1e-4)
        assert np.allclose(basis@Rotation.from_quat([*values[1:4],values[0]]).as_matrix(),rot,atol=1e-4)
        assert values[7]==1
        assert path.name.lower()!='skeleton.nif' or parent.startswith(('Core_','Spine_'))
    assert cursor==len(data) and names=={'Growth_'+k for k in NAMES}
    return len(names)

def check_seams():
    """Offline geometry model using the script constants and staged vein bounds."""
    script = Path(__file__).resolve().parents[2]/'Papyrus/Source/arc_shipgrowth.psc'
    constants = dict(re.findall(r'^float (\w+) = ([0-9.]+) Const', script.read_text(), re.M))
    pitch, rail, length, overlap, tol = (float(constants[k]) for k in
        ('BayPitch','RailOffset','RunLength','JoinOverlap','FitTolerance'))
    n = nc.NifFile((ART/'LivingShips/Growth_ceiling_vein.nif').read_bytes())
    vertices = nc.nif_triangles(n,render=True)[0].reshape(-1,3)
    limits = []
    for i in nc.Node.parse(n.blocks[0][1]).children:
        body = n.blocks[i][1]
        y = struct.unpack_from('<f',body,24)[0]
        scale = struct.unpack_from('<f',body,68)[0]
        limits.append(y + scale*np.array([vertices[:,1].min(),vertices[:,1].max()]))
    reach = min(-min(x[0] for x in limits),max(x[1] for x in limits))
    assert reach >= pitch/2 and rail-abs(vertices[:,0]).max()*1.15 > 1.0
    for finish in (pitch/2,pitch-rail):
        scale = (finish-rail+2*overlap)/length
        extra = scale*reach - (finish-rail)/2
        assert extra + reach-pitch/2 >= tol and extra > 0

    def axis(heading):
        a = np.deg2rad(heading)
        return np.array([np.cos(a),-np.sin(a),0.])

    def join_count(layout):
        origin, heading = layout[0]
        def address(pos):
            delta = pos-origin
            return (round(delta@axis(heading)/pitch) + 128*round(delta@axis(heading-90)/pitch)
                    + 16384*round(delta[2]))
        slots = {}
        for i,(pos,_) in enumerate(layout):
            slots.setdefault(address(pos),i)
        pairs = 0
        for i in slots.values():
            pos, yaw = layout[i]
            for side in (-1,1):
                target = pos + side*pitch*axis(yaw)
                j = slots.get(address(target))
                if j is None or j==i or np.max(abs(layout[j][0]-target)) > tol:
                    continue
                alignment = abs(axis(yaw)@axis(layout[j][1]))
                if alignment<=.01 or (alignment>.9999 and i<j):
                    pairs += 1
        return pairs

    for angle in range(360):
        p = np.array([71.5,-47.3,4.0])
        q = p + pitch*axis(angle)
        front = pitch*axis(angle-90)
        first = (p,angle)
        for turn in (0,90,180,270):
            second = (q,angle+turn)
            assert join_count([first,second]) == join_count([second,first]) == 1
        assert join_count([first,(p+front,angle)]) == 0
        assert join_count([first,(q+[0,0,3.5],angle)]) == 0
        assert join_count([first,(q,angle+45)]) == 0
        assert join_count([first,(q+front*.1,angle)]) == 0
        assert join_count([first,(q,angle),first,(q+front,angle),(p+front,angle)]) == 2
    print('Vein bounds and seam model passed at 360 headings')
    check_ladders(script.read_text(), constants, reach, vertices)

def check_ladders(source, constants, reach, vertices):
    """Check the ship records and the dimensions used by the deck model."""
    from index import load_index, read_record
    pitch, rail, length, overlap, tol, drift, drop = (float(constants[k]) for k in
        ('DeckPitch','RailOffset','RunLength','JoinOverlap','FitTolerance',
         'LadderTolerance','FloorDrop'))
    master = nc.sfpaths.DATA/'Starfield.esm'
    ids = [int(x,16) for x in re.findall(r'bases\[\d+\] = (0x[0-9A-F]+)',source)]
    expected = {0x2D4:'Health',0x2D5:'Oxygen',0x55B0:'OrgUncommonMembrane'}
    expected.update({0x55A6:'OrgExoticPolymer',0x55AB:'OrgUncommonAntimicrobial',
                     0x55B1:'OrgRareAdhesive',0x55CC:'OrgCommonSealant',
                     0x55B2:'OrgExoticBiosuppressant',0x777FD:'OrgCommonNutrient'})
    wanted = set(ids) | set(expected)
    entries = {e.form_id:e for e in load_index(master) if e.form_id in wanted}
    for fid,edid in expected.items():
        assert entries[fid].edid == edid
    assert [entries[i].edid for i in ids] == ['ShipLadder','ShipLadder1',
        'ShipLadder2x','ShipLadder3x','ShipLadder4x','ShipLadder5x']
    bounds = np.array([struct.unpack('<6f',read_record(master,entries[i]).sub(b'OBND'))
                       for i in ids])
    assert np.allclose(np.diff(bounds[3:,5]), pitch, atol=.01)
    radius = np.linalg.norm(np.abs(bounds[:,[0,1,3,4]]).reshape(-1,2),axis=1).max()
    thick = np.linalg.norm(vertices[:,[0,2]],axis=1).max()*1.15
    for rise in (pitch-tol,pitch,pitch+tol):
        scale = (rise+2*overlap)/length
        assert reach*scale > rise/2
        clearance = np.sqrt(2)*(rail-drift) - radius - thick*scale
        assert clearance > .25, clearance

    def joins(rooms,ladders,budget=120):
        linked=set()
        for x,y,z,levels in ladders:
            slots={}
            for i,(u,v,w,a) in enumerate(rooms):
                level=round((w-z-drop)/pitch)
                if 0<=level<levels and max(abs(u-x),abs(v-y),abs(w-z-drop-level*pitch))<=drift:
                    slots[level]=i
            for k in range(1,levels):
                if k not in slots or k-1 not in slots or budget<2:
                    continue
                i,j=slots[k-1],slots[k]
                u,v,w,a=rooms[i]
                r,s,t,b=rooms[j]
                align=abs(np.cos(np.deg2rad(a-b)))
                if i not in linked and (align>.9999 or align<.01) and max(
                        abs(u-r),abs(v-s),abs(t-w-pitch))<=tol:
                    linked.add(i)
                    budget-=2
        return linked

    shaft=(0,0,-drop,5)
    for angle in range(360):
        bays=[(0,0,k*pitch,angle+k*90) for k in range(5)]
        assert joins(bays,[])==set()
        assert joins(bays,[shaft,shaft])=={0,1,2,3}
        assert joins(bays,[shaft],3)=={0}
        assert joins(bays,[(0,0,-drop,2)])=={0}
        assert joins(bays[:2]+bays[3:],[shaft])=={0,2}
        assert not joins(bays,[(.5,0,-drop,5)])
        assert not joins([bays[0],(0,0,pitch,angle+45)],[shaft])
    print(f'Six ladder records verified. Modelled minimum shaft clearance {clearance:.2f} m')

def check_organs(records):
    script = Path(__file__).resolve().parents[2]/'Papyrus/Source/arc_shipgrowth.psc'
    c = dict(re.findall(r'^float (\w+) = ([0-9.]+) Const',script.read_text(),re.M))
    from build_livingships_plugin import SIGNATURES
    checks=[(0x80E,'RegenHeart',c['HeartScale']),(0x80F,'FluxLung',c['LungScale']),
            (0x810,'BroodNest',c['NestScale'])]
    sizes=[.17,.20,.24,.28,.28,.36,.28,.20,.17]
    assert len(SIGNATURES)==len(sizes)
    for j,(family,title,stem,effect) in enumerate(SIGNATURES):
        menu=records[0x81C+j]
        buttons=[s.data.rstrip(b'\0').decode() for s in menu.subs if s.tag==b'ITXT']
        assert len(buttons)==9 and buttons[7:]==['Use ship default',title]
        assert effect.encode() in menu.sub(b'DESC')
        assert stem.encode() in records[0x813+j].sub(b'MODL')
        checks.append((0x813+j,family,sizes[j]))
    for i,name,scale in checks:
        record = records[i]
        assert record.editor_id=='Arc_Growth_'+name and record.sub(b'FULL')
        model = STAGE/'Meshes'/record.sub(b'MODL').rstrip(b'\0').decode()
        nif = nc.NifFile(model.read_bytes())
        assert any(k=='bhkPhysicsSystem' for k,_ in nif.blocks)
        materials=[s for s in nif.strings if s.lower().endswith('.mat')]
        assert materials and all((STAGE/m).is_file() for m in materials)
        render,proxy = [nc.nif_triangles(nif,render=visible)[0].reshape(-1,3)
                        for visible in (True,False)]
        assert np.allclose(struct.unpack('<6f',record.sub(b'OBND')),
                           np.r_[render.min(0),render.max(0)])
        extent = np.vstack((render,proxy))*float(scale)
        clearance = float(c['OrganMount'])+float(c['FloorDrop'])-extent[:,2].max()
        lateral = float(c['RailOffset'])-abs(extent[:,0]).max()
        assert clearance>=2.05 and lateral>=1.20,(name,clearance,lateral)
        print(f'{name}: {clearance:.2f} m headroom, {lateral:.2f} m from centreline')

def check_venom_spitter():
    from material_links import material_id

    project = Path(__file__).resolve().parents[2]
    catalogue = json.loads((project/'MadScience/LivingModules.json').read_text(encoding='utf-8'))
    venom = next(m for m in catalogue['modules'] if m['id']==23)
    assert venom['mesh']=='venom_spitter'
    muzzle = np.array(venom['muzzle'])
    esm = STAGE/'ArcaneConduit_LivingShips.esm'
    records = {r.form_id & 0xfff:r for r in iter_records(esm)
               if 0x890 <= (r.form_id & 0xfff) <= 0x893}
    refs = set()
    for i, (name, material) in enumerate([
        ('Growth_venom_spitter', r'Materials\ArcaneConduit\Interiors\int_scSpaceShark_gill_pad.mat'),
        *((f'Design_{shade}_venom_spitter', rf'Materials\ArcaneConduit\weap_conduit_tint_{shade}.mat')
          for shade in ('cryonics', 'pyrolysis', 'vitalics')),
    ], 0x890):
        record = records[i]
        model = rf'ArcaneConduit\LivingShips\{name}.nif'
        assert record.signature==b'STAT' and record.sub(b'MODL').rstrip(b'\0').decode()==model
        raw = (STAGE/'Meshes'/model).read_bytes()
        hashes = set(re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}', raw))
        assert len(hashes)==1
        refs.update(hashes)
        assert (STAGE/'geometries'/(next(iter(hashes)).decode()+'.mesh')).is_file()
        nif = nc.NifFile(raw)
        assert not any(kind.startswith('bhk') for kind, _ in nif.blocks)
        assert any(kind=='BSLightingShaderProperty' and nif.strings[struct.unpack_from('<I', block)[0]]==material
                   for kind, block in nif.blocks)
        ids = dict(struct.unpack('<II', block) for kind, block in nif.blocks if kind=='NiIntegerExtraData')
        assert ids[nif.strings.index('MaterialID')]==material_id(material)
    assert len(refs)==1, 'All four palettes should share the exported geometry'

    model = ART/'LivingShips/Growth_venom_spitter.nif'
    rendered, _ = nc.nif_triangles(nc.NifFile(model.read_bytes()), render=True)
    view = project/'UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/grafts.js'
    mesh = json.loads(view.read_text(encoding='utf-8').split('=', 1)[1].strip().removesuffix(';'))[venom['mesh']]
    preview = np.array(mesh['vertices'])[mesh['faces']]
    for triangles in (rendered, preview):
        assert abs(triangles[:,:,1].max()-muzzle[1]) < .01
        # The center and nearby points reach the recessed throat, with no cap at the lip.
        rays = muzzle + np.array([[0,0,0],[.05,0,0],[-.05,0,0],[0,0,.05],[0,0,-.05]])
        hits = first_hits(triangles, rays, np.tile([0.,-1.,0.], (len(rays),1)))
        assert np.all((hits > .10) & (hits < .50)), hits
    print('Venom spitter: four STATs, shared geometry, material IDs and clear opening in game mesh and preview')


def check():
    check_venom_spitter()
    check_seams()
    rigs=bodies()
    for path in rigs:
        raw=path.read_bytes()
        assert fit(raw,surface(path),True)==raw,path
    files=sorted(ART.glob('hull_*.nif'))+rigs
    print('Creature skeletons verified:',len(rigs))
    assert len(files)>=48
    print('Growth nodes matched to connect points:',sum(map(check_nodes,files)))
    esm=STAGE/'ArcaneConduit_LivingShips.esm'
    errors=validate_plugin(esm)
    assert all(e.startswith('[walked ') for e in errors),errors
    records={r.form_id&4095:r for r in iter_records(esm) if r.editor_id}
    for i,stem in enumerate(SKINS,0x809):
        record=records[i]
        assert record.editor_id=='Arc_Growth_'+stem
        mesh=STAGE/'Meshes'/record.sub(b'MODL').rstrip(b'\0').decode()
        assert mesh.read_bytes()==tissue(stem)
        assert (STAGE/'Materials/ArcaneConduit/Interiors'/f'int_scSpaceShark_{stem}.mat').exists()
    assert records[0x80C].editor_id=='Arc_GrowthOwner'
    assert b'arc_shipgrowth' in records[0x80D].sub(b'VMAD')
    check_organs(records)
    common = ['Cancel','Original fittings','Living veins','Veins and ribs']
    for local, extra in [(0x811,['Heart -','Lung -','Nest -','Use ship default']),
                         (0x812,['Reset all to original','Reset all to veins','Reset all to veins and ribs'])]:
        menu = records[local]
        assert menu.sub(b'DNAM') == struct.pack('<I',1)
        labels = [s.data.rstrip(b'\0').decode() for s in menu.subs if s.tag==b'ITXT']
        assert labels[:4] == common and len(labels)==4+len(extra)
        assert all(label.startswith(prefix) for label,prefix in zip(labels[4:],extra))
        assert len(set(labels))==len(labels)
    print('Room and ship menu button order verified')
    for name,link in [('arc_conduitcontroller','arc_shellguard'),('arc_shellguard','arc_shipgrowth'),
                      ('arc_shipgrowth','JoinSide'),('arc_shipgrowth','RenderLayout'),
                      ('arc_shipgrowth','JoinDecks'),('arc_shipgrowth','TraceLadder'),
                      ('arc_shipgrowth','UseOrgan'),('arc_shipgrowth','OnActivate'),
                      ('arc_shipgrowth','ChoosingGrowth'),('arc_shipgrowth','Show'),
                      ('arc_shipgrowth','SignatureIndex'),('arc_shipgrowth','UseSignature'),
                      ('arc_livingshell','arc_shipgrowth'),('arc_shipgrowth','OnPlayerModifiedShip')]:
        assert link.lower().encode() in (STAGE/'Scripts'/(name+'.pex')).read_bytes().lower(),name
    ships={r.form_id&4095 for r in iter_records(STAGE/'MadScience_Biometal.esm')
           if (r.editor_id or '').startswith('Arc_GBFM_Biometal') and 0x140<=r.form_id&4095<=0x15d}
    assert ships==set(range(0x140,0x15e))
    names={r.form_id&4095:r.editor_id for r in iter_records(STAGE/'MadScience_Biometal.esm')
           if r.form_id&4095 in ships}
    families=['BiometalDragon','SpaceWhale','LeviathanBase','Ceratotitan']+['Horn']*2+['SpaceManta']*4+['Fauna']*14
    for fid,family in enumerate(families,0x146):
        assert names[fid].startswith('Arc_GBFM_BiometalShip_'+family),names[fid]
    print('Verified',len(ships),'presets, 3 render-only grafts, script links and plugin',errors)
if __name__=='__main__':
    check()
