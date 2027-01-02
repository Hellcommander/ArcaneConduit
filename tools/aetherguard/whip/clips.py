"""Rebuild the Aetherguard archive in an isolated stage using verified baseline clips."""
from pathlib import Path
import sys,shutil
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import rig
base=rig.WORK
work=rig.WORK=rig.GAME/'Build/Aetherguard-Whip/Animations'
data=rig.DATA=work/'Data'
work.mkdir(exist_ok=True,parents=True)
for view in ('player','1stperson'):
    shutil.copy2(base/(view+'.rig'),work)
for src in (base/'Data/meshes/actors').rglob('*.af*'):
    dest=data/src.relative_to(base/'Data')
    dest.parent.mkdir(exist_ok=True,parents=True)
    shutil.copy2(src,dest)
import motion,links,graphs,check_graphs
moves=motion.moves
def subset():
    return (r for r in moves() if r[0].startswith('whip_'))
motion.moves=links.moves=subset
for view in ('player','1stperson'):
    motion.build(view)
    links.build_offhand(view)
    for grip in links.WEAPON_STANCES:
        if grip != "Long": links.build(view,grip)
motion.moves=links.moves=moves
import chain
chain.moves=lambda: (r for r in moves() if r[0].startswith('whip_') or r[1]=='lunge')
for view in ('player','1stperson'): chain.build(view)
chain.moves=moves
# Keep this add-on's custom behavior tree bounded. The whole martial arts
# archive also overrides gun and NPC graphs and failed during data load.
graphs.groups={graphs.MELEE:[n for n in graphs.groups[graphs.MELEE]
    if '_whip_' in n.lower() or n.endswith(('_guard_high','_guard_low'))]}
graphs.roots={v+'_melee.agx':[graphs.MELEE] for v in ('player','1stperson')}
graphs.build()
archive=data/'ArcaneConduit-Aetherguard - Main.ba2'
def verify_whip(pack):
    from xml.etree import ElementTree as ET
    tags=graphs.groups[graphs.MELEE]
    assert len(tags)==16
    table=ET.fromstring(pack.read(graphs.melee.g.TABLE))
    registered=[r.findtext('name0') for r in table.iter('entry')]
    assert all(registered.count(e)==1 for e in graphs.events())
    graph=ET.fromstring(pack.read(graphs.melee.GRAPHS+graphs.MELEE.lower()+'.agx'))
    nodes=graph.findall('node')
    assert len(check_graphs.reachable(nodes))==len(nodes)==len(tags)+2
    pins=nodes[0].findall('input')
    assert len(pins)==len(tags)+1
    for tag,pin in zip(tags,pins[1:]):
        clip=nodes[int(pin.findtext('link/node'))-1]
        assert pin.findtext('name')==clip.findtext('property_sheet/row/prop[2]/value')==tag
    for view in ('player','1stperson'):
        tree=ET.fromstring(pack.read(graphs.melee.GRAPHS+view+'_melee.agx'))
        root=tree.findall('node')
        assert {len(root)-1,len(root)}<=check_graphs.reachable(root)
        assert root[-2].findtext('property_sheet/row/prop[2]/value')==graphs.MELEE
        for tag in tags:
            for ext in ('.af','.afx'):
                assert pack.read((motion.folder(view)/(tag.lower()+ext)).relative_to(data).as_posix())
    print('Whip behavior graph and guard verified in both views')
verify_whip(graphs.dw.Archive(archive))
stage=work.parent/'Data'
shutil.copy2(archive,stage)
packs=stage/'SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets'
packs.mkdir(parents=True,exist_ok=True)
shutil.copy2(rig.SOURCE/'Combat/Movesets/whip.aeg',packs)
