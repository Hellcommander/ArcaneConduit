// Run with node, optionally passing the installed designer directory and catalogue.
const fs=require('node:fs'),vm=require('node:vm'),path=require('node:path'),assert=require('node:assert/strict');
const dir=process.argv[2]||path.resolve(__dirname,'../../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/designer');
const data=JSON.parse(fs.readFileSync(process.argv[3]||path.resolve(__dirname,'../LivingModules.json'),'utf8'));
const read=file=>fs.readFileSync(path.join(dir,file),'utf8');
const els={};
class Element{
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
const context=vm.createContext({atob,btoa,assert,console,data,Option:Element,setTimeout,clearTimeout,clearInterval,setInterval:fn=>fn,
 window:{addEventListener(){}},document:{getElementById:id=>els[id]??=new Element(),createElement:()=>new Element(),
 querySelector:()=>({getContext:()=>({})})}});
for(const file of ['hulls.js','motionSkin.js','motionSurface.js','main.js'])vm.runInContext(read(file),context,{filename:file});
vm.runInContext(`
 fit=fields=draw=()=>{};
 const {intersects}=livingSurface;
 assert(intersects([-5,-5,0],[5,-5,0],[0,5,0],[1,1,1]));
 assert(!intersects([3,0,0],[0,3,0],[3,3,0],[1,1,1]));
 const skinBasis=[[1,0,0],[0,1,0],[0,0,1]];
 // The observed plane is 10 cm nearer than the rig. Verify that it alone
 // can touch the graft and that unrelated foreground pixels are discarded.
 const plane={v:new Float32Array([-1,-1,5,1,-1,5,1,1,5,-1,1,5])};
 const square={faces:[0,1,2,0,2,3]};
 const testDepth=(z,clip=[1,0,0,0,0,1,0,0,0,0,1,0])=>{
  const values=new Uint16Array(256*144);
  for(let r=68;r<76;r++)for(let x=123;x<133;x++)values[r*256+x]=Math.round(z*200);
  let bytes='',skip=0;
  const put=x=>bytes+=String.fromCharCode(x>>8,x&255);
  for(const x of values){
   if(!x){skip++;continue}
   if(skip){put(0);put(skip);skip=0}
   put(x)
  }
  if(skip){put(0);put(skip)}
  return {data:btoa(bytes),clip}
 };
 const observed=livingSurface.measured(square,plane,testDepth(4.9));
 assert(observed&&observed.mesh.faces.length===9*7*6);
 const box={center:[0,0,4.9],basis:skinBasis};
 const contact=livingSurface.contact(observed.mesh,observed.pose,box,[.02,.02,.02]);
 assert(contact&&contact.triangle.every(p=>Math.abs(p[2]-4.9)<.001));
 assert(!livingSurface.contact(observed.mesh,observed.pose,{...box,center:[0,0,5]},[.02,.02,.02]));
 assert(!livingSurface.measured(square,plane,testDepth(3)));
 assert(!livingSurface.measured(square,plane,testDepth(5,Array(12).fill(0))));
 assert(!livingSurface.measured(square,plane,{...testDepth(5),data:'AAA='}));
 console.log('Visible depth displacement, clipped surface, occluder and invalid packets passed.');
 for(const [name,profile] of Object.entries(data.skeletons)){
  const init=Date.now();
  load(['101','22',name,'1,1,1,0,0,0,0,0,0,0,100,1,0,0,0','','',JSON.stringify([data.modules,{}, {},profile,1]),'BC1|63|3|50|500|0|200|100|1|open']);
  assert(report.notes.some(s=>s.includes('moving render triangles')),name);
  const skin=livingSurface.get(name,rig);
  assert.equal(skin.poses.length,96);
  assert(motionFrames.every(f=>f.skinPreview.length>0&&f.skinPreview.every(Number.isFinite)));
  if(name==='Horn Ram'&&typeof checkInput==='function')globalThis.workerFixture=checkInput(1);
  const first=skin.poses[0],next=skin.poses[8];
  assert(first.v.every(Number.isFinite));
  assert(skin.faces.every(i=>i*3<first.v.length));
  let best=-1,offset=0;
  for(let i=0;i<skin.xyz.length;i+=3){
   const d=Math.hypot(first.v[i]-next.v[i],first.v[i+1]-next.v[i+1],first.v[i+2]-next.v[i+2]);
   if(d>best){best=d;offset=i}
  }
  assert(best>.001,name);
  const target={center:Array.from(first.v.slice(offset,offset+3)),basis:skinBasis};
  assert(livingSurface.contact(skin,first,target,[.001,.001,.001]));
  const save=poses[0];poses[0]={...save,...target};
  const lines=[];
  motionCheck(lines,[],[[.001,.001,.001]],[modules[1]]);
  assert(lines.some(x=>x.includes('mesh enters')),name);
  assert(motionFrames[0].contacts.length);
  // Independently reconstruct one moving vertex from its joint palette.
  const expected=[0,0,0],v0=skin.xyz.slice(offset,offset+3);
  let total=0;
  for(let k=0;k<4;k++){
   const j=offset/3*4+k,w=skin.weights[j],id=skin.ids[j];
   if(!w)continue;
   const m=rig.motionCache[8].transforms.get(skin.names[id-1]);
   const moved=id?plus(m.start,rot(m.delta,subtract(v0,m.origin))):v0;
   for(let c=0;c<3;c++)expected[c]+=w*moved[c];
   total+=w
  }
  assert(expected.every((x,k)=>Math.abs(x/total-next.v[offset+k])<.0001));
  poses[0].center=[500,500,500];
  poses[0].out=skinBasis;
  poses[0].end=plus(target.center,[0,-2,0]);
  const muzzle=[];
  motionCheck(muzzle,[],[[.001,.001,.001]],[{scope:'weapon',name:'Battery'}]);
  assert(motionFrames[0].blocked.has(0)&&motionFrames[0].contacts.length);
  assert(muzzle.some(s=>s.includes('mesh crosses')));
  poses[0].end=[500,500,500];
  motionCheck([],[],[[.001,.001,.001]],[modules[1]]);
  assert(motionFrames.every(f=>!f.contacts.length));
  // Encode synthetic native packets in deliberately reversed palette order.
  const packed=(v,m)=>[...v.map(x=>Math.round(1000*x)),...m.flat().map(x=>Math.round(100000*x))];
  const joints=rig.joints.slice().reverse();
  const encodePose=k=>joints.flatMap(([n,,,basis])=>{
   const m=rig.motionCache[k].transforms.get(n);
   return packed(m.start,compose(m.delta,basis))
  });
  const packet={species:name.replaceAll(' ',''),names:joints.map(j=>j[0]),
   frames:[[2,70,0,100,0,45,100,encodePose(0)],[1,0,55,25,10,45,100,encodePose(8)]]};
  rig.live=packet;
  const captured=livingSurface.captures(name,rig);
  assert.equal(captured.length,2);
  assert(!captured[0].full);
  const views=[{index:1,...testDepth(4.9)},{index:0,...testDepth(5)}];
  const paired=livingSurface.captures(name,{...rig,live:{...packet,views}});
  assert.equal(paired[0].depth,views[1]);
  assert.equal(paired[1].depth,views[0]);
  // Invert each exported inverse bind for an independent rest-pose packet.
  const complete=motionSkins[name].complete;
  const bind=new Float32Array(Uint8Array.from(atob(complete.bind),c=>c.charCodeAt(0)).buffer);
  const names=[...new Set([...complete.names,...packet.names])].reverse();
  const raw=names.flatMap(n=>{
   const i=complete.names.indexOf(n);
   if(i<0)return packed(...rig.joints.find(j=>j[0]===n).slice(2,4));
   const m=[0,1,2].map(k=>[0,3,6].map(j=>bind[12*i+k+j]));
   return packed(rot(m,Array.from(bind.slice(12*i+9,12*i+12),x=>-x)),m)
  });
  const whole=values=>livingSurface.captures(name,{...rig,live:{...packet,names,frames:[[0,0,0,0,0,100,100,values]]}})[0];
  const fullPose=whole(raw);
  assert(fullPose.full.faces.length>skin.faces.length);
  const rest=livingSurface.pose(fullPose.full,-1,fullPose.palette);
  assert(rest.v.every((x,i)=>Math.abs(x-fullPose.full.xyz[i])<.003),name+' full bind');
  const back=fullPose.full.faces.at(-1)*3;
  const rear={center:Array.from(rest.v.slice(back,back+3)),basis:skinBasis};
  assert(livingSurface.contact(fullPose.full,rest,rear,[.001,.001,.001]));
  const broken=raw.slice(),core=names.findIndex(n=>!packet.names.includes(n));
  broken.fill(0,core*12+3,core*12+12);
  assert(!whole(broken));
  // Move only non-limb influences. Vertices at the shoulder/hip blend
  // must follow their exact secondary weight, even with no depth map.
  const shifted=raw.slice(),support=complete.names.map(n=>!packet.names.includes(n));
  names.forEach((n,i)=>{if(!packet.names.includes(n))shifted[12*i+2]+=500});
  const shiftedPose=whole(shifted);
  const flex=livingSurface.pose(shiftedPose.full,-1,shiftedPose.palette);
  const fullMesh=fullPose.full;
  let affected=0,mixed=0;
  for(let i=0,j=0;i<rest.v.length;i+=3,j+=4){
   let sum=0,part=0;
   for(let k=j;k<j+4;k++){
    sum+=fullMesh.weights[k];
    if(support[fullMesh.ids[k]-1])part+=fullMesh.weights[k]
   }
   assert(Math.abs(flex.v[i+2]-rest.v[i+2]-.5*part/sum)<.00001);
   if(part)affected++;
   if(part&&part<sum)mixed++
  }
  assert(affected>0,name+' has no supporting influences');
  console.log(name,fullMesh.faces.length/3,'complete triangles,',mixed,'mixed vertices');
  rig.live={...packet,names,frames:[[2,70,0,100,0,45,100,shifted]]};
  motionCheck([],[],[[.001,.001,.001]],[modules[1]]);
  assert.equal(motionFrames.length,97);
  assert.equal(motionFrames[96].skinPreview[2],flex.v[3*fullMesh.faces[0]+2]);
  rig.live=packet;
  assert(!livingSurface.contact(fullPose.full,rest,{...rear,center:[500,500,500]},[1,1,1]));
  const invalid=packet.frames[0][7].slice();
  for(const bad of [4.010937816542828e30,0]){
   if(bad)invalid[0]=bad;
   else{invalid[0]=0;invalid.fill(0,3,12)}
   const live={...packet,frames:[[2,70,0,100,0,45,100,invalid]],depth:{index:0,...testDepth(5)}};
   assert.equal(livingSurface.captures(name,{...rig,live}).length,0);
  }
  const v= livingSurface.pose(skin,-1,captured[1].transforms).v;
  assert(v.every((x,k)=>Math.abs(x-next.v[k])<.005),name+' pose mismatch');
  assert.equal(livingSurface.captures(name,{...rig,live:{...packet,species:'Wrong'}}).length,0);
  assert.equal(livingSurface.captures(name,{...rig,live:{...packet,names:[]}}).length,0);
  poses[0]={...save,...target};
  const replay=[];
  motionCheck(replay,[],[[.001,.001,.001]],[modules[1]]);
  assert.equal(motionFrames.length,98);
  assert(motionFrames[96].contacts.length&&replay.some(s=>s.includes('Recorded damage')));
  assert(motionFrames[97].label.includes('transition'));
  packet.names.push(...sockets.map(n=>'Growth_'+n));
  for(const row of packet.frames)row[7].push(...rig.sockets.flatMap(([,p,m])=>packed(plus(p,[1,0,0]),m)));
  motionCheck([],[],[[.001,.001,.001]],[modules[1]]);
  assert(Math.abs(motionFrames[96].grafts[0].center[0]-save.center[0]-1)<.002);
  assert.equal(skin.poses.length,96);
  stepCapture();assert(playing&&holdCapture&&motionIndex===96);
  stepCapture();assert.equal(motionIndex,97);
  stepCapture();assert.equal(motionIndex,96);
  motionButton.onclick();assert(!playing&&!holdCapture);
  const replayFrame=motionFrames[96];
  const route=loadPath(0,replayFrame.model,replayFrame.grafts,replayFrame.anchors);
  assert.deepEqual(route[0][0],replayFrame.grafts[0].center);
  assert.deepEqual(route[1][0],replayFrame.anchors[0][0]);
  if(name==='Space Manta'){
   // One recorded socket moves into the muzzle, then moves clear.
   rows.push(rows[0].slice());rows[1][1]=1;
   condition=graftCondition();skeleton=solveSkeleton();
   poses=solve(rows,hull.frames,flags).poses;
   const offset=joints.length*12;
   const h=modules[1].growthNodes.outlet;
   packet.frames.forEach((row,k)=>{
    row[7].splice(offset,24,...packed([150,0,0],skinBasis),...packed([150+k*20,2*h+1,0],skinBasis))
   });
   const log=[],items=[{name:'Battery',scope:'weapon'},modules[1]];
   motionCheck(log,[],[[.1,.1,.1],[.1,.1,.1]],items);
   assert(motionFrames[96].blocked.has(0)&&motionFrames[96].obstacles.has(1));
   assert(!motionFrames[97].blocked.has(0)&&!motionFrames[97].obstacles.size);
   assert(log.some(x=>x.includes('graft #2 enters')));
   assert(motionFrames[96].loads[0]>0);
   condition[1].offline=true;
   motionCheck([],[],[[.1,.1,.1],[.1,.1,.1]],items);
   assert(!motionFrames[96].blocked.has(0))
  }
  console.log(name,skin.faces.length/3,'triangles',Date.now()-init,'ms')
 }
`,context);
if(context.workerFixture){
 const worker=vm.createContext({self:{},atob,console});
 worker.importScripts=(...files)=>files.forEach(file=>vm.runInContext(read(file),worker));
 vm.runInContext(read('main.js'),worker);
 const result=vm.runInContext('evaluateDesign',worker)(structuredClone(context.workerFixture));
 assert(result.report.notes.some(s=>s.includes('moving render triangles')));
 assert.equal(structuredClone(result.motionFrames).length,98);
 console.log('Worker loaded the animated skin and returned 96 preview and two fixture frames.');
}
