"""Validate the Blender export and stage its actor, collision, sources and root graph."""
from pathlib import Path
import json, re, runpy, shutil, struct
import numpy as np
import shark_body_collision as shell
import creature_scaffold
import sys
from linked_species import Species
from dragon_cabin import stage_cabin
verify='--verify' in sys.argv
species=Species.from_args(sys.argv)
LIFT=species.lift
name=species.actor
here=Path(__file__).resolve().parent
stage=shell.nc.sfpaths.STAGE
out=here/'output'/(species.name+'Actor')
rel=Path('Meshes/Actors')/name
actor=out/rel
body=actor/f'Mesh/{name}_Body/{name}_Body.nif'
data=body.read_bytes()
skeleton,info=creature_scaffold.build((out/'skeleton_bones.nif').read_bytes())
assert info['max_capsule_radius']<=.22
world=shell.node_world(shell.nc.NifFile(skeleton))
anchors=dict(species.anchors)
for i,(name,offset) in enumerate(species.offsets.items()):
    spec=species.spec(name)
    sockets={s['name']:np.array(s['pos'])+offset+[0,0,LIFT] for s in spec['sockets']}
    if i:
        assert np.linalg.norm(sockets['Link_Front']-prev)<.01
        anchors[f'Section_{i:02}']=prev
    prev=sockets.get('Link_Rear')
for name,value in anchors.items():
    assert np.linalg.norm(shell.ACTOR_FRAME@world[name][1]-value)<.01,name
skin=shell.nc.NifFile(data)
assert {'View_Front','View_Front_Inner','Boarding_Tendril','Cabin_Deck'}<=set(skin.strings)
links=set()
for tag,b in skin.blocks:
    if tag!='SkinAttach':continue
    pos=8
    for _ in range(struct.unpack_from('<I',b,4)[0]):
        size=struct.unpack_from('<I',b,pos)[0]
        pos+=4
        name=b[pos:pos+size].decode()
        assert name in world,name
        links.add(name)
        pos+=size
required={'Flipper_L_02','Flipper_R_02','Throat_01','Throat_02','Rear_Fluke_L','Rear_Fluke_R','Mid_Core_03'} if species.whale else {'Wing_L_05','Wing_R_05','Mid_Spine_03'}
if species.manta:
    required={'Head','Cephalic_L','Cephalic_R',species.core}
    required.update(f'Wing_{s}_{i:02}' for s in 'LR' for i in range(1,6))
    required.update(f'Tail_{i:02}' for i in range(1,7))
elif species.ceratotitan or species.horn:
    required={'Head','Horn','Pincer_L','Pincer_R','Mandible_L','Mandible_R','Elytra_L','Elytra_R'}
    if species.horn:required.difference_update(('Pincer_L','Pincer_R'))
    required.update(f'Leg_{side}_{i}_{j:02}' for side in 'LR' for i in range(1,4) for j in range(1,4))
elif species.leviathan:
    import leviathan_spine
    assert 'Leviathan_Spine' in skin.strings
    # The first hinge meets the workshop's aft socket. Check every unlocked
    # length in actor coordinates, including non-default level caps.
    for i in range(1,leviathan_spine.EXTRA+1):
        target=prev-[0.,(i-1)*leviathan_spine.PITCH,0.]
        _,pivot,rotation=world[leviathan_spine.name(i)]
        actual=shell.ACTOR_FRAME@pivot
        # Runtime collision probes follow local +X along each exported bone.
        axis=shell.ACTOR_FRAME@rotation[:,0]
        assert np.linalg.norm(axis-[0.,-1.,0.])<.001,(i,axis)
        assert np.linalg.norm(actual-target)<.01,(i,actual,target)
    required={'Mid_Core_03','Fin_Spike_01','Fin_Spike_08','Mid_Fin_L_03','Mid_Fin_R_03'}
    required.update(leviathan_spine.name(i) for i in range(1,leviathan_spine.EXTRA+1))
else:
    required.add('Rear_Tail_06')
if not (species.ceratotitan or species.horn or species.manta):required.update(('Jaw','Head'))
assert required<=links, required-links
for value in skin.strings:
    if value.lower().endswith('.mat'):assert (stage/value).is_file(),value
paths=[Path(m.decode()+'.mesh') for m in re.findall(rb'[0-9a-f]{20}\\[0-9a-f]{20}',data)]
from mesh_parts import verify_parts
from living_rig import read_glb
expected={}
for section in species.sections:
    source,_=read_glb(species.folder(section)/(section+'_rigged.glb'))
    primitive=source['meshes'][0]['primitives'][0]
    expected[section]=source['accessors'][primitive['indices']]['count']//3
verify_parts(skin,out,expected)
clips=list((actor/'Animations').rglob('*.af'))
assert len(clips)==53
for clip in clips:
    assert clip.stat().st_size and clip.with_suffix('.afx').is_file()
def copy(src,dst):
    if not verify:
        dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(src,dst)
    assert src.read_bytes()==dst.read_bytes()
for path in paths:
    copy(out/'geometries'/path,stage/'Geometries'/path)
if not verify:
    (actor/'CharacterAssets/skeleton.nif').write_bytes(skeleton)
for file in actor.rglob('*'):
    if file.is_file() and file.suffix in ('.af','.afx','.rig','.nif'):
        copy(file,stage/file.relative_to(out))
graph=stage/'Meshes/AnimTextData/Tables/Graphs'
template=(graph/'LivingShark_Root.agx').read_bytes()
assert template.count(b'LivingShark')==3
graph_path=graph/(species.actor+'_Root.agx')
graph_data=template.replace(b'LivingShark',species.actor.encode())
if not verify:
    graph_path.write_bytes(graph_data)
assert graph_path.read_bytes()==graph_data
stage_cabin(species, verify)
copy(out/(species.actor+'.blend'),here.parents[1]/'art/living_ships'/species.hull/'creature'/(species.actor+'.blend'))
print(len(world),'nodes,',len(links),'weighted bones,',len(paths),'shapes,',len(clips),'clips. Verified rig, paired sockets and deck anchors.')
