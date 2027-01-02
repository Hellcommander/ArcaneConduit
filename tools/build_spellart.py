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
def build(target=None, mesh_root=None, void=False, caps=False, hollow=False, pressure=False, blood=False):
    entries=list(enumerate(models,0xFA6))
    if mesh_root:
        entries=list(enumerate(['fx_chain_cuff','fx_chain_bind','fx_chain_gaol'],0xFF0))
    if void:
        entries=list(enumerate([r'ArendethD2\d2_fx_vdm_collapse',r'ArendethD2\d2_fx_vdm_unmake'],0xFF3))
    if caps:
        entries=list(enumerate(['ArendethD2'+chr(92)+id for id in (
            'fx_vdm_deathcap_swarm','fx_vdm_eternalcap_swarm','d2_fx_vdm_capring','d2_fx_vdm_bloombud')],0xFF5))
    if hollow:
        entries=list(enumerate(['ArendethD2'+chr(92)+'d2_fx_vdm_'+id for id in ('hollowmask','hollowring')],0xFF9))
    if pressure:
        entries.append((0xFFB,'ArendethD2'+chr(92)+'fx_sgm_pressure'))
    if blood:
        entries=[(0xFFC,r'ArendethD2\fx_sgm_bloodward'),(0xFFD,r'ArendethD2\d2_body_sgm_bloodslime')]
    if target is None:
        target = root/'Build/SpellArtRuntime/Data'/plugin
    target.parent.mkdir(exist_ok=True,parents=True)
    doc = PluginDocument.load(root/'Data'/plugin)
    prior = records(doc)
    assert doc.tes4.small and doc.tes4.masters==['Starfield.esm']
    for i,name in entries:
        fid = 0xFE000000+i
        path = 'ArcaneConduit\\'+name+'.nif'
        folder=mesh_root if 0xFF0<=i<=0xFF6 or i in (0xFFB,0xFFC) else root/'Data/Meshes'
        nif = NifFile((folder/path).read_bytes())
        bounds = [struct.unpack_from('<6f',b,92) for t,b in nif.blocks if t=='BSGeometry']
        low = [min(v[j]-v[j+3] for v in bounds)-.01 for j in range(3)]
        high = [max(v[j]+v[j+3] for v in bounds)+.01 for j in range(3)]
        ident = 'Arc_STAT_Art_'+Path(name).name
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
    assert after.keys()==prior.keys()|{0xFE000000+i for i,_ in entries}
    assert len(after)==sum(1 for _ in check.iter_records())
    for i,name in entries:
        r=check.by_edid()['Arc_STAT_Art_'+Path(name).name]
        assert r.form_id==0xFE000000+i and r.sub(b'MODL')==('ArcaneConduit\\'+name+'.nif').encode()+b'\0'
    report=validate_plugin(target)
    print(report[:4])
    assert len(report)==1
    print(len(prior),'original records preserved;',len(after),'total')
if __name__=='__main__':
    if not __debug__: raise RuntimeError('Enable assertions')
    build(Path(sys.argv[1]) if len(sys.argv) > 1 else None)
