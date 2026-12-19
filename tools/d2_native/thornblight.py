"""Thornblight form and shared powers. Keys are DirectInput scan codes."""
import json
from pathlib import Path
ac=Path(__file__).resolve().parents[2]
out=ac/'MadScience/plugins/ArcaneConduit/Thornblight.json'
def skill(name,key,sound,cost,delay,fx=(),model=None,impact=None,fragment=None,n=0,speed=42):
    opts=dict(school='Vitalics',material='gel',delivery='aimed' if model else 'actor',
              effects=[['Arc_MGEF_'+k,m,t] for k,m,t in fx],mod=[1,0,0,100,100],when=None,payload=None,target='actor')
    def art(k,role='Proj'):
        return 'Arc_'+role+'_Imported_d2_fx_qr_'+k if k else ''
    if model:opts['record']=[art(model),speed,40,0,art(impact,'Expl'),n,45 if n else 0,art(fragment),2 if impact else 0,8 if impact else 0]
    row=dict(name=name,key=key,sound='d2_qr_'+sound+'_mono',essence=cost,cooldown=delay)
    if fx:row['recipe']=[name,[],opts]
    return row
venom=('Decay',4,4)
slow=('Slow',30,4)
hit=('Contact',24,0)
doc=dict(enabled=True,seconds=60,shift=skill('Thornbear',82,'thornbear_neutral',12,2),form=[
 skill('Harrying Volley',79,'quill_throw',3,.34,[venom],'bear_spike','bramble','quill_shard',3),
 skill('Bristling Charge',80,'charge',8,3,[hit,slow]),
 skill('Goring Rush',81,'thornbear_attack',12,5,[hit,venom]),
 skill('Driving Spine',75,'wall',12,8,[hit,venom,slow],'bear_spike','bramble','quill_shard',2),
 skill('Bristle Burst',76,'burst',10,4,[hit,slow],'bear_spike'),
 skill('Quill Storm',77,'storm',7,.65,[('EM',12,1),venom],'spikecoat_dart','quill_shard','bear_spike',2,65),
 skill('Festering Barbs',71,'fester',9,5,[('Decay',8,6),slow])],
 shared=[
 skill('Bramble Snare',72,'quill_hit',7,3,[venom,slow],'bramble','bramble','quill_shard',4),
 skill('Cowing Roar',73,'roar',8,6,[slow,('Dazzle',10,3)]),
 skill('Sporeburst Pod',78,'nest',8,3,[('Decay',7,5),slow]),
 skill('Quillbloom',74,'burst',9,4,[hit,venom],'quill_shard','bramble','spikecoat_dart',4),
 skill('Quill Pack',55,'spikecoat_neutral',12,8),
 skill('Spring the Ambush',83,'ambush',10,15)])
for k,i in enumerate([0,1,2,4,5],2):doc['form'][i]['key']=k
out.write_text(json.dumps(doc,indent=2)+'\n')
