// node LivingSurfaceCamera.cjs path/to/result.json path/to/that/run/MadScience.log
const fs=require('node:fs');
const r=JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
const errors=[];
function check(value,why){if(!value)errors.push(why)}
const get=name=>r.steps.find(s=>s.name===name)?.data?.probe;
const body=get('exterior')?.form;
check(!r.failed&&!r.skipped&&!r.aborted,'Scenario incomplete');
for(const step of r.steps.filter(s=>s.do==='call'))console.log(step.name,step.data?.value);
for(const [name,inCabin] of Object.entries({exterior:false,inside:true,drive:false,turned:false,cockpit:true,outside_again:false})){
 const p=get(name),pilot=get(name+' pilot');
 if(!p?.has_3d || !pilot?.pos){errors.push(name+' missing actor or pilot');continue}
 check(p.form===body&&p.root_name==='LivingShark_mrRigRoot',name+' changed Shark');
 const panes=p.leaves.filter(x=>x.name.startsWith('View_Front')||x.name==='Cabin_Deck');
 check(panes.length===5,name+' incomplete cabin');
 for(const l of panes){
  const inside=l.name==='Cabin_Deck'||l.name.startsWith('View_Front_Inner');
  check(Boolean(l.hidden||l.hidden_path)===(inside!==inCabin),name+' wrong visibility '+l.name);
 }
 const [x,y,z]=pilot.pos.map((v,i)=>v-p.pos[i]);
 const c=Math.cos(p.angle_z),s=Math.sin(p.angle_z);
 const local=[x*c-y*s,x*s+y*c,z];
 console.log(name,p.form,p.angle[2].toFixed(1),local.map(x=>x.toFixed(2)),panes.filter(l=>!l.hidden&&!l.hidden_path).map(l=>l.name));
 if(name!=='exterior')check(Math.hypot(local[0]+2.9,local[1]-7.1,local[2]-9.35)<1,name+' pilot off helm');
}
const delta=get('turned')?.angle_z-get('drive')?.angle_z;
check(Math.abs(Math.atan2(Math.sin(delta),Math.cos(delta))*180/Math.PI-35)<3,'Did not steer 35 degrees');
const log=fs.readFileSync(process.argv[3],'utf8');
const entries=log.split(/\r?\n/).filter(l=>l.includes('native surface flight camera body=')&&body&&l.toLowerCase().includes(body.toLowerCase().replace(/^0x/,'')));
console.log(entries);
check(entries.length>=2,'Native flight entry and re-entry not confirmed');
check(!log.includes('native surface view unavailable'),'Camera fell back to chase');
if(errors.length){console.error(errors.join('\n'));process.exitCode=1}

