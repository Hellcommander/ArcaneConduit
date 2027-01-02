"""CS-770A weapon workbench attachments. Local forms 750-775 in ArcaneConduit.esm."""
import struct
from pforge.container import Record, Sub
from pforge import blank
from pforge.forge import Forge,zstr
from pforge.omod import OmodData, Property

def u(n): return struct.pack('<I',n)
def require(ok,msg):
    if not ok: raise ValueError(msg)

# Costs use Starfield resources. Stock hardware can be reinstalled for one iron.
slots=[
 ('Reactor',[
 ('Flux','High Flux Reactor','Drawn reserve recharge rises from 8 to 12 per second. Generates 15% more heat.','Copper Silver Tungsten'),
 ('Economy','Efficient Inverter','Redirects cost 20 energy. Drawn reserve recharge falls to 6 per second.','Copper Nickel Silver')]),
 ('Capacitor',[
 ('Collector','Induction Collector','Stores 50% more counterattack charge per catch. Cools 20% slower.','Silver Copper Sealant'),
 ('Pulse','Pulse Discharge Bank','Pulse damage rises 30%. Base bash damage falls 10%.','Copper Tungsten Silver')]),
 ('Emitter',[
 ('Prism','Prismatic Emitter','Extends the parry window by 60 ms. Generates 12% more heat.','Silver Copper Aluminum'),
 ('Impulse','Impulse Driver','Adds 30% base bash damage. Pulse damage falls 15%.','Tungsten Iron Nickel')]),
 ('Cooling',[
 ('Radiator','Fin Array','Improves cooling by 50% outside shutdown. Block recovery takes 10% longer.','Aluminum Copper Sealant'),
 ('Quench','Quench Loop','Halves thermal shutdown to 1.5 seconds. Generates 10% more heat.','Sealant Nickel Silver')]),
 ('Armor',[
 ('Ballistic','Ballistic Shielding','Projectile block recovery takes 25% less time. Melee recovery takes 15% longer.','Lead Tungsten Iron'),
 ('Padded','Impact Padding','Melee block recovery takes 40% less time. Projectile recovery takes 10% longer.','Structural Sealant Aluminum'),
 ('Heavy','Heavy Shielding','Reduces heat generation by 25%. Block recovery takes 15% longer.','Tungsten Lead Nickel')])]
grips=['ForceExtruded','Lightweight','ExperimentalAlloy','Ergonomic','Standard','Alloy','Weighted']
def costs(materials):
    for i,m in enumerate(materials.split()):
        prefix='ResOrgCommon' if m in ('Sealant','Structural') else 'ResInorgUncommon' if m in ('Silver','Tungsten') else 'ResInorgCommon'
        yield prefix+m, (1 if len(materials.split())==1 else 3-i)

def attach(p,w):
    f=Forge(p,plugin_name='ArcaneConduit.esm')
    records=[]
    def add(rec):
        rec.touch()
        rec.formid=p.own(0x750+len(records))
        records.append(rec)
        return rec.formid
    ma=blank.keyword(f,'ma_MS_CS770A',add=False)
    ma.set(b'TNAM',u(5))
    family=add(ma)
    w.set(b'KWDA',w.get(b'KWDA')+u(family))
    w.set(b'KSIZ',u(len(w.get(b'KWDA'))//4))
    slots_raw=w.get(b'APPR')
    old=w.get(b'OBTS')
    require(w.get(b'OBTE')==u(1) and old[:4]==u(3) and len(old)==39 and
            u(0x2fb3c0) not in slots_raw,'Expected standalone shield socket layout')
    defaults=old[18:]
    for slot,rows in slots:
        ap=add(blank.keyword(f,'ap_MS_CS770A_'+slot,attach_point=True,name=slot,add=False))
        slots_raw+=u(ap)
        for j,(suffix,title,desc,recipe) in enumerate([('Stock'+slot,'Standard '+slot,'Restore factory settings for this slot.','Iron')]+rows):
            name='MS_CS770A_'+suffix
            data=OmodData(target='TESObjectWEAP_InstanceData',attach_point=ap)
            if not j:
                data.properties.append(Property('WKEY',4,2,u(0x374efa),u(0)))  # DontShowInUI
            omod=Record(b'OMOD',0,version=581,subs=[
                Sub(b'EDID',zstr(name)),Sub(b'FULL',zstr(title)),Sub(b'DESC',zstr(desc)),
                Sub(b'FLLD',u(1)),Sub(b'DATA',data.pack()),Sub(b'MNAM',u(family))])
            mid=add(omod)
            if not j: defaults+=u(mid)+bytes([0,0,1])
            co=blank.recipe(f,'co_'+name,creates=omod,workbench='WorkbenchWeaponKeyword',components=tuple(costs(recipe)),add=False)
            co.set(b'DESC',zstr(desc))
            add(co)
    require(len(records)==38,'Allocation changed')
    w.set(b'APPR',slots_raw)
    first=w.get(b'OBTS')
    subs=w.edit()
    start=next(i for i,s in enumerate(subs) if s.tag==b'OBTE')
    stop=next(i for i,s in enumerate(subs) if s.tag==b'STOP')
    require([s.tag for s in subs[start:start+4]]==[b'OBTE',b'OBTF',b'FULL',b'OBTS'],'Unexpected template header')
    subs[start:stop]=[Sub(b'OBTE',u(1)),*subs[start+1:start+3],Sub(b'OBTS',u(len(defaults)//7)+first[4:18]+defaults)]
    for rec in records:
        existing=p.by_formid(rec.formid)
        if existing:
            require(existing.to_bytes()==rec.to_bytes(),('Form conflict',rec.edid))
        else:
            require(not p.by_edid(rec.edid),rec.edid)
            p.top(rec.sig,create=True).children.append(rec)
            p.structure_changed=True
    return records

def verify(p, *, check_native_grips=False):
    f=Forge(p,plugin_name='ArcaneConduit.esm')
    w=p.by_edid('MS_CS770A')
    family=u(p.by_edid('ma_MS_CS770A').formid)
    require(family in w.get(b'KWDA') and u(0x1f70b9) in w.get(b'KWDA'),'Missing mod family')
    require(u(0x2fb3c0) not in w.get(b'APPR') and w.get(b'OBTE')==u(1),'Blade template')
    for slot,rows in slots:
        ap=p.by_edid('ap_MS_CS770A_'+slot).formid
        require(u(ap) in w.get(b'APPR'),slot)
        for suffix in ['Stock'+slot]+[x[0] for x in rows]:
            mod=p.by_edid('MS_CS770A_'+suffix)
            data=OmodData.parse(mod.get(b'DATA'))
            require(data.target=='TESObjectWEAP_InstanceData' and data.attach_point==ap and mod.get(b'MNAM')==family,suffix)
            recipe=p.by_edid('co_'+mod.edid)
            require(recipe.get(b'CNAM')==u(mod.formid) and recipe.get(b'BNAM')==u(0x2ce1c0) and recipe.get(b'FVPA'),suffix)
            require((u(mod.formid) in w.get(b'OBTS'))==suffix.startswith('Stock'),suffix)
    require(u(0x2fb3c2) in w.get(b'APPR'), 'Missing native handle socket')
    print('5 slots, 16 weapon mods and recipes verified')
    if not check_native_grips:
        return
    for grip in grips:
        mod=f.donor('OMOD','mod_Tanto_Handle_'+grip)
        co=f.donor('COBJ','co_melee_'+mod.edid)
        require(mod.get(b'MNAM') in w.get(b'KWDA') and u(OmodData.parse(mod.get(b'DATA')).attach_point) in w.get(b'APPR') and co.get(b'CNAM')==u(mod.formid),grip)
    print('5 slots, 16 weapon mods and recipes, 7 native handle options verified')

