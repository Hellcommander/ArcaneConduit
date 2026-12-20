"""Patch Spikecoat equipment and add a single-use, collidable Driving Spine activator."""
import copy, hashlib, struct, sys
from pathlib import Path
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import nif_collision as nc
from plugin_doc import PluginDocument
from sfplugin import Sub
from upgrade_thornquill_rat_ranged import vanilla,V_RACE
root=Path(__file__).resolve().parents[3]
live=root/"Data"
stage=root/"Build/HailPass/SpineInstall"
out=stage/"Data"
art=Path("ArcaneConduit/ArendethD2")
model=art/"ACDrivingSpine.nif"
dst=out/"Meshes"/model
dst.parent.mkdir(parents=True,exist_ok=True)
n=nc.NifFile((live/"Meshes"/art/"d2_body_qr_spine_wall.nif").read_bytes())
assert not any(t=="bhkPhysicsSystem" for t,_ in n.blocks)
tris,_=nc.nif_triangles(n,render=True)
lo,hi=(op(tris.reshape(-1,3),axis=0) for op in (np.min,np.max))
assert np.allclose(hi-lo,[1.75,1.22,1.617],atol=.04)
# Keep the thorns outside the blocking core so melee contact is possible.
a=lo+np.array([.025,.27,-.09])
b=hi-np.array([.025,.27,.13])
nc.attach(n,[nc.convex_body_blob(*nc._box_hull(a,b))])
dst.write_bytes(n.encode())
check=nc.NifFile(dst.read_bytes())
assert nc.strip(check)==1
assert np.array_equal(nc.nif_triangles(check,render=True)[0],tris)
print("Havok solid",b-a,"render triangles",len(tris))
esm="ArcaneConduit.esm"
(stage/"base.sha256").write_text(hashlib.sha256((live/esm).read_bytes()).hexdigest())
doc=PluginDocument.load(live/esm)
by=doc.by_edid()
before={r.form_id:r.encode() for r in doc.iter_records()}
fresh=[]
def clone(source,key,id):
    if key in by:
        assert by[key].form_id==id
        return by[key]
    assert id not in before
    r=copy.deepcopy(by[source])
    r._raw=r._raw_payload=None
    r.form_id=id
    r.set_sub(b"EDID",key.encode()+b"\0")
    fresh.append(r)
    return r
kw=clone("KW_ThornquillRatSpecies","Arc_KW_SpikecoatSpecies",0xfe000fdb)
kw.set_sub(b"FULL",b"Spikecoat\0")
kw.set_sub(b"DNAM",b"Thornblight pack creature\0")
kw.sync()
wall=clone("Arc_ACTI_Construct","Arc_ACTI_DrivingSpine",0xfe000fdc)
wall.set_sub(b"MODL",str(model).encode()+b"\0")
wall.set_sub(b"OBND",struct.pack("<6f",*np.minimum(lo,a),*hi))
wall.set_sub(b"DEST",struct.pack("<II",240,1))
wall.sync()
race=by["Arc_Race_ACSpikecoat"]
rig=nc.NifFile((live/"Meshes/Actors/ACSpikecoat/CharacterAssets/skeleton.nif").read_bytes())
van=vanilla(V_RACE,b"RACE")
slots=[]
for s in van:
    if s.tag==b"QNAM": slots.append(s)
    if s.tag==b"ZNAM":
        # Dorsal quill groups are parented to these nodes on the authored rig.
        bone={"C_Spine5":"bone_14","C_Tail1":"bone_16"}[s.data.rstrip(b"\0").decode()]
        assert bone in rig.strings
        slots.append(Sub(b"ZNAM",bone.encode()+b"\0"))
blocks={b"WNAM":[Sub(b"KSIZ",struct.pack("<I",1)),Sub(b"KWDA",struct.pack("<I",kw.form_id))],
        b"NAM3":[s for s in van if s.tag in (b"NAM4",b"WED0",b"WED1")],b"VNAM":slots}
tags={s.tag for group in blocks.values() for s in group}
assert len(tags)==7
if not any(s.tag in tags for s in race.subs):
    race.subs[:]=[v for s in race.subs for v in [s,*blocks.get(s.tag,[])]]
    race.sync()
assert doc.inject_records(fresh)==len(fresh)
doc.sync_hedr()
doc.save(out/esm)
after={r.form_id:r for r in PluginDocument.load(out/esm).iter_records()}
assert len(after)==len(before)+len(fresh)
assert all(after[i].encode()==raw for i,raw in before.items() if i!=race.form_id)
assert all(after[r.form_id].encode()==r.encode() for r in (race,wall,kw))
assert tags<={s.tag for s in after[race.form_id].subs}
sys.path.insert(0,str(root/"PluginForge"))
from pforge import audit
issues=[x for x in audit.run(out/esm) if x.edid in (race.editor_id,wall.editor_id,kw.editor_id) or x.formid in (race.form_id,wall.form_id,kw.form_id)]
print("target advisories",[(x.edid,x.text) for x in issues])
assert not issues
print(len(before)-1,"other records preserved",len(fresh),"added")
