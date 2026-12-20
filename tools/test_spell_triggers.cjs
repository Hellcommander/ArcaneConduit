// node test_spell_triggers.cjs catalog.json combined.json triggers.json
// Verify triggers.json with SpellCraftDecodeTest against the exported DB.
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const js = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"), "utf8");
function section(from, to) {
  const start = js.indexOf(from), end = js.indexOf(to, start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
const [catalog, input, output] = process.argv.slice(2);
const read = file => JSON.parse(fs.readFileSync(file,"utf8"));
const run = new Function("assert","rows", `
  const fields = {}, el = id => fields[id] ||= {value:""};
  const document = {createElement: () => ({children:[],options:[],
    add(option) { this.options.push(option); }, appendChild(child) { this.children.push(child); }})};
  function Option(text,value) { Object.assign(this,{text,value}); }
  const osfui = {available:()=>true};
  ${section("  const records = new Map();","  function effectRow(")}
  ${section("  function customRecipe()", "  function drawCustom()")}
  ${section("      records.clear();","      const select = el(\"schoolFilter\");")}
  const row = rows[0], id = row[4][0][0];
  const base = {school:row[2], material:row[5], delivery:"touch", effects:[[id,10,0]],
    mod:[1,0,0,100,100],when:null,payload:null,target:"actor"};
  let copy, menus;
  function drawCustom() {
    const host = document.createElement();
    triggerPicker(host);
    menus = {};
    copy = null;
    for (const node of host.children[0]?.children || []) {
      if (node.onclick) copy = node;
      else menus[node.textContent] = node.children.find(child => child.onchange);
    }
    priceCustom();
  }
  function choose(label,index) {
    const menu = menus[label];
    menu.value = menu.options[index].value;
    menu.onchange();
  }
  const targets = ["actor","self",...Object.keys(fieldCosts)];
  const recipes = [], conditions = [];
  for (let i=0;i<Math.max(14,targets.length);i++) {
    const kind = i%14 + 1;
    const when = [kind,27,[5,8].includes(kind)?3:1,[6,14].includes(kind)?63:123,35];
    if (i<14) conditions.push([...when]);
    custom = {...base,when,payload:[[id,5,0],[id,1,6]]};
    setFollowTarget(targets[i%targets.length]);
    if (custom.fieldTune) custom.fieldTune = ["v",110,120];
    drawCustom();
    copy.onclick();
    custom.when[4] = 0;
    custom.payload[0][1] = 2;
    if (custom.fieldTune) custom.fieldTune[1] = 60;
  }
  assert.equal(triggerParts.effects.size,1);
  custom = {...base};
  drawCustom();
  choose("Reuse condition",1);
  assert.equal(custom.payload.length,1);
  choose("Replace follow-up effects",1);
  for (const [i,target] of targets.entries()) {
    // Reusing a target moves it to the end of the saved-parts menu.
    const index = menus["Reuse delivery"].options.findIndex(o => o.value && JSON.parse(o.value)[0] === target);
    assert(index > 0);
    choose("Reuse delivery",index);
    for (const [j,when] of conditions.entries()) {
      const option = menus["Reuse condition"].options.findIndex(o=>o.value===JSON.stringify(when));
      assert(option>0);
      choose("Reuse condition",option);
      assert.deepEqual(custom.when,when);
      assert.deepEqual(custom.payload,[[id,5,0],[id,1,6]]);
      assert.deepEqual(custom.effects,base.effects);
      assert.equal(custom.target,target);
      assert.deepEqual(custom.fieldTune,i<2 ? undefined : ["v",110,120]);
      assert.equal(el("craftApply").disabled,false);
      recipes.push([customRecipe(),"",parseFloat(el("balance").textContent)]);
    }
  }
  setTrigger(null);
  assert(!custom.fieldTune && !custom.payload && custom.target === "actor");
  drawCustom();
  choose("Reuse condition",2);
  const before = customRecipe();
  const fieldIndex = menus["Reuse delivery"].options.findIndex(o => o.value && Object.hasOwn(fieldCosts,JSON.parse(o.value)[0]));
  assert(fieldIndex > 0);
  fieldCosts = {};
  choose("Reuse delivery",fieldIndex);
  assert.equal(customRecipe(),before);
  records.clear();
  choose("Replace follow-up effects",1);
  assert.equal(customRecipe(),before);
  return recipes;
`);
const recipes = run(assert,read(catalog));
fs.writeFileSync(output,JSON.stringify([...read(input),...recipes]));
console.log(recipes.length,"trigger and delivery combinations passed Grid checks");
