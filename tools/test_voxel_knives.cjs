// Run after tools/voxel_knives.py. Exercises the actual designer functions.
const assert = require("node:assert/strict");
const fs = require("node:fs"), path = require("node:path"), crypto = require("node:crypto");
const root = path.resolve(__dirname,"..");
const code = fs.readFileSync(path.join(root,"UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"),"utf8");
const start = code.indexOf("const knifeModels =");
const end = code.indexOf("\n  }",code.indexOf("function cargoCost",start));
assert(start >= 0 && end > start);
const {knifeModels,knifeChoices,useKnife,fillKnife,cargoCost} =
  Function(code.slice(start,end+4)+"\nreturn {knifeModels,knifeChoices,useKnife,fillKnife,cargoCost}")();
const manifest = require("../assets/voxel_knives/manifest.json");
const data = path.join(root,"../Build/D2KnifeArts/Voxel/Data");
assert.deepEqual(knifeChoices(2,"skewer"),[knifeModels[0]]);
assert.deepEqual(knifeChoices(126,"skewer"),knifeModels);
assert.match(knifeChoices(2,"tanto")[1][1],/missing/);
const extra = Array.from({length:64},(_,i)=>["mod_"+i.toString(16).padStart(24,"0"),"Knife "+i]);
assert.equal(knifeChoices(2,extra[63][0],extra).length,65);
assert.equal(knifeChoices(2,extra[63][0],extra).at(-1)[1],"Knife 63");
assert.match(knifeChoices(2,extra[63][0],[]).at(-1)[1],/unavailable/);
assert.equal(knifeChoices(2,"../invalid",[]).length,1);
assert.equal(manifest.length,6);
for (const [i,[key]] of knifeModels.entries()) {
  assert.equal(knifeChoices(2 | (2<<i),key).at(-1)[0],key);
  const item = manifest.find(r=>r.weapon===key);
  assert(item.cavity > 50 && item.wall > 0);
  const nif = fs.readFileSync(path.join(data,"Meshes/ArcaneConduit/voxel_"+key+".nif"));
  assert.equal(crypto.createHash("sha256").update(nif).digest("hex"),item.sha256);
  const {segments} = require(path.join(data,"SFSE/Plugins/MadScience/Segments/voxel_"+key+".flp.json"));
  assert.deepEqual(segments.map(s=>s.node),item.nodes);
  assert.equal(segments.length,7);
  for (const segment of segments) assert(nif.includes(segment.node));
}
const spell = {delivery:"aimed",record:["x"],behavior:["Orbit"],flight:[100,0,1],
  effects:[["Contact",10,0]],mod:[1,0,0,100,100],material:"alloy",target:"SteelRain"};
useKnife(spell);
assert.equal(spell.delivery,"touch");
assert.equal(spell.knife,"skewer");
assert(!spell.flight && !spell.record && !spell.behavior);
assert.equal(spell.target,"SteelRain");
assert.equal(spell.effects.length,1);
fillKnife(spell,50);
assert.deepEqual(spell.cargo,[50,2,0]);
assert.equal(cargoCost(spell.cargo,spell.mod),20);
spell.cargo[1]=6;
fillKnife(spell,100);
assert.deepEqual(spell.cargo,[100,6,0]);
fillKnife(spell,0);
assert(!spell.cargo);
console.log("Six staged NIFs, 42 segment bindings, inventory choices, delivery, fill and price passed.");
