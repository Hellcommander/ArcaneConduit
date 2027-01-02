"""Trace the packed event -> switch -> generator -> rig-specific clip paths."""
from xml.etree import ElementTree as ET
from rig import GAME, SOURCE, melee
import graphs as g

def reachable(nodes):
    visited=set()
    stack=[1]
    while stack:
        i=stack.pop()
        assert 1<=i<=len(nodes)
        if i not in visited:
            visited.add(i)
            stack.extend(int(p.text) for p in nodes[i-1].findall('input/link/node'))
    assert len({n.findtext('guid') for n in nodes})==len(nodes)
    return visited

def verify_catalog(actions):
    rows=[line.split('|') for path in (SOURCE/'Combat/Movesets').glob('*.aeg')
          for line in path.read_text().splitlines()]
    for path in (SOURCE/'Combat/Movesets').glob('*.techniques'):
        for line in path.read_text(encoding='utf-8-sig').splitlines():
            fields=[field.strip() for field in line.split('|')]
            if fields[0]=='require':
                rows.append(fields[5:])
    cues={r[1]:r[3] for r in rows if r[0]=='move'}
    kinds={r[1]:r[2] for r in rows if r[0]=='move'}
    for r in rows:
        if r[0]=='style':
            targets=[(i in (2,3),move) for i,move in enumerate(r[2:])]
        elif r[0]=='route':
            targets=[(r[4].endswith('_kick'),r[5])]
        elif r[0]=='melee_link':
            targets=[(r[3].endswith('_kick'),r[4])]
        else:
            continue
        for foot,move in targets:
            for side in ('L_','R_'):
                tag='Aetherguard_'+('Boot_' if foot else '')+side+cues[move]
                event=tag+('_FromMelee' if r[0]=='melee_link' else '')
                group=g.LINKS if r[0]=='melee_link' else g.BOOTS if foot else g.MELEE
                assert actions[group].get(event)==event,(r[1],event)
                assert actions[group][tag+'_End']=='None'
                if kinds[move]=='lunge' or (r[0]=='route' and r[8]=='arrival' and kinds[move]=='strike'):
                    chain='Aetherguard_Chain_'+side+cues[move]
                    assert actions[g.CHAIN][chain]==chain
                    for stop in (chain+'_End','Aetherguard_ToMelee','Aetherguard_GuardCancel','Aetherguard_Interrupt'):
                        assert actions[g.CHAIN][stop]=='None'
                if not foot and kinds[move] in ('strike','guard'):
                    arm='Aetherguard_Free_'+side+cues[move]
                    assert actions[g.FREE][arm]==arm
                    for stop in (arm+'_End','Aetherguard_GuardCancel','Aetherguard_Interrupt'):
                        assert actions[g.FREE][stop]=='None'
                if r[0]=='melee_link':
                    for layer,grip in g.link_groups.items():
                        if grip=='Long' and not foot:
                            assert event+grip not in actions[layer]
                            continue
                        assert actions[layer][event+grip]==event+grip
                        for stop in (tag+'_End','Aetherguard_ToMelee','Aetherguard_GuardCancel','Aetherguard_Interrupt'):
                            assert actions[layer][stop]=='None'
                elif foot:
                    assert actions[g.MELEE]['Aetherguard_'+side+cues[move]]=='Aetherguard_'+side+cues[move]

def verify(archive,vanilla=None):
    if vanilla is None:
        vanilla=g.dw.Archive(GAME/'Data/Starfield - Animations.ba2')
    registered=[r.findtext('name0') for r in ET.fromstring(archive.read(melee.g.TABLE)).iter('entry')]
    assert all(registered.count(e)==1 for e in g.events())
    actions={}
    for group,tags in g.groups.items():
        root=ET.fromstring(archive.read(melee.GRAPHS+group.lower()+'.agx'))
        assert root.findtext('Name').endswith('\\'+group+'.agx') and root.findtext('Link_Style')=='0'
        assert not root.findall('property_sheet[2]/row')
        nodes=root.findall('node')
        assert len(reachable(nodes))==len(nodes)==len(tags)+2
        switch=nodes[0]
        assert switch.findtext('node_type')=='NT_SWITCH_NODE'
        pins=switch.findall('input')
        rows=switch.findall('property_sheet[2]/row')
        assert len(pins)==len(rows)==len(tags)+1
        actions[group]={}
        for i,(pin,row) in enumerate(zip(pins,rows)):
            fields=[v.text for v in row.findall('prop/value')]
            assert fields[0]==pin.findtext('name') and fields[3]==pin.findtext('idx')==str(i)
            node=nodes[int(pin.findtext('link/node'))-1]
            assert node.findtext('node_type')=='NT_ANIMATION_NODE'
            tag=node.findtext('property_sheet/row/prop[2]/value')
            assert tag==('None' if i==0 else tags[i-1])
            names=fields[5].split(',')
            assert names==(list(g.exits(group)) if i==0 else [tag])
            for event in names:
                assert event in registered and event not in actions[group]
                actions[group][event]=tag
    verify_catalog(actions)
    for graph,groups in g.roots.items():
        assert (g.LINKS in groups)==(g.MELEE in groups)==graph.endswith('_melee.agx')
        assert all((layer in groups)==graph.endswith('_melee.agx') for layer in g.link_groups)
        assert (g.FREE in groups)==graph.endswith('_melee.agx')
        assert (g.CHAIN in groups)==graph.endswith('_melee.agx')
        assert g.BOOTS in groups and (g.REACTION in groups)==graph.startswith('npc')
        # Each start must affect just one layer. Reaction release must not
        # clear an attack, even if its actor is running both at once.
        for event,tag in g.bindings(graph):
            assert [actions[k][event] for k in groups if event in actions[k]]==[tag]
            if tag in g.groups[g.REACTION]:
                assert all(tag+'_End' not in actions[k] for k in groups if k!=g.REACTION)
        nodes=ET.fromstring(archive.read(melee.GRAPHS+graph)).findall('node')
        live=reachable(nodes)
        i=len(nodes)
        for group in reversed(groups):
            ref,layer=nodes[i-2:i]
            assert {i-1,i}<=live and layer.findtext('node_type')=='NT_BLEND_NODE'
            assert ref.findtext('node_type')=='NT_GRAPH_REF'
            assert ref.findtext('property_sheet/row/prop[2]/value')==group
            base,overlay=layer.findall('input/link/node')
            assert int(overlay.text)==i-1
            i=int(base.text)
        assert nodes[i-1].findtext('node_type')=='NT_COPY_BONE_WEIGHTS'
    native=ET.fromstring(vanilla.read(melee.GRAPHS+'npc_meleeattacks.agx'))
    for event in ('MeleeAttack01','MeleeAttack02'):
        assert event in registered and any(row.findtext('prop/value')=='Event' and
            row.findtext('prop[2]/value')==event for row in native.iter('row'))
    owners,info=g.event_banks(vanilla)
    for key,(graph,original) in info.items():
        if graph not in owners:
            continue
        lines=archive.read(key).decode().splitlines()
        assert lines[:3]==original[:3] and lines[4:len(original)]==original[4:]
        pairs=g.bindings(owners[graph])
        assert lines[len(original):]==[s for e,t in pairs for s in (e,'0','1',t)]
        # V4 has a generator per V2 row, even when two events share one AF.
        blob=archive.read(key.replace('animeventinfo','clipgeneratordata'))
        reader=melee.offsets._Reader(blob,3)
        assert blob.startswith(b'V4\n') and reader.s()==lines[1]
        assert reader.u('I')==int(lines[3])==len(lines[7::4])
        for tag in lines[7::4]:
            reader.s()
            assert reader.s()==tag
            reader.p+=14
            for _ in range(reader.u('I')):
                reader.s()
                reader.p+=5
        assert reader.p==len(blob)
    count=0
    for key in vanilla.files:
        if '/animationoffsets/' not in key:
            continue
        raw=vanilla.read(key)
        graph=raw[4:3+raw[3]].decode('latin1').lower().split('\\')[-1]
        if graph not in owners:
            continue
        bank=melee.offsets.parse(archive.read(key))
        owner=owners[graph]
        tags=[t for group in g.roots[owner] for t in g.groups[group]]
        extra=bank['tags'][-len(tags):]
        assert [tag for tag,path in extra]==tags and bank['count']==len(bank['records'])
        files=archive.read(key.replace('animationoffsets','animationfiledata')).decode().splitlines()
        assert len(files)==4+int(files[3])
        assert files[-len(tags):]==[path+'.af' for _,path in extra]
        assert [r['path'] for r in bank['records'][-len(tags):]]==[path for _,path in extra]
        for tag,path in extra:
            path='meshes/'+path.lower().replace('\\','/')
            assert ('/_1stperson/' in path)==owner.startswith('1stperson')
            assert path.endswith('/'+tag.lower()) and path+'.af' in archive.files and path+'.afx' in archive.files
        count+=1
    print('Traced',len(g.events()),'custom events through',len(g.roots),'weapon graphs,',
          len(owners),'event/generator pairs and',count,'animation banks')
