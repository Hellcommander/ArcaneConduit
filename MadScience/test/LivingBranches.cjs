// Run with Node. Exercise the actual view's decoder, solver and edit history without a renderer.
const assert=require('node:assert/strict');
const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path');
const source=fs.readFileSync(path.resolve(__dirname,'../../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/main.js'),'utf8');
const els={},frames=Array(6).fill([[0,0,0],[[1,0,0],[0,1,0],[0,0,1]]]);
class Element {
 constructor(text='',value=''){this.textContent=text;this.value=value;this.children=[];this.style={}}
 get length(){return this.children.length}
 set selectedIndex(i){this.value=this.children[i].value}
 get selectedIndex(){return this.children.findIndex(c=>c.value===this.value)}
 replaceChildren(...items){this.children=items;this.value=items[0]?.value||''}
 append(item){this.children.push(item)}
 close(){this.open=false}
 showModal(){this.open=true}
 add(item){this.append(item)}
}
const context=vm.createContext({
 Option:Element,clearTimeout,setTimeout,console,clearInterval:()=>{},setInterval:fn=>fn,
 assert, rigs:require('../LivingModules.json').skeletons, payload:JSON.stringify([require('../LivingModules.json').modules,{}]),
 window:{addEventListener(){},hulls:{test:{frames}}},
 document:{getElementById:id=>els[id]??=new Element(),createElement:()=>new Element(),querySelector:()=>({width:960,height:720,getBoundingClientRect:()=>({width:960,height:720}),getContext(){
   return new Proxy({},{get:()=> (...args)=>{for(const n of args)if(typeof n==='number')assert(Number.isFinite(n))}})
  }})}
});
vm.runInContext(source,context);
const {Worker}=require('node:worker_threads');
const inputs=[];
context.capture=(data,report)=>inputs.push([structuredClone(data),JSON.stringify(report)]);
vm.runInContext(fs.readFileSync(path.resolve(__dirname,'../../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/hulls.js'),'utf8'),context);
vm.runInContext(fs.readFileSync(path.resolve(__dirname,'../../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer/grafts.js'),'utf8'),context);
context.window.hulls.test={frames};
vm.runInContext(`
 const fullRender=render,drawScene=draw;
 fit=()=>{};
 render=()=>{({poses,errors}=solve(rows,hull.frames,flags))};
 const open=s=>load(['0','0','test',s,'','',payload]);
 const row=(k,n)=>','+k+','+n+',0,0,0,0,0,0,100,1,0,0,0';
 const small='1,0'+row(1,0)+row(5,6);
 open(small);assert.equal(encode(),small);assert.equal(errors.length,0);
 const venomPlan='1,3,1,5,0,0,0,0,0,90,150,1,0,0,0'
                +',10000230,18,10,20,30,30,0,0,200,2,0,0,45'+row(1,7);
 open(venomPlan);assert.equal(encode(),venomPlan);assert.equal(errors.length,0);
 const mouth=poses[1],mesh=window.graftMeshes[modules[23].mesh];
 assert(mesh.faces.length>0&&mesh.vertices.some(v=>Math.abs(v[1]-.6)<.0001));
 assert.deepEqual(poses[2].base,mouth.end);
 assert(Math.hypot(...plus(launchOrigin(mouth),mul(plus(mouth.end,mul(mouth.basis[1],.4)),-1)))<.0001);
 const animated=hull.frames.slice();
 animated[5]=[[10,20,30],axes([10,20,30],0)];
 const animatedMouth=solve(rows,animated,flags).poses[1];
 assert(Math.hypot(...plus(launchOrigin(animatedMouth),mul(plus(animated[5][0],rot(animated[5][1],launchOrigin(mouth))),-1)))<.0001);
 const fork='1,0'+row(1,0)+row(3,18)+row(10100,30)+row(5,6);
 open(fork);assert.equal(encode(),fork);assert.equal(errors.length,0);
 assert(Math.abs(poses[1].end[0]+1.68)<.001&&Math.abs(poses[2].end[0]-1.68)<.001);
 open(fork+row(3,18));assert(errors.some(e=>e.includes('Outlet already occupied')));
 open('1,0'+row(1,0)+row(5,18));assert(errors[0].includes('Neural'));
 open('1,1'+row(1,0)+row(5,42));assert(errors[0].includes('Missing'));
 open('1,1'+row(1,18));assert(unknown);
 open('1,0'+row(90,0)+row(6,42));assert(poses[1].out[1][2]>.99);
 open('1,0'+row(5,0)+row(1,0)+row(3,19)+row(10100,31)+row(5,7));
 select(0);remove();assert.equal(encode(),fork);
 select(0);remove();assert(rows.every(r=>r[1]===0));
 $('undo').onclick();assert.equal(encode(),fork);
 rows[0][8]=200;rows[0][7]=90;render();
 assert(Math.abs(poses[1].end[1]+2.56)<.001);
 open(fork);
 for(let i=4;i<13;i++)add(1);
 assert(encode().startsWith('2,0'+row(1,0)+row(3,70)+row(10100,134)));
 open(encode());select(12);remove();assert(encode().startsWith(fork));
 const large='2,0'+row(1,0).repeat(63)+row(3,132);
 open(large);assert.equal(encode(),large);assert.equal(errors.length,0);
 $('installed').value='#64';installedList();
 assert.equal($('list').length,1);assert($('list').children[0].textContent.includes('#63 / 1 Neural'));
 add(1);assert.equal(rows.length,64);
 open(large+row(1,0));assert(unknown);
 open('1,0'+row(1,0));library();
 assert.equal($('category').length,new Set(catalogue.map(categoryOf)).size+1);
 $('next').onclick();assert.equal($('category').value,'Cargo');
 $('query').value='shielded cargo';filterChanged();
 assert.equal($('library').children[0].textContent,'+ Concealment organ');
 effectCaps={Cargo:2000};
 assert.equal(effectTotals(Array(10).fill(modules[31])).Cargo,2000);
 $('resetFilters').onclick();
 $('category').value='Weapons';$('origin').value='Biological';$('query').value='plasma';filterChanged();
 const results=()=>$('library').children;
 assert.equal(results().length,1);assert.equal(results()[0].textContent,'+ Plasma gland');
 $('resetFilters').onclick();$('origin').value='Mechanical';$('available').checked=true;filterChanged();
 assert(results()[0].textContent.includes('No matching'));
 parts=[{slot:1,weapon:true}];filterChanged();assert.equal(results().length,4);
 $('resetFilters').onclick();$('sort').value='ports';filterChanged();
 assert(results()[0].children[0].textContent.includes('4 outlets'));
 $('target').value='70';filterChanged();
 assert(!results().some(b=>b.textContent==='+ Heart'));
 results().find(b=>b.textContent==='+ Lens').onclick();
 assert.equal(encode(),'1,0'+row(1,0)+row(3,18));
 console.log('64 grafts, version transitions, filters and direct outlet installation passed.');
 render=fullRender;fields=draw=()=>{};
 const resources={Arc_DAV_Biomass:200,Arc_DAV_BioEnergy:100,Arc_DAV_Plasma:12,Arc_DAV_ShipPower:200};
 const dataFor=(name,plan,ctx='63|3|50|500|0|200|100|1|open',stock=resources)=>[
  '101','22',name,plan,'','stats',JSON.stringify([catalogue,stock,{Cargo:2000},rigs[name],1]),'BC1|'+ctx
 ];
 const has=(lines,s)=>lines.some(t=>t.includes(s));
 for(const name of Object.keys(window.hulls).filter(n=>n!=='test')){
  load(dataFor(name,''));
  assert.equal(errors.length,0);
  assert.equal(dockRuns.length,1);
  assert.deepEqual(dockRuns[0].origin,window.hulls[name].dock[0]);
  // Scythe's asymmetric upper shell rises above the authored socket.
  if(name==='Horn Scythe'){
   assert.equal(report.warnings.length,1);
   assert(has(report.warnings,'resting hull meets docker at 0.95 m'))
  }else assert.equal(report.warnings.length,0);
  assert(has(report.notes,'Innate gravity'));
  assert.equal(has(report.notes,'Ground driving'),['Horn Ram','Horn Scythe'].includes(name));
  load(dataFor(name,'1,0'+row(360,2)));
  assert.equal(has(report.warnings,'Single-pilot'),['Space Manta','Manta Scout','Horn Scythe'].includes(name));
 }
 load(dataFor('Horn Ram','1,0'+row(1,3),'1|0|300|500|250000|1|2|1|open'));
 assert(has(errors,'growth root missing'));assert(has(errors,'Cargo exceeds'));
 assert(has(report.warnings,'Boost'));assert($('save').disabled);
 showCheck();assert($('confirm').disabled);$('back').onclick();
 load(dataFor('Horn Ram','1,0'+row(1,0),'63|0|0|500|0|200|100|1|open'));
 const oldData=encode();add(1);
 const edited=encode();assert.notEqual(edited,oldData);
 load(dataFor('Horn Ram',oldData,'63|0|0|500|0|200|100|1|refresh',{...resources,Arc_DAV_Biomass:0}));
 assert.equal(encode(),edited);assert(has(errors,'Biomass'));
 load(dataFor('Horn Ram',oldData,'63|0|0|500|0|200|100|1|refresh'));
 assert(!has(errors,'Biomass'));assert.equal(encode(),edited);
 load(dataFor('Space Shark','1,0'+row(10000210,5)+row(1,6),'63|3|0|500|0|3|100|1|open',{...resources,Arc_DAV_Plasma:0}));
 assert(has(report.warnings,'firing line'));assert(has(report.warnings,'Plasma'));assert(has(report.notes,'surface 1 BioEnergy + 1.8 ShipPower + 1 Plasma'));
 assert(!errors.length);$('save').onclick();assert($('review').open&&!$('confirm').disabled);
 load(dataFor('Leviathan','1,0'+row(460,2),'63|0|0|500|0|200|100|1|open'));
 assert(has(report.warnings,'workstations'));
 const physical=dataFor('Space Whale','1,0'+row(10180,5));
 physical.push('W'+JSON.stringify(['Gun',{Arc_DAV_Plasma:0},false]));
 load(physical);assert(!errors.length);assert(has(report.warnings,'mount needs'));
 load(dataFor('Horn Ram','1,0'+row(1,0)));
 const t=poses[0];readings.ramp=[t.center[0]+1.25,t.center[1]];t.center[2]=1;
 assert(has(biologicalCheck({}).warnings,'boarding ramp'));
 load(dataFor('Horn Scythe',large));assert.equal(encode(),large);assert.equal(errors.length,0);
 load(dataFor('Space Manta','1,1'+row(1,0)+row(5,42)));
 assert($('save').disabled&&has(errors,'Missing outlet'));
 load(dataFor('Space Shark','1,0'+row(10000210,5),'63|3|0|500|0|200|100|1|open',{...resources,Arc_DAV_Plasma:-1}));
 assert($('save').disabled&&has(errors,'Missing ammunition'));
 const diagnostic='63|3|0|500|0|200|100|1|open|||0,0;1,3;65537,0;|';
 const live=[4,1,5,80,100,.5,.45,1,.03,.05,0,1,1,.75,1,1,1,1,1];
 load(dataFor('Space Whale','1,0'+row(350,5)+row(1,6),diagnostic+live.join('|')));
 assert(has(report.notes,'next rank at level 5'));
 assert(has(report.notes,'1 connected region by'));
 assert(has(report.warnings,'Lungs 75% · ~5 repair pulses'));
 assert(has(report.warnings,'Mutation threshold'));
 assert(has(report.warnings,'docking approach'));
 assert(has(report.notes,'largest branch'));
 assert.equal(dockRuns.length,2);
 assert(dockRuns[1].contacts.some(c=>c.key===1));
 showCheck();
 const inspectDock=$('findings').children.find(el=>el.textContent.startsWith('Inspect #1'));
 assert(inspectDock);inspectDock.onclick();
 assert.equal(dockView.index,0);drawScene();dockPlay.onclick();
 for(let i=0;i<140&&dockTimer;i++)dockTimer();
 assert.equal(dockDistance,dockView.contacts[0].distance);assert.equal(dockTimer,null);
 drawScene();dockSlider.value=6;dockSlider.oninput();assert.equal(dockDistance,6);
 dockExit.onclick();assert.equal(dockView,null);
 // A thin obstacle midway through the translation cannot fall between samples.
 const dz=[0,0,-32],half=[1,1,.01];
 assert(Math.abs(dockSweep([[0,0,13]],[],[],0,[0,0,32],half,dz)-18.99/32)<1e-8);
 assert.equal(dockSweep([[0,0,13]],[],[],0,[4,0,32],half,[-4,0,-32]),null);
 assert.equal(dockSweep([[1.1,0,13]],[],[],0,[0,0,32],half,dz),null);
 // A separate edge axis rejects this diagonal near miss despite AABB overlap.
 assert.equal(dockSweep([[.8,1.3,13],[1.3,.8,13]],[[.5,-.5,0]],[],0,[0,0,32],half,dz),null);
 load(dataFor('Space Manta','1,1'+row(590,0)+row(350,6)));
 assert(has(report.warnings,'moving mount drifts'));
 load(dataFor('Space Manta','1,1'+row(350,0),diagnostic+'GH1|0'));
 assert.equal(dockRuns.length,1);
 assert(has(report.warnings,'Docking tendril offline'));
 load(dataFor('Space Manta',''));
 const [port,basis]=hull.dock;
 const atDock=v=>plus(port,rot(basis,v));
 const savedFrames=motionFrames;
 const fake=x=>({links:[{name:'Wing_L_03',start:atDock([x,0,4]),end:atDock([x,1,4]),radius:.1}],grafts:[],label:'Stroke'});
 motionFrames=Array.from({length:32},(_,i)=>fake(i%2?8:-8));
 const testPort={index:-1,origin:port,basis};
 const testDock=[['collar',[0,0,1],[1,1,1]]];
 assert(approach(testPort,testDock,[]).contacts.some(c=>c.name==='Wing_L_03'));
 motionFrames=Array(32).fill(fake(8));
 assert(!approach(testPort,testDock,[]).contacts.some(c=>c.name==='Wing_L_03'));
 motionFrames=savedFrames;
 for(dockModel=0;dockModel<3;dockModel++){
  dockOffset=4;dockRoll=90;render();
  assert.equal(dockRuns[0].geometry.length,8);
  assert(Math.abs(dot3(dockRuns[0].basis[0],basis[0]))<.001);
 }
 dockModel=dockOffset=dockRoll=0;
 console.log('Docker meshes, species sockets, transverse motion, time of impact, alignment and offline tendrils passed.');

 for(const name of Object.keys(rigs)){
  const g=deckRoutes(name,[]);
  assert(g.start,name+' entry');
  for(const t of g.targets)assert(t.path.length,name+' '+t.name);
  if(name==='Leviathan')assert.equal(new Set(g.targets.find(t=>t.name==='Helm').path.map(p=>p.z)).size,2)
 }
 const divider={pose:{center:[0,9,11.4],basis:dockAxes},half:[4,.25,1.5],i:5};
 const blockedDeck=deckRoutes('Biometal Dragon',[divider]);
 assert(blockedDeck.hits.has(5));
 assert(!blockedDeck.targets.find(t=>t.name==='Helm').path.length);
 assert(blockedDeck.targets.find(t=>t.name==='Companion').path.length);
 divider.pose.center[2]=18;
 assert(deckRoutes('Biometal Dragon',[divider]).targets[0].path.length);
 const pair='0,0,15,0,0,0,0,3;1,0,16,800,0,0,90,0;~P,0,0,0;';
 const passage='D,400,0,0,100,20,90;';
 const isLinked=(data)=>habRoutes(data,1,{}).targets[1].path.length>0;
 assert(!isLinked(pair));assert(isLinked(pair+passage));
 assert(isLinked(pair.replace(',16,',',15,')));
 assert(!isLinked(pair+passage.replace('D','X')));
 assert(!isLinked(pair+passage+'F,350,0,0,100,200,0;'));
 const stair='0,2,15,0,0,0,0,0;65536,0,16,0,0,350,0,0;~P,-150,0,0;';
 assert(isLinked(stair));assert(!isLinked(stair.replace('0,2,','0,0,')));
 const services=habRoutes(pair+passage+'H,850,0,0,80,80,0;',1,{Galley:1,IndustrialBench:1});
 for(const name of ['Galley','IndustrialBench','Pilot seat','Heart'])assert(services.targets.find(t=>t.name===name).path.length,name);
 const divided=habRoutes(pair+'A,800,0,0,3;',1,{});
 assert.equal(divided.sources[1].name,'Crew 3');
 assert(!divided.targets[1].path.length);
 divided.route(divided.sources[1].cell);
 assert(divided.targets[1].path.length&&!divided.targets[0].path.length);
 const joined=habRoutes(pair+passage+'A,800,0,0,3;',1,{});
 joined.route(joined.sources[1].cell);
 assert(joined.targets[0].path.length);
 const keepMaps=crewMaps;crewMaps=[joined];
 const box=document.createElement('div');crewControls(box);
 const review=box.children[0],fromCrew=review.children[1],toBay=review.children[2],mapCanvas=review.children[3];
 mapCanvas.getContext=()=>document.querySelector('canvas').getContext();
 review.open=true;review.ontoggle();fromCrew.selectedIndex=1;fromCrew.onchange();
 toBay.selectedIndex=0;toBay.onchange();
 assert.equal(joined.targets[0].path[0],joined.sources[1].cell);
 crewMaps=keepMaps;
 const animals=occupants('S,800,0,0,-15,45,50,60,0,0;Z,800,0,0,32,125,160,120,0,3;B,100,0,0,32,0,0,0,0,0;');
 assert.equal(animals.length,2);
 const routeBox=document.createElement('div');
 crewControls(routeBox,[{title:'Summon',make:()=>habRoutes(pair+passage,1,{},animals[0])}]);
 const routeDetail=routeBox.children[0],create=document.createElement;
 document.createElement=tag=>tag==='canvas'?Object.assign(create(tag),{getContext:()=>document.querySelector('canvas').getContext()}):create(tag);
 routeDetail.open=true;routeDetail.ontoggle();routeDetail.ontoggle();
 assert.equal(routeDetail.children.length,4);routeDetail.children[1].onchange();
 document.createElement=create;
 const [smallPet,largePet]=animals;
 assert(smallPet.name.includes('Summon'));assert(largePet.name.includes('Xeno')&&largePet.name.includes('crew 3'));
 const returns=(data,pet)=>habRoutes(data,1,{},pet).targets[0].path.length>0;
 assert(returns(pair+passage,smallPet));assert(!returns(pair+passage,largePet));
 assert(returns(pair+passage.replace('100,20','200,20'),largePet));
 assert(!returns(pair+passage.replace('D','X'),smallPet));
 assert(!returns(pair+passage,{...smallPet,height:2.3}));
 const upstairs={...smallPet,x:0,z:3.5};
 assert(!returns(stair,upstairs));assert(returns(stair,{...upstairs,flying:true}));
 const occupant={...smallPet,x:0,y:7,z:5.4};
 assert(deckRoutes('Space Manta',[],occupant).targets[0].path.length);
 assert(!deckRoutes('Space Manta',[],{...occupant,radius:.8}).start);
 assert.equal(deckRoutes('Space Manta',[],{...occupant,z:0}),null);
 assert.equal(deckRoutes('Space Manta',[],{...occupant,x:10}),null);
 assert(occupants('B,0,0,0,15,0,0,0,0,0;')[0].estimated);
 console.log('Summons, xenos, crew deduplication, footprint, height, occupied decks and ground vs flying shaft access passed.');
 assert.equal(habRoutes('0,0;',1,{}),null);
 console.log('Crew access for all species, graft headroom, locked doors, ordinary habs, organs, service rails, furniture and ladders passed.');
 assert.equal(cabinGroups('0,0;1,0;65537,0;',3),2);
 assert.equal(cabinGroups('0,0;-128,0;-129,0;',3),1);
 assert.equal(cabinGroups('0,0;0,0;',2),null);
 live[9]=0;live[10]=1;live[5]=1.1;
 load(dataFor('Space Whale','',diagnostic.replace('1,3;','1,0;')+live.join('|')));
 assert(has(report.warnings,'2 separate clusters'));assert(has(report.warnings,'repair paused'));
 assert(has(report.warnings,'Critical instability'));
 load(dataFor('Space Manta','1,0'+row(590,0)+row(1,6)));
 assert(has(report.warnings,'wing sweep'));
 load(dataFor('Space Shark','1,0'+row(10000210,5)+row(20000220,2),undefined,{...resources,Arc_DAV_Spines:12}));
 assert.equal(errors.length,0);
 assert(has(report.notes,'BioEnergy 8.154/s'));assert(has(report.notes,'BioEnergy 2.038/s'));
 assert(has(report.notes,'Space · all emitters'));assert(has(report.notes,'Surface · all emitters'));
 assert(has(report.notes,'Plasma 1.538/s (~7.8 s)'));
 const heavyPlan='1,1'+row(1,0)+',310,6,500,0,0,0,0,0,200,1,0,0,0'+row(3,1);
 load(dataFor('Space Shark',heavyPlan,diagnostic+'GH1|100|100|100'));
 assert.equal(loadPath(1).map(step=>step[2]).join('/'),'#2/#1/Port/Core_04/Core_03/Core_02/Core_01');
 assert.equal(skeleton.root[0].mass,3480);
 assert.equal(skeleton.bone[0].mass,3565);
 assert(Math.abs(skeleton.branch[0].moment-37.09083)<.0001);
 assert(Math.abs(skeleton.branch[0].ratio-2.10510)<.0001);
 assert(has(report.warnings,'overload limits output to 48%'));
 assert.equal(efficiency(1),.48);assert.equal(efficiency(2),1);
 assert.equal(effectTotals(activeModules()).Cargo,120);
 const intact=skeleton.branch[0].ratio;
 ambient=0;render();assert(skeleton.branch[0].ratio<intact&&skeleton.branch[0].force>0);
 ambient=3;render();assert(skeleton.branch[0].ratio>intact);
 ambient=1;readings.hp[0]=50;render();
 assert.equal(skeleton.branch[0].ratio,2*intact);
 assert.equal(efficiency(1),.24);
 readings.hp[0]=100;render();assert.equal(efficiency(1),.48);
 rows[1][2]=0;render();assert(skeleton.branch[0].ratio<intact);
 readings.hp[0]=0;render();assert.equal(skeleton.bone[0].mass,85);
 assert.equal(condition[1].hp,100);assert.equal(efficiency(1),0);
 for(const [name,profile] of Object.entries(rigs)){
  const shape=window.hulls[name];
  assert.equal(JSON.stringify(profile.sockets.map(s=>s.slice(1))),JSON.stringify(shape.frames));
  load(dataFor(name,'1,1'+row(1,0)+row(310,18)+row(310,30)));
  capture(checkInput(1),report);
  assert.equal(skeleton.bone[0].mass,960);
  assert.equal(motionFrames.length,96);
  for(const frame of motionFrames){
   assert.equal(frame.links.length,profile.joints.length+2*profile.joints.filter(j=>j[0].startsWith('Wing_')).length);
   for(const link of frame.links)assert([...link.start,...link.end].every(Number.isFinite));
  }
  const sample=(idx,joint)=>motionFrames[idx].links.find(l=>l.name===joint);
  if(profile.motion==='horn'||profile.motion==='titan'){
   const foot=k=>sample(k,'Leg_L_1_03').end;
   if(profile.motion==='horn')assert.notDeepEqual(foot(0),foot(8));
   else assert.deepEqual(foot(0),foot(8));
   assert.notDeepEqual(foot(0),foot(63));
   assert(Math.hypot(...plus(sample(8,'Leg_L_1_02').end,mul(sample(8,'Leg_L_1_03').start,-1)))<.0003);
  }else assert(motionFrames[0].links.some((l,i)=>l.end.some((v,j)=>Math.abs(v-motionFrames[8].links[i].end[j])>.01)));
 }
 // Isolate one animated foot and test an edge contact under increasing load.
 load(dataFor('Horn Ram','1,1'+row(1,0)));
 const probe=motionFrames[0].links.find(l=>l.name==='Leg_L_1_03');
 const saved=poses[0].center;
 poses[0].center=probe.end;
 const contact=()=>{
  const lines=[];motionCheck(lines,[],[[.01,.01,.01]],[modules[1]]);
  return lines
 };
 assert(has(contact(),'Tripod stride'));
 assert(motionFrames[0].sweeps.some(l=>l.source.name==='Leg_L_1_03'));
 assert(!motionFrames[32].sweeps.length&&!motionFrames[64].sweeps.length);
 // A small obstacle halfway across a moving membrane misses both endpoint poses.
 const strip=y=>({name:'wing membrane',start:[-2,y,0],end:[2,y,0],radius:.25});
 const paths=[];traceLimb(strip(-1),strip(1),paths);
 assert(paths.some(p=>p.start[0]===0&&p.start[1]===-1&&p.end[1]===1));
 const stationary=[];traceLimb(strip(1),strip(1),stationary);assert.equal(stationary.length,0);
 // Relative motion catches a crossing between two clear frames, but not
 // a sibling riding the same translation or rotation.
 const frameAt=y=>({center:[0,y,0],basis:dockAxes});
 const crossing=wingTrace(strip(-1),strip(1),frameAt(1),frameAt(-1));
 assert(crossing.some(p=>p.start[0]===0&&p.start[1]===-3&&p.end[1]===1));
 assert.equal(wingTrace(strip(-1),strip(1),frameAt(-1),frameAt(1)).length,0);
 const turned={center:[0,0,0],basis:[[0,1,0],[-1,0,0],[0,0,1]]};
 assert.equal(wingTrace(strip(1),{...strip(1),start:[-1,-2,0],end:[-1,2,0]},frameAt(0),turned).length,0);
 const whale={motion:'whale',sections:new Map(),joints:[['Rear_Fluke_L',null,[0,0,0],dockAxes,[0,1,0]]]};
 const fluke=limbFrame(whale,0,1,0)[0].end;
 assert(Math.abs(fluke[0]-Math.sin(.065))<1e-6&&fluke[2]<-.1);
 skeleton.branch[0].ratio=2;
 assert(has(contact(),'0.44 m load allowance'));
 condition[0].offline=true;assert.equal(contact().length,0);
 condition[0].offline=false;poses[0].center=[500,500,500];assert.equal(contact().length,0);
 poses[0].center=saved;
 // A native missile leaves the muzzle along outlet Y. Put the animated
 // toe halfway down its path while the weapon box stays clear.
 const muzzle=poses[0].end;
 poses[0].end=plus(probe.end,mul(poses[0].out[1],-2));
 const firing=[];
 motionCheck(firing,[],[[.01,.01,.01]],[{name:'Test battery',scope:'weapon'}]);
 assert(has(firing,'firing line'));
 assert(motionFrames[0].blocked.has(0));
 poses[0].end=[500,500,500];
 motionCheck([],[],[[.01,.01,.01]],[{name:'Test battery',scope:'weapon'}]);
 assert(motionFrames.every(f=>!f.blocked.size));
 poses[0].end=muzzle;
 load(dataFor('Space Manta','1,0'+row(590,0)+row(1,6)));
 assert(has(report.warnings,'wing sweep'));
 assert(motionFrames.some(f=>f.links.some(l=>l.hit&&l.owner===0)));
 // A child follows its rotating wing without changing the saved layout.
 const restLayout=JSON.stringify(poses);
 const raised=motionFrames[8].grafts,lowered=motionFrames[24].grafts;
 assert.notDeepEqual(raised[0].end,lowered[0].end);
 assert.deepEqual(raised[1].base,raised[0].end);
 assert.deepEqual(lowered[1].base,lowered[0].end);
 const stressSeries=motionFrames.slice(0,32).map(f=>f.active[0].stress);
 assert(Math.max(...stressSeries)>Math.min(...stressSeries));
 const fixed=JSON.stringify([skeleton,condition]);
 solveSkeleton(30);solveSkeleton(-30);
 assert.equal(JSON.stringify([skeleton,condition]),fixed);
 assert.equal(JSON.stringify(poses),restLayout);
 // Opposing wings approach one another at the top of the stroke.
 load(dataFor('Space Manta','1,1'+row(590,0)+row(590,0)));
 rows[1][4]=220;rows[1][6]=180;
 condition.forEach(c=>c.output=100);
 const movingCheck=()=>{
  const warnings=[];
  motionCheck(warnings,[],[[.88,.4,.9],[.88,.4,.9]],rows.map(r=>modules[r[0]]));
  return warnings
 };
 assert(has(movingCheck(),'wing sweep'));
 const collides=idx=>motionFrames[idx].links.some(l=>l.owner!==undefined&&l.hit);
 assert(!collides(0)&&collides(8)&&!collides(24));
 condition.forEach(c=>c.output=5);
 assert(!has(movingCheck(),'wing sweep'));
 console.log('Animated wing sockets, opposing strokes and reduced output passed.');
 console.log('96 animated poses per species, leg chains, load margins, disabled grafts and wing contacts passed.');
 console.log('Skeleton profiles, native parity, damage, recovery and gravity passed.');
 console.log('Core health, repair, instability, growth, cabin links, docking, branch mass, wing sweep and emitter endurance passed.');
 const woundedPlan='1,0'+row(1,0)+row(310,6)+row(10000210,5);
 const wounds='63|3|0|500|0|200|100|1|open|||0,0;1,3;65537,0;|GH1|0|-100|45';
 load(dataFor('Space Shark',woundedPlan,wounds));
 assert(!errors.length);assert(has(report.notes,'Functional grafts · 1 / 3'));
 assert(has(report.warnings,'#1 Relay · destroyed · next repair 4 Biomass'));
 assert(has(report.warnings,'offline until parent #1'));
 assert(has(report.warnings,'45% health · 45% efficiency'));
 assert.equal(efficiency(1),0);
 assert.equal(efficiency(2),.45);
 assert(has(report.notes,'40.5 damage in space'));
 assert(has(report.notes,'16 paid pulses'));
 assert(has(report.notes,'surface 1 BioEnergy + 2 ShipPower + 1 Plasma'));
 assert(!activeModules().some(m=>m.effects?.Cargo));
 rows[1][1]=2;render();
 assert(!condition[1].offline&&activeModules().some(m=>m.effects?.Cargo));
 load(dataFor('Space Shark',woundedPlan,wounds.replace('open','refresh').replace('0|-100|45','10|100|0'),{...resources,Arc_DAV_Biomass:0}));
 assert.equal(rows[1][1],2);
 assert(has(report.warnings,'Biomass (short)'));
 assert(!has(report.notes,'all emitters'));
 assert(!errors.length);
 load(dataFor('Space Shark',woundedPlan,wounds.replace('0|-100|45','50|25|100')));
 assert.equal(strength(activeModules(),1),.5);
 assert.equal(effectTotals(activeModules()).Cargo,modules[31].effects.Cargo*.25);
 assert(has(report.notes,'1.9 ShipPower'));
 load(dataFor('Space Shark','1,1'+row(6,0)+row(310,6),diagnostic+'GH1|30|100'));
 assert.equal(efficiency(1),.3);
 assert(has(report.warnings,'support limits efficiency to 30%'));
 console.log('Destroyed parent, reattachment, offline cargo and weapons, repair forecast and refresh passed.');
 console.log('All species, innate gravity, live roots, cargo, reserves, linked ammo, muzzle, cabin, ramp, warning review and refresh passed.');
`,context);
// Drive the view-side scheduler separately from the real worker parity run.
const submitted=[];
context.Worker=class{
 constructor(){context.fake=this}
 postMessage(x){submitted.push(structuredClone(x))}
 terminate(){}
};
vm.runInContext("fullRender();fullRender();assert(checking&&$('save').disabled&&$('confirm').disabled)",context);
assert.equal(submitted.length,1);
context.fake.onmessage({data:{id:submitted[0].id}});
assert.equal(submitted.length,2);
assert(submitted[1].id>submitted[0].id);
const isolated=vm.createContext({self:{postMessage(data){context.fake.onmessage({data:structuredClone(data)})}}});
vm.runInContext(source,isolated);
isolated.self.onmessage({data:submitted[1]});
vm.runInContext("assert(!checking);assert(crewMaps.some(g=>typeof g.route==='function'));assert.equal(efficiency(1),.3)",context);
console.log('Stale reports discarded, crew maps restored and latest design validated.');
vm.runInContext("fullRender();assert(checking)",context);
context.fake.onerror();
vm.runInContext("assert(!checking&&workerFailed);assert.equal(efficiency(1),.3)",context);
console.log('Worker failure recovered through synchronous validation.');
const worker=new Worker("const {parentPort}=require('node:worker_threads');global.self={postMessage:data=>parentPort.postMessage(data)};\n"+source+"\nparentPort.on('message',data=>self.onmessage({data}));",{eval:true});
let seen=0;
worker.on('message',result=>{
 assert.equal(JSON.stringify(result.report),inputs[seen][1]);
 assert.equal(result.motionFrames.length,96);
 assert.equal(result.skeleton.bone[0].mass,960);
 if(++seen===inputs.length){worker.terminate();console.log('Threaded biological reports match all '+seen+' species.')}
});
assert.equal(inputs.length,11);
for(const [data] of inputs)worker.postMessage(data);
console.log('Branch preview, legacy save, reindexing, removal, undo, rotation and scaling passed.');
