"""Build Aetherguard behavior subgraphs and link the installed human weapon graphs."""
from copy import deepcopy
from xml.etree import ElementTree as ET
import uuid
import struct
import partners
import boots
import chain
from links import transitions, offhand, WEAPON_STANCES
from rig import GAME, WORK, DATA, melee
from motion import folder, moves

dw=melee.dw
MELEE='Aetherguard_Melee'
LINKS='Aetherguard_Links'
BOOTS='Aetherguard_Boots'
FREE='Aetherguard_Free'
CHAIN='Aetherguard_Chain'
REACTION='Aetherguard_Reactions'
tags=['Aetherguard_'+side+'_'+cue for cue,*_ in moves() for side in 'LR']
link_groups={LINKS+grip:grip for grip in WEAPON_STANCES}
groups={MELEE:tags,**{name:[r[0] for r in transitions(grip)] for name,grip in link_groups.items()},
        BOOTS:list(boots.kicks()),FREE:[row[0] for row in offhand()],
        CHAIN:[row[0] for row in chain.clips()],REACTION:[row[0] for row in partners.responses()]}
roots={actor+'_'+weapon+'.agx':layers+([REACTION] if actor=='npc' else [])
       for actor in ('player','1stperson','npc')
       for weapon,layers in [('melee',[MELEE,BOOTS,FREE,*link_groups,CHAIN]),('gun',[BOOTS])]}

def exits(group):
    yield 'ActionInterrupt'
    if group!=REACTION:
        yield 'Aetherguard_Interrupt'
        yield 'Aetherguard_GuardCancel'
    if group in link_groups or group==CHAIN:
        yield 'Aetherguard_ToMelee'
    for tag in groups[group]:
        yield tag.removesuffix('_FromMelee'+link_groups.get(group,''))+'_End'

def bindings(graph):
    return [(tag,tag) for group in roots[graph] for tag in groups[group]]

def events():
    return sorted({event for group in groups for event in exits(group) if event!='ActionInterrupt'} |
                  {event for graph in roots for event,_ in bindings(graph)})

def guid(node,key):
    node.find('guid').text=str(uuid.uuid5(uuid.NAMESPACE_URL,'Aetherguard/'+key))

def behavior(group,template,sheets):
    # A non-wrapped graph reference reads node 1. The native None pose
    # contributes no bones when idle, leaving the underlying weapon active.
    root=ET.Element('root')
    ET.SubElement(root,'Name').text='Data\\Meshes\\AnimTextData\\Tables\\Graphs\\'+group+'.agx'
    ET.SubElement(root,'Link_Style').text='0'
    switch=ET.fromstring(dw.switch_node('\n',2,3,920,820)
        .replace('DW_OffhandMirror',group)
        .replace(dw.EVENTS_OFF,','.join(exits(group)))
        .replace('<value>0.1</value>','<value>0.075</value>' if group in link_groups else '<value>0.035</value>'))
    guid(switch,group)
    root.append(switch)
    pin_template=switch.findall('input')[1]
    sheet=switch.findall('property_sheet')[1]
    row_template=sheet.findall('row')[1]
    switch.remove(pin_template)
    sheet.remove(row_template)
    switch.find('output/id').text=str(len(groups[group])+2)
    for j,tag in enumerate(['None']+groups[group]):
        clip=deepcopy(template)
        guid(clip,group+'/'+tag)
        clip.find('property_sheet/row/prop[2]/value').text=tag
        for prefix in ('','expanded_'):
            clip.find(prefix+'pos_x').text='480'
            clip.find(prefix+'pos_y').text=str(80+j*100)
        root.append(clip)
        if not j:
            continue
        pin,row=deepcopy(pin_template),deepcopy(row_template)
        pin.find('name').text=tag
        pin.find('id').text=str(j+1)
        pin.find('idx').text=str(j)
        pin.find('link/node').text=str(j+2)
        switch.insert(list(switch).index(switch.find('output')),pin)
        values=row.findall('prop/value')
        values[0].text,values[3].text,values[5].text=tag,str(j),tag
        sheet.append(row)
    root.extend(deepcopy(sheets))
    return ET.tostring(root,short_empty_elements=False)

def patch(raw,graph,ref_template,layer_template):
    root=ET.fromstring(raw)
    nodes=root.findall('node')
    sources=[i for i,n in enumerate(nodes,1) if n.findtext('node_type')=='NT_COPY_BONE_WEIGHTS'
             and 'BoneWeightsAction' in [v.text for v in n.iter('value')]]
    if graph in ('player_gun.agx','1stperson_gun.agx'):
        # Leave the Direct At aiming branch and weapon assembly intact.
        sources=[i for i in sources if any(n.findtext('node_type')=='NT_BLEND_NODE'
                 and str(i) in [l.findtext('node') for l in n.findall('input/link')] for n in nodes)]
    source,=sources
    final=len(nodes)+2*len(roots[graph])
    changed=0
    for n in nodes:
        for link in n.findall('input/link'):
            if link.findtext('node')==str(source) and link.findtext('output')=='0':
                link.find('node').text=str(final)
                changed+=1
    assert changed
    insert=list(root).index(nodes[-1])+1
    for j,group in enumerate(roots[graph]):
        ref,layer=deepcopy(ref_template),deepcopy(layer_template)
        index=len(nodes)+1+2*j
        ref.find('property_sheet/row/prop[2]/value').text=group
        for r in layer.findall('property_sheet/row'):
            v=r.findall('prop/value')
            if v[0].text=='Name':
                v[1].text=group
            if v[0].text=='Max Blend Time':
                v[1].text='0.035'
        rows=layer.findall('property_sheet')[1].findall('row')
        assert len(rows)==len(layer.findall('input'))==2
        for k,(pin,row) in enumerate(zip(layer.findall('input'),rows)):
            pin.find('link/node').text=str(index if k else source)
            v=row.findall('prop/value')
            pin.find('name').text=v[0].text=group if k else 'Base'
            v[1].text='1'
            v[3].text=v[4].text=None
        for node in (ref,layer):
            guid(node,graph+'/'+group+'/'+node.findtext('node_type'))
            root.insert(insert,node)
            insert+=1
        source=index+1
    return ET.tostring(root,short_empty_elements=False)

def event_banks(vanilla):
    # Animation event info names the immediate linked graph. Follow multiple
    # wrappers (including first person MT -> melee) to the actual clip owner.
    info={}
    linked={}
    for k in vanilla.files:
        if '/animeventinfo/' not in k:
            continue
        lines=vanilla.read(k).decode().splitlines()
        graph,child=[x.split('\\')[-1].lower() for x in lines[1:3]]
        if child:
            linked[graph]=child
        info[k]=(graph,lines)
    owners=dict(zip(roots,roots))
    for graph,_ in info.values():
        name=graph
        seen=set()
        while name in linked:
            assert name not in seen
            seen.add(name)
            name=linked[name]
        if name in roots:
            owners[graph]=name
    return owners,info

def extra_banks(entries,vanilla,src,npc):
    offsets=melee.offsets
    tables={}
    for graph in roots:
        view='1stperson' if graph.startswith('1stperson') else 'player'
        npc_graph=graph.startswith('npc')
        dest=folder(view)
        choices=[tag for group in roots[graph] if group!=REACTION for tag in groups[group]]
        path=str(dest.relative_to(DATA/'meshes'))
        extra,missing=offsets.build(graph,path,dest,WORK/(view+'.rig'),choices)
        assert not missing
        table=offsets.parse(extra)
        assert [name for name,_ in table['tags']]==choices
        if npc_graph and npc:
            extra,missing=offsets.build(graph,str(partners.DEST.relative_to(DATA/'meshes')),
                                        partners.DEST,WORK/'player.rig',npc)
            assert not missing
            added=offsets.parse(extra)
            assert [name for name,_ in added['tags']]==npc
            for field in ('tags','records'):
                table[field].extend(added[field])
        assert all(not (r['R'] or r['T'] or r['E']) for r in table['records'])
        tables[graph]=table
    def save(k,data):
        if k in entries or k in src.files or (GAME/'Data'/k).exists():
            raise ValueError('Merge animation override first: '+k)
        entries[k]=data
    owners,info=event_banks(vanilla)
    counts={name:[0,0] for name in owners}
    for key,(graph,lines) in info.items():
        if graph not in owners:
            continue
        assert lines[0]=='V2' and len(lines)==4+4*int(lines[3])
        links=bindings(owners[graph])
        lines[3]=str(int(lines[3])+len(links))
        for event,tag in links:
            lines.extend([event,'0','1',tag])
        save(key,('\n'.join(lines)+'\n').encode())
    for k in vanilla.files:
        if '/animationoffsets/' not in k and '/clipgeneratordata/' not in k:
            continue
        raw=vanilla.read(k)
        start=4+raw[3]
        graph=raw[4:start-1].decode('latin1').lower().split(chr(92))[-1]
        if graph not in owners:
            continue
        owner=owners[graph]
        if '/clipgeneratordata/' in k:
            choices=[tag for _,tag in bindings(owner)]
            assert raw.startswith(b'V4\n')
            count,=struct.unpack_from('<I',raw,start)
            data=raw[:start]+struct.pack('<I',count+len(choices))+raw[start+4:]
            data+=b''.join(offsets._s(t)*2+struct.pack('<f',1.)+bytes(14) for t in choices)
            assert offsets.clipgen_tags(data)==offsets.clipgen_tags(raw)+list(dict.fromkeys(choices))
            save(k,data)
            counts[graph][0]+=1
            continue
        original=offsets.parse(raw)
        add=tables[owner]
        records=[r['raw'] for r in original['records']]
        # Some installed NPC banks declare one more record than exists.
        # Accept only a count discrepancy and preserve every original byte
        # outside that field. Write the real number after adding the clips.
        restored=bytearray(offsets.write(original['graph'],original['tags'],records))
        count_at=len(restored)-sum(map(len,records))-4
        assert original['count']-len(records) in (0,1)
        struct.pack_into('<I',restored,count_at,original['count'])
        assert restored==raw
        merged=original['tags']+add['tags']
        data=offsets.write(original['graph'],merged,records+[r['raw'] for r in add['records']])
        verified=offsets.parse(data)
        assert verified['tags']==merged and verified['count']==len(verified['records'])
        assert [r['raw'] for r in verified['records'][:len(records)]]==records
        save(k,data)
        key=k.replace('animationoffsets','animationfiledata')
        lines=vanilla.read(key).decode().splitlines()
        assert len(lines)==4+int(lines[3])
        lines.extend(path+'.af' for _,path in add['tags'])
        lines[3]=str(len(lines)-4)
        save(key,('\n'.join(lines)+'\n').encode())
        counts[graph][1]+=1
    assert all(gens==1 and sets>0 for gens,sets in counts.values()),counts
    print('Verified',len(counts),'behavior tables and',sum(b for _,b in counts.values()),'animation banks')

def build():
    vanilla=dw.Archive(GAME/'Data/Starfield - Animations.ba2')
    src=dw.Archive(GAME/'Data'/dw.ARCHIVE)
    nodes=ET.fromstring(src.read(melee.GRAPHS+'1stperson_melee.agx')).findall('node')
    entries={}
    table=melee.g.TABLE
    base=vanilla.read(table)
    assert table not in src.files and not (GAME/'Data'/table).exists(), 'Merge the existing event table first'
    npc=groups.get(REACTION,[])
    event_names=events()
    assert len(set(event_names))==len(event_names)
    extra=''.join(f'<entry><name0>{t}</name0><name1>Graph Event</name1><name2></name2></entry>\r\n'
                  for t in event_names)
    entries[table]=base.replace(b'</table>',extra.encode()+b'</table>')
    assert all(entries[table].count(('>'+t+'<').encode())==1 for t in event_names)
    rows=list(ET.fromstring(entries[table]).iter('entry'))[-len(event_names):]
    assert [r.findtext('name0') for r in rows]==event_names
    assert all(r.findtext('name1')=='Graph Event' for r in rows)
    standard=ET.fromstring(vanilla.read(melee.GRAPHS+'player_melee.agx'))
    # A child blend tree must not inherit equip/swim swaps from a weapon root.
    sheets=ET.fromstring(vanilla.read(melee.GRAPHS+'biped_idlelocomotion.agx')).findall('property_sheet')
    assert len(sheets)==2 and not sheets[1].findall('row')
    ref,=[n for n in standard.findall('node') if n.findtext('node_type')=='NT_GRAPH_REF'
          and n.findtext('property_sheet/row/prop[2]/value')=='Biped_IdleLocomotion']
    assert nodes[5].findtext('node_type')=='NT_ANIMATION_NODE'
    assert nodes[15].findtext('node_type')=='NT_BLEND_NODE'
    for group in groups:
        key=melee.GRAPHS+group.lower()+'.agx'
        assert key not in vanilla.files and key not in src.files and not (GAME/'Data'/key).exists(),key
        entries[key]=behavior(group,nodes[5],sheets)
    for graph in roots:
        key=melee.GRAPHS+graph
        assert not (GAME/'Data'/key).exists(),key
        if graph.startswith('npc'):
            assert key not in src.files,key
            base_graph=vanilla.read(key)
        else:
            base_graph=src.read(key)
        entries[key]=patch(base_graph,graph,ref,nodes[15])
    for view in ['player','1stperson']:
        dest=folder(view)
        for tag in [tag for name in roots['player_melee.agx'] for tag in groups[name]]:
            for ext in ['.af','.afx']:
                path=dest/(tag.lower()+ext)
                entries[path.relative_to(DATA).as_posix()]=path.read_bytes()
    for tag in npc:
        for ext in ('.af','.afx'):
            path=partners.DEST/(tag.lower()+ext)
            entries[path.relative_to(DATA).as_posix()]=path.read_bytes()
    extra_banks(entries,vanilla,src,npc)
    out=DATA/'ArcaneConduit-Aetherguard - Main.ba2'
    dw.ba2_pack.write([(k.replace('/',chr(92)),v) for k,v in entries.items()],out)
    check=dw.Archive(out)
    assert set(entries)==set(check.files) and all(check.read(k)==v for k,v in entries.items())
    print(len(entries),'verified records in',out)

if __name__=='__main__':
    build()
