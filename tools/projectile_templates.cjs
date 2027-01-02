// Build portable aimed variants using the same conversion as the Grid.
// No preset reference: SpellDB must never substitute the original delivery.
const fs = require("node:fs");
const path = require("node:path");
const assert = require("node:assert/strict");
const root = path.resolve(__dirname,"..");
const templates = path.join(root,"MadScience/plugins/ArcaneConduit/Templates");
const grid = fs.readFileSync(path.join(root,"UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"),"utf8");
const library = require("../spells/components.json");
function section(start,end) {
  const a=grid.indexOf(start), b=grid.indexOf(end,a);
  assert(a>=0 && b>a);
  return grid.slice(a,b);
}
const api = new Function("library",[
  section("  const effectsPerStage =", ";").trim()+";",
  "const projectileFeatures={motion:1,summons:{},impacts:{Beam:24,Push:14,Pull:15,Pulse:20,RiftPair:48,Deluge:32,TidalWave:24,Bloom:18,ClusterBomb:24,Hydra:36,Forking:22,Saw:18,LightningOrb:26,MagmaOrb:28,Flail:20,NeedleShower:26}};",
  section("  const projectileBodies =", "  function presetDelivery("),
  section("  function convertProjectile(", "  function editImport("),
  section("  function recordError(", "  function recordPicker("),
  "return {duringFlight,projectileBodies,projectileDelivery,convertProjectile,recordError};"
].join("\n"))(library);
const generated = [];
for (const file of fs.readdirSync(templates).filter(f=>/^arendeth_.*\.json$/.test(f))) {
  const doc = JSON.parse(fs.readFileSync(path.join(templates,file),"utf8"));
  const cell = doc.banks[doc.activeBank].cells[0];
  const spec = cell.recipe?.[2];
  if (!spec || (spec.delivery !== "touch" && !(spec.record && Object.hasOwn(api.projectileBodies,doc.name)))) continue;
  assert(Object.hasOwn(api.projectileBodies,doc.name),doc.name);
  const shot = api.projectileDelivery(doc.name,spec.material);
  if (!spec.record) assert.equal(api.convertProjectile(spec,shot),undefined,doc.name);
  if (spec.payload?.length === 1) spec.payload = spec.payload[0];
  assert.equal(api.recordError(spec.record),"");
  assert.equal(spec.delivery,"aimed");
  delete cell.preset;
  doc.id = doc.id.replace(/^arendeth_/,"projectile_");
  doc.name += " (Projectile)";
  cell.recipe[0] = doc.name;
  doc.tags.push("Projectile");
  doc.description = "Fire an aimed projectile carrying " +
    spec.effects.map(e=>e[0].replace(/^Arc_MGEF_/,"")).join(" and ") + "." +
    (spec.impactShape ? (api.duringFlight(spec.impactShape[0]) ? " During flight, use " : " On first impact, release ") + spec.impactShape[0].replace(/([a-z])([A-Z])/g,"$1 $2") + "." : "") +
    (spec.when ? " On impact, release " + spec.target.replace(/([a-z])([A-Z])/g,"$1 $2") + "." : "");
  assert(Buffer.byteLength(JSON.stringify(cell.recipe)) <= 768);
  generated.push(doc);
}
assert.equal(generated.length,Object.keys(api.projectileBodies).length);
const selected = new Set(process.argv.slice(2).filter(arg=>arg.startsWith("projectile_")));
for (const doc of generated) {
  if (selected.size && !selected.has(doc.id)) continue;
  const file=path.join(templates,doc.id+".json");
  if (process.argv.includes("--check"))
    assert.deepEqual(JSON.parse(fs.readFileSync(file,"utf8")),doc,doc.id);
  else if (!process.argv.includes("--missing") || !fs.existsSync(file))
    fs.writeFileSync(file,JSON.stringify(doc,null,2)+"\n");
}
console.log(generated.length,"aimed projectile templates");
