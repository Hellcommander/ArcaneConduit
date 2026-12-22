// Exercise Grid actions against the native shape registry without starting SFSE.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const read = file => fs.readFileSync(path.join(__dirname, "..", file), "utf8");
const js = read("UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js");
const native = read("MadScience/plugins/ArcaneConduit/src/SpellCraft.cpp");
const shapes = [...native.matchAll(/\{"(\w+)",\{(\d+),'(.)',"(\w+)"\}\}/g)];
assert(shapes.length >= 40);
function section(a,b) {
  const start = js.indexOf(a), end = js.indexOf(b,start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
new Function("assert","shapes", `
  const el = () => ({value:"Test"});
  const document = { createElement: () => ({}) };
  const drawCustom = () => {};
  ${section("  const records = new Map();","  function control(")}
  ${section("  function componentAction(","  function effectRow(")}
  ${section("  function passiveRows(", "  function passiveCost(")}
  ${section("  function customRecipe()", "  function priceCustom()")}
  function actions() {
    const route = "touch", host = [], line = () => ({appendChild: b => host.push(b)});
    ${section('    if (route === "touch" && (custom.pattern || custom.behavior || custom.shape))','    importPicker(host);')}
    return host;
  }
  const base = {delivery:"touch", school:"Pyrolysis", material:"ember",
    effects:[["Contact",24,1]], mod:[1,0,0,100,100], when:[5,10,2,25,0], target:"actor", payload:[["Burn",2,3]]};
  for (const [,key,cost,mode,handler] of shapes) {
    shapeCosts[key] = Number(cost);
    shapeModes[key] = mode;
    records.set(key,{parts:[handler],mode,cost:99,name:key});
  }
  patternVersion = 1;
  indexPatterns();
  for (const [,key,cost,mode,handler] of shapes) {
    const tune = defaultTuning(mode);
    tune[2] = 120;
    if (key === "RiftPair") {
      // The shared DimRift keyword alone selects the single rift.
      custom = {...base, pattern:[key,[handler]], tune};
      assert.equal(detachedShape(),"DimRift");
      assert(selectShape(key));
      assert.equal(custom.shape,key);
      continue;
    }
    custom = {...base, pattern:[key,[handler]], tune};
    actions().find(b => b.textContent.startsWith("Use standalone")).onclick();
    assert.equal(custom.shape,key);
    assert.equal(behaviorCost(),Number(cost));
    assert.equal(customRecipeError(customRecipe()),"");
    assert.deepEqual(JSON.parse(customRecipe())[2], {...base, payload:base.payload[0], shape:key, tune});
  }
  custom = {...base, pattern:["Prism",["Glyph"]]};
  assert(!detachedShape());
  custom.pattern = ["Prism",["Prism"]];
  for (const conflict of [{flight:[]},{traits:{}},{mod:[2,0,0,100,100]},{tune:["B",100,100]}]) {
    custom = {...base,pattern:["Prism",["Prism"]],...conflict};
    assert(!detachedShape());
  }
  cores = {Flight:["Spiral","Homing","Orbit","Pierce","Bounce","Cluster"],
    Saw:["Homing","Bounce","Pierce","Pull"]};
  coreCost = 12; switchCost = 4;
  custom = {...base, behavior:["Flight","Spiral","Pierce","Bounce"]};
  actions()[0].onclick();
  custom.behavior = ["Saw","Pull"];
  actions().find(b => b.textContent.startsWith("Add ")).onclick();
  assert.deepEqual(custom.behavior,["Saw","Bounce","Pierce","Pull"]);
  assert.equal(behaviorCost(),24);
  assert.deepEqual(missingSwitches(),[]);
  profileFlags = {Mine:["ChargedRunes","Wildmagic","EnergyLeach","Groundburst","Forking"],
    Field:["Groundburst","Forking"]};
  custom = {...base,pattern:["mine",["Mine","Wildmagic","Groundburst","Forking"]]};
  actions()[0].onclick();
  custom.pattern = ["field",["Field","Forking"],["Forking"]];
  actions().find(b => b.textContent.startsWith("Add ")).onclick();
  assert.deepEqual(custom.pattern,["field",["Field","Forking"],["Groundburst"]]);
  assert.deepEqual(enabledSwitches(),["Groundburst","Forking"]);
  assert.deepEqual(missingSwitches(),[]);
  profileFlags.Lift = profileFlags.Throw = ["EnergyLeach"];
  custom = {...base,pattern:["Lift",["Lift"],["EnergyLeach"]],tune:["Q",85,130]};
  actions().find(b => b.textContent.startsWith("Use standalone")).onclick();
  assert.deepEqual(custom.shapeFlags,["EnergyLeach"]);
  assert.deepEqual(custom.tune,["Q",85,130]);
  assert(selectShape("Throw"));
  assert.deepEqual(custom.shapeFlags,["EnergyLeach"]);
  assert(selectShape("WaterBolt"));
  assert(!custom.shapeFlags);
  profileFlags.Maw = profileFlags.Eye = ["Forking"];
  custom = {...base,pattern:["Maw",["Maw"],["Forking"]],tune:["U",80,145]};
  actions().find(b => b.textContent.startsWith("Use standalone")).onclick();
  assert.deepEqual(custom.shapeFlags,["Forking"]);
  assert(selectShape("Eye"));
  assert.deepEqual(custom.tune,["U",80,145]);
  assert.deepEqual(custom.shapeFlags,["Forking"]);
  assert(selectShape("Lift"));
  assert(!custom.shapeFlags);
  applySwitches(["Forking"]);
  assert(!custom.shapeFlags);
  profileFlags.Drone = ["EnergyLeach","Groundburst"];
  assert(selectShape("Mine"));
  applySwitches(["Forking","Groundburst","EnergyLeach"]);
  assert.deepEqual(enabledSwitches(),["EnergyLeach","Groundburst","Forking"]);
  assert(selectShape("Drone"));
  assert.deepEqual(enabledSwitches(),["EnergyLeach","Groundburst"]);
  custom.shapeFlags.reverse();
  assert(customRecipeError(customRecipe()));
  console.log(shapes.length, "standalone shape mappings and switch transfers passed");
`)(assert,shapes);
