// node LivingSkeleton.cjs path/to/living_hull_skeleton_check_.../result.json
// A successful probe command can still report a collapsed or unloaded actor.
const fs = require('node:fs');
const {steps, failed, aborted, skipped} = JSON.parse(fs.readFileSync(process.argv[2], 'utf8'));
const failures = [];
const single = process.argv.includes('--single');
const resized = process.argv.includes('--48m');
const expected = single ? ['geometry_0'] : [
 'LivingShark_Body','LivingShark_Body_Part01','LivingShark_Body_Part02','LivingShark_Body_Part03',
 'View_Front','View_Front_Part01','View_Front_Inner','View_Front_Inner_Part01',
 'Cabin_Deck','KittenPod_Membrane','Pads','Pod_Cradle','Pod_Cushion',
 ...Array.from({length:24},(_,i)=>'Cord_'+String(i).padStart(2,'0'))
];
if (failed || aborted || skipped) failures.push('Scenario incomplete or failed');
const names = ['spawn','near rest','near bend readback','near released','far rest',
 'far turned','return to near','reloaded body'];
const tail = [];
const vector = (v, n) => Array.isArray(v) && v.length === n && v.every(Number.isFinite);
const distance = (a,b) => Math.hypot(...a.map((v,i)=>v-b[i]));
for (const name of names) {
 const p = steps.find(s=>s.do === 'probe' && s.name === name)?.data?.probe;
 if (!p?.has_3d || p.root_name !== 'LivingShark_mrRigRoot') {
  failures.push(name+' missing shark');
  continue;
 }
 const bones = new Map(p.bones.map(b=>[b.name,b]));
 if (resized) {
  const scale=bones.get('LivingShark_mrRigRoot')?.s;
  if (!Number.isFinite(scale) || Math.abs(scale-2)>.01)
   failures.push(name+' expected a 48 m hull, got root scale '+scale);
  for(const l of p.leaves.filter(l=>l.name==='Cabin_Deck'||l.name.startsWith('View_Front'))) {
   if ((l.hidden || l.hidden_path)!==(l.name==='Cabin_Deck'||l.name.startsWith('View_Front_Inner')))
    failures.push(name+' incorrect outside visibility on '+l.name);
  }
 }
 const invalid = p.bones.filter(b=>!Number.isFinite(b.s) || b.s<=0 ||
  !vector(b.t,3) || !vector(b.wr,9) || distance(b.t,p.root_pos)>100 ||
  [0,3,6].some(i=>Math.abs(Math.hypot(...b.wr.slice(i,i+3))-1)>.02));
 const missing = ['Root','COM','Core_01','Tail_01','Tail_04','Living_MouthCast',
  ...['Port','Starboard','Fore','Aft','Dorsal','Ventral'].map(s=>'Growth_'+s)]
  .filter(k=>!bones.has(k));
 console.log(name, bones.size, 'nodes,', p.leaves.length, 'leaves,', invalid.length, 'invalid transforms');
 if (invalid.length) failures.push(name+' invalid '+invalid[0].name);
 if (missing.length) failures.push(name+' missing '+missing.join(', '));
 const parts = new Map(p.leaves.map(l=>[l.name.toLowerCase(),l]));
 const absent = expected.filter(n=>!parts.has(n.toLowerCase()));
 if (absent.length) failures.push(name+' missing '+absent.length+' shapes starting with '+absent[0]);
 for (const key of expected) {
  const part=parts.get(key.toLowerCase());
  if (!part) continue;
  if (!(part.world_s>0) || !vector(part.world_t,3)) failures.push(name+' invalid '+key);
  if ((single || key.startsWith('LivingShark_Body')) &&
      (part.hidden || part.hidden_path || !(part.bound_r>0) || !vector(part.bound_c,3) ||
       distance(part.bound_c,p.root_pos)>40)) failures.push(name+' hidden or displaced '+key);
 }
 // The Shark can swim or turn during the hold. Project the distal tip
 // onto the three world axes of Tail_01's parent, as stored by ModBot.
 const parent=bones.get('Core_06'),tip=bones.get('Tail_04')?.t;
 if (vector(parent?.wr,9) && vector(parent.t,3) && parent.s>0 && vector(tip,3)) {
  const delta=tip.map((x,i)=>(x-parent.t[i])/parent.s);
  tail.push([0,1,2].map(o=>delta.reduce((v,x,i)=>v+x*parent.wr[o+3*i],0)));
 }
}
if (tail.length!==names.length || !tail.every(v=>vector(v,3))) failures.push('Incomplete tail samples');
else {
 const bend=distance(tail[1],tail[2]), residual=distance(tail[1],tail[3]);
 console.log('Tail bend',bend,'m, residual after release',residual,'m');
 if (bend<.01) failures.push('No measured distal tail movement');
 if (residual>.01) failures.push('Tail did not return to rest');
}
if (failures.length) {
 console.error(failures.join('\n'));
 process.exitCode=1;
}
