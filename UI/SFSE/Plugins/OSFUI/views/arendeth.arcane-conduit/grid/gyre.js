"use strict";
(() => {
  const $ = id => document.getElementById(id);
  const defaults = "074500";
  const labels = [
    ["Primary cast", "Left Alt + tap Auxiliary"],
    ["Alternate cast", "Left Alt + Kick + tap Auxiliary"],
    ["Ground release", "Tap Left Alt in Whirlwind"],
    ["Aerial release", "Tap Left Alt in helicopter spin"],
    ["Whirlwind", "Left Alt + hold Auxiliary"],
    ["Helicopter", "Hold Kick while spinning"]
  ];
  const choices = ["7801236","7801236","40123","50123","012","012"];
  const attacks = [
    ["Gravity hook","15 AE · 22 m","Pull the first target toward the blade tip."],
    ["Repulsion lance","13 AE · 18 m","Drive the target away along the cast line."],
    ["Updraft","18 AE · 16 m","Lift a target off the ground."],
    ["Gravity hammer","22 AE · 20 m","Drive the target down with a crushing pulse."],
    ["Cinder gust","40 heat","Launch five streams of burning wind ahead."],
    ["Cinder halo","65 heat","Fan twelve burning streams out from overhead."],
    ["Gravlance","15 AE","Cast the original catalog spell with normal targeting."],
    ["Spear thrust","No Essence","Strike with the spearhead alone. Only the point can score a hit."],
    ["Lance thrust","13 AE · 18 m","Thrust, then fire Repulsion Lance from the extended tip."]
  ];
  const spin = [
    ["Whirlwind","10 AE/s","Standard sweeping damage and Essence use."],
    ["Heavy sweep","13.5 AE/s","Increase sweep damage by 35%."],
    ["Light sweep","7.5 AE/s","Trade 25% of sweep damage for longer spins."]
  ];
  const rotor = [
    ["Helicopter","+9 AE/s","Raise the axe overhead and lift up to 3 m."],
    ["High lift","+12.15 AE/s","Climb faster and lift up to 4.05 m."],
    ["Short lift","+6.75 AE/s","Lift up to 2.25 m at a reduced drain."]
  ];
  const bank = index => index === 4 ? spin : index === 5 ? rotor : attacks;
  let current=defaults, draft=defaults, selected=0, waiting=false, loaded=false;
  const live=osfui.available();
  function el(tag,text) {
    const e=document.createElement(tag);
    e.textContent=text;
    return e;
  }
  function button(on,click) {
    const b=document.createElement("button");
    b.type="button";
    b.setAttribute("aria-pressed",String(on));
    b.addEventListener("click",click);
    return b;
  }
  function draw(status) {
    const slots=$("gySlots"), options=$("gyOptions");
    slots.replaceChildren();
    labels.forEach(([name,key],i)=>{
      const b=button(i===selected,()=>{selected=i;draw();slots.children[i].focus();});
      b.append(el("small",name.toUpperCase()),el("strong",bank(i)[draft[i]][0]),el("span",key));
      slots.append(b);
    });
    $("gyLabel").textContent="MOVE "+(selected+1)+" / 6";
    $("gyTitle").textContent=labels[selected][0];
    options.replaceChildren();
    [...choices[selected]].forEach((id,j)=>{
      const [title,cost,note]=bank(selected)[id];
      const b=button(draft[selected]===id,()=>{
        draft=draft.slice(0,selected)+id+draft.slice(selected+1);
        draw();options.children[j].focus();
      });
      const line=el("strong",title);
      line.append(el("em",cost));
      b.append(line,el("span",note));
      b.disabled=waiting || !loaded;
      options.append(b);
    });
    const total=[10,13.5,7.5][draft[4]]+[9,12.15,6.75][draft[5]];
    $("gySummary").textContent="Full lift   "+Number(total.toFixed(2))+" Arcane Essence/s   ·   Chain stays on the left fist.\nRelease Left Alt after entering the spin. Tap it again to trigger the selected release.";
    $("gyApply").disabled=$("gyUndo").disabled=waiting || !loaded || current===draft;
    $("gyReset").disabled=waiting || !loaded || draft===defaults;
    $("gyStatus").textContent=status || (waiting?"Waiting for game…":!loaded?"Reading moves…":draft!==current?"Unapplied changes":live?"Current moves":"Offline preview");
  }
  function request(action,...args) {
    waiting=true;
    draw();
    osfui.action(action,...args);
    clearTimeout(request.timeout);
    request.timeout=setTimeout(()=>{
      if(waiting) {waiting=false;draw("No reply. Reopen Poleaxe to refresh.");}
    },3500);
  }
  osfui.data.on("gyreMoves",value=>{
    const code=String(value);
    if(code.length!==6 || !choices.every((list,i)=>list.includes(code[i]))) return;
    const applied=waiting && loaded && draft===code;
    current=draft=code;
    loaded=true;
    waiting=false;
    draw(applied?"Moves applied. Save the game to keep them.":"Current moves");
  });
  $("gyReset").onclick=()=>{draft=defaults;draw();};
  $("gyUndo").onclick=()=>{draft=current;draw();};
  $("gyApply").onclick=()=>{
    if(live) request("gyreApply",draft);
    else {current=draft;draw("Preview only. No game connected.");}
  };
  document.addEventListener("arcmode",e=>{
    if(e.detail!=="gyre") return;
    $("viewTitle").textContent="Poleaxe spell grid";
    $("viewLead").textContent="Select a slot, choose a move and apply your loadout. AE is Arcane Essence.";
    if(live) {loaded=false;request("gyreRead");}
    else {loaded=true;draw();}
  });
})();
