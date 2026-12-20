"""Merge only the five standalone creature records into the active CK plugin."""
from pathlib import Path
import sys,hashlib,struct
sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from plugin_doc import PluginDocument
root=Path(__file__).resolve().parents[3]
stage=root/"Build/HailPass/ThornInstall"
out=stage/"Data"
out.mkdir(parents=True,exist_ok=True)
esm="ArcaneConduit.esm"
live=root/"Data"/esm
(stage/"base.sha256").write_text(hashlib.sha256(live.read_bytes()).hexdigest())
doc=PluginDocument.load(live)
before={r.form_id:r.encode() for r in doc.iter_records()}
src=PluginDocument.load(root/"Build/Thornblight/GraphBuild/Release/Data"/esm)
rows={r.form_id:r for r in src.iter_records()}
for i in range(0xfe000fd0,0xfe000fd3):assert before[i]==rows[i].encode()
by_id=doc.by_edid()
add=[]
for i in range(0xfe000fd3,0xfe000fd8):
    r=rows[i]
    print(hex(i),r.editor_id)
    if i==0xfe000fd4 and "Arc_KW_SpikecoatSpecies" in by_id:
        # A later Driving Spine patch fills the equipment and species fields.
        current=by_id[r.editor_id]
        assert current.form_id==i
        added={b"KSIZ",b"KWDA",b"NAM4",b"WED0",b"WED1",b"QNAM",b"ZNAM"}
        assert [(s.tag,s.data) for s in current.subs if s.tag not in added]==[(s.tag,s.data) for s in r.subs]
    elif i in before:assert before[i]==r.encode()
    else:
        assert r.editor_id not in doc.by_edid()
        add.append(r)
if add:
    assert doc.inject_records(add)==len(add)
    doc.sync_hedr()
doc.save(out/esm)
saved=PluginDocument.load(out/esm)
after={r.form_id:r for r in saved.iter_records()}
assert len(after)==len(before)+len(add) and saved.tes4_rec.flags==doc.tes4_rec.flags
assert all(after[i].encode()==b for i,b in before.items())
for i,r in enumerate([after[k] for k in range(0xfe000fd3,0xfe000fd8)]):
    subs={s.tag:s.data for s in r.subs}
    for tag,offset in [{b'RNAM':0},{b'WNAM':6},{b'RNAM':4},{b'RNAM':4,b'MODL':5},{b'RNAM':4}][i].items():
        assert struct.unpack("<I",subs[tag])[0]==0xfe000fd0+offset
    for tag in ([b'ANAM',b'NAM5',b'NAM6',b'DNAM',b'SAPT'] if i==1 else [b'MOD2'] if i==2 else []):
        path=subs[tag].rstrip(bytes(1)).decode()
        assert (root/"Build/Thornblight/GraphBuild/ACSpikecoat/Data/Meshes"/path).exists(),path
print(len(before),"unchanged",len(add),"added")
