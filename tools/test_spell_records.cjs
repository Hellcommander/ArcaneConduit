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
  return results;
`);
const recipes = test(assert,read(catalog)[0]);
fs.writeFileSync(output,JSON.stringify([...read(patterns),...recipes]));
console.log(recipes.length,"projectile recipes passed Grid checks");
