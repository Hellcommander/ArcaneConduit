const assert = require("node:assert/strict");
const fs = require("node:fs");
const source = fs.readFileSync(__dirname + "/../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js","utf8").replace(/\r/g,"");
function section(start,end) {
  const i=source.indexOf(start), j=source.indexOf(end,i+1);
  assert(i>=0 && j>i,start);
  return source.slice(i,j);
}
const fields={}, controls={}, features={astral:1};
const el=id=>fields[id] ||= {value:"",classList:{toggle(){}}};
const grid = new Function("el","control","projectileFeatures",[
  'const craftRank="", routes={touch:"Touch"}, library=null, knifeMask=0, fieldCosts={}, bombChoices=[], previousDraft=new WeakMap();',
  'const osfui={available:()=>true}, line=()=>({}), pretty=String;',
  section("  function astralDraft(", "  function bombQuote("),
  section("  function passiveRows(", "  function passiveCost("),
  section("  function customRecipe()", "  function customRecipeError("),
  section("  function priceCustom()", "  function drawCustom()"),
  section("  function drawCustom()", "    if (custom.bomb) {\n      const choices")+"}",
  "let custom=astralDraft(); return {custom:()=>custom,drawCustom,customRecipe,astralQuote};"
].join("\n"))(el,(_,key,value,options,set)=>controls[key]={value,options,set},features);
grid.drawCustom();
assert.match(fields.balance.textContent,/32 Essence/);
assert.equal(fields.craftApply.disabled,false);
assert.equal(fields.addLayer.disabled,true);
const fixtures=[];
function capture(cost) {
  grid.drawCustom();
  const [name,links,spec]=JSON.parse(grid.customRecipe());
  assert.equal(name,fields.spellName.value.trim() || "Astral Fire");
  assert.deepEqual(links,[]);
  assert.equal(grid.astralQuote(spec).cost,cost);
  assert.equal(fields.craftApply.disabled,!cost);
  fixtures.push([spec,cost || 0]);
}
capture(32);
const preset=require("../MadScience/plugins/ArcaneConduit/Templates/astral_fire.json");
const cell=preset.banks[0].cells[0];
assert.equal(cell.preset,"weave:astral_fire");
assert.deepEqual(cell.recipe,JSON.parse(grid.customRecipe()));
if (process.argv[3]) {
  const db=JSON.parse(fs.readFileSync(process.argv[3],"utf8"));
  assert.deepEqual(db.dynamicPresets[cell.preset],cell.recipe);
}
fields.spellName.value="  Twin fires  ";
for (const key of ["Speed","Lobe width","Separation","Rotation","Leading side","Light"])
  controls[key].set(controls[key].options.at(-1)[0]);
capture(57);
assert.deepEqual(fixtures[1][0].astral,[1,150,125,150,200,1,1]);
controls.Separation.set("75");
capture(undefined);
for (const extra of [{payload:[1]}, {school:"Ice"}, {effects:[1]}, {astral:[1,99.5,100,100,100,0,0]}]) {
  const spec={...fixtures[0][0],...extra};
  assert(grid.astralQuote(spec).error);
  fixtures.push([spec,0]);
}
controls.Delivery.set("bomb");
controls.Delivery.set("astral");
controls.Delivery.set("touch");
assert(!grid.custom().astral && !grid.custom().bomb);
controls.Delivery.set("astral");
features.astral=0;
assert(grid.astralQuote(fixtures[0][0]).error);
if (process.argv[2]) fs.writeFileSync(process.argv[2],JSON.stringify(fixtures));
console.log("Astral Fire Grid controls, pricing, serialization and invalid recipes passed");
