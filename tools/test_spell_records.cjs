// node test_spell_records.cjs catalog.json patterns.json combined.json
// Pass the combined file back to SpellCraftDecodeTest for native round trips.
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const js = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"), "utf8");
function section(from, to) {
  const start = js.indexOf(from), end = js.indexOf(to,start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
const [catalog, patterns, output] = process.argv.slice(2);
const read = file => JSON.parse(fs.readFileSync(file,"utf8"));
const test = new Function("assert","row", `
  const fields = {}, el = id => fields[id] ||= {value:""};
  const document = {createElement: () => ({children:[],options:[],
    add(option) { this.options.push(option); }, appendChild(child) { this.children.push(child); }})};
  function Option(text,value) { Object.assign(this,{text,value}); }
  const osfui = {available:()=>true};
  ${section("  const records = new Map();","  function effectRow(")}
  ${section("  function customRecipe()", "  function drawCustom()")}
  library = row[8];
  projectileFeatures = row[7][10];
  cellCosts = row[7][8];
  assert.equal(projectileFeatures.motion,1);
  const bodies = Object.keys(library.projectiles), blasts = Object.keys(library.explosions);
  const [a,b,c] = bodies;
  const donor = [a,75,60,0,blasts[0],4,90,c,8,100];
  const blank = [b,5,5,200,"",0,0,"",0,0];
  custom = {school:row[2], material:row[5], delivery:"aimed", effects:[[row[4][0][0],10,0]],
    mod:[1,0,0,100,100],when:null,payload:null,target:"actor",record:[...donor]};
  let button, menus;
  function drawCustom() {
    const host = document.createElement();
    recordPicker(host,custom.record);
    const [copy,...labels] = host.children[0].children;
    button = copy;
    menus = Object.fromEntries(labels.map(label => [label.textContent,label.children[0]]));
    priceCustom();
  }
  function reuse(name) {
    const menu = menus["Reuse " + name];
    menu.value = menu.options[1].value;
    menu.onchange();
  }
  const results = [];
  function capture() {
    assert.equal(el("craftApply").disabled,false);
    results.push([customRecipe(),"",parseFloat(el("balance").textContent)]);
  }
  drawCustom();
  button.onclick();
  button.onclick();
  assert(recordParts.every(p => p.saved.size === 1));
  custom.record = [...blank];
  drawCustom();
  capture();
  assert(!menus["Reuse Fragments"]);
  reuse("Trajectory");
  assert.deepEqual(custom.record,[b,75,60,0,"",0,0,"",0,0]);
  reuse("Explosion");
  assert.deepEqual(custom.record,[b,75,60,0,blasts[0],0,0,"",8,100]);
  capture();
  reuse("Fragments");
  assert.deepEqual(custom.record,[b,...donor.slice(1)]);
  capture();
  custom.record[1] = 6;
  reuse("Trajectory");
  assert.equal(custom.record[1],75);
  const old = library.projectiles[c];
  delete library.projectiles[c];
  custom.record = [...blank];
  reuse("Fragments");
  assert.deepEqual(custom.record,blank);
  library.projectiles[c] = old;
  for (const [index,value] of [[1,76],[2,4],[3,201],[5,5],[6,91],[7,""],[8,0],[9,101],[5,0],[4,""]]) {
    const bad = [...donor];
    bad[index] = value;
    assert(recordError(bad));
  }
  // Keep exhaustive coverage for the original donors. Exercise every imported
  // ID in every slot without generating hundreds of millions of recipes.
  const baseBodies = bodies.filter(x=>!x.includes("_Imported_"));
  const baseBlasts = blasts.filter(x=>!x.includes("_Imported_"));
  const mixes = [];
  for (const body of baseBodies) for (const blast of baseBlasts) for (const child of baseBodies)
    mixes.push([body,blast,child]);
  for (let i=0;i<Math.max(bodies.length,blasts.length);i++)
    mixes.push([bodies[i%bodies.length],blasts[(i+19)%blasts.length],bodies[(i+47)%bodies.length]]);
  for (const [body,blast,child] of mixes) {
    custom.record = [body,35,40,100,blast,2,15,child,3,20];
    drawCustom();
    capture();
    reuse("Explosion");
    assert.deepEqual(custom.record,[body,35,40,100,blasts[0],2,15,child,8,100]);
    capture();
  }
  const panel=document.createElement();
  projectileControls(panel);
  const inputs=panel.children[0].children.map(l=>l.children[0]);
  assert.equal(inputs.length,4);
  for (const [i,value] of [90,3,15,5].entries()) {
    inputs[i].value=String(value);
    inputs[i].onchange();
    capture();
  }
  assert.deepEqual(custom.motion,[90,3,15,5]);
  const slot=panel.children[1].children[0].children.find(c=>c.onchange);
  assert.equal(slot.options.length,43);
  for (const option of slot.options.slice(1)) {
    slot.value=option.value;
    slot.onchange();
    assert.equal(custom.summon,option.value);
    assert.deepEqual(custom.motion,[90,3,15,5]);
    capture();
  }
  const impact=panel.children[2].children[0].children.find(c=>c.onchange);
  assert.equal(impact.options.length,134);
  for (const key of ["GravityMatrix","DevouringChaos","EnergyLeach","Shrinkwarp","ChargedRunes","Wildmagic","Shadowphase","Bloom","ClusterBomb","Hydra","Forking","Saw","LightningOrb","MagmaOrb","Flail","ElectricOrb","ElectricCharge","ReflectEnergy","Chain","Stun","Irradiate","DragonBreath","FlameLance","VineOrb","ColdSpiral","Groundburst","Mortar","Meteorite","LobbingGrenade","Splitter","ChaosBalls","NeedleShower","Twining","RatSwarm","Embed","Cluster","Portal","Storm","SteelRain","Hailstorm","MiniTwister","MagneticTwister","ShadowVortex","Field","Cloak","Ward","Repair","Host","Well","Spirally","Liquid","Imbue","Dash","SlowTime","AngelSeraph","AngelCherub","AngelOphanim","Calm","Frenzy","HostOfChains","CatchProjectile","BurgeoningGrowth","Extract","Regrow","Amalgam"]) assert(impact.options.some(o=>o.value===key));
  for(const option of impact.options.slice(1)) {
    impact.value=option.value;
    impact.onchange();
    assert.deepEqual(custom.impactShape,[option.value,100,100]);
    assert.deepEqual(custom.motion,[90,3,15,5]);
    assert(custom.summon);
    capture();
    const tuned=document.createElement();
    projectileControls(tuned);
    const [radius,secondary]=tuned.children[2].children.slice(1).map(l=>l.children[0]);
    radius.value="150"; radius.onchange();
    secondary.value="125"; secondary.onchange();
    assert.deepEqual(custom.impactShape,[option.value,150,125]);
    capture();
    custom.when=[1,1,1,25,0];
    custom.payload=[[row[4][0][0],5,0]];
    priceCustom();
    capture();
    custom.when=custom.payload=null;
  }
  for (const [base,partner] of projectilePairs()) {
    for (const first of [base,partner]) {
      selectImpact([first,115,90]);
      const start=document.createElement();
      projectileControls(start);
      const menu=start.children[3].children[0].children[0];
      assert(menu.options.some(o=>o.value===(first===base ? partner : base)));
      menu.value=first===base ? partner : base;
      menu.onchange();
      assert.equal(custom.impactShape[0],base);
      assert.equal(custom.paired[0],partner);
      assert.deepEqual((first===base ? custom.impactShape : custom.paired).slice(1),[115,90]);
      const paired=document.createElement();
      projectileControls(paired);
      const [a,b]=paired.children[3].children.slice(1).map(l=>l.children[0]);
      a.value="130"; a.onchange();
      b.value="85"; b.onchange();
      assert.deepEqual(custom.paired,[partner,130,85]);
      custom.contacts=[["Pulse",100,100]];
      custom.when=[1,1,1,25,0];
      custom.payload=[[row[4][0][0],5,0]];
      priceCustom();
      capture();
      delete custom.contacts;
      custom.when=custom.payload=null;
      menu.value=""; menu.onchange();
      assert(!custom.paired);
    }
  }
  assert(projectileFeatures.mix);
  const keys=Object.keys(projectileFeatures.impacts);
  for (const [i,key] of keys.entries()) {
    selectImpact([key,100,100]);
    const host=document.createElement();
    projectileControls(host);
    const add=host.children.at(-1).children[0].children.at(-1);
    assert.deepEqual(add.options.slice(1).map(o=>o.value).sort(),keys.filter(k=>k!==key).sort());
    const other=keys[(i+1)%keys.length];
    add.value=other;
    add.onchange();
    const edited=document.createElement();
    projectileControls(edited);
    const [remove,x,y]=edited.children.at(-2).children.map(l=>l.children.at(-1));
    x.value="115"; x.onchange();
    y.value="75"; y.onchange();
    assert.deepEqual(custom.mix,[[other,115,75]]);
    capture();
    remove.value=""; remove.onchange();
    assert(!custom.mix);
  }
  selectImpact(["Flail",100,100]);
  custom.paired=["Imbue",130,75];
  custom.contacts=[["Pulse",100,100]];
  custom.mix=["Shadowphase","LightningOrb","Hydra","Bloom","Storm","Mine","Ward","Spirally","Slam","ChargedRunes"].map(k=>[k,125,85]);
  custom.when=[1,1,1,25,0];
  custom.payload=[[row[4][0][0],5,0]];
  priceCustom();
  capture();
  for (const key of ["Imbue","Pulse","Flail","Hydra","Missing"]) {
    custom.mix.push([key,100,100]);
    assert(customRecipeError(customRecipe()));
    custom.mix.pop();
  }
  delete custom.contacts;
  delete custom.mix;
  custom.when=custom.payload=null;
  custom.paired=["Embed",100,100];
  assert(customRecipeError(customRecipe()));
  selectImpact(["Spirally",100,100]);
  assert(!custom.paired);
  custom.Air=[75,6];
  custom.CellG=[35,10];
  const cells=document.createElement();
  cellControls(cells);
  const timing=cells.children[0].children.find(label=>label.textContent==="Cell effects").children[0];
  for (const key of ["Splitter","Spirally"]) {
    impact.value=key;
    impact.onchange();
    for (const value of ["hit","cast"]) {
      timing.value=value;
      timing.onchange();
      assert.equal(custom.cellImpact,value==="hit" ? true : undefined);
      capture();
    }
  }
  delete custom.Air;
  delete custom.CellG;
  for (const bad of [["WaterBolt",49,100],["RiftPair",100,151],["SlowTime",100,151],["Crossfire",100,100],["Calm",100,151]]) {
    custom.impactShape=bad;
    assert(customRecipeError(customRecipe()));
  }
  impact.value="";
  impact.onchange();
  assert(!custom.impactShape);
  custom.summon="form:FluxDeployTurret";
  assert(customRecipeError(customRecipe()));
  slot.value="";
  slot.onchange();
  assert(!custom.summon);
  for (const input of inputs) {
    input.value="0";
    input.onchange();
  }
  assert(!custom.motion);
  const parts=document.createElement();
  borrowMotion(parts,[60,1,10,2]);
  for(const b of parts.children) b.onclick();
  assert.deepEqual(custom.motion,[60,1,10,2]);
  slot.value=slot.options[1].value;
  slot.onchange();
  capture();
  assert.equal(projectileFeatures.contacts.length,14);
  custom.impactShape=["Splitter",100,100];
  for (const key of projectileFeatures.contacts) {
    const extra=document.createElement();
    projectileControls(extra);
    const contactRow=pairPartners(custom.impactShape[0]).length ? 4 : 3;
    const menu=extra.children[contactRow].children[0].children[0];
    assert(menu.options.some(o=>o.value===key));
    menu.value=key;
    menu.onchange();
    const tuned=document.createElement();
    projectileControls(tuned);
    const extent=tuned.children[contactRow].children[1].children[0];
    extent.value="120";
    extent.onchange();
    const second=tuned.children[contactRow+1].children[0].children[0];
    assert(!second.options.some(o=>o.value===key));
    second.value=key==="Embed" ? "Push" : "Embed";
    second.onchange();
    assert.deepEqual(custom.contacts,[[key,120,100],[second.value,100,100]]);
    capture();
    second.value="";
    second.onchange();
    assert.equal(custom.contacts.length,1);
    menu.value="";
    menu.onchange();
    assert(!custom.contacts);
  }
  custom.contacts=[["Stun",100,100],["Stun",100,100]];
  assert(customRecipeError(customRecipe()));
  custom.impactShape=["Deluge",100,100];
  useKnife(custom);
  assert(!custom.contacts);
  assert(!custom.impactShape);
  assert(!custom.record && !custom.summon && !custom.motion);
  console.log("All 133 projectile behaviors, follow-ups, summon slots, combined motion, removal, borrowing and knife switch passed");
  return results;
`);
const recipes = test(assert,read(catalog)[0]);
fs.writeFileSync(output,JSON.stringify([...read(patterns),...recipes]));
console.log(recipes.length,"projectile recipes passed Grid checks");
