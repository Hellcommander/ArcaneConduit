"""Optional audit of loaded-source Blacksite data without making it a master."""
from workbench import Plugin,stage,name,root,u,OmodData
import collections, mmap, re, struct,sys
from pathlib import Path
p=Plugin.load(stage/name)
assert p.kind=='small' and p.masters==['Starfield.esm']
assert all(p.is_own(r.formid) and r.sig!=b'WEAP' for r in p.records())
owner=Plugin.load(root/'Data/ArcaneConduit.esm')
assert owner.kind=='small' and owner.masters==['Starfield.esm']
w=owner.by_edid('Arc_Weap_MagitechWhip')
assert owner.is_own(w.formid) and w.get(b'ETYP')==u(0x13f45)
binding=(root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/Aetherguard.cpp').read_text()
binding=binding.split('void BindWorkbench(',1)[1].split('Rule Resolve(',1)[0]
for edid in ('ma_Arc_Whip','ap_Arc_Whip_Core','ap_Arc_Whip_Edge','ap_Arc_Whip_Lash'):
    assert p.by_edid(edid).sig==b'KYWD' and f'local("{edid}")' in binding
for keyword in (0x2fb3c0,0x2fb3c2,0x3197c8,0x1f70b9):
    assert f'LookupByID<Key>({hex(keyword)})' in binding
code=(root/'ArcaneConduit/MadScience/plugins/ArcaneConduit/src/AdaptiveWhip.h').read_text()
path=Path(sys.argv[1]) if len(sys.argv)>1 else root/'Data/avontechblacksiteblueprints.esm'
def fields(buf,i,tag):
    sig,length,flags,form=struct.unpack_from('<4sIII',buf,i-30)
    assert sig==tag and not flags&0x40000
    at=i-6
    end=at+length
    result={}
    while at<end:
        key,n=struct.unpack_from('<4sH',buf,at)
        result[key]=buf[at+6:at+6+n]
        at+=6+n
    assert at==end
    return form,result

counts=collections.Counter()
mods={}
recipes={}
with path.open('rb') as stream,mmap.mmap(stream.fileno(),0,access=mmap.ACCESS_READ) as buf:
    for row in re.finditer(rb'atbb_(omod|co)_mod_Tanto_(Blade|Handle)_([^\0]+)\0',buf):
        if row[1]==b'co':
            _,co=fields(buf,row.start(),b'COBJ')
            if co.get(b'BNAM')==u(0x2ce1c0) and co.get(b'FVPA') and co.get(b'CTDA'):
                recipes[co[b'CNAM']]=co[b'EDID']
            continue
        fid,part=fields(buf,row.start(),b'OMOD')
        if part.get(b'MNAM')!=u(0x1f70b9): continue
        data=OmodData.parse(part[b'DATA'])
        assert data.target=='TESObjectWEAP_InstanceData'
        assert data.attach_point=={b'Blade':0x2fb3c0,b'Handle':0x2fb3c2}[row[2]]
        kind=re.search(rb'Adds (Fire|Shock|Cryo) Damage',part.get(b'DESC',b''))
        if not kind: continue
        family=row[3].split(b'_')[-2].decode()
        assert 'family=="'+family+'"' in code
        mods[u(fid)]=part[b'EDID']
        counts[kind[1].decode()]+=1
assert mods and all(recipes.get(fid)==ed.replace(b'atbb_omod_',b'atbb_co_') for fid,ed in mods.items())
print('Matching Blacksite elemental mods with original gated recipes:',len(mods),dict(counts))
print('Required masters:',p.masters)
