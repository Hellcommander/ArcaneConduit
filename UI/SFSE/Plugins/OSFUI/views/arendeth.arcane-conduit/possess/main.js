"use strict";
const byId = id => document.getElementById(id);
let data, pick = 0;
function assign(slot) {
  if (data) osfui.action("possessAssign",data.revision,slot,pick);
}
function button(parent,label,run,selected=false) {
  const b=document.createElement("button");
  b.textContent=b.title=label;
  if (selected) b.className="selected";
  b.onclick=run;
  byId(parent).appendChild(b);
}
function render() {
  const scroll=byId("abilities").scrollTop;
  byId("abilities").replaceChildren();
  byId("slots").replaceChildren();
  byId("host").textContent=data.host.split("|").slice(-3).filter(Boolean).join("  /  ") || "Current host";
  data.names.forEach((name,i)=>{
    const n=data.slots.indexOf(i);
    button("abilities",(n<0?"":("["+ (n+1) +"]  "))+name,()=>{pick=i;render();},i===pick);
  });
  button("abilities","Clear a slot",()=>{pick=-1;render();},pick===-1);
  data.slots.forEach((idx,i)=>button("slots",(i+1)+"     "+(data.names[idx]??"—"),()=>assign(i)));
  byId("abilities").scrollTop=scroll;
  byId("status").textContent=data.saved ? "Select an ability, then click a slot or press 1–8. Assigned abilities swap places." : "Changed for this session only. Could not save favorites.";
}
function closeBar(){osfui.action("possessClose");}
byId("close").onclick=closeBar;
document.addEventListener("keydown",e=>{
  if(e.repeat)return;
  if(e.key==="Escape"||e.key==="9")closeBar();
  else if(/^[1-8]$/.test(e.key))assign(Number(e.key)-1);
  else if(data && ["ArrowUp","ArrowDown"].includes(e.key)){
    e.preventDefault();
    pick=Math.max(-1,Math.min(data.names.length-1,pick+(e.key==="ArrowDown"?1:-1)));
    render();
    byId("abilities").querySelector(".selected").scrollIntoView({block:"nearest"});
  }
});
osfui.data.on("possessBar",raw=>{
  const next=typeof raw==="string"?JSON.parse(raw):raw;
  if(!next?.names)return;
  if(data?.revision!==next.revision)pick=0;
  data=next;render();
});
osfui.action("possessRead");
