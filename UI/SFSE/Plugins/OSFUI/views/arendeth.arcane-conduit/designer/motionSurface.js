// Weighted render surfaces for the biological check. Only the current species
// owns a pose cache. Never send the full vertex buffers through postMessage.
globalThis.livingSurface=(()=>{
 const Math=globalThis.Math;
 let cache;
 function unpack(text,ArrayType){
  const bytes=atob(text),buf=new Uint8Array(bytes.length);
  for(let i=0;i<bytes.length;i++)buf[i]=bytes.charCodeAt(i);
  return new ArrayType(buf.buffer)
 }
 function get(name,rig){
  const data=globalThis.motionSkins?.[name];
  if(!data||data.names.length!==rig.joints.length||data.names.some((n,i)=>n!==rig.joints[i][0]))return null;
  const key=JSON.stringify([name,rig.motion,rig.joints]);
  if(cache?.key===key)return cache;
  cache=null;
  return cache={key,names:data.names,xyz:unpack(data.xyz,Float32Array),ids:unpack(data.ids,Uint8Array),
   weights:unpack(data.weights,Uint16Array),faces:unpack(data.faces,data.wide?Uint32Array:Uint16Array),poses:[]}
 }
 // Decode the complete mesh only for a live actor with its whole palette.
 function complete(name,rig,indices){
  const data=globalThis.motionSkins?.[name]?.complete;
  if(!data||!data.names.every(n=>indices.has(n)))return null;
  const skin=get(name,rig);
  if(!skin)return null;
  return skin.complete??={names:data.names,bind:unpack(data.bind,Float32Array),
   xyz:unpack(data.xyz,Float32Array),ids:unpack(data.ids,Uint8Array),
   weights:unpack(data.weights,Uint16Array),faces:unpack(data.faces,data.wide?Uint32Array:Uint16Array)}
 }
 function pose(mesh,index,links){
  if(index>=0&&mesh.poses[index])return mesh.poses[index];
  const {xyz,ids,weights,faces}=mesh;
  const transforms=new Float64Array((mesh.names.length+1)*12);
  transforms[0]=transforms[4]=transforms[8]=1;
  mesh.names.forEach((name,i)=>{
   const {delta,origin,start}=links.get(name),o=12*(i+1);
   for(let k=0;k<3;k++){
    transforms[o+k]=delta[0][k];transforms[o+3+k]=delta[1][k];transforms[o+6+k]=delta[2][k];
    transforms[o+9+k]=start[k]-delta[0][k]*origin[0]-delta[1][k]*origin[1]-delta[2][k]*origin[2]
   }
  });
  const v=new Float32Array(xyz.length),m=transforms;
  for(let p=0,j=0;p<v.length;p+=3,j+=4){
   const x=xyz[p],y=xyz[p+1],z=xyz[p+2];
   let X=0,Y=0,Z=0,total=0;
   for(let k=j;k<j+4;k++){
    const w=weights[k];if(!w)continue;
    const o=12*ids[k];total+=w;
    X+=w*(m[o]*x+m[o+3]*y+m[o+6]*z+m[o+9]);
    Y+=w*(m[o+1]*x+m[o+4]*y+m[o+7]*z+m[o+10]);
    Z+=w*(m[o+2]*x+m[o+5]*y+m[o+8]*z+m[o+11])
   }
   v[p]=X/total;v[p+1]=Y/total;v[p+2]=Z/total
  }
  const bounds=batchBounds(v,faces);
  if(index<0)return {v,bounds};
  return mesh.poses[index]={v,bounds}
 }
 function batchBounds(v,faces){
  const bounds=new Float32Array(6*Math.ceil(faces.length/192));
  for(let i=0,b=0;i<faces.length;i+=192,b+=6){
   let x=Infinity,y=x,z=x,X=-x,Y=-x,Z=-x;
   for(let j=i;j<Math.min(i+192,faces.length);j++){
    const p=3*faces[j];
    x=Math.min(x,v[p]);y=Math.min(y,v[p+1]);z=Math.min(z,v[p+2]);
    X=Math.max(X,v[p]);Y=Math.max(Y,v[p+1]);Z=Math.max(Z,v[p+2])
   }
   bounds[b]=x;bounds[b+1]=y;bounds[b+2]=z;bounds[b+3]=X;bounds[b+4]=Y;bounds[b+5]=Z
  }
  return bounds
 }
 // Separating axes of a triangle and an axis-aligned box in graft space.
 function intersects(a,b,c,h){
  for(let i=0;i<3;i++)if(Math.min(a[i],b[i],c[i])>h[i]||Math.max(a[i],b[i],c[i])< -h[i])return false;
  function separates(x,y,z){
   const r=h[0]*Math.abs(x)+h[1]*Math.abs(y)+h[2]*Math.abs(z);
   const p=x*a[0]+y*a[1]+z*a[2],q=x*b[0]+y*b[1]+z*b[2],s=x*c[0]+y*c[1]+z*c[2];
   return Math.min(p,q,s)>r||Math.max(p,q,s)< -r
  }
  function edge(x,y,z){return separates(0,z,-y)||separates(-z,0,x)||separates(y,-x,0)}
  const x=b[0]-a[0],y=b[1]-a[1],z=b[2]-a[2],u=c[0]-a[0],v=c[1]-a[1],w=c[2]-a[2];
  return !(edge(x,y,z)||edge(u,v,w)||edge(u-x,v-y,w-z)||separates(y*w-z*v,z*u-x*w,x*v-y*u))
 }
 function contact(mesh,{v,bounds},box,h){
  const {faces,weights,ids,names}=mesh,{center,basis}=box;
  const extent=center.map((_,k)=>Math.abs(basis[0][k])*h[0]+Math.abs(basis[1][k])*h[1]+Math.abs(basis[2][k])*h[2]);
  const lo=center.map((x,k)=>x-extent[k]),hi=center.map((x,k)=>x+extent[k]);
  const a=[0,0,0],b=[0,0,0],c=[0,0,0];
  function local(p,out){
   const x=v[p]-center[0],y=v[p+1]-center[1],z=v[p+2]-center[2];
   for(let k=0;k<3;k++)out[k]=x*basis[k][0]+y*basis[k][1]+z*basis[k][2]
  }
  for(let i=0;i<bounds.length;i+=6){
   if(bounds[i]>hi[0]||bounds[i+1]>hi[1]||bounds[i+2]>hi[2]||bounds[i+3]<lo[0]||bounds[i+4]<lo[1]||bounds[i+5]<lo[2])continue;
   const stop=Math.min(faces.length,i*32+192);
   for(let j=i*32;j<stop;j+=3){
    const p=3*faces[j],q=3*faces[j+1],r=3*faces[j+2];
    local(p,a);local(q,b);local(r,c);
    if(!intersects(a,b,c,h))continue;
    if(mesh.depth)return {name:'Visible depth',triangle:[p,q,r].map(o=>[v[o],v[o+1],v[o+2]])};
    let best=0,name;
    for(let f=j;f<j+3;f++)for(let k=4*faces[f];k<4*faces[f]+4;k++){
     if(ids[k]&&weights[k]>best){best=weights[k];name=names[ids[k]-1]}
    }
    return {name,triangle:[p,q,r].map(o=>[v[o],v[o+1],v[o+2]])}
   }
  }
 }
 // A captured joint already includes the entire parent chain. Remove its
 // bind orientation exactly once, keeping growth scale and joint translation.
 function captures(name,rig){
  const live=rig.live;
  if(!live||typeof live.species!=='string'||!live.species||!name.replaceAll(' ','').endsWith(live.species)||
    !Array.isArray(live.names)||!Array.isArray(live.frames)||live.frames.length>10)return [];
  const indices=new Map(live.names.map((n,i)=>[n,12*i]));
  if(rig.joints.some(([n])=>!indices.has(n)))return [];
  if(indices.size!==live.names.length)return [];
  const full=complete(name,rig,indices);
  const result=[];
  for(const [slot,row] of live.frames.entries()){
   if(!Array.isArray(row)||row.length!==8)continue;
   const [kind,shock,fold,walk,bank,left,right,raw]=row;
   if(![0,1,2].includes(kind)||!row.slice(1,7).every(Number.isFinite)||!Array.isArray(raw)||
      raw.length!==live.names.length*12||!raw.every(Number.isFinite))continue;
   function read(n){
    const i=indices.get(n);
    if(i===undefined)return null;
    const vec=(j,k)=>raw.slice(i+j,i+j+3).map(x=>x/k);
    const point=vec(0,1000),basis=[3,6,9].map(j=>vec(j,100000));
    if(Math.hypot(...point)>1000||basis.some(v=>Math.hypot(...v)<.00005||Math.hypot(...v)>20))return null;
    return [point,basis]
   }
   const transforms=new Map(),links=[];
   let valid=true;
   for(const [joint,,origin,basis,tip] of rig.joints){
    const transform=read(joint);
    if(!transform){valid=false;break}
    const [start,current]=transform;
    const delta=compose(current,basis.map((_,k)=>basis.map(v=>v[k])));
    transforms.set(joint,{start,origin,delta});
    links.push({name:joint,start,end:plus(start,rot(delta,tip)),radius:0})
   }
   // Full mesh uses each BSSkin inverse bind, without rounding pivots
   // through the structural catalogue. Keep the limb-only map independent.
   const palette=new Map();
   if(full)for(const [i,n] of full.names.entries()){
    const transform=read(n);
    if(!transform){valid=false;break}
    const [point,current]=transform;
    const vector=k=>Array.from(full.bind.subarray(12*i+k,12*i+k+3));
    palette.set(n,{origin:[0,0,0],start:plus(point,rot(current,vector(9))),
     delta:compose(current,[vector(0),vector(3),vector(6)])})
   }
   if(!valid)continue;
   const frames=sockets.map(s=>read('Growth_'+s));
   const label=['Recorded motion','Recorded transition','Recorded damage'][kind];
   const views=Array.isArray(live.views)?live.views.slice(0,4):[live.depth];
   result.push({kind,transforms,links,full,palette,depth:views.find(view=>view?.index===slot)??null,frames:frames.every(Boolean)?frames:null,
    label:label+' · hit '+shock+'% · fold '+fold+'% · walk '+walk+'% · bank '+bank+'% · L/R '+left+'/'+right+'%'})
  }
  return result
 }
 // Reconstruct the visible surface from the scene depth, independently of
 // the rig. Only retain connected samples supported by the projected skin.
 // Scene depth has no actor ID, so this is advisory, never a replacement.
 function measured(mesh,pose,sample){
  if(!sample||typeof sample.data!=='string'||sample.data.length>200000||
    !Array.isArray(sample.clip)||sample.clip.length!==12||!sample.clip.every(Number.isFinite))return null;
  const W=256,H=144,N=W*H,m=sample.clip;
  const depth=new Float32Array(N);
  let raw;
  try{raw=atob(sample.data)}catch{return null}
  let cursor=0;
  const word=i=>raw.charCodeAt(i)*256+raw.charCodeAt(i+1);
  for(let i=0;i<raw.length;i+=2){
   if(i+1>=raw.length||cursor>=N)return null;
   const value=word(i);
   if(value)depth[cursor++]=value*.005;
   else{
    i+=2;
    if(i+1>=raw.length||!word(i))return null;
    cursor+=word(i)
   }
  }
  if(cursor!==N)return null;
  // Invert the three independent clip rows X,Y,W. Projected positions
  // retain perspective depth, so a varying surface is not affine in Z.
  const A=m.slice(0,3),B=m.slice(4,7),C=m.slice(8,11);
  const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
  const U=cross(B,C),V=cross(C,A),T=cross(A,B);
  const det=A[0]*U[0]+A[1]*U[1]+A[2]*U[2];
  if(!Number.isFinite(det)||Math.abs(det)<1e-6)return null;
  const p=pose.v,screen=new Float32Array(p.length),front=new Float32Array(N).fill(Infinity);
  for(let i=0;i<p.length;i+=3){
   const x=p[i],y=p[i+1],z=p[i+2],w=m[8]*x+m[9]*y+m[10]*z+m[11];
   screen[i]=((m[0]*x+m[1]*y+m[2]*z+m[3])/w+1)*W/2-.5;
   screen[i+1]=(1-(m[4]*x+m[5]*y+m[6]*z+m[7])/w)*H/2-.5;
   screen[i+2]=w
  }
  const f=mesh.faces;
  for(let j=0;j<f.length;j+=3){
   const a=f[j]*3,b=f[j+1]*3,c=f[j+2]*3;
   if(Math.min(screen[a+2],screen[b+2],screen[c+2])<.1)continue;
   const x=screen[a],y=screen[a+1],bx=screen[b],by=screen[b+1],cx=screen[c],cy=screen[c+1];
   const D=(by-cy)*(x-cx)+(cx-bx)*(y-cy);
   if(Math.abs(D)<1e-7)continue;
   const x0=Math.max(0,Math.ceil(Math.min(x,bx,cx))),x1=Math.min(W-1,Math.floor(Math.max(x,bx,cx)));
   const y0=Math.max(0,Math.ceil(Math.min(y,by,cy))),y1=Math.min(H-1,Math.floor(Math.max(y,by,cy)));
   for(let r=y0;r<=y1;r++)for(let q=x0;q<=x1;q++){
    const i=r*W+q;if(!depth[i])continue;
    const u=((by-cy)*(q-cx)+(cx-bx)*(r-cy))/D,v=((cy-y)*(q-cx)+(x-cx)*(r-cy))/D;
    if(u<0||v<0||u+v>1)continue;
    const z=1/(u/screen[a+2]+v/screen[b+2]+(1-u-v)/screen[c+2]);
    if(z<front[i])front[i]=z
   }
  }
  const xyz=new Float32Array(N*3),ok=new Uint8Array(N),faces=[];
  for(let i=0;i<N;i++){
   const z=depth[i];if(!z||Math.abs(z-front[i])>.18)continue;
   const x=((i%W+.5)*2/W-1)*z-m[3],y=(1-(Math.floor(i/W)+.5)*2/H)*z-m[7];
   for(let k=0;k<3;k++)xyz[3*i+k]=(x*U[k]+y*V[k]+(z-m[11])*T[k])/det;
   ok[i]=1
  }
  function triangle(a,b,c){
   if(!ok[a]||!ok[b]||!ok[c])return;
   const da=depth[a]-front[a],db=depth[b]-front[b],dc=depth[c]-front[c];
   if(Math.max(da,db,dc)-Math.min(da,db,dc)>.065)return;
   if(Math.max(depth[a],depth[b],depth[c])-Math.min(depth[a],depth[b],depth[c])>.35)return;
   faces.push(a,b,c)
  }
  for(let i=0;i<N-W;i++)if(i%W<W-1){
   triangle(i,i+1,i+W);triangle(i+1,i+W+1,i+W)
  }
  if(!faces.length)return null;
  return {mesh:{faces,depth:true},pose:{v:xyz,bounds:batchBounds(xyz,faces)}}
 }
 return {get,pose,contact,intersects,captures,measured}
})();
