"""Stage the free chain link and its placeable activator from the installed assets."""
import copy, hashlib, struct, sys
from pathlib import Path
import chain_bodies as cb
from plugin_doc import PluginDocument
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'PluginForge'))
from pforge import audit
live=root/'Data'
out=root/'Build/ChainSpan/Data'
model=Path('ArcaneConduit/fx_chain_physical.nif')
dst=out/'Meshes'/model
dst.parent.mkdir(parents=True,exist_ok=True)
src=cb.nc.NifFile((live/'Meshes/ArcaneConduit/fx_chain_link.nif').read_bytes())
assert not any(k.startswith('bhk') for k,b in src.blocks)
geometry=[bytes(b) for k,b in src.blocks if k=='BSGeometry']
donor=cb.cc._donor()
blob=next(bytes(b[4:]) for k,b in donor.blocks if k=='bhkPhysicsSystem' and b'hknpSphereShape' in b)
cb.cc.attach(src,0,cb.cc.sphere_system(blob,.038,.075))
def bsx(n):
    return next(b for k,b in n.blocks if k=='BSXFlags')
def flags(n):
    return struct.unpack_from('<I',bsx(n),4)[0]
print('BSX original / donor',flags(src),flags(donor))
struct.pack_into('<I',bsx(src),4,flags(src)|2)
dst.write_bytes(src.encode())
check=cb.nc.NifFile(dst.read_bytes())
assert cb.nc.Node.parse(check.blocks[0][1]).collision==len(check.blocks)-2
assert struct.unpack('<iHii',check.blocks[-2][1])==(0,128,len(check.blocks)-1,0)
cb.verify(bytes(check.blocks[-1][1][4:]),.038,.075)
assert geometry and geometry==[bytes(b) for k,b in check.blocks if k=='BSGeometry']
esm='ArcaneConduit_SpellVisuals.esm'
(out.parent/'base.sha256').write_text(hashlib.sha256((live/esm).read_bytes()).hexdigest())
doc=PluginDocument.load(live/esm)
before={r.form_id:r.encode() for r in doc.iter_records()}
key='Arc_ACTI_ChainLink'
fid=0xfe000fef
if key not in doc.by_edid():
    assert fid not in before
    r=copy.deepcopy(PluginDocument.load(live/'ArcaneConduit.esm').by_edid()['Arc_ACTI_Construct'])
    r.form_id=fid
    r._raw=r._raw_payload=None
    r.subs[:]=[s for s in r.subs if s.tag not in (b'VMAD',b'DEST',b'DSTD',b'DSTF')]
    r.set_sub(b'EDID',key.encode()+b'\0')
    r.set_sub(b'MODL',str(model).encode()+b'\0')
    r.set_sub(b'OBND',struct.pack('<6f',*([-.082]*3+[.082]*3)))
    r.sync()
    assert doc.inject_records([r])==1
    doc.sync_hedr()
doc.save(out/esm)
after=PluginDocument.load(out/esm)
r=after.by_edid()[key]
assert r.form_id==fid and any(s.tag==b'MODL' and s.data==str(model).encode()+b'\0' for s in r.subs)
records={x.form_id:x.encode() for x in after.iter_records()}
assert records.keys()==before.keys()|{fid} and all(records[i]==v for i,v in before.items())
issues=[x.text for x in audit.run(out/esm) if x.formid==fid or x.edid==key]
assert not issues,issues
print(len(before),'old records unchanged, chain ACTI audit clean, dynamic sphere and geometry verified')
