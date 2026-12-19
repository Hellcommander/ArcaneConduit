"""Rebuild the three independent CS-770A Creation adapters against installed source records.
Run from the game root. Only writes the compatibility staging directory."""
from pathlib import Path
import sys,struct
sys.path[:0]=['PluginForge','.','ArcaneConduit/tools','SFMAG/tools']
from pforge.container import Plugin
mo=Path('D:/ModOrganizer/Starfield')
profile=mo/'profiles/Default'
mods=[mo/'overwrite']+[mo/'mods'/x[1:] for x in (profile/'modlist.txt').read_text(encoding='utf-8-sig').splitlines() if x.startswith('+')]+[Path('Data')]
active=[x[1:] for x in (profile/'plugins.txt').read_text(encoding='utf-8-sig').splitlines() if x.startswith('*')]
def locate(n):return next((d/n for d in mods if (d/n).is_file()),None)

import mmap
from pforge.forge import Forge,new_plugin,zstr
from pforge.container import Record,Sub
from pforge.omod import OmodData,Property
from pforge.validate import validate
from pforge import blank
out=Path('SFCoreFixes/plugins/CombatShields/compat')
out.mkdir(exist_ok=True)
ac='ArcaneConduit.esm'
base=Plugin.load(locate(ac))
def u(n):return struct.pack('<I',n)
def check(ok,why):
 if not ok:raise ValueError(why)
def read_one(buf,name,sig):
 # Avoid materializing Blacksite's half million recipes.
 i=buf.find(name.encode()+b'\0')
 check(i>=30 and buf[i-6:i-2]==b'EDID',name)
 tag,size,flags,fid=struct.unpack_from('<4sIII',buf,i-30)
 check(tag==sig and not flags&0x40000,(name,tag))
 subs=[]
 j=i-6
 while j<i-6+size:
  t,n=struct.unpack_from('<4sH',buf,j)
  subs.append(Sub(t,buf[j+6:j+6+n]))
  j+=6+n
 check(j==i-6+size,name)
 return Record(sig,fid,subs=subs)
def build(label,source,kind,rows):
 check(source in active and ac in active,source)
 name='ArcaneConduit_CS770A_'+label+'.esm'
 p=new_plugin(masters=['Starfield.esm',source,ac],kind='full',author='MadScience',description='CS-770A / '+label)
 kinds={ac:'small',source:kind}
 p.set_master_kinds(kinds)
 f=Forge(p,plugin_name=name)
 def arc(ed):return p.join(ac,base.object_id(base.by_edid(ed).formid))
 family=arc('ma_MS_CS770A')
 expected=[]
 with locate(source).open('rb') as fp,mmap.mmap(fp.fileno(),0,access=mmap.ACCESS_READ) as buf:
  for suffix,title,description,original in rows:
   ed='MS_CS770A_'+suffix
   donor=read_one(buf,original,b'OMOD')
   d=OmodData.parse(donor.get(b'DATA'))
   check(donor.formid==p.join(source,donor.formid & (0xffff if kind=='medium' else 0xffffff)),original)
   data=OmodData.parse(base.by_edid('MS_CS770A_Heavy').get(b'DATA'))
   check(not data.properties and not data.includes,ed)
   if label=='Voltaic':
    check(d.target=='TESObjectARMOR_InstanceData',original)
    keyword=read_one(buf,original.replace('mod_Legendary','HasLegendary'),b'KYWD')
    check(any(prop.code=='AKEY' and prop.raw1==u(keyword.formid) for prop in d.properties),ed)
    data.properties=[Property('WKEY',4,2,u(keyword.formid),u(0))]
    spell=read_one(buf,'Legendary_Armor_'+suffix+'_HitSpell',b'SPEL')
    check(spell.formid==p.join(source,dict(Voltaic=3,Blizzard=2071,Miasma=2078)[suffix]),ed)
    ref=keyword.formid
   else:
    check(d.target=='TESObjectWEAP_InstanceData' and d.attach_point==0x2fb3c2,original)
    data.attach_point=d.attach_point
    data.includes=[(donor.formid,0,0,1)]
    ref=donor.formid
   check(u(data.attach_point) in base.by_edid('MS_CS770A').get(b'APPR'),ed)
   mod=Record(b'OMOD',f.alloc(),version=f.version(),subs=[Sub(b'EDID',zstr(ed)),Sub(b'FULL',zstr(title)),Sub(b'DESC',zstr(description)),Sub(b'FLLD',u(1)),Sub(b'DATA',data.pack()),Sub(b'MNAM',u(family))])
   f.add(mod)
   if label=='Voltaic':
    co=blank.recipe(f,'co_'+ed,creates=mod,workbench='WorkbenchWeaponKeyword',components=(('ResInorgUncommonSilver',4),('ResInorgUncommonTungsten',3),('ResOrgCommonSealant',2)))
    co.set(b'DESC',zstr(description))
   else:
    origco=original.replace('atbb_omod_','atbb_co_').replace('kgcDoom_mod_', 'kgcDoom_co_melee_mod_')
    co0=read_one(buf,origco,b'COBJ')
    check(co0.get(b'CNAM')==u(ref) and co0.get(b'CTDA') and co0.get(b'BNAM')==u(0x2ce1c0),origco)
    # Both source files have only Starfield.esm as master. Their full / medium
    # indexes are unchanged by the additional small master ArcaneConduit.
    if label=='Blacksite':
     glob=read_one(buf,original.replace('atbb_omod_','atbb_g_'),b'GLOB')
     check(co0.get(b'CTDA')[12:16]==u(glob.formid),origco)
    co=Record(b'COBJ',f.alloc(),version=f.version(),subs=[Sub(s.tag,s.data) for s in co0.subs])
    co.set(b'EDID',zstr('co_'+ed))
    co.set(b'DESC',zstr(description))
    co.set(b'CNAM',u(mod.formid))
    f.add(co)
   expected.append((ed,ref,co.get(b'FVPA'),co.get(b'CTDA')))
 p.save(out/name)
 q=Plugin.load(out/name)
 q.set_master_kinds(kinds)
 check(q.masters==['Starfield.esm',source,ac] and len(list(q.records()))==2*len(rows),name)
 for ed,ref,cost,unlock in expected:
  mod=q.by_edid(ed)
  co=q.by_edid('co_'+ed)
  check(mod.get(b'MNAM')==u(family) and u(ref) in mod.get(b'DATA') and q.is_own(mod.formid),ed)
  check(co.get(b'CNAM')==u(mod.formid) and co.get(b'CTDA')==unlock and co.get(b'FVPA')==cost and cost,ed)
 print(name,q.masters,[(e,hex(r)) for e,r,_,_ in expected])
 errors,warnings=validate(out/name)
 print('validation',errors[:3],warnings[:3])
 check(not errors,name)
build('Blacksite','avontechblacksiteblueprints.esm','full',[
 ('AT_Guardbrace','Guardbrace III / Interceptor','Blacksite Guardbrace III. Projectile block recovery is 14% shorter.','atbb_omod_mod_Tanto_Handle_Standard_Guardbrace_40'),
 ('AT_Stonehold','Stonehold VI / Breacher','Blacksite Stonehold VI. Generates 12% less heat and adds 12% base bash damage.','atbb_omod_mod_Tanto_Handle_Weighted_Stonehold_180'),
 ('AT_Stillcore','Stillcore VII / Sentinel','Blacksite Stillcore VII. Cools 20% faster and extends parries by 20 ms.','atbb_omod_mod_Tanto_Handle_Ergonomic_Stillcore_340')])
build('Crucible','kgcdoom.esm','medium',[
 ('KGC_ForceExtruded','Crucible / Force Extruded','Melee block recovery is 25% shorter.','kgcDoom_mod_Crucible_Handle_ForceExtruded'),
 ('KGC_Weighted','Crucible / Weighted','Adds 25% base bash damage. Recovery takes 10% longer.','kgcDoom_mod_Crucible_Handle_Weighted'),
 ('KGC_Ergonomic','Crucible / Ergonomic','Extends parries by 40 ms.','kgcDoom_mod_Crucible_Handle_Ergonomic')])
build('Voltaic','voltaic_legendary_armor_effect.esm','full',[
 (n,n+' Reactive Plate','A bash with at least 12 charge releases the '+n+' armor effect on contact.','mod_Legendary_Armor_'+rank+'_'+n) for n,rank in [('Voltaic','03'),('Blizzard','02'),('Miasma','02')]])

