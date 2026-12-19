// node test_spell_imports.cjs catalog.json motion.json imports.json
// Pass imports.json through the native SpellCraftDecodeTest verifier.
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const dir = path.join(__dirname,"../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid");
const js = fs.readFileSync(path.join(dir,"main.js"),"utf8");
function section(a,b) {
  const start = js.indexOf(a), end = js.indexOf(b,start);
  assert(start >= 0 && end > start);
  return js.slice(start,end);
}
const [database,input,output] = process.argv.slice(2);
const read = file => JSON.parse(fs.readFileSync(file,"utf8"));
const run = new Function("catalog","rows","assert",`
  const document = {createElement:()=>({children:[],options:[],value:"",classList:{toggle(){}},
    add(o){this.options.push(o)},appendChild(c){this.children.push(c)},append(...items){this.children.push(...items)},
    set textContent(v){this.text=v;this.children=[]},get textContent(){return this.text}})};
  const fields={},el=id=>fields[id] ||= document.createElement();
  function Option(text,value){Object.assign(this,{text,value})}
  const osfui={available:()=>true};
  ${section("  const records = new Map();",'  el("unpack").onclick')}
  ${section("      records.clear();",'      const select = el("schoolFilter");')}
  const recipes = [];
  let elin = 0, bolts = 0, scratch = 0, grids = 0, cells = 0, transfers = 0;
  const fresh = () => ({school:rows[0][2],material:rows[0][5],effects:[[rows[0][4][0][0],11,0]],
    mod:[1,0,0,100,100],delivery:"touch",target:"actor",when:null,payload:null});
  function capture(name){
    priceCustom();
    assert.equal(customRecipeError(customRecipe()),"",name);
    assert(!el("craftApply").disabled,name);
    recipes.push([customRecipe(),custom.pattern?.[0] || "",parseFloat(el("balance").textContent)]);
  }
  for (const [family,entries] of Object.entries(catalog.imports)) {
    importGroup = family;
    for (const [i,entry] of entries.entries()) {
      importIndex = i;
      if(entry.rune) elin++; else if(entry.recipe) scratch++; else grids++;
      const sources = importSources(entry);
      assert(sources.length);
      for (const [j,src] of sources.entries()) {
        assert(src,entry.name || entry.rune);
        importCell = j;
        if(entry.forms) cells++;
        const host=document.createElement();
        custom=fresh();
        importPicker(host);
        const buttons = host.children.flatMap(row=>row.children).filter(c=>c.onclick);
        const click = prefix => buttons.find(b=>b.textContent.startsWith(prefix)).onclick();
        click("Replace draft");
        assert.equal(el("spellName").value, records.get(src)?.name || entry.name,el("craftStatus").textContent);
        capture(entry.name || entry.rune);
        if(entry.recipe) {
          assert.deepEqual(JSON.parse(customRecipe())[2],entry.recipe);
          custom=fresh();
          click("Replace delivery");
          assert.deepEqual(custom.effects,fresh().effects);
          assert.equal(custom.when,null);
          assert.equal(custom.delivery,src.delivery);
          capture(entry.name);
          custom=fresh();
          if(src.record) {
            custom.delivery="aimed";
            custom.record=[Object.keys(library.projectiles)[0],28,29,100,"",0,0,"",0,0];
          }
          if(src.behavior?.[0]==="Saw") custom.behavior=["Saw"];
          if(src.fieldTune) {
            setTrigger([5,12,2,25,0]);
            custom.payload=[[rowEffect(),40,0]];
          }
          const actions=document.createElement();
          importedParts(actions,src);
          for (const action of actions.children) {
            action.onclick();
            assert.match(el("craftStatus").textContent,/^Applied /);
            assert.deepEqual(custom.effects,fresh().effects);
            capture(entry.name);
            transfers++;
          }
          if(src.record) assert.deepEqual(custom.record,src.record);
          if(src.flight) assert.deepEqual(custom.flight,src.flight);
          if(src.fieldTune) assert.deepEqual(custom.when,[5,12,2,25,0]);
          if(src.behavior?.[0]==="Saw") assert.deepEqual(custom.behavior,src.behavior);
        }
        if(entry.rune && records.get(src).mode==="B"){
          custom=fresh();
          click("Standalone bolt");
          assert.deepEqual(custom.tune,["B",100,100,...entry.bolt]);
          assert(!custom.pattern);
          capture(entry.rune);
          custom.tune=["B",125,80,0,0,0];
          const boltHost=document.createElement();
          importPicker(boltHost);
          for (const action of boltHost.children.flatMap(r=>r.children).filter(b=>/^(Homing |Groundburst |Pierces )/.test(b.textContent))) {
            action.onclick();
            transfers++;
          }
          assert.deepEqual(custom.tune,["B",125,80,...entry.bolt]);
          capture(entry.rune);
          bolts++;
        }
        custom=fresh();
        click("Add ");
        assert.equal(custom.effects.length,2);
        capture(entry.name || entry.rune);
      }
    }
  }
  assert.deepEqual([elin,scratch,grids],[394,18,15]);
  assert(bolts>0);
  function rowEffect(){return rows[0][4][0][0]}
  assert(transfers>531);
  console.log({elin,bolts,scratch,grids,cells,transfers,recipes:recipes.length});
  return recipes;
`);
const recipes=run(read(path.join(dir,"catalog.json")),read(database),assert);
fs.writeFileSync(output,JSON.stringify([...read(input),...recipes]));
