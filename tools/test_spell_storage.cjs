// Recreate the Grid view between writes and reads. Only browser storage
// survives. Run with the catalog exported by SpellCraftDecodeTest.
const assert = require("node:assert/strict");
const fs = require("node:fs"), path = require("node:path");
const js = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"),"utf8");
function section(from,to) {
  const start = js.indexOf(from), end = js.indexOf(to,start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
const rows = JSON.parse(fs.readFileSync(process.argv[2],"utf8"));
const open = new Function("window","rows","field = \"SteelRain\"",`
  const fields = {}, el = id => fields[id] ||= {value:""};
  const document = {createElement: () => ({children:[], options:[],
    add(option){this.options.push(option)}, appendChild(node){this.children.push(node)}})};
  function Option(text,value){Object.assign(this,{text,value})}
  ${section("  const records = new Map();","  function effectRow(")}
  ${section("  function customRecipe()", "  function priceCustom()")}
  ${section("      records.clear();","      const select = el(\"schoolFilter\");")}
  const body = Object.keys(library.projectiles)[0], blast = Object.keys(library.explosions)[0];
  const effect = rows[0][4][0][0];
  custom = {delivery:"aimed",record:[body,45,35,80,blast,2,30,body,5,75],
    effects:[[effect,6,0]], when:[5,15,4,25,35],target:field,fieldTune:["v",110,125],
    payload:[[effect,100000,0],[effect,210.5,2]], mod:[1,0,0,100,100]};
  let buttons, menus;
  custom.impactShape=["RiftPair",120,135];
  custom.motion=[70,2,12,3];
  custom.summon=Object.keys(projectileFeatures.summons)[0];
  function drawCustom(){
    buttons = {}; menus = {};
    const host = document.createElement();
    recordPicker(host,custom.record);
    triggerPicker(host);
    manageParts(host);
    for (const row of host.children) for (const node of row.children) {
      if (node.onclick) buttons[node.textContent] = node;
      else menus[node.textContent] = node.children.find(child => child.onchange);
    }
  }
  drawCustom();
  return {
    counts:()=>partLists.slice(0,6).map(m => m.size),
    recipe:customRecipe,
    message:()=>el("craftStatus").textContent,
    click:name => buttons[name].onclick(),
    choose(name,i=1) {
      const menu = menus[name];
      if (!menu) throw Error("Missing "+name+" among "+Object.keys(menus));
      menu.value = String(menu.options[i].value);
      menu.onchange();
    },
    reset(){
      delete custom.impactShape;
      delete custom.motion;
      delete custom.summon;
      custom.record = [body,10,10,100,"",0,0,"",0,0];
      setTrigger(null);
      drawCustom();
    },
    options:name => menus[name]?.options.length || 0,
    fill(){
      for(let i=1;i<=65;i++) {
        custom.when[1] = i;
        buttons["Copy trigger parts"].onclick();
      }
    }
  };
`);
let raw;
const browser = {localStorage:{getItem(){return raw}, setItem(k,v){raw=v}}};
const disasters = require("../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json")
  .imports["D2R / DruidPoisonDisaster"];
const imports = require("../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json").imports;
const elements = [...imports["D2R / DruidEarthMagic"], ...imports["D2R / DruidWeatherMagic"]]
  .filter(row => ["Crystal Shards","Jagged Earth","Black Ice","Diamond Dust","Lightning Rod","Sheet Lightning","Rainfront","Freezing Fog","High Sun","Solar Flare","Flash Freeze","Storm Cell","Sun Dog","Heatstroke","Whiteout","Breaking Weather","Weatherwise","Eye of the Tempest","Rain Shadow","Heart of the Tempest"].includes(row.name));
elements.push(...imports["D2R / DruidHydromancy"]);
elements.push(...imports["D2R / DruidBaromancy"]);
elements.push(...imports["D2R / QuillRatDruid"]);
assert.equal(elements.length,93);
for (const {recipe} of [...disasters,...elements]) {
  raw = undefined;
  const field = recipe.field || recipe.target;
  const source = open(browser,rows,field);
  source.click("Copy trigger parts");
  const restored = open(browser,rows);
  restored.reset();
  restored.choose("Reuse condition");
  restored.choose("Reuse delivery");
  restored.choose("Replace follow-up effects");
  const [, , spec] = JSON.parse(restored.recipe());
  assert.equal(spec.target,field);
  assert.deepEqual(spec.fieldTune,["v",110,125]);
  assert.deepEqual(spec.payload,JSON.parse(source.recipe())[2].payload);
}
raw = undefined;
let grid = open(browser,rows);
const original = grid.recipe();
grid.click("Copy projectile parts");
grid.click("Copy trigger parts");
const good = raw;
grid = open(browser,rows);
assert.deepEqual(grid.counts(),[1,1,1,1,1,1]);
grid.reset();
assert.equal(grid.options("Reuse Fragments"),0);
for (const part of ["Trajectory","Explosion","Fragments","condition","delivery"])
  grid.choose("Reuse " + part);
grid.choose("Replace follow-up effects");
for (const name of ["Homing %","Pierce count","Orbit × 0.1 s","Wall bounces","Summon","Impact"])
  grid.choose("Reuse "+name);
assert.deepEqual(JSON.parse(grid.recipe()),JSON.parse(original));
grid.choose("Copied parts",2);
grid.click("Clear copies");
assert.deepEqual(JSON.parse(grid.recipe()),JSON.parse(original));
assert.deepEqual(open(browser,rows).counts(),[1,0,1,1,1,1]);
grid.fill();
assert.deepEqual(open(browser,rows).counts(),[1,0,1,64,1,1]);
raw = "{";
assert.deepEqual(open(browser,rows).counts(),[0,0,0,0,0,0]);
raw = JSON.stringify(JSON.parse(good).slice(0,-1));
assert.equal(open(browser,rows).options("Reuse Summon"),2);
assert.equal(open(browser,rows).options("Reuse Impact"),0);
// A previous Grid release only wrote the first six lists.
const bad = JSON.parse(good).slice(0,6);
const invalid = [[10,10,201],[null,1,1],[0,10,"x"],[6,1,2,110,0],["self",["v",100,100]],[["x",1,-1]]];
bad[5].push([["x",10000001,1]]);
bad.forEach((group,i) => group.push(null,{},invalid[i]));
raw = JSON.stringify(bad);
assert.deepEqual(open(browser,rows).counts(),[1,1,1,1,1,1]);
bad[1] = [["missing",5,25]];
raw = JSON.stringify(bad);
assert.equal(open(browser,rows).options("Reuse Explosion"),0);
for (const unavailable of [{get localStorage(){throw Error("denied")}},
    {localStorage:{getItem(){return null}, setItem(){throw Error("quota")}}}]) {
  grid = open(unavailable,rows);
  grid.click("Copy trigger parts");
  assert.match(grid.message(),/session only/);
  assert.deepEqual(grid.counts(),[0,0,0,1,1,1]);
}
console.log("Grid component storage passed reload, isolation, limits, validation and session fallback");
