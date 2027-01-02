"""Local whip recipes and keywords. MadScience binds them after data load."""
from pathlib import Path
import sys, struct
root=Path(__file__).resolve().parents[4]
sys.path[:0]=[str(root/d) for d in ('PluginForge','.','ArcaneConduit/tools','SFMAG/tools')]
from pforge.container import Plugin
from pforge.forge import Forge,new_plugin,zstr
from pforge.omod import OmodData
from pforge.validate import validate
from pforge import blank
from shield_mods import costs

name='ArcaneConduit_WhipWorkbench.esm'
stage=root/'Build/Aetherguard-Whip/Data'
def u(value): return struct.pack('<I',value)

# Append within new slots only after reserving stable IDs for existing rows.
slots=[
 ('Core','Elemental core',[
 ('Ember','Ember Prism','Fire bursts on contact for 6 extra damage.','Tungsten Copper Sealant'),
 ('Rime','Rime Prism','A cryo burst deals 2 extra damage and staggers the target.','Silver Nickel Sealant'),
 ('Arc','Storm Prism','Shock deals 3 extra damage and arcs to one nearby hostile for 3.','Silver Copper Aluminum')]),
 ('Edge','Blade joints',[
 ('Breaker','Breaker Hinges','Stiffer, narrower cuts drive the target away.','Tungsten Lead Iron'),
 ('Crescent','Crescent Hinges','Wider lateral cuts. Return strikes deal 30% more damage.','Silver Tungsten Aluminum')]),
 ('Lash','Flexible links',[
 ('Snare','Snare Braid','Loose links curl farther and tug the target toward you.','Structural Nickel Copper'),
 ('Snap','Quickdraw Braid','Tighter links retract in 85 ms. Smooth tip strikes deal 25% more damage.','Aluminum Silver Sealant')])]

def build():
    p=new_plugin(masters=['Starfield.esm'],kind='small',author='Arcane Conduit',
                 description='Segmented whip workbench. Requires the matching MadScience runtime for adaptive effects.')
    f=Forge(p,plugin_name=name)
    vanilla=f.donor('WEAP','Tanto')
    handle=f.donor('OMOD','mod_Tanto_Handle_Standard')
    blade=f.donor('OMOD','mod_Tanto_Blade_Standard')
    tuning=f.donor('OMOD','mod_wep_melee_statUpgrade_None')
    assoc=handle.get(b'MNAM')
    assert assoc==blade.get(b'MNAM')==u(0x1f70b9)
    family=blank.keyword(f,'ma_Arc_Whip')
    family.set(b'TNAM',u(5))
    for part,point in zip((blade,handle,tuning),(0x2fb3c0,0x2fb3c2,0x3197c8)):
        data=OmodData.parse(part.get(b'DATA'))
        assert data.target=='TESObjectWEAP_InstanceData' and data.attach_point==point and u(point) in vanilla.get(b'APPR')
    expected={}
    for key,label,options in slots:
        ap=blank.keyword(f,'ap_Arc_Whip_'+key,attach_point=True,name=label)
        for i,(suffix,title,desc,materials) in enumerate([('Stock'+key,'Standard '+label.lower(),
                'Restore the original '+label.lower()+'.','Iron')]+options):
            effect=blank.keyword(f,'Arc_Whip_'+suffix) if i else 0x374efa
            mod=blank.part_mod(f,'mod_Arc_Whip_'+suffix,name=title,description=desc,model=None,
                               attach_point=ap,adds_keywords=(effect,))
            mod.set(b'MNAM',u(family.formid))
            co=blank.recipe(f,'co_'+mod.edid,creates=mod,workbench='WorkbenchWeaponKeyword',
                            components=tuple(costs(materials)))
            co.set(b'DESC',zstr(desc))
            expected[mod.edid]=(ap.formid,effect.formid if i else effect)
    # Append after the upgrades so existing saves keep the same part IDs.
    view=f.new('TRNS','Arc_Whip_WorkbenchView',like=0x2efd80)
    view.set(b'DATA',struct.pack('<9f',0,0,0,.18,0,-1.57079633,.72,0,0))
    stage.mkdir(parents=True,exist_ok=True)
    path=stage/name
    p.save(path)
    q=Plugin.load(path)
    assert q.kind=='small' and q.masters==['Starfield.esm']
    assert all(q.is_own(r.formid) and r.sig in (b'KYWD',b'COBJ',b'OMOD',b'TRNS') for r in q.records())
    assert q.by_edid(view.edid).get(b'DATA')==view.get(b'DATA')
    assert len(expected)==10 and len(set(r.formid for r in q.records()))==len(list(q.records()))
    for ed,(ap,kw) in expected.items():
        m=q.by_edid(ed)
        data=OmodData.parse(m.get(b'DATA'))
        assert data.target=='TESObjectWEAP_InstanceData' and data.attach_point==ap
        assert m.get(b'MNAM')==u(family.formid) and data.properties[0].code=='WKEY' and data.properties[0].raw1==u(kw)
        co=q.by_edid('co_'+ed)
        assert co.get(b'CNAM')==u(m.formid) and co.get(b'BNAM')==u(0x2ce1c0) and co.get(b'FVPA')
    errors,warnings=validate(path)
    assert not errors,errors[:5]
    print(name,'verified independent small plugin, seven upgrades, three stock options and ten recipes',warnings[:3])
    return name

if __name__=='__main__': build()
