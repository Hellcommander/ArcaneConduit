// node test_spell_motion.cjs catalog.json triggers.json motion.json
// Feed motion.json to SpellCraftDecodeTest with the same exported database.
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const js = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"),"utf8");
function section(from,to) {
  const start = js.indexOf(from), end = js.indexOf(to,start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
const [catalog,input,output] = process.argv.slice(2);
const read = file => JSON.parse(fs.readFileSync(file,"utf8"));
let raw;
const window = {localStorage:{getItem:()=>raw,setItem:(key,value)=>{raw=value}}};
const open = new Function("window","row",`
  const fields = {}, el = id => fields[id] ||= {value:""};
  const document = {createElement: () => ({children:[],options:[],
    add(option){this.options.push(option)},appendChild(child){this.children.push(child)}})};
  function Option(text,value) { Object.assign(this,{text,value}); }
  const osfui = {available:()=>true};
  ${section("  const records = new Map();","  function effectRow(")}
  ${section("  function customRecipe()", "  function drawCustom()")}
  let menu, copy;
  function drawCustom(){
    const host = document.createElement();
    motionPicker(host,custom.traits?.hitscan ? "hitscan" : "touch");
    const [button,label] = host.children[0].children;
    copy = button;
    menu = label?.children.find(child => child.onchange);
    priceCustom();
  }
  return {
    edit(extra={}){
      custom = {school:row[2], material:row[5], delivery:"touch", effects:[[row[4][0][0],10,0]],
        mod:[1,0,0,100,100], when:[1,10,1,25,0], payload:[[row[4][0][0],3,0]], target:"actor",...extra};
      drawCustom();
    },
    copy:()=>copy.onclick(),
    labels:()=>menu.options.map(o=>o.text),
    apply(prefix) {
      menu.value = String(menu.options.find(o=>o.text.startsWith(prefix)).value);
      menu.onchange();
    },
    entry:()=>[customRecipe(),"",parseFloat(el("balance").textContent)],
    state:()=>JSON.parse(customRecipe())[2],
    status:()=>el("craftStatus").textContent
  };
`);
const row = read(catalog)[0], recipes = [];
let grid = open(window,row);
const traits = {range:140,hitscan:0,containment:0,blast:null,volley:3};
grid.edit({traits,mod:[4,2,50,180,75],flight:[80,60,2]});
grid.copy();
grid.edit({traits:{...traits,blast:[4,6],containment:35}});
grid.copy();
const saved = JSON.parse(raw);
saved[6].push([1,1,5],[0,4,5]);
saved[7].push([999,25,25,0]);
saved[8].push([1,0,4]);
saved[9].push([0,4]);
saved[10].push([-1]);
raw = JSON.stringify(saved);
grid = open(window,row);
grid.edit();
assert.equal(grid.labels().length,11);
for (const prefix of ["Motion / 180","Volley / 4","Targeting / 2"]) {
  grid.apply(prefix);
  recipes.push(grid.entry());
}
assert.deepEqual(grid.state().mod,[4,2,50,180,75]);
assert.deepEqual(grid.state().flight,[80,60,2]);
assert.deepEqual(grid.state().traits,traits);
const original = grid.entry();
for (const conflict of ["Impact / 4","Material charge / 35"]) {
  grid.apply(conflict);
  assert.deepEqual(grid.entry(),original);
  assert.match(grid.status(),/Ricochets/);
}
grid.apply("Targeting / 0");
grid.apply("Impact / 4");
grid.apply("Material charge / 35");
assert.deepEqual(grid.state().flight,[80,60,0]);
assert.deepEqual(grid.state().traits.blast,[4,6]);
assert.equal(grid.state().traits.containment,35);
assert.deepEqual(grid.state().when,[1,10,1,25,0]);
recipes.push(grid.entry());
grid.edit({delivery:"actor",traits:{hitscan:45,range:100,containment:0,blast:null}});
assert.equal(grid.labels().length,3);
grid.apply("Impact / 4");
assert.deepEqual(grid.state().traits,{hitscan:45,range:100,containment:0,blast:[4,6]});
recipes.push(grid.entry());
grid.edit({cargo:[50,2,0]});
const filled = grid.entry();
for (const prefix of ["Material charge / 35","Impact / 4","Targeting / 2"]) {
  grid.apply(prefix);
  assert.deepEqual(grid.entry(),filled);
}
for (let count=1;count<=6;count++) for (let volley=1;volley<=4;volley++) {
  grid.edit({mod:[count,0,0,100,100],traits:{...traits,volley}});
  grid.apply("Motion / 180");
  grid.apply("Targeting / 2");
  assert.equal(grid.state().mod[0],count);
  assert.equal(grid.state().traits.volley,volley);
  recipes.push(grid.entry());
}
fs.writeFileSync(output,JSON.stringify([...read(input),...recipes]));
console.log(recipes.length,"motion transfers passed including all bolt and shard counts");
