"use strict";
const sockets=["Port","Starboard","Dorsal","Ventral","Aft","Fore"];
let catalogue=[],modules={},types=[],colors=[],balances={},parts=[],original=[],unknown=false;
const notes=["Structural growth","Weapon power −10%","Travel speed +10%","Gun +3 · bite +0.6","Boost cost −3","Recovery heart +10%"];
const hues=["#d0dbe0","#f9c273","#77e5d1","#f48688","#94bbff","#ca9af2"];
const linked=m=>m.source!=='none';
const sources=m=>parts.filter(p=>p && (m.source!=='weapon'||p.weapon));
const vacant=m=>sources(m).find(p=>!rows.some(r=>r[14]===p.slot))?.slot||0;
let effectCaps={};
const effectName=k=>k.replace(/([a-z])([A-Z])/g,'$1 $2').replace('Mult','multiplier');
const effectText=(key,value)=>{
 const name=effectName(key);
 if(/Bench$|Galley$|ResearchStation$/.test(key))return name+' · cabin station';
 const pulse=/Recovery$|^Cabin/.test(key);
 return name+' +'+Number(value.toFixed(3))+(pulse?' / 5s':'')
};
const traits=m=>[...m.traits.map(t=>notes[t]),...Object.entries(m.effects||{}).map(([k,v])=>effectText(k,v))].join(' · ')||notes[0];
function effectTotals(items){
 const result={};
 for(const m of items)for(const [key,n] of Object.entries(m.effects||{}))
  result[key]=Math.min(effectCaps[key]??Infinity,(result[key]||0)+Math.round(Math.round(n*1000)*(m.rate??1))/1000);
 return result
}
const shortName=n=>n.replace(/^Arc_DAV_/,'');
const freeGroup=()=>[1,2,3].find(i=>!rows.some(r=>modules[r[0]].scope==='emitter'&&r[15]===i))||0;
const shotColor={plasma:'#66dfff',venom:'#a2ef61',boneSpike:'#ffe1ac'};
function operating(items){
 const totals={};
 for(const m of items)for(const [action,resources] of Object.entries(m.use||{})){
  const sum=totals[action]??={};
  for(const [key,n] of Object.entries(resources))sum[key]=(sum[key]||0)+n
 }
 return totals
}
function perUse(totals,relays){
 const lines=[];
 for(const [action,charges] of Object.entries(totals)){
  const cost=scale=>Object.entries(charges).map(([key,n])=>{
   const discount=key==='Arc_DAV_ShipPower'&&action!=='boost'?1-.1*relays:1;
   return Number((n*discount*scale).toFixed(3))+' '+shortName(key)
  }).join(' + ');
  if(action==='shot')lines.push('Space shot +'+cost(1),'Planet shot +'+cost(.25));
  if(action==='bite')lines.push('Bite +'+cost(.25));
  if(action==='boost')lines.push('Boost +'+cost(1))
 }
 return lines.join('\n')
}
const categoryOf=m=>typeof m.category==='string'&&m.category.trim()?m.category.trim():'Other';
const portCount=m=>1+(m.growthNodes.branches?.length||0);
function resetFilters(){
 const categories=$('category');
 categories.replaceChildren(new Option('All categories',''));
 for(const name of [...new Set(catalogue.map(categoryOf))].sort())categories.add(new Option(name,name));
 for(const key of ['query','origin','sort','target'])$(key).value='';
 $('available').checked=false;
}
function sourceIssue(m){
 if(linked(m)&&!vacant(m))return m.source==='weapon'?'Needs a free weapon':'Needs a free part';
 if(m.scope==='emitter'){
  if(rows.some(r=>r[0]===m.id))return 'Already installed';
  if(!freeGroup())return 'Needs a firing group';
 }
 return '';
}
function browse({category,origin,query,sort,available,node}){
 const words=query.toLowerCase().trim().split(/\s+/);
 const found=catalogue.filter(m=>{
  if(category&&categoryOf(m)!==category||origin&&origin!==m.origin||available&&sourceIssue(m))return false;
  if(node!==null){
   const port=outletAt(poses,node);
   if(!port||(!(flags&1)&&(!accepts(m,port.type)||!m.roots.includes(poses[parentOf(node)].root)||rows.some(r=>r[1]===node))))return false;
  }
  const text=[m.name,categoryOf(m),m.origin,m.source,traits(m),m.projectile?.type,
   ...Object.keys(m.install),...Object.keys(m.ammo||{}),...Object.values(m.use||{}).flatMap(Object.keys),
   ...(m.growthNodes.accepts||[]),...(m.growthNodes.branches||[]).map(b=>b.type)].join(' ').toLowerCase();
  return words.every(w=>text.includes(w))
 });
 if(sort==='name')found.sort((a,b)=>a.name.localeCompare(b.name));
 if(sort==='ports')found.sort((a,b)=>portCount(b)-portCount(a));
 return found
}
function library(){
 const target=$('target'),prior=target.value;
 target.replaceChildren(new Option('Attach to hull',''));
 if(at>=0)for(const [id,p] of poses[at].ports){
  const n=socketId(at,id),busy=rows.some(r=>r[1]===n);
  const option=new Option('#'+(at+1)+' / '+id+' · '+p.type+(busy?' · used':''),String(n));
  option.disabled=busy&&!(flags&1);target.add(option);
  if(!option.disabled&&String(n)===prior)target.value=prior;
 }
 const node=target.value===''?null:Number(target.value);
 const found=browse({category:$('category').value,origin:$('origin').value,query:$('query').value,
  sort:$('sort').value,available:$('available').checked,node});
 const box=$('library'),scroll=box.scrollTop;box.replaceChildren();
 $('matches').textContent=found.length+' / '+catalogue.length;
 if(!found.length){
  const hint=document.createElement('p');hint.textContent='No matching modules. Clear filters or choose another outlet.';box.append(hint)
 }
 for(const m of found){
  const b=button('+ '+m.name,()=>add(m.id,node)),s=document.createElement('span');
  const cost=Object.entries(m.install).map(([k,v])=>v+' '+shortName(k)).join(' + ')||'Free';
  const issue=sourceIssue(m);
  b.style.color=colors[m.id];b.title=[categoryOf(m),traits(m),perUse(operating([m]),0),issue].filter(Boolean).join('\n');
  b.disabled=rows.length>=capacity||!!issue;
  s.textContent=m.origin+' · '+portCount(m)+' outlets · '+(issue||cost);
  b.append(s);box.append(b)
 }
 box.scrollTop=scroll
}
function bill(){
 const credit=original.slice(),cost={};
 for(const [index,r] of rows.entries()){
  const start=errors.length;
  const m=modules[r[0]],slot=r[14]||0;
  if(m.scope==='emitter'){
   if(rows.filter(a=>a[0]===r[0]).length>1)errors.push('Only one '+m.name+' per creature');
   if(!r[15]||r[15]>3||rows.filter(a=>modules[a[0]].scope==='emitter'&&a[15]===r[15]).length>1)
    errors.push('Choose a separate firing group for each natural emitter');
   for(const key of Object.keys(m.ammo))if(!(balances[key]>=0))errors.push('Missing ammunition: '+shortName(key))
  }
  if(linked(m)&&(!sources(m).some(p=>p.slot===slot)||rows.filter(a=>a[14]===slot).length>1))
   errors.push('Choose an unused installed '+(m.source==='weapon'?'weapon':'part')+' for '+m.name);
  if(m.scope==='weapon'&&slot){
   const source=parts[slot-1];
   if(source?.manual&&!r[15])errors.push('Choose a surface group for mount #'+slot);
   for(const key of Object.keys(m.ammo||{}))if(!(source?.ammo?.[key]>=0))errors.push('Missing ammunition: '+shortName(key));
  }
  for(let e=start;e<errors.length;e++)errors[e]='#'+(index+1)+' '+m.name+' · '+errors[e];
  const i=credit.findIndex(a=>a[0]===r[0]&&a[14]===slot);
  if(i>=0){credit.splice(i,1);continue}
  for(const [key,v] of Object.entries(m.install))cost[key]=(cost[key]||0)+v
 }
 for(const [key,n] of Object.entries(cost)){
  if(!(balances[key]>=0))errors.push(shortName(key)+' unavailable for installation');
  else if(balances[key]<n)errors.push(shortName(key)+' · need '+n+', have '+balances[key].toFixed(1)+' · refresh after recharge');
 }
 $('bill').textContent=Object.entries(balances).map(([key,v])=>{
  const amount=cost[key]||0;
  return shortName(key)+'   '+Number(amount.toFixed(2))+' / '+(v<0?'unavailable':Math.floor(v))
 }).join('\n')||'No cost'
 const items=activeModules(),totals=operating(items.filter(m=>!m.scope||m.scope==='vessel'));
 for(const m of items.filter(m=>m.scope==='weapon'||m.scope==='emitter'))for(const k of Object.keys(m.use?.shot||{})){
  if(!(balances[k]>=0))errors.push('Missing weapon reserve: '+shortName(k))
 }
 for(const charges of Object.values(totals))for(const key of Object.keys(charges)){
  if(!(balances[key]>=0))errors.push('Missing module resource: '+shortName(key))
 }
 const use=perUse(totals,strength(items,1));
 if(use)$('bill').textContent+='\n\nMODULE USE\n'+use;
 return cost
}
const tint=r=>[colors[r[0]],'#74d4ff','#ff8148','#70ef83'][r[13]||0];
const rad=Math.PI/180;
const plus=(a,b)=>a.map((n,i)=>n+b[i]), mul=(v,n)=>v.map(x=>x*n);
const rot=(m,v)=>m.map((_,i)=>m[0][i]*v[0]+m[1][i]*v[1]+m[2][i]*v[2]);
const compose=(m,b)=>b.map(v=>rot(m,v));
function axes(r,i){
 const [x,y,z]=r.slice(i,i+3).map(n=>n*rad);
 const [a,b,c]=[x,y,z].map(Math.cos),[d,e,f]=[x,y,z].map(Math.sin);
 return [[c*b,f*b,-e],[c*e*d-f*a,f*e*d+c*a,b*d],[c*e*a+f*d,f*e*a-c*d,b*a]];
}
// The editor always uses the larger stride. Only the wire format varies.
const legacy=12,capacity=64;
const parentOf=n=>(n-6)%capacity;
const socketId=(parent,id)=>6+parent+capacity*id;
const branchOf=n=>Math.floor((n-6)/capacity);
const convertSocket=(n,from,to)=>n<6?n:6+(n-6)%from+to*Math.floor((n-6)/from);
const accepts=(m,type)=>!m.growthNodes.accepts||type==='Universal'||m.growthNodes.accepts.some(t=>t==='Universal'||t===type);
function outlets(t,r){
 const result=new Map([[0,{type:'Universal',point:t.end,basis:t.out}]]);
 for(const b of modules[r[0]].growthNodes.branches||[]){
  result.set(b.id,{type:b.type,point:plus(t.center,rot(t.basis,mul(b.position,r[8]/100))),basis:compose(t.out,axes(b.rotation,0))});
 }
 return result;
}
const outletAt=(poses,n)=>poses[parentOf(n)]?.ports.get(branchOf(n));
const meshPoint=(pose,scale,point)=>plus(pose.center,rot(pose.basis,mul(point,scale)));
const launchOrigin=pose=>pose.muzzle??pose.end;
function solve(rows,frames,flags,stroke=0){
 let poses=[],errors=[],used=new Set();
 rows.forEach((r,i)=>{
  const firstIssue=errors.length;
  const [kind,node]=r,parent=poses[parentOf(node)],root=parent?parent.root:node;
  const port=outletAt(poses,node);
  if(node>=6&&!port)errors.push('Missing outlet on graft #'+(parentOf(node)+1)+' · choose another attachment');
  const [base,m]=port?[port.point,port.basis]:parent?[parent.end,parent.out]:frames[root];
  const h=modules[kind].growthNodes.outlet*r[8]/100,p=[0,-h,h][r[9]];
  let basis=compose(m,axes(r,5));
  let center=plus(plus(base,rot(m,[r[2]/100,r[3]/100+h+p,r[4]/100])),rot(basis,[0,-p,0]));
  // Keep the inboard hinge fixed. Rebuild all descendant sockets in the
  // moving frame so the displayed geometry and collision boxes agree.
  if(stroke&&modules[kind].id===59&&!condition[i].offline){
   const hinge=plus(center,mul(basis[1],-h));
   const moving=compose(basis,axes([stroke*efficiency(i),0,0],0));
   center=plus(hinge,mul(moving[1],h));
   basis=moving
  }
  const end=plus(center,rot(basis,[0,h,0]));
  poses.push({center,basis,end,out:compose(basis,axes(r,10)),base,m,root,h});
  if(modules[kind].muzzle)poses[i].muzzle=meshPoint(poses[i],r[8]/100,modules[kind].muzzle);
  poses[i].ports=outlets(poses[i],r);
  if(!(flags&1)){
   if(port&&!accepts(modules[kind],port.type))errors.push(types[kind]+' cannot connect to '+port.type);
   if(parent&&used.has(node))errors.push('Outlet already occupied');
   if(!modules[kind].roots.includes(root))errors.push(types[kind]+' requires '+modules[kind].roots.map(i=>sockets[i]).join(', '));
  }
  if(!(flags&2)&&r.slice(10,13).some(Boolean))errors.push('Enable node rotation or reset node angles');
  if(modules[kind].rigid&&(r[8]!==100||r.slice(5,8).some(n=>n%90)))errors.push(types[kind]+' requires 90° steps and fixed scale');
  for(let e=firstIssue;e<errors.length;e++)errors[e]='#'+(i+1)+' '+types[kind]+' · '+errors[e];
  used.add(node);
 });
 return {poses,errors};
}
const workerMode=typeof document==='undefined',environment=workerMode?{}:window,billLabel={};
const $=id=>workerMode?billLabel:document.getElementById(id);
const canvas=workerMode?null:document.querySelector("canvas"),ctx=canvas?.getContext("2d");
let opts={angle:15,offset:10,deck:50,maxOffset:500,maxScale:400,toggle:'H',x:'#fe8584',y:'#7de2b6',z:'#87b7ff'};
if(!workerMode)try{Object.assign(opts,JSON.parse(localStorage.getItem('livingTools')||'{}'))}catch{}
let rows=[],flags=0,selected=new Set(),at=-1,history=[],future=[],locks=[false,false,false],clip=null;
let hull,ticket,poses=[],errors=[],picks=[],handles=[],deck=0,slice=false,hidden=false,drag=null;
let yaw=-.44,pitch=.65,zoom=1,pan=[0,0],origin=[0,0,0],unit=1;
const bridge=!workerMode&&!!(window.osfui&&osfui.available());
const snapshot=()=>JSON.stringify([rows,flags,at,[...selected]]);
function restore(s){let ids;[rows,flags,at,ids]=JSON.parse(s);selected=new Set(ids);render()}
function change(fn){let old=snapshot();fn();if(snapshot()!==old){history.push(old);if(history.length>80)history.shift();future=[]}render()}
function select(i,multi=false){
 if(!multi)selected.clear();
 if(multi&&selected.has(i))selected.delete(i);else if(i>=0)selected.add(i);
 at=[...selected].pop()??-1;render()
}
function encode(){
 const version=rows.length<=legacy?1:2;
 return rows.length?[version,flags,...rows.flatMap(r=>[
  r[0]<=6?r[0]+10*r[13]:10000000*r[15]+10000*r[14]+10*r[0]+r[13],
  convertSocket(r[1],capacity,version===1?legacy:capacity),...r.slice(2,13)
 ])].join(','):''
}
let rig=null,ambient=1,skeleton=null,readings=null,report={warnings:[],notes:[]},refreshTimeout,condition=[];
const efficiency=i=>(condition[i]?.output??100)/100;
const activeModules=()=>rows.flatMap((r,i)=>{
 const rate=efficiency(i),m=modules[r[0]];
 return rate?[{...m,rate}]:[]
});
const strength=(items,k)=>Math.min(2,items.reduce((total,m)=>total+(m.traits.includes(k)?m.rate:0),0));
// Mirror GraftHealth::align. A refit can reorder duplicates and replace parents.
function graftCondition(){
 const hp=readings?.hp;
 const used=new Set(),result=[];
 const valid=hp?.length===original.length&&hp.every(v=>Number.isInteger(v)&&Math.abs(v)<=100);
 if(valid){
  for(const exact of [true,false])rows.forEach((r,i)=>{
   if(result[i])return;
   const j=original.findIndex((a,k)=>!used.has(k)&&a[0]===r[0]&&(a[14]||0)===(r[14]||0)&&
    (!exact||a.slice(1,13).every((v,n)=>v===r[n+1])));
   if(j>=0){used.add(j);result[i]={hp:Math.abs(hp[j])}}
  })
 }
 rows.forEach((r,i)=>{
  const part=result[i]??={hp:100,unmeasured:!valid};
  part.parent=r[1]>=6?parentOf(r[1]):-1;
  part.unsupported=!!result[part.parent]?.offline;
  part.offline=!part.hp||part.unsupported;
  const m=modules[r[0]];
  part.support=result[part.parent]?.support??100;
  part.output=part.offline?0:Math.min(part.support,part.hp);
  if(!m.traits.length&&!m.effects&&!['weapon','emitter'].includes(m.scope))part.support=part.output
 });
 return result
}
function load(data){
 if(!Array.isArray(data)||data.length<4)return;
 const context=data[7]?.startsWith('BC1|')?data[7].split('|'):null;
 const refresh=context?.[9]==='refresh';
 if(refresh&&(!ticket||ticket[0]!==data[0]||ticket[1]!==data[1]))return;
 checking=false;revision++;
 const [mask,bays,weight,capacityNow,applied,power,boost,gravity]=context?context.slice(1,9).map(Number):[];
 const marker=context?.indexOf('GH1')??-1;
 readings=context?{mask,bays,weight,capacityNow,applied:applied/1000,power,boost,gravity,
  ramp:context[10]&&context[11]?context.slice(10,12).map(Number):[],
  map:context[12]?.split('^')[0],occupants:context[12]?.split('^')[1],vitals:context.slice(13,marker<0?undefined:marker).map(Number),
  hp:marker>=0?context.slice(marker+1).map(Number):null}:null;
 try{
  [catalogue,balances,effectCaps={},rig=null,ambient=1]=JSON.parse(data[6]||window.previewModules);
  modules=Object.fromEntries(catalogue.map(m=>[m.id,m]));
  for(const m of catalogue){types[m.id]=m.name;colors[m.id]=shotColor[m.projectile?.type]||hues[m.traits[0]||0]}
  parts=data.slice(context?8:7).map((name,i)=>{
   if(name==='-')return null;
   const raw=name.slice(1);
   const [label,ammo,manual]=raw.startsWith('[')?JSON.parse(raw):[raw,{},false];
   return {slot:i+1,weapon:name[0]==='W',name:'#'+(i+1)+' '+label,ammo,manual}
  });
  ticket=data;
  clearTimeout(refreshTimeout);
  $('refresh').disabled=!bridge;
  if(refresh){
   if(window.hulls[data[2]])hull=window.hulls[data[2]];
   $('name').textContent=data[2];
   $('snapshot').textContent='Readings refreshed · '+new Date().toLocaleTimeString();
   $('stats').textContent=data[5];render();return
  }
  $('snapshot').textContent='Reserves measured when the designer opened';
  if($('review').open)$('review').close();
  resetFilters();
  $('installed').value='';
 }catch{
  $('save').disabled=true;$('status').textContent='Catalogue unavailable · check LivingModules.json and restart';return
 }
 unknown=false;
 const arr=data[3]?data[3].split(',').map(Number):[1,0];
 const stride=arr[0]===1?legacy:capacity;
 if(![1,2].includes(arr[0])||(arr.length-2)%13||arr.length>2+stride*13){unknown=true;arr.splice(0,arr.length,1,0)}
 flags=arr[1];rows=[];for(let i=2;i<arr.length;i+=13){
  const r=arr.slice(i,i+13),code=r[0];r[14]=Math.floor(code/10000)%1000;r[15]=Math.floor(code/10000000);
  r[13]=code<40?Math.floor(code/10):code%10;r[0]=code<40?code%10:Math.floor(code%10000/10);
  r[1]=convertSocket(r[1],stride,capacity);
  if(!r.every(Number.isInteger)||!modules[r[0]]||r[13]<0||r[13]>3||r[1]<0||r[1]>5+16*capacity||parentOf(r[1])>=rows.length){
   rows=[];flags=0;unknown=true;break
  }
  rows.push(r)
 }
 original=rows.slice().map(r=>r.slice());
 $('name').textContent=data[2];$('alias').value=data[4]||'';
 $('stats').textContent=data[5]||'';
 hull=window.hulls[data[2]]||window.hulls["Space Shark"];
 closeApproach();history=[];future=[];poses=[];selected.clear();at=-1;deck=0;slice=false;
 $('slice').textContent='Slice off';fit();select(rows.length-1)
}
function fit(){
 if(!hull)return;
 origin=[0,1,2].map(i=>{const nums=hull.vertices.map(v=>v[i]);return (Math.max(...nums)+Math.min(...nums))*.5});
 const rect=canvas.getBoundingClientRect();
 unit=Math.min(rect.width,rect.height)*.42/Math.max(...hull.vertices.map(v=>Math.hypot(...plus(v,mul(origin,-1)))));
 pan=[0,0];zoom=1;
 draw()
}
function project(v){
 let [x,y,z]=plus(v,mul(origin,-1)),a=Math.sin(yaw),b=Math.cos(yaw),s=Math.sin(pitch),c=Math.cos(pitch),q=x*a+y*b;
 return [canvas.width/2+pan[0]+(x*b-y*a)*unit*zoom,canvas.height/2+pan[1]-(z*c+q*s)*unit*zoom,q*c-z*s];
}
function path(points,col,width=1,fill=''){
 if(!points.length)return;
 ctx.beginPath();points.forEach(([x,y],i)=>i?ctx.lineTo(x,y):ctx.moveTo(x,y));
 if(fill){ctx.closePath();ctx.fillStyle=fill;ctx.fill()}
 ctx.strokeStyle=col;ctx.lineWidth=width;ctx.stroke()
}
function dot([x,y],color,size,label=''){
 ctx.fillStyle=color;ctx.beginPath();ctx.arc(x,y,size,0,Math.PI*2);ctx.fill();
 if(label){ctx.font="14px Consolas";ctx.fillText(label,x+9,y-6)}
}
// Follow just the selected load path so sibling labels remain readable.
function loadPath(index,model=skeleton,placed=poses,anchors=null){
 if(!model?.branch[index]?.mass)return [];
 const steps=[];
 for(let i=index;i>=0;i=condition[i].parent)
  steps.push([placed[i].center,model.branch[i],'#'+(i+1)]);
 const root=placed[index].root;
 steps.push([anchors?.[root]?.[0]??rig.sockets[root][1],model.root[root],sockets[root]]);
 for(let j=rig.sockets[root][0];j>=0;j=rig.bones[j][1])
  steps.push([rig.bones[j][2],model.bone[j],rig.bones[j][0]]);
 return steps
}
function draw(){
 if(!hull)return;
 let box=canvas.getBoundingClientRect();
 canvas.width=Math.max(1,Math.round(box.width));canvas.height=Math.max(1,Math.round(box.height));
 picks=[];handles=[];
 const proj=project;
 if(motionButton.step)motionButton.step.hidden=motionFrames.length<=96;
 for(let i=-60;i<=60;i+=5)for(let a of [0,1]){
  const ends=[-60,60].map(n=>proj(a?[i,n,deck]:[n,i,deck]));
  path(ends,i?'#20404b':'#41646e',.65)
 }
 const points=hull.vertices.map(proj),depth=f=>points[f[0]][2]+points[f[1]][2]+points[f[2]][2];
 const faces=hull.faces.slice().sort((a,b)=>depth(b)-depth(a));
 for(const f of faces){
   if(slice&&f.every(i=>hull.vertices[i][2]>deck))continue;
   const [a,b,c]=f.map(i=>points[i]),u=plus(b,mul(a,-1)),v=plus(c,mul(a,-1));
   const normal=[u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]];
   const light=Math.round(62*Math.abs((normal[0]*.35+normal[1]*.75+normal[2]*.55)/(Math.hypot(...normal)||1)));
   path([a,b,c],'#6ec4d333',.55,'rgb('+(12+light*.42)+','+(36+light)+','+(48+light)+')')
 }
 if(!hidden&&!slice){
  const frame=playing&&motionFrames[motionIndex%motionFrames.length];
  const steps=frame?.recorded?loadPath(at,frame.model,frame.grafts,frame.anchors):loadPath(at);
  steps.forEach(([point,b,name],i)=>{
   const color=b.ratio>1?'#ff765e':b.ratio>=.85?'#ffca66':'#77edce';
   if(i)path([proj(steps[i-1][0]),proj(point)],color,2.5);
   if(i&&name[0]!=='#'&&!sockets.includes(name))dot(proj(point),color,4)
  })
 }
 const replay=playing&&motionFrames[motionIndex%motionFrames.length];
 if(!hidden)(replay?.anchors??hull.frames).forEach(([pt],i)=>dot(proj(pt),'#9cbcc5',3,sockets[i].toUpperCase()));
 const displayed=((playing||dockView)&&motionFrames.length&&motionFrames[motionIndex%motionFrames.length].grafts)||poses;
 displayed.map((t,i)=>[t,i,proj(t.center)]).sort((a,b)=>b[2][2]-a[2][2]).forEach(([t,i,p])=>{
  let r=rows[i],k=r[0],on=selected.has(i),c=tint(r);
  const state=condition[i];
  if(dockView?.contacts.some(hit=>hit.key===i))c='#ff674c';
  else if(state?.offline)c=state.hp?'#ac9cc9':'#ff706a';
  else if(replay?.obstacles?.has(i))c='#ff674c';
  else if(replay?.loads?.[i]>1||state?.limit<100)c='#ff9768';
  else if(state?.hp<100)c='#ffc265';
  if(slice&&Math.abs(t.center[2]-deck)>Math.max(.25,opts.deck/100))return;
  const m=modules[k];
  const half=halfSize(m,r[8]);
  const v=Array.from({length:8},(_,j)=>proj(plus(t.center,rot(t.basis,half.map((n,a)=>j&(1<<a)?n:-n)))));
  path([proj(t.base),p],c,1.5);
  const mesh=window.graftMeshes?.[m.mesh];
  if(mesh){
   const points=mesh.vertices.map(point=>proj(meshPoint(t,r[8]/100,point)));
   const depth=face=>face.reduce((sum,id)=>sum+points[id][2],0);
   for(const face of mesh.faces.slice().sort((a,b)=>depth(b)-depth(a)))
    path(face.map(id=>points[id]),c+'55',.5,c+'ba');
  }else{
   for(const side of [[0,1,3,2],[4,5,7,6],[0,1,5,4],[2,3,7,6],[0,2,6,4],[1,3,7,5]])
    path(side.map(j=>v[j]),on?'#ffffff':c,on?1.6:1,c+'43');
  }
  const status=state?.offline?(state.hp?' OFFLINE':' DESTROYED'):state?.hp<100?' '+state.hp+'%':'';
  const rating=replay?.loads?.[i];
  dot(p,c,4,hidden?'':String(i+1)+status+(rating>=.85?' · '+Math.round(rating*100)+'% load':''));
  if(!hidden)for(const [id,port] of t.ports){
   const n=socketId(i,id),point=proj(port.point);
   const target=i<at,occupied=rows.some((row,j)=>row[1]===n&&j!==at);
   const active=target&&rows[at][1]===n;
   const blocked=target&&!(flags&1)&&(occupied||!accepts(modules[rows[at][0]],port.type)||!modules[rows[at][0]].roots.includes(t.root));
   dot(point,active?'#fff':blocked?'#ff8878':occupied?'#eac373':'#72e3ca',active?6:on?5:3,on||active?id+' '+port.type:'');
  }
  if((m.projectile||m.scope==='weapon')&&!hidden&&!state?.offline){
   const muzzle=launchOrigin(t);
   const tail=proj(muzzle),tip=proj(plus(muzzle,mul(t.out[1],4))),dir=Math.atan2(tip[1]-tail[1],tip[0]-tail[0]);
   const wing=a=>[tip[0]-10*Math.cos(dir+a),tip[1]-10*Math.sin(dir+a)];
   const obstructed=playing&&motionFrames[motionIndex%motionFrames.length]?.blocked?.has(i);
   const lineColor=obstructed?'#ff674c':c;
   path([tail,tip],lineColor,obstructed?5:2);path([wing(.5),tip,wing(-.5)],lineColor,2);
   if(on)dot(tip,c,2,!m.projectile?'SURFACE BOLT':m.projectile.type==='boneSpike'?'BONE SPIKE':m.projectile.type.toUpperCase())
  }
  picks.push({i,p,v});
 });
 if(at>=0&&!hidden&&!slice){
  const t=displayed[at],p=proj(t.center);
  t.m.forEach((axis,i)=>{
   let q=proj(plus(t.center,mul(axis,82/(unit*zoom)))),c=locks[i]?'#647480':opts['xyz'[i]];
   path([p,q],c,2.5);dot(q,c,6,'XYZ'[i]);handles.push({p,q,i});
  })
 }
 if((playing||dockView)&&motionFrames.length){
  const frame=motionFrames[motionIndex%motionFrames.length];
  if(playing&&frame.skinPreview){
   const v=frame.skinPreview;
   for(let i=0;i<v.length;i+=9){
    if(slice&&v[i+2]>deck&&v[i+5]>deck&&v[i+8]>deck)continue;
    const a=proj([v[i],v[i+1],v[i+2]]),b=proj([v[i+3],v[i+4],v[i+5]]),c=proj([v[i+6],v[i+7],v[i+8]]);
    path([a,b,c,a],'#64e6db99',.8,'#64e6db38')
   }
  }
  for(const link of frame.links.concat(frame.sweeps)){
   const c=link.hit||dockView?.contacts.some(c=>c.name===link.name)?'#ff674c':'#65f3de';
   path([proj(link.start),proj(link.end)],c,link.hit?5:2);
   dot(proj(link.start),c,3)
  }
  if(playing&&frame.depthPreview){
   const v=frame.depthPreview;
   for(let i=0;i<v.length;i+=9){
    if(slice&&v[i+2]>deck&&v[i+5]>deck&&v[i+8]>deck)continue;
    const a=proj([v[i],v[i+1],v[i+2]]),b=proj([v[i+3],v[i+4],v[i+5]]),c=proj([v[i+6],v[i+7],v[i+8]]);
    path([a,b,c,a],'#ffc461',1,'#f9a53455')
   }
  }
  for(const tri of frame.contacts??[]){
   const points=tri.map(proj);
   path([...points,points[0]],'#ff674c',3,'#ff493899');
   dot(points[0],'#ff674c',4)
  }
  ctx.fillStyle='#ffffff';ctx.font='14px Consolas';ctx.fillText(frame.label+(frame.recorded?'  '+(motionIndex-95)+'/'+(motionFrames.length-96):'  '+(motionIndex%32+1)+'/32'),16,canvas.height-44)
 }
 if(dockView)drawApproach();
 $('height').textContent=deck.toFixed(2)+' m';
 $('readout').textContent=at<0?'BIND POSE  /  METRES':sockets[poses[at].root].toUpperCase()+'   '+poses[at].center.map(x=>x.toFixed(2)).join('  ')+' m';
}
function edit(field,value,delta=false){
 for(let i of selected){
  let r=rows[i],dim=field===8?-1:(field-2)%3;
  if(locks[dim]||field===8&&modules[r[0]].rigid)continue;
  let n=Number(value);if(!Number.isFinite(n))continue;
  if(delta)n+=r[field];n=Math.round(n);
  if(field<5)n=Math.max(-opts.maxOffset,Math.min(opts.maxOffset,n));
  else if(field===8)n=Math.max(5,Math.min(opts.maxScale,n));
  else {if(modules[r[0]].rigid&&field<8)n=Math.round(n/90)*90;n=Math.max(-360,Math.min(360,n))}
  r[field]=n;
 }
}
function add(k,target=null){
 if(rows.length>=capacity||!hull)return;
 change(()=>{
  const m=modules[k];
  let node=target??m.root;if(node===0&&m.roots.includes(1)&&rows.some(r=>r[1]===0))node=1;
  rows.push([k,node,0,0,0,0,0,0,m.skin==='vein'&&!m.rigid?50:100,1,0,0,0,0,linked(m)?vacant(m):0,m.scope==='emitter'?freeGroup():0]);at=rows.length-1;selected=new Set([at])
 })
}
function remove(){
 change(()=>{
  let drop=new Set(selected),newRows=[],ids={};
  rows.forEach((r,i)=>{
    if(drop.has(i))return;
    let n=r[1];while(n>=6&&drop.has(parentOf(n)))n=rows[parentOf(n)][1];
    r[1]=n<6?n:n-parentOf(n)+ids[parentOf(n)];ids[i]=newRows.length;newRows.push(r)
  });
  rows=newRows;at=-1;selected.clear()
 })
}
function button(label,click,cls=''){
 const b=document.createElement('button');b.textContent=label;b.className=cls;b.onclick=click;return b
}
function bar(parent){const d=document.createElement('div');d.className='row';parent.append(d);return d}
function caption(parent,title){const d=document.createElement('small');d.textContent=title;parent.append(d)}
function dropdown(parent,items,index,fn){
 const d=document.createElement('select');items.forEach((x,i)=>d.add(new Option(x,i)));d.selectedIndex=index;
 d.onchange=()=>change(()=>fn(d.selectedIndex));parent.append(d)
}
function fields(){
 let el=$('fields'),r=rows[at];el.replaceChildren();
 $('title').textContent=r?(selected.size>1?selected.size+' grafts':types[r[0]]+'  /  '+(at+1)):'Choose a graft';
 if(!r){el.innerHTML='<p>Add a graft from the library or select one in the viewport. Shift-click to group parts. Hold Shift while dragging the background to pan.</p>';return}
 const m=modules[r[0]];
 dropdown(el,catalogue.map(x=>x.name),catalogue.indexOf(m),i=>{
  const next=catalogue[i];r[0]=next.id;
  if(next.scope==='emitter')r[15]=r[15]||freeGroup();
  else if(next.scope!=='weapon')r[15]=0;
  r[14]=linked(next)?(sources(next).some(p=>p.slot===r[14])?r[14]:vacant(next)):0;
  if(next.rigid){r[8]=100;for(let j=5;j<8;j++)r[j]=90*Math.round(r[j]/90)}
 });
 const hint=document.createElement('p');hint.textContent=Math.round(efficiency(at)*100)+'% efficiency · '+m.origin+' · '+traits(m);el.append(hint);
 const b=skeleton?.branch[at];
 if(b?.mass){
  const stats=document.createElement('p');
  stats.textContent=Number(b.own.toFixed(2))+' kg graft · '+Number(b.mass.toFixed(2))+' kg branch · '+Number(b.moment.toFixed(2))+' kN·m · '+Number((100*b.ratio).toFixed(1))+'% joint load';
  el.append(stats);
  const route=document.createElement('p');
  route.textContent=loadPath(at).map(([,joint,name])=>name+' '+Number((100*joint.ratio).toFixed(1))+'%').join(' → ');
  el.append(route)
 }
 if(m.effects){
  const description=document.createElement('p');
  const totals=effectTotals(activeModules());
  description.textContent=Object.keys(m.effects).map(k=>effectName(k)+' '+Number((totals[k]||0).toFixed(3))+' / '+effectCaps[k]).join(' · ');
  caption(el,'DESIGN TOTAL / CAP');el.append(description)
 }
 if(m.scope==='emitter'){
  caption(el,'FIRING GROUP · TAKES PRIORITY ON LAND');
  dropdown(el,['Choose group','Numpad 1','Numpad 2','Numpad 3'],r[15],i=>r[15]=i);
  const info=document.createElement('p');info.style.whiteSpace='pre-line';
  info.textContent=[perUse(operating([m]),0),...Object.entries(m.ammo).map(([name,v])=>
   shortName(name)+' · '+v+' per shot · '+Math.floor(balances[name]??0)+' left')].join('\n');el.append(info)
 }
 if(m.projectile){
  const s=m.projectile,info=document.createElement('p');
  const lens=Math.min(2,rows.filter(a=>modules[a[0]].traits.includes(3)).length);
  info.textContent=s.damage+' damage in space · '+Math.min(35,.3*s.damage+3*lens).toFixed(1)+' on land · '+s.cooldown+' s cooldown · '+s.speed+' m/s in space';
  info.style.color=shotColor[s.type];el.append(info)
 }
 if(linked(m)){
  const options=sources(m);
  caption(el,m.source==='weapon'?'INSTALLED WEAPON':'INSTALLED SHIP PART');
  dropdown(el,['Choose source',...options.map(p=>p.name)],1+options.findIndex(p=>p.slot===r[14]),i=>{r[14]=options[i-1]?.slot||0;r[15]=0});
  if(m.scope==='weapon'){
   const source=parts[r[14]-1];
   caption(el,'SURFACE WEAPON GROUP');
   dropdown(el,[source?.manual?'Select group':'Automatic','Group 1','Group 2','Group 3'],r[15],i=>r[15]=i);
   caption(el,'THIS MOUNT ONLY');
   const info=document.createElement('p');info.style.whiteSpace='pre-line';
   const relays=Math.min(2,rows.filter(a=>modules[a[0]].traits.includes(1)).length);
   info.textContent=[perUse(operating([m]),relays),...Object.entries(m.ammo||{}).map(([k,v])=>{
    const have=source?.ammo?.[k];
    return shortName(k)+' · '+v+' per shot · '+(have>=0?Math.floor(have):'—')+' left'
   })].join('\n');el.append(info)
  }
 }
 caption(el,'TISSUE COLOR · SELECTED');
 dropdown(el,['Natural','Cryonics · blue','Pyrolysis · amber','Vitalics · green'],r[13],i=>{for(let j of selected)rows[j][13]=i});
 caption(el,'ATTACH TO');
 const choices=sockets.slice(),ids=sockets.map((_,i)=>i);
 for(let i=0;i<at;i++)for(const [id,port] of poses[i].ports){
  const n=socketId(i,id),used=rows.some((a,j)=>j!==at&&a[1]===n);
  const warning=used?'occupied':!accepts(modules[r[0]],port.type)?'incompatible':!modules[r[0]].roots.includes(poses[i].root)?'wrong side':'';
  choices.push('#'+(i+1)+' '+types[rows[i][0]]+' · '+id+' '+port.type+(warning?' · '+warning:''));
  ids.push(n);
 }
 if(!ids.includes(r[1])){ids.push(r[1]);choices.push('Missing outlet · reattach')}
 dropdown(el,choices,ids.indexOf(r[1]),i=>r[1]=ids[i]);
 caption(el,'ROTATION PIVOT');
 dropdown(el,['Centre','Inlet','Outlet'],r[9],i=>{for(let j of selected)rows[j][9]=i});
 function control(j){
  let d=bar(el);d.classList.add('axis');
  let a=j===8?-1:(j-2)%3;
  let step=j<5?opts.offset:j===8?5:m.rigid&&j<8?90:opts.angle;
  let lock=button(a<0?'%':'XYZ'[a]+(locks[a]?' •':''),()=>{if(a>=0){locks[a]=!locks[a];fields()}});
  if(a>=0)lock.style.color=opts['xyz'[a]];
  let inp=document.createElement('input');inp.type='number';inp.value=r[j];inp.step=step;
  inp.onchange=()=>change(()=>edit(j,inp.value));
  d.append(lock,button('−',()=>change(()=>edit(j,-step,true))),inp,button('+',()=>change(()=>edit(j,step,true))));
  if(locks[a]||j===8&&m.rigid)Array.from(d.children).slice(1).forEach(c=>c.disabled=true)
 }
 caption(el,'OFFSET  /  CM');[2,3,4].forEach(control);
 caption(el,'ROTATION  /  DEGREES');[5,6,7].forEach(control);
 caption(el,'SCALE');control(8);
 if(flags&2){caption(el,'OUTLET ROTATION  /  EXPERIMENTAL');[10,11,12].forEach(control)}
 let line=bar(el);
 line.append(button('Copy',()=>{clip=r.slice();fields()}),button('Paste',()=>change(()=>{
   if(!clip)return;for(let j=2;j<13;j++)if(j===9){for(let i of selected)rows[i][9]=clip[9]}else if(j!==8&&(j<10||flags&2))edit(j,clip[j])
 })),button('Flip',()=>change(()=>{for(let i of selected)if(!locks[2])rows[i][7]+=rows[i][7]>=0?-180:180})));
 line.children[1].disabled=!clip;
 const duplicate=button('Duplicate',()=>{if(rows.length<capacity)change(()=>{rows.push([...r]);at=rows.length-1;selected=new Set([at])})});
 duplicate.disabled=rows.length>=capacity;
 bar(el).append(duplicate,button('Remove',remove));
}
const halfSize=(m,scale)=>(m.skin==='rib'?[.27,m.growthNodes.outlet,1.15]:m.skin==='vein'?[.16,m.growthNodes.outlet,.18]:[.88,m.growthNodes.outlet,.9]).map(n=>n*scale/100);
const dot3=(a,b)=>a.reduce((sum,n,i)=>sum+n*b[i],0);
// Intersect the muzzle's forward segment with a rotated preview box in its local frame.
function crosses(start,axis,t,half,length=4){
 const offset=plus(start,mul(t.center,-1));
 let near=.01,far=length;
 for(let i=0;i<3;i++){
  const d=dot3(axis,t.basis[i]),o=dot3(offset,t.basis[i]);
  if(Math.abs(d)<1e-6){if(Math.abs(o)>half[i])return false;continue}
  const a=(-half[i]-o)/d,b=(half[i]-o)/d;
  near=Math.max(near,Math.min(a,b));far=Math.min(far,Math.max(a,b));
  if(near>far)return false
 }
 return true
}
// Coordinates use arc_shipgrowth.BayAddress. Deck changes require a matched ladder.
function cabinGroups(map,bays){
 const tiles=map.split(';').filter(Boolean).map(pair=>pair.split(',').map(Number));
 if(tiles.length!==bays||tiles.some(row=>row.length!==2||!row.every(Number.isInteger)||row[1]<0||row[1]>bays))return null;
 const index=new Map(tiles.map(([address],i)=>[address,i]));
 if(index.size!==bays)return null;
 const groups=tiles.map((_,i)=>i);
 function join(i,j){
  if(j===undefined)return;
  const from=groups[j],to=groups[i];
  groups.forEach((g,k)=>{if(g===from)groups[k]=to})
 }
 tiles.forEach(([a,upper],i)=>{
  join(i,index.get(a+1));join(i,index.get(a+128));
  if(upper)join(i,upper-1)
 });
 return new Set(groups).size
}
// Floor panels in actor metres from crew_deck.PANELS and linked_species.
// Each entry contains floor Z, boarding, helm, guest, panels and furniture.
const deckProfiles={
 'Space Shark':[4.65,[-2.05,-1.8],[-1.45,3.55],[-2.23,-.43],[],[[.1,-1.95],[-2.69,1.18],[.48,0]]],
 'Biometal Dragon':[10.65,[-1.6,-.5],[0,21],[-.95,1.2],[[4.5,-3,4],[2.5,4,12],[2,12,17],[1,17,21.8]],[[3.2,-1.65],[-3.4,1.5],[3.2,1.4],[-1.78,7.2],[1.78,7.2],[-3.55,-2.8]]],
 'Space Whale':[8,[-1.4,3.4],[0,14.1],[1.4,3.6],[[3.5,0,4],[2.8,4,7],[2,7,11],[1,11,14.6]],[[2.45,1.45],[-2.45,1.45],[-2,5.55]]],
 Leviathan:[4.12,[11.1,-22.47],[.2,8.95],[11.1,-19.2],[[3.5,-23.22,-18.42,12.65]],[[15.1,-22.07],[10.2,-20.92],[15.1,-19.55]]],
 Ceratotitan:[3.5,[-1.3,-4.7],[0,.25],[-1.4,-3],[[2.8,-8,-3.5],[2.5,-3.5,-1],[1.1,-1,.9]],[[2,-6.82],[-1.75,-6.6],[2.1,-4.3]]],
 'Horn Ram':[2.3,[-1.45,-1.65],[0,3.9],[-1.45,0],[[2.8,-5.5,1.9],[1.5,1.9,3.35],[.9,3.35,4.4]],[[1.8,-4.45],[-2.1,-4],[2.12,-1]]],
 'Horn Scythe':[5.35,[-1.3,-2.55],[-1.3,-1.75],null,[[.55,-2.95,-1.35,-1.3]],[]],
 'Space Manta':[5.35,[0,6.4],[0,7.55],null,[[.7,5.9,8.1]],[]],
 'Manta Scout':[1.8,[0,2.15],[0,3.3],null,[[.65,1.65,3.85]],[]],
 'Manta Guardian':[7.55,[-1.4,.15],[0,8.15],[-1.4,1.55],[[2.8,-3,2.4],[1.5,2.4,6],[.8,6,8.7]],[[1.88,-1.75],[-2.1,-1.75],[2.1,1.1]]],
 'Manta Rift':[4.1,[-1.4,.15],[0,5.95],[-1.4,1.55],[[2.8,-3,2.4],[1.3,2.4,4.8],[.7,4.8,6.45]],[[1.88,-1.75],[-2.1,-1.75],[2.1,1.1]]]
};
let crewMaps=[];
function crewGrid(step,{cells=new Map(),targets=[],portals=new Map()}={}){
 const stride=10000,layer=stride*stride;
 const key=(x,y,z)=>Math.round(x/step)+stride*Math.round(y/step)+layer*z;
 const put=(x,y,z,room=0)=>cells.set(key(x,y,z),{x,y,z,room});
 function nearest(x,y,z,r,room){
  let best,dist=r*r;
  const n=Math.ceil(r/step);
  for(let i=-n;i<=n;i++)for(let j=-n;j<=n;j++){
   const c=cells.get(key(x+i*step,y+j*step,z));
   if(!c||room!==undefined&&c.room!==room)continue;
   const d=(c.x-x)**2+(c.y-y)**2;
   if(d<=dist){best=c;dist=d}
  }
  return best
 }
 function connect(a,b){
  if(!a||!b)return false;
  for(const [c,d] of [[a,b],[b,a]]){
   if(!portals.has(c))portals.set(c,[]);
   portals.get(c).push(d)
  }
  return true
 }
 function route(start){
  for(const c of cells.values()){c.dist=undefined;c.prev=null}
  const queue=start?[start]:[];
  if(start)start.dist=0;
  for(let i=0;i<queue.length;i++){
   const p=queue[i],id=key(p.x,p.y,p.z);
   function visit(c){
    if(!c||c.dist!==undefined)return;
    c.prev=p;c.dist=p.dist+1;queue.push(c)
   }
   for(const delta of [1,-1,stride,-stride]){
    const c=cells.get(id+delta);
    if(c?.room===p.room)visit(c)
   }
   for(const c of portals.get(p)||[])visit(c)
  }
  for(const t of targets){
   t.path=[];
   if(t.cell?.dist!==undefined)for(let c=t.cell;c;c=c.prev)t.path.push(c);
   t.path.reverse()
  }
  return queue.length
 }
 return {cells,put,nearest,connect,route,targets,step,portals}
}
// Dimensions in centimetres, in the surveyed reference frame. A body may
// occupy a crew slot and be a summon simultaneously. Keep one identity.
function occupants(data){
 const found=new Map();
 for(const row of (data||'').split(';')){
  const [kind,...values]=row.split(','),numbers=values.map(Number);
  if(!['B','N','S','Z'].includes(kind)||numbers.length!==9||!numbers.every(Number.isSafeInteger))continue;
  const [x,y,z,id,w,d,h,flight,slot]=numbers;
  if(!id||found.has(id))continue;
  const human=kind==='N',label={B:'Creature',S:'Summon',Z:'Xeno',N:'Passenger'}[kind];
  const name=human&&slot?'Crew '+slot:label+' '+(id>>>0).toString(16).toUpperCase()+(slot?' · crew '+slot:'');
  // Include tail length for turning clearance. The fallback is approximate.
  const radius=human?.32:w>0&&d>0?Math.max(.12,Math.max(w,d)/200):.5;
  found.set(id,{id,name,x:x/100,y:y/100,z:z/100,radius,height:human?1.9:h>0?h/100:1.9,
   slot,human,flying:!!flight,estimated:!human&&!(w>0&&d>0&&h>0)})
 }
 return [...found.values()]
}
function deckRoutes(species,obstacles,body){
 const [floor,entry,helm,guest,panels,props]=deckProfiles[species];
 const areas=panels.map(([w,y,Y,x=0])=>[x-w,x+w,y,Y,floor]);
 if(species==='Space Shark')areas.push(...[[-2.65,1,-3,-.9],[-2.65,.7,-.9,0],[-3.4,.7,0,.9],[-3.4,-.22,.9,2.4],[-2.35,-.65,2.4,3.4],[-2.1,-.8,3.4,4.45]].map(p=>[...p,floor]));
 const lift=species==='Leviathan';
 if(lift)areas.push([-.3,.7,3.5,9.5,16.65]);
 const g=crewGrid(.2),hits=new Set();
 const radius=body?.radius??.32,height=body?.height??1.9;
 const inside=body&&areas.find(([l,r,b,t,z])=>body.x>=l&&body.x<=r&&body.y>=b&&body.y<=t&&body.z>=z-.35&&body.z<=z+(body.flying?1.9:.65));
 if(body&&!inside)return null;
 // Sample a standing crew envelope, including shoulders and headroom.
 for(const [l,r,b,t,z] of areas){
  for(let i=Math.ceil(l*5);i<=r*5;i++)for(let j=Math.ceil(b*5);j<=t*5;j++){
   const x=i/5,y=j/5;
   if(![-radius,0,radius].every(dx=>[-radius,0,radius].every(dy=>areas.some(([a,A,h,H,Z])=>z===Z&&x+dx>=a&&x+dx<=A&&y+dy>=h&&y+dy<=H))))continue;
   if((body&&height>2.1)||z===floor&&props.some(([u,v],n)=>Math.abs(x-u)<.34+radius&&Math.abs(y-v)<(n===3||n===4?.96:.38)+radius))continue;
   let blocked=false;
   for(const o of obstacles){
    const p=o.pose.center,b=o.bounds;
    if(b&&(Math.abs(x-p[0])>b[0]||Math.abs(y-p[1])>b[1]||z>p[2]+b[2]||z+height<p[2]-b[2]))continue;
    if(crosses([x,y,z],[0,0,1],o.pose,o.half,height)){hits.add(o.i);blocked=true}
   }
   if(!blocked)g.put(x,y,z)
  }
 }
 const start=body?g.nearest(body.x,body.y,inside[4],.23):g.nearest(...entry,floor,.32);
 const target=(name,pt,z=floor,r=.36)=>g.targets.push({name,cell:g.nearest(...pt,z,r)});
 if(body)target('Boarding hatch',entry);
 if(lift){
  const a=g.nearest(12.65,-19.15,floor,.45),b=g.nearest(.2,4.25,16.65,.4);
  if(!body)g.connect(a,b);g.targets.push({name:'Deck transfer',cell:a})
 }
 target('Helm',helm,lift?16.65:floor);
 if(guest)target('Companion',guest);
 props.forEach(([x,y],i)=>{
  const side=x<(lift?12.65:species==='Space Shark'?-1.45:0)?1:-1;
  target(['Research','Industrial','Pharmacy','Port bunk','Starboard bunk','Washroom'][i],i===5?[x,y+1]:[x+side*.95,y],floor,.46)
 });
 g.route(start);return {...g,hits,start,title:species+' · hatch'}
}
// New map rows carry room identity and unrounded bay positions. Never join
// distinct hab records solely because their rounded addresses are adjacent.
function habRoutes(map,bays,effects,body){
 const [layout,survey]=map.split('~');
 if(!survey)return null;
 const parse=s=>s.split(';').filter(Boolean).map(line=>line.split(','));
 const tiles=parse(layout).map(row=>row.map(Number));
 if(!tiles.length||tiles.length>60||tiles.length<bays||tiles.some(r=>r.length!==8||!r.every(Number.isSafeInteger)))return null;
 const g=crewGrid(.5),doors=[],fixtures=[],gaps=[],goals=[],crew=[];
 const rooms=tiles.map(([id,upper,room,x,y,z,yaw,organ],i)=>({i,room,upper,x:x/100,y:y/100,z:Math.round(z/350),yaw,organ,blocks:[]}));
 const radius=body?.radius??.32,height=body?.height??1.9;
 let player;
 const locate=(x,y,z)=>rooms.find(a=>a.z===z&&Math.max(Math.abs(a.x-x),Math.abs(a.y-y))<=4.08);
 for(const actor of occupants(survey))if(actor.human)crew.push({...actor,z:Math.round(actor.z/3.5)});
 for(const [kind,...values] of parse(survey)){
  if(['B','N','S','Z'].includes(kind))continue;
  const [x,y,h,w,d,yaw]=values.map(Number);
  if(!values.every(v=>Number.isFinite(Number(v)))||values.length!==(kind==='P'?3:kind==='A'?4:6))return null;
  const obj={kind,x:x/100,y:y/100,z:Math.round(h/350),w:w/100,d:d/100,yaw};
  if(kind==='P')player=obj;
  else if(kind==='A')crew.push({...obj,slot:w});
  else if(kind==='X'||kind==='D')doors.push(obj);
  else if('HCF'.includes(kind)&&Math.abs(h-obj.z*350)<155)fixtures.push(obj)
 }
 if(!player)return null;
 function fixture(o,name){
  const a=locate(o.x,o.y,o.z);
  if(!a)return;
  const c=Math.cos(o.yaw*rad),s=Math.sin(o.yaw*rad);
  const u=Math.min(2,Math.max(.28,o.w/2))+radius,v=Math.min(2,Math.max(.28,o.d/2))+radius;
  const reach=Math.hypot(u,v)+4;
  for(const room of rooms)if(room.z===a.z&&Math.abs(room.x-o.x)<reach&&Math.abs(room.y-o.y)<reach)
   room.blocks.push((x,y)=>Math.abs((x-o.x)*c-(y-o.y)*s)<u&&Math.abs((x-o.x)*s+(y-o.y)*c)<v);
  if(name)goals.push({name,a,x:o.x,y:o.y,r:Math.max(u,v)+.55})
 }
 for(const o of fixtures)fixture(o,o.kind==='H'?'Pilot seat':o.kind==='C'?'Locker '+(goals.length+1):'Furniture '+(goals.length+1));
 function local(a,x,y,name,w,d){
  const c=Math.cos(a.yaw*rad),s=Math.sin(a.yaw*rad);
  fixture({x:a.x+x*c+y*s,y:a.y+y*c-x*s,z:a.z,w,d,yaw:a.yaw},name)
 }
 // Same sorted negative service keys as AppliedOrgans in RenderLayout.
 ['Galley','WeaponBench','SuitBench','PharmaBench','IndustrialBench','ResearchStation'].filter(k=>effects[k]>0).forEach((k,i)=>{
  if(i<2*bays)local(rooms[i>>1],i%2?-2.2:2.2,1.8,k,1.1,1.6)
 });
 // A large body can straddle adjacent open bays, but cannot clip a wall
 // alongside the doorway. Use the same aperture for edge and portal tests.
 function aperture(a,b,dx,dy){
  const near=doors.filter(o=>o.z===a.z&&Math.abs((o.x-a.x)*dx+(o.y-a.y)*dy-4)<.85&&Math.abs((o.x-a.x)*dy-(o.y-a.y)*dx)<3.9);
  const allows=(x,y)=>a.room===b.room&&!near.length||near.some(o=>o.kind==='D'&&height<=2.1&&
    Math.abs((o.x-x)*dy-(o.y-y)*dx)<=(body?Math.min(1.5,o.w>.4?o.w/2:.75)-radius:.42));
  return {near,allows}
 }
 for(const a of rooms){
  const edges=[];
  if(body&&radius>.5)for(const [dx,dy] of [[1,0],[-1,0],[0,1],[0,-1]]){
   const b=rooms.find(r=>r.z===a.z&&Math.hypot(r.x-a.x-8*dx,r.y-a.y-8*dy)<=.18);
   edges.push({dx,dy,allows:b&&aperture(a,b,dx,dy).allows})
  }
  if(a.organ>=3)local(a,-1.5,0,['Heart','Lung','Nest','Species organ'][a.organ-3]||'Organ',1,1);
  for(let dx=-7;dx<=7;dx++)for(let dy=-7;dy<=7;dy++){
   const x=a.x+dx*.5,y=a.y+dy*.5;
   if(body&&(height>2.5||radius>4||edges.some(e=>(dx*e.dx+dy*e.dy)*.5+radius>4&&!e.allows?.(x,y))))continue;
   if(!a.blocks.some(block=>block(x,y)))g.put(x,y,a.z,a.i)
  }
 }
 const at=(a,x,y,r=.36)=>g.nearest(x,y,a.z,r,a.i);
 for(const a of rooms){
  const center=at(a,a.x,a.y,1.6);
  g.targets.push({name:'Bay '+(a.i+1),cell:center});
  if(a.upper&&(!body||body.flying&&radius<=.45&&height<=1.8)){
   const b=rooms[a.upper-1];
   if(!b||b.z!==a.z+1||Math.hypot(a.x-b.x,a.y-b.y)>.2||!g.connect(at(a,a.x,a.y,.4),at(b,b.x,b.y,.4)))gaps.push('Blocked ladder at bay '+(a.i+1))
  }
  for(const b of rooms){
   if(a.i>=b.i||a.z!==b.z)continue;
   const dx=Math.round((b.x-a.x)/8),dy=Math.round((b.y-a.y)/8);
   if(Math.abs(dx)+Math.abs(dy)!==1||Math.hypot(b.x-a.x-8*dx,b.y-a.y-8*dy)>.18)continue;
   const {near:doorsHere,allows}=aperture(a,b,dx,dy);
   let connected=false;
   for(let k=-7;k<=7;k++){
    const x=a.x+dx*4+dy*k*.5,y=a.y+dy*4-dx*k*.5;
    if(!allows(x,y))continue
    if(g.connect(at(a,x-dx*.5,y-dy*.5),at(b,x+dx*.5,y+dy*.5)))connected=true
   }
   if(!connected)gaps.push('Bays '+(a.i+1)+'–'+(b.i+1)+' · '+(!doorsHere.length?'no confirmed doorway':doorsHere.every(o=>o.kind==='X')?'locked or inaccessible':'doorway obstructed'))
  }
 }
 for(const t of goals)g.targets.push({name:t.name,cell:at(t.a,t.x,t.y,t.r)});
 if(body){
  const deck=Math.round(body.z/3.5);
  const a=locate(body.x,body.y,deck),start=a&&at(a,body.x,body.y,.38);
  const home=locate(player.x,player.y,player.z);
  g.targets.unshift({name:'Player',cell:home&&at(home,player.x,player.y,.8)});
  g.route(start);
  return {...g,start}
 }
 const origin=locate(player.x,player.y,player.z);
 const start=origin&&at(origin,player.x,player.y,1.25);
 const sources=[{name:'Player',cell:start}];
 for(const person of crew){
  const a=locate(person.x,person.y,person.z);
  const source={name:person.name||'Crew '+person.slot,cell:a&&at(a,person.x,person.y,1.25)};
  sources.push(source);g.targets.push(source)
 }
 g.route(start);
 return {...g,title:'Bonded ship',start,gaps,sources}
}
function creatureCheck(body,model,where,warnings,notes,make){
 if(!model)return;
 const size=(2*body.radius).toFixed(2)+' m turning width · '+body.height.toFixed(2)+' m tall';
 const title=where+' · '+body.name;
 const destinations=model.targets.filter(t=>t.path.length).length;
 notes.push(title+' · '+size+(body.estimated?' (estimated)':'')+(body.flying?' · airborne':'')+' · '+destinations+'/'+model.targets.length+' reachable.');
 if(!model.start)warnings.push(title+' · no clearance at current location. Check headroom and turning space.');
 else if(!model.targets[0].path.length)warnings.push(title+' · cannot reach '+model.targets[0].name+' from this position. Check door width and deck access.');
 if(model.start){
  const blocked=model.targets.slice(1).filter(t=>!t.path.length&&t.name.startsWith('Bay '));
  if(blocked.length)warnings.push(title+' · '+blocked.length+' bay centres inaccessible at this size or movement mode.');
  crewMaps.push(workerMode?{...model,title,expand:true}:{title,make})
 }
}
function crewCheck(species,items,boxes,effects,warnings,notes){
 crewMaps=[];
 if(deckProfiles[species]){
  function obstaclesFor(radius){
  const obstacles=[];
  poses.forEach((pose,i)=>{
   if(condition[i].offline)return;
   const half=boxes[i].map((h,j)=>h+radius*Math.hypot(pose.basis[j][0],pose.basis[j][1]));
   const bounds=[0,1,2].map(axis=>half.reduce((s,h,j)=>s+h*Math.abs(pose.basis[j][axis]),0));
   obstacles.push({pose,half,i,bounds})
  });
  return obstacles
  }
  const g=deckRoutes(species,obstaclesFor(.32));
  for(const body of occupants(readings?.occupants)){
   const obstacles=obstaclesFor(body.radius);
   const make=()=>deckRoutes(species,obstacles,body);
   creatureCheck(body,make(),'Cabin',warnings,notes,make)
  }
  for(const i of g.hits)warnings.push('#'+(i+1)+' '+items[i].name+' · intrudes into standing crew clearance. Move the graft outside the deck.');
  crewMaps.push(g)
 }
 const hab=readings?.bays>=0&&habRoutes(readings.map||'',readings.bays,effects);
 if(hab){
  crewMaps.push(hab);
  notes.push(...hab.gaps.slice(0,8));
  if(!hab.targets.some(t=>t.name==='Pilot seat'))notes.push('Pilot seat outside the current survey. Cockpit access unverified.');
  if(hab.sources.length>1)notes.push('Crew survey · '+(hab.sources.length-1)+' human occupants aboard.');
  const {map,bays}=readings;
  for(const body of occupants(map.split('~')[1])){
   if(body.human)continue;
   const make=()=>habRoutes(map,bays,effects,body);
   creatureCheck(body,make(),'Bonded ship',warnings,notes,make)
  }
 }else notes.push('Crew routes · board the bonded ship and refresh after interior growth for door and fixture readings.');
 for(const g of crewMaps){
  if(g.make||g.expand)continue;
  if(g.sources)for(const s of g.sources.slice(1))if(!s.cell)warnings.push(s.name+' · outside the mapped aisle network.');
  if(!g.start){warnings.push(g.title+' · route origin blocked or outside mapped floor.');continue}
  const missed=g.targets.filter(t=>!t.path.length);
  notes.push(g.title+' · '+(g.targets.length-missed.length)+' / '+g.targets.length+' crew destinations reachable in the clearance model.');
  if(missed.length)warnings.push(g.title+' · no confirmed route to '+missed.slice(0,8).map(t=>t.name).join(', ')+(missed.length>8?' and '+(missed.length-8)+' more':'')+'. Check aisle, door and ladder clearance.')
 }
}
function crewControls(box,maps=crewMaps,expanded=false){
 for(const g of maps){
  if(g.make){
   const outer=document.createElement('details'),summary=document.createElement('summary');
   summary.textContent='Crew routes · '+g.title;outer.append(summary);
   outer.ontoggle=()=>{
    if(!outer.open||outer.children.length>1)return;
    const model=g.make();
    crewControls(outer,[{...model,title:g.title}],true)
   };
   box.append(outer);continue
  }
  if(!g.start&&!g.sources?.some(s=>s.cell))continue;
  const details=expanded?box:document.createElement('details');
  if(!expanded){
   const summary=document.createElement('summary');
   summary.textContent='Crew routes · '+g.title;details.append(summary)
  }
  const pick=document.createElement('select'),canvas=document.createElement('canvas');
  let origin=g.start||g.sources.find(s=>s.cell).cell;
  const choices=()=>{
   pick.replaceChildren();
   g.targets.forEach((t,i)=>pick.add(new Option(t.name+(t.path.length?'':' · unreachable'),i)));
   pick.selectedIndex=0
  };
  if(g.sources){
   const from=document.createElement('select');
   for(const [i,s] of g.sources.entries()){
    const option=new Option('From '+s.name+(s.cell?'':' · unmapped'),i);
    option.disabled=!s.cell;from.add(option)
   }
   from.selectedIndex=g.sources.findIndex(s=>s.cell===origin);
   from.onchange=()=>{
    const target=pick.selectedIndex;
    origin=g.sources[+from.value].cell;
    g.route(origin);choices();pick.selectedIndex=target;paint()
   };
   g.route(origin);details.append(from)
  }
  canvas.width=600;canvas.height=280;canvas.style.width='100%';canvas.style.height='auto';
  choices();
  function paint(){
   const ctx=canvas.getContext('2d'),t=g.targets[+pick.value||0];
   ctx.fillStyle='#08141c';ctx.fillRect(0,0,600,280);
   const floors=[...new Set([...g.cells.values()].map(c=>c.z))].sort((a,b)=>a-b);
   const cols=Math.ceil(Math.sqrt(floors.length)),w=600/cols,h=280/Math.ceil(floors.length/cols);
   floors.forEach((z,n)=>{
    const cells=[...g.cells.values()].filter(c=>c.z===z),xs=cells.map(c=>c.x),ys=cells.map(c=>c.y);
    const l=Math.min(...xs),top=Math.max(...ys),scale=Math.min((w-20)/(Math.max(...xs)-l+g.step),(h-28)/(top-Math.min(...ys)+g.step));
    const x=n%cols*w+10,y=Math.floor(n/cols)*h+19;
    ctx.fillStyle='#ebffff';ctx.fillText('Deck '+(n+1),x,y-5);
    function mark(c,color,d){
     if(c?.z!==z)return;
     ctx.fillStyle=color;ctx.fillRect(x+(c.x-l)*scale-d/2,y+(top-c.y)*scale-d/2,d,d)
    }
    for(const c of cells)mark(c,c.dist===undefined?'#733943':'#275361',g.step*scale+.3);
    for(const c of t.path)mark(c,'#4ee4cf',Math.max(2,g.step*scale));
    mark(origin,'#fff',7);mark(t.cell,t.path.length?'#ffcb69':'#ff6055',7)
   })
  }
  pick.onchange=paint;details.ontoggle=()=>{if(details.open)paint()};
  details.append(pick);details.append(canvas);
  const key=document.createElement('p');key.textContent='White start · teal route · gold destination · red disconnected. Estimated clearance, independent of NPC navmesh.';details.append(key);if(expanded)paint();else box.append(details)
 }
}
function physiology(warnings,notes,fmt){
 if(readings?.bays>0&&!readings.map?.includes("~")){
  const groups=cabinGroups(readings.map||'',readings.bays);
  if(groups>1)warnings.push('Cabin map · '+groups+' separate clusters. Check passages and ladders between mapped bays.');
  notes.push(groups?'Cabin map · '+readings.bays+' bays · '+groups+' connected region'+(groups===1?'':'s')+' by adjacency and detected ladders. Doors and crew routes unverified.':'Cabin connectivity unavailable. Refresh after interior growth finishes.')
 }
 const v=readings?.vitals;
 if(!v||v.length<19||!v.every(Number.isFinite)){
  notes.push('Core organ health and growth readings unavailable.');return
 }
 const [level,rank,next,xp,goal,instability,mutation,limit,heat,regen,dry,enabled]=v;
 notes.push('Growth · level '+level+' · rank '+rank+(goal?' · '+fmt(xp)+' / '+fmt(goal)+' XP':' · level cap')+(next?' · next rank at level '+next:''));
 if(!enabled){notes.push('Core organ simulation disabled.');return}
 const names=['Heart','Lungs','Mantle','Vascular rails','Glands','Mesh','Egg chamber'];
 const injured=[];
 names.forEach((name,i)=>{
  const hp=v[12+i];
  if(hp<1)injured.push(name+' '+fmt(100*hp)+'%'+(regen>0?' · ~'+Math.ceil((1-hp)/regen-1e-6)+' repair pulses':''));
 });
 if(injured.length){
  warnings.push('Core organ damage · '+injured.join(' / '));
  if(dry)warnings.push('Organ repair paused · replenish aether.');
  else notes.push('Current organ recovery · '+fmt(100*regen)+' percentage points per pulse while supplied.')
 }else notes.push('All seven core organs healthy.');
 notes.push('Thrust heat · +'+fmt(heat)+' instability/s before cooling · instability '+fmt(instability)+' / '+fmt(limit));
 if(instability>=limit)warnings.push('Critical instability · vent before flight.');
 else if(instability>=mutation)warnings.push('Mutation threshold reached · review instability before flight.')
}
// Mirrors Structure::solve in SkeletalLoad.h. Evaluate every edit with
// the same bind frames used by the runtime, even with a missing preview mesh.
function solveSkeleton(stroke=0,captured=null){
 if(!rig||!rows.length)return null;
 const frames=captured??rig.sockets.map(([,p,m])=>[p,m]);
 const placed=solve(rows,frames,flags,stroke).poses;
 const load=()=>({mass:0,first:[0,0,0],force:0,moment:0,ratio:0,output:100});
 const branch=rows.map(load),root=rig.sockets.map(load),bone=rig.bones.map(load);
 const merge=(dst,src)=>{dst.mass+=src.mass;dst.first=plus(dst.first,src.first)};
 const g=.2*ambient,a=.25,k=.00980665;
 function assess(b,p,capacity,span){
  const [x,y,z]=plus(b.first,mul(p,-b.mass));
  b.force=b.mass*k*Math.hypot(g,a);
  b.moment=k*Math.hypot(Math.abs(y*g)+Math.abs(z*a),x*g,x*a);
  b.ratio=(b.force+b.moment/span)/capacity;
  if(b.ratio>1)b.output=Math.max(1,Math.round(100/b.ratio))
 }
 for(let i=rows.length-1;i>=0;i--){
  const part=condition[i];if(part.offline)continue;
  const t=placed[i],b=branch[i],m=modules[rows[i][0]],scale=rows[i][8]/100;
  b.own=m.massKg*scale**3;
  merge(b,{mass:b.own,first:mul(t.center,b.own)});
  assess(b,t.base,m.ratingKN*scale**2*part.hp/100,2*scale);
  merge(part.parent<0?root[t.root]:branch[part.parent],b)
 }
 rig.sockets.forEach(([id,p],i)=>{
  assess(root[i],frames[i][0],.4*rig.ratingKN,4);
  merge(bone[id],root[i])
 });
 for(let i=bone.length-1;i>=0;i--){
  const [,parent,p]=rig.bones[i];
  assess(bone[i],p,rig.ratingKN,8);
  if(parent>=0)merge(bone[parent],bone[i])
 }
 // Sampling a pose must never feed its load back into the next stroke.
 if(stroke||captured)return {branch,root,bone};
 placed.forEach((t,i)=>{
  const part=condition[i];if(part.offline)return;
  let limit=Math.min(branch[i].output,root[t.root].output,condition[part.parent]?.limit??100);
  for(let j=rig.sockets[t.root][0];j>=0;j=rig.bones[j][1])limit=Math.min(limit,bone[j].output);
  part.limit=limit;
  part.output=Math.min(part.output,limit)
 });
 return {branch,root,bone}
}
function structuralCheck(warnings,notes,fmt){
 if(!rows.length)return;
 if(!skeleton){warnings.push('Skeletal profile unavailable. Load the creature and refresh to check loads.');return}
 const {branch,root,bone}=skeleton;
 const percent=b=>fmt(100*b.ratio)+'%';
 notes.push('Skeleton · '+fmt(root.reduce((n,b)=>n+b.mass,0))+' kg of attached grafts · '+fmt(ambient)+' g exterior · '+fmt(ambient*.2)+' g after innate lift · 0.25 g manoeuvre reserve');
 const describe=(name,b)=>{
  if(!b.mass)return;
  const line=name+' · '+fmt(b.mass)+' kg · '+fmt(b.force)+' kN · '+fmt(b.moment)+' kN·m · '+percent(b)+' of rating';
  if(b.ratio>1)warnings.push(line+' · overload limits output to '+b.output+'%. Repair, shorten or redistribute this branch.');
  else if(b.ratio>=.85)warnings.push(line+' · nearing structural limit');
  else notes.push(line)
 };
 root.forEach((b,i)=>describe(sockets[i]+' → '+rig.bones[rig.sockets[i][0]][0],b));
 bone.forEach((b,i)=>describe(rig.bones[i][0],b));
 branch.forEach((b,i)=>{if(b.ratio>=.85)describe('#'+(i+1)+' '+types[rows[i][0]],b)});
 const heavy=branch.reduce((best,b,i)=>b.mass>branch[best].mass?i:best,0);
 if(branch[heavy].mass)notes.push('#'+(heavy+1)+' '+types[rows[heavy][0]]+' · largest branch including children · '+fmt(branch[heavy].mass)+' kg')
}
// Forward kinematics mirrors LivingHull.cpp at full stride / speed.
// In actor space a joint rotates by B * R * transpose(B) around its pivot.
// Compose parent deltas first so children follow their moving attachment.
let motionFrames=[],playing=false,motionIndex=0,motionTimer,recordedTicks=0,holdCapture=false;
const motionButton=workerMode?{}:button('Motion',()=>{
 if(dockView)pauseDock();
 playing=!playing;
 holdCapture=false;
 clearInterval(motionTimer);
 motionButton.textContent=playing?'Stop motion':'Motion';
 if(playing){motionIndex=motionFrames.length>96?96:0;recordedTicks=0}
 if(playing)motionTimer=setInterval(()=>{
  if(!$('review').open && motionFrames.length && !document.hidden){
   if(holdCapture&&motionFrames[motionIndex]?.recorded)return;
   holdCapture=false;
   if(motionFrames[motionIndex]?.recorded&&++recordedTicks<8)return;
   recordedTicks=0;
   motionIndex=(motionIndex+1)%motionFrames.length;draw()
  }
 },65);
 draw()
});
if(!workerMode)$('focus').parentElement?.append(motionButton);
function stepCapture(){
 const count=motionFrames.length-96;
 if(count<=0)return;
 const next=playing&&motionFrames[motionIndex]?.recorded?(motionIndex-95)%count:0;
 if(!playing)motionButton.onclick();
 holdCapture=true;motionIndex=96+next;
 draw()
}
if(typeof document!=='undefined'){
 const step=button('Next capture',stepCapture);
 step.title='Hold a recorded pose for inspection. Click again to advance. Stop motion exits.';
 $('focus').parentElement?.append(step);
 motionButton.step=step
}
// A Manta twists about the length of the spar. Sample the transverse
// membrane too: its edges move even when the spar itself stays still.
function wingSections(profile){
 const sections=new Map();
 for(const [name,,origin,basis,tip] of profile.joints){
  if(!name.startsWith('Wing_'))continue;
  const span=Math.hypot(...tip),center=plus(origin,mul(tip,.5));
  let low=-.45,high=.45;
  for(const v of hull.vertices){
   const offset=plus(v,mul(center,-1));
   if(Math.abs(dot3(offset,basis[0]))>.5*span||Math.abs(dot3(offset,basis[2]))>1)continue;
   const chord=dot3(offset,basis[1]);
   if(Math.abs(chord)>2.5*span)continue;
   low=Math.min(low,chord);high=Math.max(high,chord)
  }
  sections.set(name,[low,high])
 }
 return sections
}
function limbFrame(profile,phase,bank,fold){
 const sections=profile.sections??=wingSections(profile);
 const transpose=m=>m.map((_,i)=>m.map(v=>v[i]));
 const links=new Map(),result=[];
 const horn=profile.motion==='horn',titan=profile.motion==='titan';
 for(const [name,parent,origin,basis,tip] of profile.joints){
  const side=name.includes('_L')?1:-1,n=Number(name.slice(-1))||1;
  const leg=name.startsWith('Leg_');
  let x=0,y=0,z=0;
  if(leg){
   const row=Number(name[6])-2,tuck=fold*(horn?.16:1);
   y=side*tuck*[-.21,.48,-.33][n-1];
   z=side*tuck*(row*.10+.04*Math.sin(phase+row));
   if(horn&&!fold){
    const tripod=side*(row===0?-1:1);
    z+=side*tripod*Math.cos(phase)*(n===1?.19:.04);
    y+=side*Math.max(0,tripod*Math.sin(phase))*[-.12,.26,-.14][n-1]
   }
  }else if(name.startsWith('Elytra_'))y=side*((titan?.018:.009)*(1+Math.sin(phase))+(titan?.09:.04)*fold);
  else if(profile.motion==='manta'&&name.startsWith('Wing_'))x=side*(.128*Math.sin(phase-.52*n)+.09*bank);
  else if(name.startsWith('Flipper_'))z=side*(.15*Math.sin(phase-.42*n)+.14*bank);
  else if(name.includes('Fluke_')){x=.185*Math.sin(phase-2.5);z=-side*.065*bank}
  else if(name.startsWith('Fin_Spike'))x=.1*Math.sin(phase-.44*n);
  else if(name.startsWith('Fin_Caudal'))z=.06*Math.sin(phase-2);
  else if(name.startsWith('Fin_Dorsal'))z=-.045*bank;
  else z=side*(.10*bank+.105*Math.sin(phase-.35*n));
  const p=links.get(parent);
  const start=p?plus(p.start,rot(p.delta,plus(origin,mul(p.origin,-1)))):origin;
  // LivingHull postmultiplies in X,Y,Z order. Flukes pitch and bank together.
  let turn=basis;
  if(x)turn=compose(turn,axes([x/rad,0,0],0));
  if(y)turn=compose(turn,axes([0,y/rad,0],0));
  if(z)turn=compose(turn,axes([0,0,z/rad],0));
  const local=compose(turn,transpose(basis));
  const delta=p?compose(p.delta,local):local;
  links.set(name,{start,origin,delta});
  result.push({name,start,end:plus(start,rot(delta,tip)),radius:leg?.22:.38});
  if(sections.has(name)){
   const [low,high]=sections.get(name),chord=rot(delta,basis[1]);
   for(const f of [.25,.75]){
    const center=plus(start,mul(rot(delta,tip),f));
    result.push({name:name+' membrane',start:plus(center,mul(chord,low)),end:plus(center,mul(chord,high)),radius:.25*Math.hypot(...tip)})
   }
  }
 }
 result.transforms=links;
 return result
}
// Join matching points of each native link across a single phase interval.
// Long membrane chords need more than a tip trace. Skip stationary traces.
function traceLimb(previous,link,sweeps){
 const at=(l,u)=>plus(mul(l.start,1-u),mul(l.end,u));
 const steps=Math.min(16,Math.max(1,Math.ceil(Math.hypot(...subtract(link.end,link.start))/(2*link.radius))));
 for(let k=0;k<=steps;k++){
  const start=at(previous,k/steps),end=at(link,k/steps);
  if(Math.hypot(...subtract(end,start))<1e-5)continue;
  sweeps.push({name:link.name,radius:link.radius,start,end,source:link})
 }
}
// Express the previous wing in the current target frame. Equal motion
// cancels out, so a following outlet cannot strike its own earlier pose.
function wingTrace(before,now,from,to){
 const carry=p=>{
  const offset=subtract(p,from.center);
  return plus(to.center,rot(to.basis,from.basis.map(a=>dot3(a,offset))))
 };
 const paths=[];
 traceLimb({start:carry(before.start),end:carry(before.end)},now,paths);
 return paths
}
function motionCheck(warnings,notes,boxes,items){
 motionFrames=[];
 motionButton.disabled=!rig?.joints?.length;
 if(motionButton.disabled){
  if(rows.length)warnings.push('Motion profile unavailable. Refresh with the creature loaded.');
  return
 }
 const surface=globalThis.livingSurface;
 const skin=surface?.get(ticket?.[2],rig);
 function previewSkin(meshPose,geometry=skin){
  // Sample only the overlay. Collision tests use every moving face.
  const step=Math.max(1,Math.ceil(geometry.faces.length/(3*640)));
  const preview=new Float32Array(9*Math.ceil(geometry.faces.length/(3*step)));
  for(let j=0,p=0;j<geometry.faces.length;j+=3*step){
   for(let k=j;k<j+3;k++){
    const v=3*geometry.faces[k];
    for(let c=0;c<3;c++)preview[p++]=meshPose.v[v+c]
   }
  }
  return preview
 }
 if(skin)notes.push('Animated skin · '+(skin.faces.length/3)+' moving render triangles · weighted by species joints. Red patches show first contact per graft or muzzle. Load flex is estimated.');
 else if(rows.length)notes.push('Animated mesh unavailable. Using estimated limb widths.');
 const stride=rig.motion==='horn',folding=stride||rig.motion==='titan';
 const phases=folding?[stride?'Tripod stride':'Landed brace','Leg fold','Unfold']:['Level stroke','Port bank','Starboard bank'];
 const wings=[],seen=new Set(),strokes=[],guns=[],peaks=[];
 const stressAt=(i,model)=>Math.max(...loadPath(i,model).map(([,b])=>b.ratio),0);
 poses.forEach((t,i)=>{
  if(condition[i].offline)return;
  if(items[i].id===59)wings.push(i);
  if(items[i].projectile||items[i].scope==='weapon')guns.push(i)
 });
 // Each bank uses the same graft actuator cycle. Reuse the bind-frame
 // moment calculation across banks, keeping the preview geometry separate.
 function strokeAt(sample){
  const angle=sample%16?30*Math.sin(sample*Math.PI/16):0;
  const grafts=wings.length?solve(rows,hull.frames,flags,angle).poses:poses;
  const model=angle?solveSkeleton(angle):skeleton;
  const active=[];
  grafts.forEach((t,i)=>{
   if(condition[i].offline)return;
   const stress=stressAt(i,model);
   if(!peaks[i]||stress>peaks[i].stress)peaks[i]={sample,stress};
   const margin=.04+.20*Math.min(stress,2);
   const half=boxes[i].map(h=>h+margin);
   active.push({i,margin,half,bound:Math.hypot(...half),stress})
  });
  return {grafts,active}
 }
 for(const [mode,label] of phases.entries())for(let sample=0;sample<32;sample++){
  const phase=sample*Math.PI/16,bank=folding?0:[0,-1,1][mode];
  const fold=mode===0?0:mode===1?sample/31:1-sample/31;
  const cache=rig.motionCache??=[];
  const frame=cache[mode*32+sample]??=limbFrame(rig,phase,bank,fold);
  const links=frame.map(link=>({...link}));
  const {grafts,active}=strokes[wings.length?sample:0]??=strokeAt(wings.length?sample:0);
  const blocked=new Set();
  const barrels=guns.map(i=>{
   const t=grafts[i];
   return {i,center:plus(launchOrigin(t),mul(t.out[1],2)),basis:t.out}
  });
  function obstruct(i,name){
   blocked.add(i);
   const key=i+':muzzle';
   if(seen.has(key))return;
   seen.add(key);
   warnings.push('#'+(i+1)+' '+items[i].name+' · '+label+' '+Math.round(100*sample/32)+'% · '+name+' crosses the first 4 m of the firing line. Rotate the muzzle.')
  }
  for(const {i} of barrels){
   const t=grafts[i];
   for(const {i:j,half} of active){
    if(i!==j&&crosses(launchOrigin(t),t.out[1],grafts[j],half.map(h=>h+.08))){
     obstruct(i,'graft #'+(j+1));break
    }
   }
  }
  function wingLink(t,i){
   const start=plus(t.center,mul(t.basis[1],-t.h));
   return {name:'wing sweep #'+(i+1),owner:i,start,end:t.end,radius:Math.max(boxes[i][0],boxes[i][2])}
  }
  for(const i of wings)links.push(wingLink(grafts[i],i))
  // Only cyclic sequences wrap. Fold/unfold are one-way transitions.
  const sweeps=[];
  if(active.length&&(!folding||mode===0||sample>0)){
   // Native trajectories depend only on the rig. Keep per-design hit flags separate.
   const traces=rig.traceCache??=[];
   const key=mode*32+sample;
   if(!traces[key]){
    const prev=(sample+31)%32,index=mode*32+prev;
    const prior=cache[index]??=limbFrame(rig,prev*Math.PI/16,bank,0);
    traces[key]=frame.map((link,j)=>{
     const paths=[];traceLimb(prior[j],link,paths);return paths
    })
   }
   traces[key].forEach((paths,j)=>{
    for(const p of paths)sweeps.push({...p,source:links[j]})
   })
  }
  // The graft actuator is cyclic even when the host folds its legs.
  // Associate each relative trace exclusively with its own target.
  if(wings.length){
   const prev=(sample+31)%32;
   const prior=(strokes[prev]??=strokeAt(prev)).grafts;
   const gunByIndex=new Map(barrels.map(g=>[g.i,g]));
   for(const wing of links.slice(frame.length)){
    const owner=wing.owner,before=wingLink(prior[owner],owner);
    for(const target of active){
     const {i}=target;
     if(i===owner||i===condition[owner].parent)continue;
     for(const path of wingTrace(before,wing,prior[i],grafts[i]))
      sweeps.push({...path,owner,targets:[target],guns:gunByIndex.has(i)?[gunByIndex.get(i)]:[]})
    }
   }
  }
  const contacts=[];
  let skinPreview;
  if(skin){
   const meshPose=surface.pose(skin,mode*32+sample,frame.transforms);
   skinPreview=previewSkin(meshPose);
   for(const {i,half,margin} of active){
    const hit=surface.contact(skin,meshPose,grafts[i],half);
    if(!hit)continue;
    contacts.push(hit.triangle);
    const key=i+':mesh';
    if(seen.has(key))continue;
    seen.add(key);
    warnings.push('#'+(i+1)+' '+items[i].name+' · '+label+' '+(sample+1)+'/32 · '+hit.name+' mesh enters the graft clearance zone including '+margin.toFixed(2)+' m load allowance. Move or shorten the graft.')
   }
   for(const barrel of barrels){
    const hit=surface.contact(skin,meshPose,barrel,[.08,2,.08]);
    if(hit){contacts.push(hit.triangle);obstruct(barrel.i,hit.name+' mesh')}
   }
  }
  for(const link of links.concat(sweeps)){
   // Render triangles replace the capsule at each sampled pose. Retain
   // conservative inter-frame traces and the separate graft wing geometry.
   if(skin&&link.owner===undefined&&!link.source)continue;
   const d=plus(link.end,mul(link.start,-1)),length=Math.hypot(...d);
   if(!length)continue;
   const axis=mul(d,1/length);
   for(const barrel of link.guns??barrels){
    const r=link.radius+.08;
    if(crosses(link.start,axis,barrel,[r,2+link.radius,r],length)){
     link.hit=true;
     if(link.source)link.source.hit=true;
     obstruct(barrel.i,link.name+(skin&&link.owner===undefined?' (estimated sweep)':''))
    }
   }
   for(const {i,margin,half,bound} of link.targets??active){
    const t=grafts[i];
    const reach=length+bound+1.733*link.radius;
    if(Math.abs(t.center[0]-link.start[0])>reach||Math.abs(t.center[1]-link.start[1])>reach||Math.abs(t.center[2]-link.start[2])>reach)continue;
    if(link.owner!==undefined&&(i===link.owner||i===condition[link.owner].parent))continue;
    const r=link.radius;
    if(!crosses(link.start,axis,t,[half[0]+r,half[1]+r,half[2]+r],length))continue;
    link.hit=true;
    if(link.source)link.source.hit=true;
    const key=i+':'+(link.owner===undefined?'body':'wing');
    if(seen.has(key))continue;
    seen.add(key);
    warnings.push('#'+(i+1)+' '+items[i].name+' · '+label+' '+Math.round(100*sample/32)+'% · '+link.name+(skin&&link.owner===undefined?' (estimated sweep)':'')+' enters clearance zone including '+margin.toFixed(2)+' m load allowance. Move or shorten the graft.')
   }
  }
  motionFrames.push({label,links,grafts,blocked,active,contacts,skinPreview,sweeps:sweeps.filter(l=>l.hit)})
 }
 // Recorded poses are independent snapshots. Never wrap, interpolate or
 // connect unrelated hits to the procedural flight or stride sequences.
 const captures=skin?surface.captures(ticket?.[2],rig):[];
 if(skin&&!captures.length)notes.push('No recorded poses available. Refresh with this creature loaded to include its recent movements and hits.');
 if(captures.length){
  if(!captures.some(c=>c.depth))notes.push('Renderer depth unavailable for these recordings. Showing joint reconstruction.');
  const count=k=>captures.filter(p=>p.kind===k).length;
  notes.push('Game capture · '+count(2)+' damage / '+count(1)+' transition / '+count(0)+' other poses. Motion starts with these samples. Refresh for newer readings.');
  if(captures.some(c=>!c.frames))notes.push('Some recorded poses lack growth sockets. Their grafts use the resting attachment frames.');
 }
 const recordedPeaks=[];
 for(const [index,capture] of captures.entries()){
  const {label,links,transforms,frames}=capture;
  const geometry=capture.full||skin;
  if(!index)notes.push(capture.full?'Recorded skin · '+geometry.faces.length/3+' triangles including hidden surfaces reconstructed from the complete bone palette.':'Partial bone palette. Recorded checks cover moving limbs only.');
  const meshPose=surface.pose(geometry,-1,capture.full?capture.palette:transforms);
  const depth=surface.measured(geometry,meshPose,capture.depth);
  const depthPreview=depth?previewSkin(depth.pose,depth.mesh):null;
  if(depth)notes.push('Capture '+(index+1)+' · '+depth.mesh.faces.length/3+' amber triangles from scene depth near the moving skin. Nearby objects can contribute. Hidden surfaces use joint reconstruction.');
  else if(capture.depth)notes.push('Capture '+(index+1)+' · no reliable visible depth overlap. Using the recorded skeleton.');
  function checkDepth(i,t,half,reason){
   if(!depth)return;
   const hit=surface.contact(depth.mesh,depth.pose,t,half);
   if(!hit)return;
   contacts.push(hit.triangle);
   const key=i+':depth:'+reason;
   if(seen.has(key))return;
   seen.add(key);
   warnings.push('#'+(i+1)+' '+items[i].name+' · possible '+reason+' in visible scene depth (capture '+(index+1)+'). Check for foreground objects before moving the graft.')
  }
  const grafts=frames?solve(rows,frames,flags).poses:poses;
  const model=frames?solveSkeleton(0,frames):skeleton;
  const blocked=new Set(),contacts=[],obstacles=new Set(),loads=[],clearance=[];
  function reportHit(i,hit,reason){
   contacts.push(hit.triangle);
   const key=i+':recorded:'+capture.kind+':'+reason;
   if(seen.has(key))return;
   seen.add(key);
   warnings.push('#'+(i+1)+' '+items[i].name+' · '+label+' · '+hit.name+' mesh '+reason+' (capture '+(index+1)+').')
  }
  grafts.forEach((t,i)=>{
   if(condition[i].offline)return;
   const stress=stressAt(i,model);
   const margin=.04+.20*Math.min(stress,2);
   loads[i]=stress;
   if(!recordedPeaks[i]||stress>recordedPeaks[i].stress)recordedPeaks[i]={stress,index,label};
   clearance[i]=boxes[i].map(h=>h+margin);
   checkDepth(i,t,clearance[i],'graft contact');
   const hit=surface.contact(geometry,meshPose,t,clearance[i]);
   if(hit)reportHit(i,hit,'enters the load-adjusted graft clearance zone')
  });
  for(const i of guns){
   const t=grafts[i],barrel={center:plus(launchOrigin(t),mul(t.out[1],2)),basis:t.out};
   checkDepth(i,barrel,[.08,2,.08],'muzzle obstruction');
   const hit=surface.contact(geometry,meshPose,barrel,[.08,2,.08]);
   if(hit){blocked.add(i);reportHit(i,hit,'crosses the first 4 m of the firing line')}
   // Both ends are in the same recorded socket frame. Never compare
   // the muzzle at one instant with the blocker at a different instant.
   clearance.forEach((half,j)=>{
    if(i===j||!crosses(launchOrigin(t),t.out[1],grafts[j],half.map(h=>h+.08)))return;
    blocked.add(i);obstacles.add(j);
    const key=i+':recorded:'+capture.kind+':blocked:'+j;
    if(seen.has(key))return;
    seen.add(key);
    warnings.push('#'+(i+1)+' '+items[i].name+' · '+label+' · graft #'+(j+1)+' enters the first 4 m of the firing line (capture '+(index+1)+').')
   })
  }
  motionFrames.push({label,links,grafts,blocked,contacts,skinPreview:previewSkin(meshPose,geometry),sweeps:[],recorded:true,model,anchors:frames,loads,obstacles,depthPreview})
 }
 recordedPeaks.forEach(({stress,index,label},i)=>{
  const rest=stressAt(i,skeleton);
  if(stress<.85||stress<=rest+.005)return;
  const line='#'+(i+1)+' '+items[i].name+' · '+label+' · peak support load '+Math.round(100*stress)+'% of rating in capture '+(index+1)+' ('+Math.round(100*rest)+'% at rest).';
  if(stress>1)warnings.push(line+' Reduce the load or shorten the branch.');
  else notes.push(line)
 });
 if(wings.length)peaks.forEach(({sample,stress},i)=>{
  const rest=stressAt(i,skeleton);
  if(stress<=rest+.005)return;
  const message='#'+(i+1)+' peak support load · '+Math.round(100*stress)+'% at '+Math.round(100*sample/32)+'% of wing stroke · '+Math.round(100*rest)+'% at rest';
  if(stress>1&&rest<=1)warnings.push(message+'. Shorten the branch or reduce its mass.');
  else notes.push(message)
 });
 notes.push('Motion · '+phases.join(' / ')+' · 96 poses · '+rig.joints.length+' joints · '+seen.size+' clearance warnings. Use Motion beside Focus to inspect red contacts. Limb widths and load flex are estimated.')
}
// Work in the port frame. Intersect the time intervals on every separating
// axis for a translating box vs a triangle, oriented graft or thick segment.
// A collision must overlap on all axes at the SAME time along the leg.
const dockAxes=[[1,0,0],[0,1,0],[0,0,1]];
const subtract=(a,b)=>[a[0]-b[0],a[1]-b[1],a[2]-b[2]];
const vectorCross=([x,y,z],[a,b,c])=>[y*c-z*b,z*a-x*c,x*b-y*a];
function dockSweep(points,edges,normals,pad,center,half,travel){
 let enter=0,leave=1;
 function overlap(axis){
  let lo=Infinity,hi=-Infinity;
  const [x,y,z]=axis;
  for(const v of points){
   const p=x*v[0]+y*v[1]+z*v[2];
   lo=Math.min(lo,p);hi=Math.max(hi,p)
  }
  const h=half[0]*Math.abs(x)+half[1]*Math.abs(y)+half[2]*Math.abs(z)+pad*Math.hypot(x,y,z);
  const mid=dot3(axis,center),v=dot3(axis,travel);
  if(Math.abs(v)<1e-9)return mid+h>=lo&&mid-h<=hi;
  const a=(lo-h-mid)/v,b=(hi+h-mid)/v;
  enter=Math.max(enter,Math.min(a,b));leave=Math.min(leave,Math.max(a,b));
  return enter<=leave
 }
 for(const axis of dockAxes)if(!overlap(axis))return null;
 for(const axis of normals)if(!overlap(axis))return null;
 for(const edge of edges)for(const axis of dockAxes)if(!overlap(vectorCross(edge,axis)))return null;
 return enter
}
function dockCorners(center,basis,half){
 return Array.from({length:8},(_,i)=>plus(center,rot(basis,half.map((h,j)=>i&(1<<j)?h:-h))))
}
let dockModel=0,dockOffset=0,dockRoll=0,dockRuns=[],dockView=null,dockDistance=32;
function dockGeometry(slabs){
 // 1.8 m telescoping collar, module body and adjacent 3 x 3 hab footprint.
 const last=slabs[slabs.length-1],back=last[0][2]+last[1][2];
 return [['collar',[0,0,.9],[.94,.94,.9]],
  ...slabs.map(([p,h])=>['docker',plus(p,[0,0,1.8]),h]),
  ['backing hull',[0,0,back+3.55],[12,12,1.75]]]
}
const dockShift=d=>[dockOffset*Math.max(0,d-6)/26,0,d];
function approach(port,geometry,boxes){
 // The collar seats into the host skin by up to 20 cm. Grafts and moving
 // extremities never receive this allowance.
 const skinGeometry=geometry.map(([name,c,h])=>name==='collar'?[name,plus(c,[0,0,.1]),subtract(h,[0,0,.1])]:[name,c,h]);
 const basis=compose(port.basis,axes([0,0,dockRoll],0));
 const local=v=>basis.map(a=>dot3(a,v)),point=v=>local(subtract(v,port.origin));
 const contacts=new Map();
 const legs=[[32,6],[6,0]].map(([from,to])=>({
  from,to,shift:dockShift(from),travel:subtract(dockShift(to),dockShift(from))
 }));
 function inspect(key,name,points,edges,normals,pad,frame=-1){
  // Broad rejection against the full swept target, including alignment.
  for(let i=0;i<3;i++){
   const min=i===2?0:-12-(i===0?Math.abs(dockOffset):0),max=i===2?46:-min;
   if(points.every(p=>p[i]+pad<min)||points.every(p=>p[i]-pad>max))return
  }
  let best=contacts.get(key)?.distance??-1;
  for(const leg of legs){
   if(best>=leg.from)break;
   for(const [section,c,h] of (key==='skin'?skinGeometry:geometry)){
    const t=dockSweep(points,edges,normals,pad,plus(c,leg.shift),h,leg.travel);
    if(t===null)continue;
    const distance=leg.from+(leg.to-leg.from)*t;
    if(distance<=best)continue;
    best=distance;
    contacts.set(key,{name,section,distance,frame,key})
   }
  }
 }
 const vertices=hull.vertices.map(point);
 for(const f of hull.faces){
  const a=vertices[f[0]],b=vertices[f[1]],c=vertices[f[2]];
  // Allow the host skin at the mating surface, never exclude a whole limb.
  if(Math.max(a[2],b[2],c[2])<.19999)continue;
  const u=subtract(b,a),v=subtract(c,a);
  inspect('skin','resting hull',[a,b,c],[u,v,subtract(c,b)],[vectorCross(u,v)],0)
 }
 const margin=poses.map((_,i)=>.04+.20*Math.min(2,Math.max(0,...loadPath(i).map(([,b])=>b.ratio))));
 function graft(t,i,frame,next){
  const axes=t.basis.map(local);
  const half=boxes[i].map(n=>n+margin[i]),points=dockCorners(point(t.center),axes,half);
  // Union supporting intervals at both ends of a stroke increment. This
  // encloses linear corner motion even between non-overlapping sampled boxes.
  if(next)points.push(...dockCorners(point(next.center),next.basis.map(local),half));
  inspect(i,'graft #'+(i+1),points,axes,axes,0,frame)
 }
 const moving=[];
 poses.forEach((t,i)=>{
  if(condition[i].offline||port.index===i)return;
  moving[i]=rows[i][0]===59||moving[condition[i].parent];
  if(!moving[i]||!motionFrames.length)graft(t,i,-1)
 });
 const folding=['horn','titan'].includes(rig?.motion);
 for(let n=0;n<Math.min(96,motionFrames.length);n++){
  const frame=motionFrames[n];
  // Use flight poses, never a ground stride on final approach.
  if(folding&&n!==63&&n>=32)continue;
  const next=motionFrames[n-n%32+(n+1)%32];
  if(!folding||n===63)frame.links.forEach((l,j)=>{
   if(l.owner!==undefined)return;
   const a=point(l.start),b=point(l.end),points=[a,b],edges=[subtract(b,a)];
   if(!folding){
    const other=next.links[j],c=point(other.start),d=point(other.end);
    points.push(c,d);edges.push(subtract(d,c),subtract(c,a),subtract(d,b))
   }
   inspect('limb',l.name,points,edges,[],l.radius,n)
  });
  if(n<32)moving.forEach((yes,i)=>{if(yes)graft(frame.grafts[i],i,n,next.grafts[i])})
 }
 return {...port,basis,geometry,contacts:[...contacts.values()].sort((a,b)=>b.distance-a.distance)}
}
function dockingCheck(warnings,notes,items,boxes,known){
 dockRuns=[];dockView=null;
 const targets=Object.entries(environment.dockingTargets||{});
 if(!known||!hull.dock||!targets[dockModel]){
  warnings.push('Docking approach unavailable · missing species socket, hull or reference docker.');return
 }
 const [target,slabs]=targets[dockModel],geometry=dockGeometry(slabs);
 const ports=[{name:'Species port',index:-1,origin:hull.dock[0],basis:hull.dock[1]}];
 items.forEach((m,i)=>{
  if(m.category!=='Dockers')return;
  if(condition[i].offline){warnings.push('#'+(i+1)+' Docking tendril offline · excluded from docking approach.');return}
  const t=poses[i];
  const drift=motionFrames.reduce((peak,f)=>Math.max(peak,Math.hypot(...subtract(f.grafts[i].end,t.end))),0);
  const tilt=motionFrames.reduce((peak,f)=>Math.max(peak,Math.acos(Math.min(1,Math.max(-1,dot3(f.grafts[i].out[1],t.out[1]))))/rad),0);
  if(drift>.1||tilt>3)warnings.push('#'+(i+1)+' Docking approach · moving mount drifts '+drift.toFixed(2)+' m / '+tilt.toFixed(1)+'°. Move the tendril onto a rigid branch to hold alignment.');
  ports.push({name:'#'+(i+1)+' Tendril',index:i,origin:t.end,basis:[t.out[0],mul(t.out[2],-1),t.out[1]]})
 });
 notes.push('Docking approach · '+target+' · '+dockRoll+'° roll · '+dockOffset+' m lateral correction · 32 m to capture. Reference hardware and adjacent hull estimate, not a live target scan.');
 if(!motionFrames.length)warnings.push('Docking approach lacks animated limb samples.');
 for(const port of ports){
  const run=approach(port,geometry,boxes);
  dockRuns.push(run);
  const prefix=port.name+' docking approach';
  const hit=run.contacts[0];
  if(!hit){notes.push(prefix+(motionFrames.length?' · no obstruction detected.':' · static test only.'));continue}
  if(run.contacts.length>5)notes.push(prefix+' · '+run.contacts.length+' obstruction groups. Showing the first five.');
  for(const c of run.contacts.slice(0,5)){
   const id=port.index<0&&typeof c.key==='number'?'#'+(c.key+1)+' ':'';
   const phase=c.frame<0?'':' · '+motionFrames[c.frame].label+' '+(c.frame%32+1)+'/32';
   warnings.push(id+prefix+' · '+c.name+' meets '+c.section+' at '+c.distance.toFixed(2)+' m remaining'+phase+'. '+(typeof c.key==='number'?'Move or shorten the graft.':'Try a different roll or port.'))
  }
 }
}
let dockSlider,dockPlay,dockExit,dockTimer;
if(!workerMode){
dockSlider=document.createElement('input');
dockSlider.type='range';dockSlider.min=0;dockSlider.max=32;dockSlider.step=.01;
dockSlider.title='Metres remaining to docking contact';
dockSlider.style.width='10vw';
}
function pauseDock(){
 clearInterval(dockTimer);dockTimer=null;dockPlay.textContent='Run approach'
}
if(!workerMode){
dockSlider.oninput=()=>{pauseDock();dockDistance=Number(dockSlider.value);draw()};
dockPlay=button('Run approach',()=>{
 if(dockTimer){pauseDock();return}
 if(!dockView)return;
 if(playing)motionButton.onclick();
 const stop=dockView.contacts[0]?.distance??0;
 dockDistance=32;dockSlider.value=32;dockPlay.textContent='Pause';
 dockTimer=setInterval(()=>{
  if(document.hidden||$('review').open)return;
  dockDistance=Math.max(stop,dockDistance-.25);
  dockSlider.value=dockDistance;
  // End the animation at the offending phase even after a replay.
  const contact=dockView.contacts[0]?.frame??-1;
  if(!['horn','titan'].includes(rig?.motion)||contact>=0&&contact<32){
   const f=Math.max(0,contact),left=Math.ceil((dockDistance-stop)*4);
   motionIndex=f-f%32+(f%32+160-left)%32
  }
  if(dockDistance===stop)pauseDock();
  draw()
 },50)
});
dockExit=button('End approach',()=>{closeApproach();fit()});
}
function closeApproach(){
 if(workerMode)return;
 pauseDock();dockView=null;dockSlider.hidden=dockExit.hidden=dockPlay.hidden=true
}
if(!workerMode){
closeApproach();
const dockBar=document.createElement('div');
dockBar.append(dockSlider,dockPlay,dockExit);
$('focus').parentElement?.append(dockBar);
}
function dockControls(box){
 if(!dockRuns.length)return;
 caption(box,'Docking simulation · reference target / roll / lateral offset');
 const controls=bar(box);
 function menu(labels,current,update){
  const el=document.createElement('select');
  labels.forEach((s,i)=>el.add(new Option(s,i)));el.selectedIndex=current;
  el.onchange=()=>{update(el.selectedIndex);render()};
  controls.append(el)
 }
 menu(Object.keys(window.dockingTargets),dockModel,i=>dockModel=i);
 menu(['0°','90°','180°','270°'],dockRoll/90,i=>dockRoll=i*90);
 menu(['−4 m','Aligned','+4 m'],1+dockOffset/4,i=>dockOffset=4*(i-1));
 for(const run of dockRuns){
  const first=run.contacts[0];
  box.append(button('Inspect '+run.name+' · '+(first?'first contact at '+first.distance.toFixed(2)+' m':'final capture'),()=>{
   $('review').close();
   if(playing)motionButton.onclick();
   dockView=run;dockDistance=first?.distance??0;
   pauseDock();dockSlider.hidden=dockExit.hidden=dockPlay.hidden=false;dockSlider.value=dockDistance;
   motionIndex=first?.frame>=0?first.frame:['horn','titan'].includes(rig?.motion)?63:0;
   slice=false;$('slice').textContent='Slice off';
   origin=plus(run.origin,mul(run.basis[2],16));
   pan=[0,0];zoom=Math.min(30,Math.min(canvas.width,canvas.height)*.38/(30*unit));
   draw()
  },first?'caution':'reading'))
 }
}
function drawApproach(){
 const {origin:p,basis,geometry,contacts,name}=dockView;
 const world=q=>project(plus(p,rot(basis,q)));
 const shift=dockShift(dockDistance);
 path([32,6,0].map(d=>world(dockShift(d))),'#f0cf71',2);
 dot(world([0,0,0]),'#ffffff',4,name);
 const hit=contacts[0];
 for(const [part,c,h] of geometry){
  const v=dockCorners(plus(c,shift),dockAxes,h).map(world);
  const color=hit?.section===part&&Math.abs(hit.distance-dockDistance)<.02?'#ff644d':part==='collar'?'#f0cf71':part==='docker'?'#89d6ff':'#a1a4cf';
  for(let i=0;i<8;i++)for(const bit of [1,2,4])if(!(i&bit))path([v[i],v[i|bit]],color,1.3)
 }
 ctx.fillStyle='#fff';ctx.font='14px Consolas';
 ctx.fillText(dockDistance.toFixed(2)+' m · '+(hit?'First contact · '+hit.name+' at '+hit.distance.toFixed(2)+' m':'Clear reference approach'),16,canvas.height-65)
}
function biologicalCheck(cost){
 const warnings=[],notes=[],items=rows.map(r=>modules[r[0]]),active=activeModules(),effects=effectTotals(active);
 const species=ticket?.[2]||$('name').textContent;
 const walker=['Horn Ram','Horn Scythe'].includes(species);
 const solo=['Horn Scythe','Space Manta','Manta Scout'].includes(species);
 const count=k=>strength(active,k);
 const fmt=n=>Number(n.toFixed(3));
 physiology(warnings,notes,fmt);
 const known=!!environment.hulls[species]&&!!hull.vertices?.length;
 notes.push('Innate gravity · atmospheric lift, hover and cabin gravity'+(readings?' · cabin setting '+fmt(readings.gravity)+' g':''));
 notes.push('Native heart and neural control · additional organs are optional. '+(walker?'Ground driving uses natural limbs.':'No legs required for flight.'));
 if(!known)warnings.push('Species geometry unavailable. Verify the creature body before relying on clearance estimates.');
 if(solo&&(effects.Passengers||effects.CrewSlots||effects.CrewStations))
  warnings.push('Single-pilot creature cabin · crew and passenger bonuses apply to the bonded vessel only.');
 if(flags&1)warnings.push('Socket restrictions bypassed. Inspect shared outlets and incompatible connections.');
 if(rows.length&&!readings?.mask)warnings.push('Growth rig unavailable. Load the creature and refresh to check attachment roots.');
 const ground=known?Math.min(...hull.vertices.map(v=>v[2])):0;
 const boxes=items.map((m,i)=>halfSize(m,rows[i][8]));
 const propulsion=[0,0];
 structuralCheck(warnings,notes,fmt);
 crewCheck(species,items,boxes,effects,warnings,notes);
 motionCheck(warnings,notes,boxes,items);
 closeApproach();
 dockingCheck(warnings,notes,items,boxes,known);
 poses.forEach((t,i)=>{
  const id='#'+(i+1)+' '+items[i].name+' · ';
  if(readings?.mask&&!(readings.mask&(1<<t.root)))errors.push(id+sockets[t.root]+' growth root missing on the loaded body');
  if(condition[i].offline)return;
  const extent=[0,1,2].map(axis=>boxes[i].reduce((n,h,j)=>n+h*Math.abs(t.basis[j][axis]),0));
  const bottom=t.center[2]-extent[2];
  if(known&&readings?.ramp?.length===2){
   // Same local boarding region as arc_livingshell.AtRamp, using the rotated preview bounds.
   const [x,y]=readings.ramp;
   if(Math.abs(t.center[0]-x+1.25)<=extent[0]+1.25&&Math.abs(t.center[1]-y)<=extent[1]+1.4&&bottom<=2.85&&t.center[2]+extent[2]>=-.75)
    warnings.push(id+'may obstruct the '+species+' boarding ramp. Move it clear of the entrance.')
  }
  if(known&&bottom<ground-.1&&items[i].category!=='Landing Gear')
   warnings.push(id+(walker?'may obstruct the stride':'may touch terrain while landing')+' · '+fmt(ground-bottom)+' m below the resting body. Raise the graft.');
  if(t.root<2&&['Engines','Propulsion'].includes(items[i].category))propulsion[t.root]++;
  if(!motionFrames.length&&(items[i].projectile||items[i].scope==='weapon')){
   const hit=poses.findIndex((other,j)=>i!==j&&!condition[j].offline&&crosses(launchOrigin(t),t.out[1],other,boxes[j]));
   if(hit>=0)warnings.push(id+'graft #'+(hit+1)+' crosses the first 4 m of the firing line. Rotate the muzzle.')
  }
 });
 if(propulsion[0]!==propulsion[1])warnings.push('Uneven propulsion · '+propulsion[0]+' port / '+propulsion[1]+' starboard. Gravity still supplies lift.');
 const stations=Object.keys(effects).filter(k=>/Bench$|Galley$|ResearchStation$/.test(k)).length;
 if(stations){
  if(!readings||readings.bays<0)warnings.push('Board the bonded ship to verify space for '+stations+' workstations.');
  else if(stations>readings.bays*2)warnings.push(stations+' workstations need '+Math.ceil(stations/2)+' growth bays. Only '+readings.bays+' mapped.');
  else notes.push('Workstations · '+stations+' / '+readings.bays*2+' mapped positions')
 }
 if(readings){
  const delta=(effects.Cargo||0)+(effects.ShieldedCargo||0)-readings.applied;
  const projected=readings.capacityNow+delta;
  notes.push('Cargo · '+fmt(readings.weight)+' / '+fmt(projected)+' projected capacity');
  if(readings.weight>projected)(delta<0?errors:warnings).push('Cargo exceeds projected capacity by '+fmt(readings.weight-projected)+'. Unload cargo or add storage.');
 }
 const power='Arc_DAV_ShipPower',boost='Arc_DAV_LivingShipBoost';
 const stock={...balances};
 if(readings){stock[power]=readings.power;stock[boost]=readings.boost}
 const left=k=>(stock[k]??-1)-(cost[k]||0);
 const vessel=operating(active.filter(m=>!m.scope||m.scope==='vessel'));
 const fullRepair={};
 let pulses=0;
 if(condition.some(c=>c.unmeasured))notes.push('Graft health unavailable. Refresh readings to verify operation.');
 else if(items.length)notes.push('Functional grafts · '+active.length+' / '+items.length+' · '+condition.filter(c=>!c.hp).length+' destroyed');
 condition.forEach(({hp,parent,unsupported},i)=>{
  const label='#'+(i+1)+' '+items[i].name+' · ';
  if(unsupported)warnings.push(label+'offline until parent #'+(parent+1)+' regrows or is replaced.');
  if(!unsupported&&hp>condition[i].output)warnings.push(label+((condition[i].limit??100)<condition[i].support?'skeletal load':'damaged structural support')+' limits efficiency to '+condition[i].output+'%');
  if(hp===100)return;
  const steps=(100-hp)/10,energy=linked(items[i])?4:2;
  pulses+=Math.ceil(steps);
  const needs=amount=>({Arc_DAV_Biomass:amount+(hp?0:3),Arc_DAV_BioEnergy:amount*2,[power]:amount*energy});
  for(const [key,n] of Object.entries(needs(steps)))fullRepair[key]=(fullRepair[key]||0)+n;
  const next=Object.entries(needs(Math.min(1,steps))).map(([key,n])=>
   fmt(n)+' '+shortName(key)+(!(left(key)>=n)?' (short)':'')).join(' + ');
  warnings.push(label+(hp?hp+'% health · '+Math.round(efficiency(i)*100)+'% efficiency':'destroyed')+' · next repair '+next)
 });
 if(pulses)notes.push('Full recovery · '+pulses+' paid pulses, one per 5 s outside combat · '+Object.entries(fullRepair).map(([k,n])=>fmt(n)+' '+shortName(k)).join(' + '));
 const discount=1-.1*count(1);
 const sustained=[{},{}];
 function use(label,action,base,factor,m,i){
  const drain={};
  for(const charges of [vessel[action],m?.use?.[action]])for(const [k,n] of Object.entries(charges||{}))drain[k]=(drain[k]||0)+factor*n;
  const resource=action==='boost'?boost:power;
  if(factor===1&&m?.scope==='weapon'&&!m.projectile)base/=Math.max(.1,efficiency(i));
  drain[resource]=(drain[resource]||0)+base;
  if(action!=='boost')drain[power]*=discount;
  for(const [k,n] of Object.entries(m?.ammo||{})){
   if(m.scope==='emitter')drain[k]=(drain[k]||0)+n;
   else{
    const available=parts[rows[i][14]-1]?.ammo?.[k];
    if(available>=0&&available<n)warnings.push(label+' · mount needs '+n+' '+shortName(k)+', has '+fmt(available))
   }
  }
  for(const [k,n] of Object.entries(drain)){
   if(m?.projectile?.cooldown>0){
    const rates=sustained[factor===1?0:1];
    rates[k]=(rates[k]||0)+n/m.projectile.cooldown
   }
   if(!(stock[k]>=0))warnings.push(label+' · '+shortName(k)+' unavailable');
   else if(left(k)<n)warnings.push(label+' · needs '+fmt(n)+' '+shortName(k)+', '+fmt(left(k))+' after installation')
  }
  return Object.entries(drain).map(([k,n])=>fmt(n)+' '+shortName(k)).join(' + ')
 }
 if(readings){
  notes.push('After installation · '+[power,boost].map(k=>shortName(k)+' '+(stock[k]<0?'unavailable':fmt(left(k)))).join(' · '));
  notes.push('Boost · '+use('Boost','boost',20-3*count(4),1)+' / planetary bite · '+use('Bite','bite',2,.25))
 }
 let shots=0;
 items.forEach((m,i)=>{
  if(condition[i].offline||!['weapon','emitter'].includes(m.scope))return;
  shots++;
  const label='#'+(i+1)+' '+m.name;
  const space=use(label+' in space','shot',8,1,m,i),planet=use(label+' on surface','shot',2,.25,m,i);
  notes.push(label+' · space '+space+' / surface '+planet+(m.projectile?' · '+fmt(m.projectile.damage*efficiency(i))+' damage in space / '+fmt(Math.min(35,.3*m.projectile.damage+3*count(3))*efficiency(i))+' on surface':' · surface bolt 90 m/s · 90 m range'));
  if(m.scope==='weapon'&&rows[i][15]&&rows.some((r,j)=>!condition[j].offline&&r[15]===rows[i][15]&&modules[r[0]].scope==='emitter'))
   warnings.push(label+' · natural emitter takes priority in surface group '+rows[i][15])
 });
 if(!shots&&vessel.shot)notes.push('Shared shot · space '+use('Space shot','shot',8,1)+' / surface '+use('Surface shot','shot',2,.25));
 const supply={[power]:16+(effects.PowerRecovery||0)/5,Arc_DAV_BioEnergy:(effects.BioEnergyRecovery||0)/5,Arc_DAV_Biomass:(effects.BiomassRecovery||0)/5};
 sustained.forEach((rates,index)=>{
  const label=index?'Surface':'Space';
  const draw=Object.entries(rates).map(([key,rate])=>{
   const deficit=rate-(supply[key]||0);
   const seconds=deficit>0&&stock[key]>=0?Math.max(0,left(key))/deficit:null;
   if(seconds!==null&&seconds<5&&left(key)>0)warnings.push(label+' · under 5 s of '+shortName(key)+' at full emitter fire. Fire in bursts.');
   return shortName(key)+' '+fmt(rate)+'/s'+(seconds===null?(deficit<=0?' covered':''):' (~'+fmt(seconds)+' s)')
  });
  if(draw.length)notes.push(label+' · all emitters at maximum rate · '+draw.join(' / '))
 });
 if(Object.keys(sustained[0]).length)notes.push('Endurance uses averaged organ pulses and nominal power recovery. External refills and ammunition regeneration excluded.');
 const linkedCount=items.filter(linked).length;
 if(linkedCount)notes.push('Equipment links · '+linkedCount+' checked for source and installation costs. No timed assimilation requirement.');
 notes.push('Unverified · full skin deformation, terrain contact, crew navigation and species evolution paths.');
 if(shots||vessel.shot)notes.push('Shot estimates use default power, before recharge delays and other loads. Custom bindings may change costs. Ammunition stays at full cost.');
 return {warnings:[...new Set(warnings)],notes}
}
function showCheck(){
 const box=$('findings');box.replaceChildren();dockControls(box);crewControls(box);
 $('reviewSpecies').textContent=($('name').textContent||'Living ship')+' · '+rows.length+' / '+capacity+' grafts';
 $('reviewCounts').textContent=errors.length+' errors · '+report.warnings.length+' warnings';
 for(const [title,kind,lines] of [['Fix before applying','fault',errors],['Review before flight','caution',report.warnings],['Anatomy and resources','reading',report.notes]]){
  if(!lines.length)continue;
  caption(box,title);
  for(const text of lines){
   const index=Number(/^#(\d+)/.exec(text)?.[1])-1;
   const item=rows[index]?button(text,()=>{$('review').close();select(index);$('focus').click()}):document.createElement('p');
   item.textContent=text;item.className=kind;box.append(item)
  }
 }
 $('confirm').disabled=!!errors.length||!ticket;
 $('confirm').textContent=report.warnings.length?'Apply with warnings':'Apply design';
 if(!$('review').open){box.scrollTop=0;$('review').showModal()}
}
// Shared worker entry point. Graph methods are restored after structured clone.
function checkInput(id){
 const species=ticket?.[2]||$('name').textContent;
 return {id,rows,flags,hull,modules,types,parts,original,balances,effectCaps,rig,ambient,readings,
  species,errors,dockModel,dockOffset,dockRoll,known:!!window.hulls[species],targets:window.dockingTargets}
}
function evaluateDesign(data){
 ({rows,flags,hull,modules,types,parts,original,balances,effectCaps,rig,ambient,readings,
   errors,dockModel,dockOffset,dockRoll}=data);
 ticket=[0,0,data.species];
 environment.hulls=data.known?{[data.species]:hull}:{};
 environment.dockingTargets=data.targets;
 poses=solve(rows,hull.frames,flags).poses;
 condition=graftCondition();
 skeleton=solveSkeleton();
 report=biologicalCheck(bill());
 const maps=crewMaps.map(({put,nearest,connect,route,...g})=>g);
 return {id:data.id,errors,condition,skeleton,report,motionFrames,dockRuns,maps,bill:billLabel.textContent}
}
let checker=null,revision=0,activeCheck=0,checking=false,workerFailed=false,watchdog;
function fallback(){
 clearTimeout(watchdog);
 checker?.terminate();checker=null;workerFailed=true;activeCheck=0;
 if(checking){checking=false;render()}
}
function submitCheck(){
 if(activeCheck)return;
 try{
  if(!checker){
   checker=new Worker('main.js');
   checker.onerror=checker.onmessageerror=fallback;
   checker.onmessage=({data})=>{
    if(data.id!==activeCheck)return;
    clearTimeout(watchdog);activeCheck=0;
    if(!checking)return;
    if(data.id!==revision){submitCheck();return}
    ({errors,condition,skeleton,report,motionFrames,dockRuns}=data);
    crewMaps=data.maps.map(g=>{
     const model={...g,...crewGrid(g.step,g)};
     return g.expand?{title:g.title,make:()=>model}:model
    });
    $('bill').textContent=data.bill;
    motionButton.disabled=!rig?.joints?.length;
    checking=false;finishRender(true)
   }
  }
  activeCheck=revision;
  watchdog=setTimeout(fallback,15000);
  checker.postMessage(checkInput(revision))
 }catch{fallback()}
}
function render(){
 if(!hull)return;
 ({poses,errors}=solve(rows,hull.frames,flags));
 if(unknown)errors.push('Unknown saved module · restore its catalogue or explicitly reset');
 condition=graftCondition();
 revision++;
 if(ticket&&!workerFailed&&typeof Worker==='function'){
  checking=true;closeApproach();motionFrames=[];dockRuns=[];crewMaps=[];skeleton=null;
  $('save').disabled=$('confirm').disabled=$('check').disabled=true;
  $('check').textContent=$('status').textContent='Checking biology...';
  if($('review').open)$('findings').replaceChildren();
  // Keep editing available while the expensive checks run.
  $('total').textContent='GRAFTS   '+rows.length+' / '+capacity;
  $('undo').disabled=!history.length;$('redo').disabled=!future.length;
  library();installedList();fields();
  draw();submitCheck();return
 }
 checking=false;
 skeleton=solveSkeleton();
 report=biologicalCheck(bill());
 finishRender()
}
function finishRender(alreadyListed=false){
 errors=[...new Set(errors)];
 $('check').disabled=false;
 const label=(n,word)=>n+' '+word+(n===1?'':'s');
 $('check').textContent='Biological check · '+(errors.length?label(errors.length,'error'):report.warnings.length?label(report.warnings.length,'warning'):'Ready');
 $('check').className=errors.length?'fault':report.warnings.length?'caution':'reading';
 if($('review').open)showCheck();
 $('total').textContent='GRAFTS   '+rows.length+' / '+capacity;
 if(!alreadyListed)library();
 installedList();
 $('undo').disabled=!history.length;$('redo').disabled=!future.length;
 $('save').disabled=!!errors.length||!ticket;
 $('status').textContent=errors[0]||report.warnings[0]||(!rows.length?'Automatic growth':'Valid · all grafts connected');
 $('status').style.color=errors.length?'#ffa18a':report.warnings.length?'#ffce7a':'';
 const current=activeModules(),count=k=>strength(current,k),round=n=>Number(n.toFixed(3));
 $('summary').textContent='Power draw '+round(100-10*count(1))+'% · speed +'+round(10*count(2))+'% · damage +'+round(3*count(3))+' · boost '+round(20-3*count(4))+' · heart '+round(25+10*count(5))+'%';
 const effects=effectTotals(activeModules());
 $('summary').textContent+=Object.entries(effects).map(([k,v])=>' · '+effectText(k,v)).join('');
 fields();draw()
}
function installedList(){
 const list=$('list'),scroll=list.scrollTop,query=$('installed').value.trim().toLowerCase();
 list.replaceChildren();
 rows.forEach((r,i)=>{
  const location=r[1]<6?sockets[r[1]]:'#'+(parentOf(r[1])+1)+' / '+branchOf(r[1])+' '+(outletAt(poses,r[1])?.type||'?');
  const c=condition[i];
  const status=!c||c.unmeasured?'':!c.hp?'Destroyed':(c.offline?'Offline · ':'')+c.hp+'%';
  const label='#'+(i+1)+'   '+types[r[0]]+'   ·   '+location+(status?' · '+status:'')+(c?.limit<100?' · Overload '+c.limit+'% cap':'');
  if(/^#?\d+$/.test(query)?Number(query.replace('#',''))!==i+1:!label.toLowerCase().includes(query))return;
  const b=button(label,e=>select(i,e.shiftKey||e.ctrlKey),selected.has(i)?'active':'');
  b.style.borderLeft='4px solid '+tint(r);list.append(b)
 });
 if(rows.length&&!list.children.length)list.textContent='No matching grafts';
 list.scrollTop=scroll
}
if(!workerMode)$('installed').oninput=()=>{installedList();$('list').scrollTop=0};
function settings(){
 const el=$('config');el.replaceChildren();
 for(const [key,label,lo,hi] of [['angle','Angle step °',1,90],['offset','Nudge cm',1,500],['deck','Deck step cm',1,500],['maxOffset','Maximum offset cm',1,500],['maxScale','Maximum scale %',100,400],['toggle','Toggle key'],['x','X handle'],['y','Y handle'],['z','Z handle'],['open','Allow any socket'],['nodes','Experimental outlet rotation']]){
  let bit=key==='open'?1:key==='nodes'?2:0;
  const d=bar(el),l=document.createElement('label'),input=document.createElement('input');l.textContent=label;l.htmlFor='opt'+key;input.id=l.htmlFor;
  input.type=bit?'checkbox':lo?'number':key==='toggle'?'text':'color';
  if(bit)input.checked=!!(flags&bit);else input.value=opts[key];
  if(lo){input.min=lo;input.max=hi}
  input.onchange=()=>{
   if(bit)change(()=>{flags=input.checked?flags|bit:flags&~bit;if(bit===2&&!input.checked)rows.forEach(r=>r.fill(0,10,13))});
   else{
    opts[key]=lo?Math.min(hi,Math.max(lo,Math.round(+input.value))):key==='toggle'?(/^[a-qs-z]$/i.test(input.value)&&input.value.toUpperCase()!=='F'?input.value.toUpperCase():'H'):input.value;
    input.value=opts[key];try{localStorage.setItem('livingTools',JSON.stringify(opts))}catch{}render()
   }
  };d.append(l,input)
 }
 $('settings').hidden=false
}
function pick(x,y){
 return picks.filter(({v})=>[x,y].every((q,i)=>q>=Math.min(...v.map(p=>p[i]))-12&&q<=Math.max(...v.map(p=>p[i]))+12)).reverse()
}
if(!workerMode){
canvas.oncontextmenu=e=>{
 e.preventDefault();
 let pop=$('pop');pop.replaceChildren();
 if(!hidden)for(let i=0;i<at;i++){
  const t=poses[i];
  if(slice&&Math.abs(t.center[2]-deck)>Math.max(.25,opts.deck/100))continue;
  for(const [id,port] of t.ports){
   const [x,y]=project(port.point);
   if(Math.hypot(x-e.offsetX,y-e.offsetY)>13)continue;
   const n=socketId(i,id),child=modules[rows[at][0]];
   const blocked=!(flags&1)&&(!accepts(child,port.type)||!child.roots.includes(t.root)||rows.some((r,j)=>at!==j&&r[1]===n));
   const b=button('Attach to #'+(i+1)+' · '+id+' '+port.type,()=>{
    pop.hidden=true;change(()=>rows[at][1]=n)
   });
   b.disabled=blocked;pop.append(b)
  }
 }
 for(const {i} of pick(e.offsetX,e.offsetY)){
  let b=button('#'+(i+1)+'  '+types[rows[i][0]],ev=>{select(i,ev.shiftKey);pop.hidden=true});b.style.color=tint(rows[i]);pop.append(b)
 }
 if(!pop.children.length)pop.textContent='No grafts here';
 pop.hidden=false;pop.style.left=Math.max(0,Math.min(e.offsetX,canvas.width-pop.offsetWidth))+'px';pop.style.top=Math.max(0,Math.min(e.offsetY,canvas.height-pop.offsetHeight))+'px'
};
canvas.onpointerdown=e=>{
 $('pop').hidden=true;if(e.button===2||!hull)return;
 const x=e.offsetX,y=e.offsetY;
 drag={x,y,yaw,pitch,pan,old:snapshot(),shift:e.shiftKey||e.button===1,h:handles.find(({q})=>Math.hypot(q[0]-x,q[1]-y)<13),rot:e.altKey};
 canvas.setPointerCapture(e.pointerId)
};
canvas.onpointermove=e=>{
 if(!drag)return;
 const dx=e.offsetX-drag.x,dy=e.offsetY-drag.y;
 if(!drag.moved&&Math.hypot(dx,dy)<3)return;
 drag.moved=true;
 if(drag.h){
  let {p,q,i}=drag.h,axis=plus(q,mul(p,-1)),len=Math.hypot(...axis);
  if(len<3||locks[i])return;
  const distance=(dx*axis[0]+dy*axis[1])/len;
  rows=JSON.parse(drag.old)[0];
  const step=drag.rot?(modules[rows[at][0]].rigid?90:opts.angle):opts.offset;
  edit((drag.rot?5:2)+i,step*Math.round((drag.rot?distance:100*distance/(zoom*unit))/step),true);
  // Invalidate an older check during the drag. Schedule its replacement on release.
  checking=false;revision++;$('save').disabled=$('check').disabled=true;
  // Rebuild the catalogue and long attachment lists only when the drag ends.
  ({poses,errors}=solve(rows,hull.frames,flags));draw()
 }else if(drag.shift){pan=plus(drag.pan,[dx,dy]);draw()}
 else{yaw=drag.yaw+dx*.01;pitch=Math.max(-1.57,Math.min(1.57,drag.pitch+dy*.01));draw()}
};
canvas.onpointerup=e=>{
 if(!drag)return;
 if(drag.h&&drag.moved){history.push(drag.old);future=[];render()}
 else if(!drag.moved)select(pick(e.offsetX,e.offsetY)[0]?.i??-1,e.shiftKey);
 drag=null
};
canvas.onpointercancel=()=>{if(drag?.h)restore(drag.old);drag=null};
canvas.onwheel=e=>{e.preventDefault();zoom=Math.min(45,Math.max(.1,zoom*Math.exp(-e.deltaY*.0015)));draw()};
}
function filterChanged(){library();$('library').scrollTop=0}
if(!workerMode){
for(const key of ['category','origin','sort','available','target'])$(key).onchange=filterChanged;
$('query').oninput=filterChanged;
$('resetFilters').onclick=()=>{resetFilters();filterChanged()};
for(const [key,step] of [['prev',-1],['next',1]])$(key).onclick=()=>{
 const c=$('category');c.selectedIndex=(c.selectedIndex+step+c.length)%c.length;filterChanged()
};
$('undo').onclick=()=>{if(history.length){future.push(snapshot());restore(history.pop())}};
$('redo').onclick=()=>{if(future.length){history.push(snapshot());restore(future.pop())}};
$('opts').onclick=settings;$('done').onclick=()=>{$('settings').hidden=true};
$('home').onclick=fit;$('top').onclick=()=>{yaw=0;pitch=Math.PI/2;draw()};$('side').onclick=()=>{yaw=Math.PI/2;pitch=0;draw()};
$('focus').onclick=()=>{if(at>=0){origin=poses[at].center;pan=[0,0];zoom=Math.min(35,65/unit);draw()}};
$('down').onclick=()=>{deck-=opts.deck/100;draw()};$('up').onclick=()=>{deck+=opts.deck/100;draw()};
$('slice').onclick=()=>{slice=!slice;$('slice').textContent=slice?'Slice on':'Slice off';draw()};
$('clear').onclick=()=>change(()=>{rows=[];at=-1;selected.clear();flags=0;unknown=false});
}
function send(save){
 if(save&&(checking||drag?.h))return;
 closeApproach();
 clearInterval(motionTimer);playing=false;motionButton.textContent='Motion';
 if(!ticket||save&&errors.length)return;
 if(!bridge){$('status').textContent=save?'Preview only · no game connected':'Preview only';return}
 const name=$('alias').value.trim().slice(0,24);
 if(osfui.action(save?'designSave':'designCancel',ticket[0],ticket[1],encode(),name)){
   checking=false;ticket=null;$('save').disabled=true
 }
}
if(workerMode){
 if(typeof importScripts==='function'){
  try{importScripts('motionSkin.js','motionSurface.js')}catch(e){console.warn('Living ship skin unavailable',e)}
 }
 self.onmessage=({data})=>self.postMessage(evaluateDesign(data))
}else{
$('check').onclick=showCheck;
$('back').onclick=()=>$('review').close();
$('refresh').onclick=()=>{
 if(!bridge||!ticket)return;
 $('snapshot').textContent='Refreshing ship readings…';
 $('refresh').disabled=true;
 refreshTimeout=setTimeout(()=>{
  $('snapshot').textContent='No update. Stay near the parked home ship and retry.';
  $('refresh').disabled=false
 },6000);
 osfui.action('designRefresh',ticket[0],ticket[1])
};
$('confirm').onclick=()=>{if(!errors.length){$('review').close();send(true)}};
$('save').onclick=()=>report.warnings.length?showCheck():send(true);$('cancel').onclick=()=>send(false);
window.addEventListener('keydown',e=>{
 if($('review').open)return;
 const key=e.key.toUpperCase();
 if(key==='ESCAPE'){if(!$('settings').hidden)$('settings').hidden=true;else send(false);return}
 if(e.target.matches('input,select')||!$('settings').hidden)return;
 if(e.ctrlKey&&['Z','Y','C','V'].includes(key)){
  e.preventDefault();if(key==='Z')$('undo').click();if(key==='Y')$('redo').click();
  if(at>=0&&key==='C')clip=rows[at].slice();
  if(at>=0&&clip&&key==='V'){fields();Array.from($('fields').querySelectorAll('button')).find(b=>b.textContent==='Paste').click()}
 }else if(key===opts.toggle){hidden=!hidden;document.body.classList.toggle('clean',hidden);draw()}
 else if(key==='R')$('down').click();else if(key==='F')$('up').click();else if(key==='DELETE')remove()
});
window.addEventListener('resize',draw);
if(bridge){
 osfui.data.on('designer',load);
 osfui.ready.then(()=>{osfui.viewReady()});
}else if(window.previewModules)load(['0','0','Horn Ram','1,0,2,0,0,0,0,0,0,0,100,1,0,0,0,2,1,0,0,0,0,0,0,100,1,0,0,0','','Offline preview']);
}
