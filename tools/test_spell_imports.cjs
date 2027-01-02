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
const run = new Function("catalog","rows","assert","templates",`
  const document = {createElement:()=>({children:[],options:[],value:"",style:{},insertBefore(c){this.children.unshift(c)},classList:{toggle(){}},
    add(o){this.options.push(o)},appendChild(c){this.children.push(c)},append(...items){this.children.push(...items)},
    set textContent(v){this.text=v;this.children=[]},get textContent(){return this.text}})};
  const fields={},el=id=>fields[id] ||= document.createElement();
  function Option(text,value){Object.assign(this,{text,value})}
  const osfui={available:()=>true};
  ${section("  const records = new Map();",'  el("unpack").onclick')}
  ${section("      records.clear();",'      const select = el("schoolFilter");')}
  const recipes = [];
  let copied = 0, fieldsTested = 0;
  let aimed = 0, detached = 0;
  let flux = 0, bolts = 0, scratch = 0, grids = 0, cells = 0, transfers = 0;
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
      if(entry.rune) flux++; else if(entry.recipe) scratch++; else grids++;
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
        const rift=family==="D2R / WarlockRiftcaller";
        click("Replace draft");
        if (rift) {
          assert.deepEqual(custom,src);
          assert(!custom.record && !custom.when && !custom.behavior);
          capture(entry.name);
          click("Convert to projectile variant");
        }
        if (family==="D2R / SorceressCosmicMagic" && src.delivery==="self") {
          assert.deepEqual(custom,src);
          assert.equal(passiveRows(custom).length,2);
          custom.effects.push(["Arc_MGEF_Mend",3,2]);
          capture(entry.name);
          continue;
        }
        assert.equal(custom.delivery,"aimed",entry.name || entry.rune);
        if (entry.rune && records.get(src).mode==="S") assert.equal(custom.summon,entry.rune);
        if (entry.rune && records.get(src).mode==="B" && entry.bolt[0]===2)
          assert.equal(custom.motion[0],75);
        assert(custom.record && !custom.pattern && !custom.behavior && !custom.shape && !custom.field);
        if(entry.recipe && !src.record) {
          assert(Object.hasOwn(projectileBodies,entry.name),entry.name);
          if (["RiftPair","Deluge","TidalWave","Pulse","Beam","Push","Pull"].includes(src.shape)) {
            const expected=[src.shape,...src.tune.slice(1)];
            assert.deepEqual(custom.impactShape,expected);
            delete custom.impactShape;
            const aimedHost=document.createElement();
            importPicker(aimedHost);
            const borrow=aimedHost.children.flatMap(row=>row.children).find(b=>b.textContent==="Use " + src.shape + " on impact");
            assert(borrow,src.shape);
            borrow.onclick();
            assert.deepEqual(custom.impactShape,expected);
          }
          const template=templates.get(entry.name);
          assert(!template.preset);
          // Authored venom carriers deliver a separate 4-point contact hit.
          // Grid conversion splits the existing poison between the two stages.
          const converted=JSON.parse(customRecipe())[2];
          const expectedShot=structuredClone(converted);
          if (src.field?.startsWith("Venom")) {
            expectedShot.effects=[["Arc_MGEF_Contact",4,0]];
            expectedShot.payload=src.effects[0];
          }
          assert.deepEqual(template.recipe[2],expectedShot);
          el("spellName").value=template.recipe[0];
          assert.deepEqual(JSON.parse(customRecipe()),[template.recipe[0],[],converted]);
          capture(template.recipe[0]);
          el("spellName").value=entry.name;
          assert(custom.record[0].endsWith(projectileBodies[entry.name][0]));
          if(src.field) {
            assert.equal(custom.target,src.field);
            assert.equal(custom.effects[0][2],src.effects[0][2]);
            assert.equal(custom.payload[0][2],src.effects[0][2]);
            assert.deepEqual(custom.payload.slice(1),src.effects.slice(1));
            if (src.field.startsWith("Acid")) {
              assert.deepEqual(custom.effects,[["Arc_MGEF_Contact",1,0]]);
              assert.deepEqual(custom.payload,src.effects);
            } else assert.equal(custom.effects[0][1]+custom.payload[0][1],src.effects[0][1]);
            assert.deepEqual(custom.fieldTune,src.tune);
          } else {
            assert.deepEqual(custom.effects,src.effects);
            assert.deepEqual(custom.when,src.when);
            assert.deepEqual(custom.payload,src.when ? followEffects(src) : null);
          }
        }
        capture(entry.name || entry.rune);
        aimed++;
        if(!src.record) click(rift ? "Replace draft with spacetime spell" : "Use original spell delivery");
        if(entry.rune) {
          const row=records.get(src);
          const key=detachedShape();
          if (["S","X","O"].includes(row.mode)) assert(!key);
          else {
            assert.equal(key,row.mode==="D" ? "Turret" : row.mode);
            const original=custom;
            custom=fresh();
            click("Use standalone ");
            assert.equal(custom.shape,key);
            assert(!custom.pattern);
            capture(entry.rune);
            custom=original;
            detached++;
          }
        }
        assert.equal(el("spellName").value, records.get(src)?.name || entry.name,el("craftStatus").textContent);
        capture(entry.name || entry.rune);
        if(entry.recipe) {
          assert.deepEqual(JSON.parse(customRecipe())[2],entry.recipe);
          if (family==="Conduit / Starter missiles" || family==="D2R / SorceressCosmicMagic") {
            assert.equal(custom.delivery,"aimed");
            assert(custom.record[0].startsWith("Arc_Proj_Imported_d2_fx_"));
            assert(!custom.traits && !custom.pattern && !custom.field);
            const extra = custom.effects.some(e=>e[0]==="Arc_MGEF_Slow")
              ? ["Arc_MGEF_Arc",9,0] : ["Arc_MGEF_Slow",20,3];
            custom.effects.push(extra);
            assert.deepEqual(JSON.parse(customRecipe())[2].record,src.record);
            capture(entry.name);
            if (family==="D2R / SorceressCosmicMagic") {
              const rows=passiveRows(custom);
              assert.equal(rows.length,27);
              for (const [id] of rows) {
                custom.passives=[id];
                assert.deepEqual(JSON.parse(customRecipe())[2].passives,[id]);
                capture(entry.name);
              }
            }
          }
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
            if (src.fieldTune) {
              setTrigger([5,12,2,25,0]);
              setFollowTarget("actor");
              custom.payload=[[rowEffect(),40,0]];
            }
            action.onclick();
            assert.match(el("craftStatus").textContent,/^Applied /);
            assert.deepEqual(custom.effects,fresh().effects);
            if (src.fieldTune) {
              const label=action.textContent;
              const all=label==="Replace entire follow-up";
              const field=all || label.endsWith(" field");
              assert.deepEqual(custom.when,all || label==="Borrow trigger condition" ? src.when : [5,12,2,25,0]);
              assert.deepEqual(custom.payload,all || label==="Replace follow-up effects" ?
                followEffects(src) : [[rowEffect(),40,0]]);
              assert.equal(custom.target,field ? src.target : "actor");
              assert.deepEqual(custom.fieldTune,field ? src.fieldTune : undefined);
            }
            capture(entry.name);
            transfers++;
          }
          if(src.record) assert.deepEqual(custom.record,src.record);
          if(src.flight) assert.deepEqual(custom.flight,src.flight);
          if(src.behavior?.[0]==="Saw") assert.deepEqual(custom.behavior,src.behavior);
          if(src.fieldTune) {
            custom=fresh();
            const before=customRecipe();
            const stale=document.createElement();
            importedParts(stale,{...src,payload:["MissingEffect",10,0]});
            stale.children.find(b=>b.textContent==="Replace entire follow-up").onclick();
            assert.equal(customRecipe(),before);
            assert.match(el("craftStatus").textContent,/unavailable/);
            click("Replace entire follow-up");
            assert.deepEqual(custom.payload,followEffects(src));
            assert.equal(custom.target,src.target);
            capture(entry.name);
            custom.payload[0][1]++;
            assert.notEqual(custom.payload[0][1],followEffects(src)[0][1]);
            custom=fresh();
            custom.field="Storm";
            custom.tune=["v",100,100];
            const placed=document.createElement();
            importedParts(placed,src);
            placed.children.find(b=>b.textContent.endsWith("as placed field")).onclick();
            assert.equal(custom.field,src.target);
            assert.deepEqual(custom.tune,src.fieldTune);
            assert.equal(custom.when,null);
            capture(entry.name);
            fieldsTested++;
          }
          custom=fresh();
          click("Select effects for copying");
          const expected=[...src.effects,...followEffects(src)];
          for (const [index,effect] of expected.entries()) {
            custom=fresh();
            setTrigger([5,12,2,25,0]);
            const picker=document.createElement();
            effectPicker(picker,entry);
            const controls=picker.children[0].children;
            function choose(label,value) {
              const select=controls.find(c=>c.textContent===label).children.find(c=>c.onchange);
              select.value=String(value);
              select.onchange();
            }
            choose("Effect to copy",index);
            const destination=controls.find(c=>c.textContent==="Destination").children.find(c=>c.onchange);
            choose("Destination",destination.options.find(o=>o.text.startsWith("Replace follow-up 1")).value);
            controls.find(c=>c.textContent==="Copy effect").onclick();
            assert.deepEqual(custom.payload,[effect]);
            assert.deepEqual(custom.effects,fresh().effects);
            capture(entry.name);
            copied++;
          }
          donorSchool="";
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
  const chains=catalog.imports["D2R / BarbarianChainMagic"];
  assert.equal(chains.length,9);
  assert(chains.every(entry=>entry.recipe?.delivery==="aimed" && entry.recipe.record));
  assert.deepEqual([flux,scratch,grids],[394,235+chains.length,0]);
  assert(bolts>0);
  function rowEffect(){return rows[0][4][0][0]}
  assert(transfers>531);
  // Lightning Rod moved to a placed field with an aimed variant.
  // Five former impact follow-ups now use primary field delivery.
  assert.equal(fieldsTested,3);
  assert.equal(catalog.imports["D2R / WarlockRiftcaller"].filter(e=>e.recipe.field).length,5);
  assert.equal(templates.get("Lightning Rod").recipe[2].target,"LightningRod");
  assert.equal(aimed,627+chains.length);
  assert.equal(detached,348);
  console.log({flux,bolts,scratch,grids,cells,transfers,copied,fieldsTested,aimed,detached,recipes:recipes.length});
  return recipes;
`);
const folder=path.join(__dirname,"../MadScience/plugins/ArcaneConduit/Templates");
const templates=new Map(fs.readdirSync(folder).filter(f=>/^projectile_.*\.json$/.test(f)).map(f=>{
  const doc=read(path.join(folder,f));
  return [doc.name.replace(/ \(Projectile\)$/,""),doc.banks[doc.activeBank].cells[0]];
}));
const recipes=run(read(path.join(dir,"catalog.json")),read(database),assert,templates);
fs.writeFileSync(output,JSON.stringify([...read(input),...recipes]));
