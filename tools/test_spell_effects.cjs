// Run the actual Grid picker and serializer with a small DOM stand-in.
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const catalog = require("../spells/catalog.json");
const js = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"), "utf8");
function section(from, to) {
  const start = js.indexOf(from), end = js.indexOf(to, start);
  assert(start >= 0 && end > start);
  return js.slice(start, end);
}
class Element {
  children = [];
  options = [];
  appendChild(child) { this.children.push(child); }
  add(option) { this.options.push(option); }
}
function Option(text, value) { Object.assign(this, {text, value}); }
const run = new Function("assert","catalog","Element","Option", `
  const document = {createElement: () => new Element()};
  const el = () => ({value:"Test"});
  ${section("  const records = new Map();", "  function effectRow(")}
  ${section("  function customRecipe()", "  function priceCustom()")}
  let controls, button;
  function drawCustom() {
    const host = new Element();
    effectPicker(host);
    controls = {};
    button = null;
    for (const node of host.children[0].children) {
      if (node.onclick) button = node;
      // Long lists insert a search box ahead of the actual select.
      else controls[node.textContent] = node.children.find(child => child.onchange);
    }
  }
  function choose(field, index) {
    const select = controls[field];
    select.value = String(select.options[index].value);
    select.onchange();
  }
  for (const s of catalog.spells) {
    const id = catalog.archetypes[s.archetype].edid;
    if (!s.magnitude && s.duration) timedOnly.add(id);
    records.set(s.id, {name:s.name, school:s.school, effects:[[id,s.magnitude,s.duration]]});
  }
  custom = {effects:[], when:null, payload:null, delivery:"touch", mod:[1,0,0,100,100]};
  drawCustom();
  assert(!button);
  let total = 0;
  for (const school of distinct("school")) {
    choose("Take effect from", distinct("school").indexOf(school)+1);
    const expected = [...records.values()].filter(r => r.school === school)
      .map(r => JSON.stringify(r.effects[0])).sort();
    const actual = [];
    const count = controls["Effect to copy"].options.length;
    for (let i = 0; i < count; i++) {
      choose("Effect to copy", i);
      button.onclick();
      actual.push(JSON.stringify(custom.effects.pop()));
      drawCustom();
      total++;
    }
    assert.deepEqual(actual.sort(), expected);
  }
  const first = records.values().next().value;
  const original = [...first.effects[0]];
  records.clear();
  records.set("multi", {name:"Pair", school:"Test", effects:[original,["Timed",0,6],["Bad",300,2]]});
  timedOnly.add("Timed");
  donorSchool = "Test";
  drawCustom();
  assert.equal(controls["Effect to copy"].options.length, 2);
  button.onclick();
  assert.notEqual(custom.effects[0], original);
  custom.when = [5,10,2,25,0];
  custom.payload = [["Placeholder",10,0]];
  drawCustom();
  choose("Effect to copy", 1);
  choose("Destination", 3);
  button.onclick();
  assert.deepEqual(JSON.parse(customRecipe())[2].payload, ["Timed",0,6]);
  choose("Take effect from", 0);
  choose("Destination", 2);
  button.onclick();
  custom.effects[0][1] = 99;
  assert.deepEqual(JSON.parse(customRecipe())[2].payload, [["Timed",0,6],original]);
  choose("Effect to copy", 1);
  button.onclick();
  assert.deepEqual(custom.effects[1], ["Timed",0,6]);
  assert.notEqual(custom.effects[1], custom.payload[0]);
  while (custom.effects.length < 6) button.onclick();
  button.onclick();
  assert.equal(custom.payload.length, 3);
  assert(button.disabled);
  assert.equal(controls.Destination.options.length, 10);
  assert(controls.Destination.options.slice(1).every(o => o.text.startsWith("Replace")));
  choose("Destination", 9);
  assert(!button.disabled);
  button.onclick();
  assert.equal(custom.effects.length, 6);
  assert.equal(custom.payload.length, 3);
  assert.deepEqual(custom.when, [5,10,2,25,0]);
  assert.deepEqual(custom.mod, [1,0,0,100,100]);
  console.log(total, "catalog effects and cross-stage copies passed");
`);
run(assert, catalog, Element, Option);
