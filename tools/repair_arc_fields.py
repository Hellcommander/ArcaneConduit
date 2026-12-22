"""Stage field repairs from the current CK master. Never write live Data."""
import copy, hashlib, struct, sys, re
from pathlib import Path
from plugin_doc import PluginDocument
from sfplugin import Sub,iter_records,pack_version,_read_record,encode_written
import sfform as sf
import nif_collision as nc
root=Path(__file__).resolve().parents[2]
base=root/'Data'
stage=root/'Build/HailPass/FieldsInstall'
out=stage/'Data'
out.mkdir(parents=True,exist_ok=True)
esm='ArcaneConduit.esm'
doc=PluginDocument.load(base/esm)
by=doc.by_edid()
before={r.form_id:encode_written(r) for r in doc.iter_records()}
(stage/'base.sha256').write_text(hashlib.sha256((base/esm).read_bytes()).hexdigest())
vs={}
for r in iter_records(base/'Starfield.esm',set(b'FLST STAT MISC BOOK FURN FLOR HAZD EXPL AMMO ALCH RACE PNDT STDT WRLD BIOM'.split())):
    if r.editor_id and not r.flags&32:vs.setdefault(r.signature.decode(),{})[r.editor_id]=r

def get(r,t):
    return next((s.data for s in r.subs if s.tag==t.encode()),None)
def pick(r,*tags):
    parts=[Sub(t.encode(),get(r,t)) for t in tags]
    assert all(s.data is not None for s in parts),(r.editor_id,tags)
    return parts
def put(r,tag,parts,after=False):
    idx=next((i for i,s in enumerate(r.subs) if s.tag==tag.encode()),None)
    assert idx is not None,(r.editor_id,tag)
    idx+=int(after)
    r.subs[idx:idx]=parts
def model(r,v):
    put(r,'FLLD',pick(v,'MODL'))
    if get(r,'OBND')==bytes(24):r.set_sub(b'OBND',get(v,'OBND'))
def z(t,s):return Sub(t.encode(),s.encode()+b'\0')
def u(t,i):return Sub(t.encode(),struct.pack('<I',i))
def misc(k):
    for pat,edid in [
        ('MechCore','Mfg_Tier03_MicrosecondRegulator'),('Shield|Stabilizer|Armor|Rig','Mfg_Tier01_AdaptiveFrame'),
        ('Vial|Infusion|Payout','ScienceGlass_Vial03Closed01Full04'),
        ('Wafer|Conductor|Tuner|Key','Mfg_Tier02_SemimetalWafer'),
        ('Crystal|Prism|Pearl|Stone|Fragment','InorgUniqueIndicite'),
        ('Core|Catalyst','Mfg_Tier03_IndiciteWafer'),
        ('Gel|Resin|Oil|Residue','OrgCommonSealant'),('Scale|Shard|Plate|Chitin|Ore','InorgRareTitanium'),
        ('Fiber|Filament|Tendril|Feather|Membrane','OrgCommonFiber'),('Seed|Cap|Spore|Mulch|Fruit','OrgExoticPolymer_Seed'),
        ('Essence|Wisp|Reagent','ScienceGlass_Vial03Closed01Full04')]:
        if re.search(pat,k,re.I):return edid
    return 'OrgExoticPolymer'

# The empty capture slots are shared by all equipment categories for a species.
# Carry the real species key until DynamicAV imports it before XM registration.
species={}
for k,r in by.items():
    if k.startswith('Arc_FLST_XM_') and not k.endswith('Reserved'):
        ids=[struct.unpack('<I',s.data)[0] for s in r.subs if s.tag==b'LNAM']
        if len(ids)>=6:
            if k=='Arc_FLST_XM_Hydromeycel':
                old=by['Arc_FLST_XM_SlotReserved'].form_id
                own=by['Arc_FLST_XM_HydroReserved'].form_id
                for i,s in enumerate(r.subs):
                    if s.tag==b'LNAM' and s.data==struct.pack('<I',old):r.subs[i]=u('LNAM',own)
                ids=[own if x==old else x for x in ids]
            for slot in ids[2:6]:species[slot]=ids[0]
            r.sync()
new=[]
changed={r.form_id for r in by.values() if encode_written(r)!=before[r.form_id]}
worlds=[]
for k,r in by.items():
    typ=r.signature.decode()
    if typ not in vs and typ not in ('IRES','ZOOM'):continue
    if typ=='IRES':
        if r.form_version==581:continue
        r.version=pack_version(form_version=581)
    elif typ=='ZOOM':
        if r.form_version in (581,582):continue
        r.version=pack_version(form_version=582)
    elif typ=='RACE' and not get(r,'NAM4'):
        nodes=nc.NifFile((base/'Meshes'/get(r,'ANAM')[:-1].decode()).read_bytes()).strings
        name='ModelARace' if 'Mech' in k else 'FloaterARace' if 'COM' in nodes and not any('spine' in n.lower() for n in nodes) else 'CritterRace'
        donor=vs['RACE'][name]
        put(r,'NAM3',pick(donor,'NAM4','WED0','WED1'),True)
        slots=[]
        for s in donor.subs:
            if s.tag==b'QNAM':slots.append(s)
            if s.tag==b'ZNAM':
                bone=s.data[:-1].decode()
                choices=[bone,'C_Spine2','C_spine2','Spine_02','COM']
                slots.append(z('ZNAM',next(b for b in choices if b in nodes)))
        put(r,'VNAM',slots,True)
        if not get(r,'KSIZ'):
            idx={'Arc_Race_ACThornbear':0xfe000fdd,'Arc_Race_ACLivingGale':0xfe000fde}[k]
            assert idx not in before
            key=copy.deepcopy(by['Arc_KW_SpikecoatSpecies'])
            key.form_id=idx
            title='Thornbear' if 'Thornbear' in k else 'Living Gale'
            for s in [z('EDID','Arc_KW_'+title.replace(' ','')+'Form'),z('FULL',title),z('DNAM',title+' transformation')]:
                key.set_sub(s.tag,s.data)
            key.sync();new.append(key)
            put(r,'WNAM',[u('KSIZ',1),u('KWDA',idx)],True)
    elif typ in ('MISC','BOOK','ALCH') and not get(r,'MODL'):
        donor=vs[typ][misc(k) if typ=='MISC' else 'OE_Note_MysteriousTragedy_01' if typ=='BOOK' else 'Aid_MedPack']
        put(r,'ODTY',pick(donor,'PTT2'),True);model(r,donor)
        if typ=='BOOK':put(r,'DATA',pick(donor,'KSIZ','KWDA'))
        if typ=='ALCH':
            put(r,'DESC',pick(donor,'PUSH','PDSH'))
            put(r,'EFIF',pick(donor,'ZNAM'))
    elif typ=='STAT' and not get(r,'BFCB'):
        put(r,'ODTY',[z('BFCB','BGSKeywordForm_Component'),Sub(b'BFCE',b'')],True)
        if not get(r,'MODL'):model(r,vs[typ]['ResourceIndiciteOre01' if 'Phase' in k else 'RockFlatSmallA'])
    elif typ=='FLOR' and not get(r,'MODL'):
        donor=vs[typ]['FloraBiomeDesertRocky10']
        model(r,donor);put(r,'FULL',pick(donor,'OPDS'))
        put(r,'PNAM',pick(donor,'PRPS'));put(r,'FNAM',pick(donor,'ATTX'))
        r.subs.extend(pick(donor,'FMIG'))
    elif typ=='FURN' and not get(r,'MODL'):
        donor=vs[typ]['Bed_Single01'];model(r,donor);put(r,'STOP',pick(donor,'XMRK'))
    elif typ=='AMMO' and not get(r,'PUSH'):
        donor=vs[typ]['Ammo40mmXPL' if 'Grenade' in k else 'AmmoShotshell']
        put(r,'DESC',pick(donor,'PUSH','PDSH'));put(r,'DATA',pick(donor,'KSIZ','KWDA'))
    elif typ in ('HAZD','EXPL') and not get(r,'MODL'):
        model(r,vs[typ]['ExplosionGrenadeShell' if typ=='EXPL' else 'ENV_GenericHazard_Cold_CryoLeak' if 'Cryo' in k else 'ENV_PoolHazard_ToxicGas'])
    elif typ=='FLST':
        if get(r,'ANAM') is None:r.subs.append(u('ANAM',0))
        if not get(r,'LNAM'):
            assert k.endswith('Reserved')
            put(r,'ANAM',[u('LNAM',species[r.form_id])])
    elif typ=='BIOM' and not get(r,'ENAM'):
        donor=next(v for v in vs[typ].values() if get(v,'RNAM')==get(r,'RNAM') and get(v,'ENAM') and get(v,'SNAM') and (get(r,'SNAM') or get(v,'SNAM'))==get(v,'SNAM'))
        if not get(r,'SNAM'):put(r,'PNAM',pick(donor,'SNAM'))
        put(r,'MNAM',pick(donor,'ENAM'))
        if not get(r,'ANAM'):
            assert k=='Arc_BIOM_Fluxmere'
            ii=next(i for i,s in enumerate(r.subs) if s.tag==b'LNAM' and s.data[:4]==struct.pack('<I',1))
            r.subs.insert(ii+1,pick(vs[typ]['OceanLife08'],'ANAM')[0])
    elif typ in ('STDT','PNDT') and not get(r,'PCCC'):
        star=typ=='STDT'
        stem=k.split('_')[-1]
        orbital=not star and not get(r,'MODL')
        if not star:
            # A zero-length survey string has a 4-byte length. Base game orbital bodies
            # use the same 104-byte unpopulated survey, with no extra strings.
            empty=next(get(v,'HNAM') for v in vs[typ].values() if get(v,'HNAM')==bytes(104))
            seed=get(r,'KNAM')[-8:-4]
            data=empty if orbital else empty[:-8]+seed+empty[-4:]
            put(r,'KNAM' if get(r,'INAM') is None else 'INAM',[Sub(b'HNAM',data)])
        if not orbital:
            title=get(r,'ANAM')[:-1].decode()
            if star:
                donor=vs[typ]['BohrStar']
                preset={'planet_name':title}
            else:
                kind=sf.biom_terrain_kind(sf.landing_ground_spec(stem).palette)
                donor=vs[typ][sf.landing_houdini_donor(kind)]
                preset=sf.landing_houdini_preset(kind,planet_name=title,biome_count=sum(s.tag==b'PPBD' for s in r.subs),stem=stem)
            blob=sf.rewrite_houdini_pccc(get(donor,'PCCC'),component_idx=sf.landing_pccc_idx(stem),
                  hda_path=sf.landing_hda_path(stem),asset_name=sf.landing_hda_asset(stem),preset=preset)
            assert sf.parse_houdini_pccc(blob)['planet_name'].strip('"')==title,(k,title,sf.parse_houdini_pccc(blob)['planet_name'])
            put(r,'KSIZ' if star else 'CNAM',[z('BFCB','HoudiniData_Component'),Sub(b'PCCC',blob),Sub(b'BFCE',b'')])
    elif typ=='WRLD':
        worlds.append(r)
        for tag in (b'OFST',b'CLSZ'):r.set_sub(tag,bytes(64))
    else:continue
    r.sync()
    if encode_written(r)!=before[r.form_id]:changed.add(r.form_id)
if new:
    count=doc.inject_records(new)
    assert count==len(new)
doc.sync_hedr()
# World-relative byte offsets, X fastest. CLSZ includes the cell group plus
# its header allowance, measured on LC172World and the 3x3 overlay worlds.
def tables(data,r):
    origin=data.index(encode_written(r))
    i=origin+len(encode_written(r))
    assert data[i:i+4]==b'GRUP' and struct.unpack_from('<I',data,i+8)[0]==r.form_id
    stop=i+struct.unpack_from('<I',data,i+4)[0]
    offs=[0]*16;sizes=[0]*16
    while i<stop:
        if data[i:i+4]==b'GRUP':i+=24;continue
        rr,end=_read_record(data,i)
        if rr.signature==b'CELL' and get(rr,'XCLC'):
            x,y=struct.unpack_from('<ii',get(rr,'XCLC'))
            if (x,y)!=(2147483647,2147483647):
                assert -1<=x<=1 and -1<=y<=1
                j=x+1+4*(y+1)
                assert not offs[j]
                offs[j]=i-origin;sizes[j]=end-i
                if data[end:end+4]==b'GRUP' and struct.unpack_from('<I',data,end+8)[0]==rr.form_id:
                    sizes[j]+=24+struct.unpack_from('<I',data,end+4)[0]
        i=end
    assert i==stop and sum(bool(x) for x in offs)==9
    return [struct.pack('<16I',*arr) for arr in (offs,sizes)]
data=encode_written(doc.tes4_rec)+b''.join(g.encode() for g in doc.tops)
for r in worlds:
    for tag,raw in zip((b'OFST',b'CLSZ'),tables(data,r)):r.set_sub(tag,raw)
    r.sync()
print('changed',len(changed),'added',len(new),flush=True)
doc.save(out/esm)
saved=PluginDocument.load(out/esm)
after={r.form_id:r for r in saved.iter_records()}
assert set(after)==set(before)|{r.form_id for r in new}
assert all(encode_written(after[i])==raw for i,raw in before.items() if i not in changed)
assert all(encode_written(after[r.form_id])==encode_written(r) for r in doc.iter_records())
assert saved.tes4_rec.flags==doc.tes4_rec.flags
data=(out/esm).read_bytes()
for r in worlds:assert tables(data,r)==[get(r,'OFST'),get(r,'CLSZ')]
print('Verified',len(after),'records and',len(worlds)*9,'exterior offsets')

