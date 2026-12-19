"""Add the spell art statics, preserving every existing record and FormID."""
import sys, struct
from pathlib import Path
root = Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root))
from plugin_doc import PluginDocument
from sfplugin import new_record, validate_plugin
from nif_collision import NifFile
plugin = 'ArcaneConduit_SpellVisuals.esm'
models = ['fx_anchor_swing','proj_arcing_bolt','fx_surface_ride','fx_end_hook',
          'fx_repair_corrupted','fx_repair_mutated','fx_repair_rupture','proj_spectral_needle']
def sub(tag, b):
    return tag + struct.pack('<H',len(b)) + b
def records(doc):
    return {r.form_id:(r.signature,r.flags,r.payload) for r in doc.iter_records()}
def build(target=None):
    if target is None:
        target = root/'Build/SpellArtRuntime/Data'/plugin
    target.parent.mkdir(exist_ok=True,parents=True)
    doc = PluginDocument.load(root/'Data'/plugin)
    prior = records(doc)
    assert doc.tes4.small and doc.tes4.masters==['Starfield.esm']
    for i,name in enumerate(models,0xFA6):
        fid = 0xFE000000+i
        path = 'ArcaneConduit\\'+name+'.nif'
        nif = NifFile((root/'Data/Meshes'/path).read_bytes())
        bounds = [struct.unpack_from('<6f',b,92) for t,b in nif.blocks if t=='BSGeometry']
        low = [min(v[j]-v[j+3] for v in bounds)-.01 for j in range(3)]
        high = [max(v[j]+v[j+3] for v in bounds)+.01 for j in range(3)]
        ident = 'Arc_STAT_Art_'+name
        payload = (sub(b'EDID',ident.encode()+b'\0')+sub(b'OBND',struct.pack('<6f',*low,*high))+
                   sub(b'ODTY',bytes(4))+sub(b'BFCB',b'BGSKeywordForm_Component\0')+
                   sub(b'BFCE',b'')+sub(b'MODL',path.encode()+b'\0')+
                   sub(b'FLLD',struct.pack('<I',1))+sub(b'DNAM',struct.pack('<ff',1,1)))
        if fid in prior:
            assert prior[fid]==(b'STAT',0,payload),ident
            continue
        assert doc.alloc()==fid,ident
        assert doc.inject_records([new_record(b'STAT',fid,payload)])==1
    doc.sync_hedr()
    doc.save(target)
    check=PluginDocument.load(target)
    after=records(check)
    assert all(after[k]==v for k,v in prior.items())
    assert after.keys()==prior.keys()|set(range(0xFE000FA6,0xFE000FA6+len(models)))
    assert len(after)==sum(1 for _ in check.iter_records())
    for i,name in enumerate(models,0xFA6):
        r=check.by_edid()['Arc_STAT_Art_'+name]
        assert r.form_id==0xFE000000+i and r.sub(b'MODL')==('ArcaneConduit\\'+name+'.nif').encode()+b'\0'
    report=validate_plugin(target)
    print(report[:4])
    assert len(report)==1
    print(len(prior),'original records preserved;',len(after),'total')
if __name__=='__main__':
    if not __debug__: raise RuntimeError('Enable assertions')
    build(Path(sys.argv[1]) if len(sys.argv) > 1 else None)
