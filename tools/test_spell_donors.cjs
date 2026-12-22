// node tools/test_spell_donors.cjs rows.json donors.json
// Pass the output to SpellCraftDecodeTest with the same DB used for export.
const fs = require("node:fs"), assert = require("node:assert/strict");
const js = fs.readFileSync(require("node:path").join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"), "utf8");
function section(a,b) {
  const i = js.indexOf(a), j = js.indexOf(b,i);
  assert(i >= 0 && j > i);
  return js.slice(i,j);
}
const run = new Function("rows","assert","hail","disasters", `
  const fields = {}, el = id => fields[id] ||= {value:""};
  const document = {createElement: () => ({children:[], options:[],
    appendChild(c){this.children.push(c)}, add(o){this.options.push(o)},
    set textContent(v){this.text=v;this.children=[]}})};
  function Option(text,value){Object.assign(this,{text,value})}
  const osfui = {available:()=>true};
  function drawCustom(){priceCustom()}
  ${section("  const records = new Map();","  function effectRow(")}
  ${section("  function customRecipe()", "  function drawCustom()")}
  ${section("      records.clear();",'      const select = el("schoolFilter");')}
  const recipes = [];
  const make = r => ({school:r.school,material:r.material,effects:r.effects.map(e=>[...e]),
    delivery:"touch",mod:[1,0,0,100,100],when:[1,10,1,25,0],target:"actor",
    payload:[[r.effects[0][0],10,0]]});
  function buttons(id) {
    const host = document.createElement();
    donorActions(host,id);
    return host.children[0].children;
  }
  function save() {
    assert(!el("craftApply").disabled, el("craftApply").title);
    recipes.push([customRecipe(),custom.pattern?.[0] || "",parseFloat(el("balance").textContent)]);
  }
  let switches=0, split=0, pieces=0;
  const names = new Set(), profiles = new Set(), profiled = new Set(), single = new Set();
  const targets = new Map(), mixed = new Set();
  for (const [id,r] of records) {
    const delivery = presetDelivery(id);
    if (!delivery.pattern) continue;
    for (const flag of availableFlags(r.parts))
      if (!r.parts.includes(flag) && !targets.has(flag)) targets.set(flag,delivery);
  }
  for (const [id,r] of records) {
    const other = [...records.values()].find(o=>o.school!==r.school && o.material!==r.material &&
      o.effects[0][0]!==r.effects[0][0]);
    custom = make(other);
    const before = structuredClone(custom);
    const actions = buttons(id);
    assert.match(actions[0].text,/^Use delivery/);
    actions[0].onclick();
    assert.deepEqual(custom,{...before,...presetDelivery(id)});
    save();
    const holder = document.createElement();
    donorActions(holder,id);
    const parts = individualDeliveries(r);
    if (parts.length) {
      split++;
      mixed.add(id);
      assert.equal(holder.children[1].children.length,parts.length);
      for (const [i,[name,cost,part]] of parts.entries()) {
        custom = {...make(other), ...presetDelivery(id)};
        holder.children[1].children[i].onclick();
        assert.deepEqual(custom,{...before,...part});
        assert.equal(behaviorCost(),cost);
        names.add(name);
        pieces++;
        save();
      }
    }
    const variants = profileComponents(r);
    if (variants.length) {
      const [label,button] = holder.children.at(-1).children;
      const menu = label.children.find(child => child.options.length > 0);
      assert.equal(menu.options.length,variants.length);
      for (const [i,[rune,caption,cost]] of variants.entries()) {
        const keys = records.get(rune).parts;
        assert(keys.length === 1 && r.parts.includes(keys[0]) ||
          keys.join("+")==="Saw+Embed" && r.parts.includes("Embed") && caption.includes("on Saw"));
        assert.equal(menu.options[i].value,rune);
        custom = {...make(other),...presetDelivery(id)};
        menu.value=rune;
        menu.onchange();
        button.onclick();
        assert.deepEqual(custom,{...before,pattern:[rune,keys]});
        assert.notEqual(custom.pattern[1],keys);
        assert.equal(behaviorCost(),cost);
        profiles.add(rune);
        profiled.add(id);
        if (keys.length===1) single.add(id);
        mixed.add(id);
        save();
      }
    }
    custom = {...make(other),...presetDelivery(id)};
    for (const action of actions.filter(b=>/^Use (school|material)/.test(b.text))) action.onclick();
    assert.equal(custom.school,r.school);
    assert.equal(custom.material,r.material);
    save();
    custom = {...make(other),behavior:["Flight","Spiral"]};
    for (const action of buttons(id).filter(b=>b.text.startsWith("Add "))) {
      action.onclick();
      assert.equal(custom.behavior[0],"Flight");
      save();
      switches++;
    }
    custom.flight=[100,50,0];
    const prior = customRecipe();
    buttons(id)[0].onclick();
    assert.equal(customRecipe(),prior);
    for (const flag of r.parts) {
      if (!targets.has(flag)) continue;
      custom = {...make(other),...structuredClone(targets.get(flag))};
      const action = buttons(id).find(b=>b.text==="Add "+partName(flag));
      assert(action);
      action.onclick();
      assert.deepEqual(custom.pattern[2],[flag]);
      assert(!buttons(id).some(b=>b.text===action.text));
      save();
      if (r.parts.length>1) mixed.add(id);
      switches++;
    }
  }
  assert(switches>0);
  let fieldsCopied=0, combined=0;
  for (const [id,r] of records) {
    custom={...make(r),...presetDelivery(id)};
    const shape=detachedShape();
    if(shape && r.parts.length>1) {
      assert(selectShape(shape));
      assert.deepEqual(custom.shapeFlags,r.parts.slice(1));
      drawCustom();
      save();
      combined++;
    }
    for (const field of r.parts.filter(k=>fieldCosts[k])) {
      custom=make(r);
      const payload=structuredClone(custom.payload);
      buttons(id).find(b=>b.text.startsWith("Use follow-up field ")).onclick();
      assert.equal(custom.target,field);
      assert.deepEqual(custom.payload,payload);
      save();
      setTrigger(null);
      buttons(id).find(b=>b.text.startsWith("Use placed field ")).onclick();
      assert.equal(custom.field,field);
      save();
      custom={...make(r),...projectileDelivery("",r.material),when:null,payload:null};
      const body=[...custom.record];
      buttons(id).find(b=>b.text.startsWith("Add impact field ")).onclick();
      assert.equal(custom.delivery,"aimed");
      assert.deepEqual(custom.record,body);
      assert.equal(custom.when[0],1);
      assert.equal(custom.target,field);
      assert.deepEqual(custom.payload,r.effects);
      save();
      fieldsCopied++;
    }
  }
  console.log(fieldsCopied,"field sources and",combined,"combined profiles detached");
  assert(fieldsCopied>=24 && combined>=14);
  donorSchool = rows[0][2];
  const host = document.createElement();
  effectPicker(host);
  const menu = host.children[0].children[1].children[0];
  menu.value = menu.options.at(-1).value;
  menu.onchange();
  assert(menu.options.at(-1).text.startsWith(records.get(donorId).name+" / "));
  delete custom.flight;
  host.children[1].children[0].children[0].onclick();
  assert.deepEqual(custom.pattern,presetDelivery(donorId).pattern);
  assert(split>0 && names.has("Ward") && names.has("Catch Projectile"));
  if (cores.Mortar) {
    assert(names.has("Mortar"));
    assert.equal(rows.filter(r=>r[6]?.includes("Mortar")).length,2);
    for (const [id,r] of records) if (r.parts.includes("Mortar")) {
      assert.deepEqual(presetDelivery(id).pattern,[id,["Mortar","Hydro"]]);
      assert(individualDeliveries(r).some(p=>p[2].behavior?.[0]==="Mortar"));
    }
  }
  if (cores.Saw?.includes("Embed")) {
    assert(names.has("Embed on Saw"));
    custom=make(records.values().next().value);
    custom.behavior=["Saw","Homing","Bounce","Pierce"];
    const donor=rows.find(r=>r[6]?.join("+")==="Magitech+Embed");
    buttons(donor[0]).find(b=>b.text==="Add Embed").onclick();
    assert.deepEqual(custom.behavior,["Saw","Homing","Embed"]);
    save();
    applySwitches(["Bounce"]);
    assert.deepEqual(custom.behavior,["Saw","Homing","Bounce"]);
  }
  // Drive the field selector on both stages. Never silently turn a
  // duration-only effect into an invalid instant zero.
  function copyField(source,dest,field) {
    donorSchool="";
    const host=document.createElement();
    effectPicker(host);
    const controls=host.children[0].children;
    function choose(label,value) {
      const menu=controls.find(c=>c.text===label).children[0];
      menu.value=String(value);
      menu.onchange();
    }
    choose("Effect to copy",source);
    choose("Destination",dest);
    choose("Copy",field);
    controls.at(-1).onclick();
  }
  const positive = rows.find(r=>r[4][0][1]>0);
  const timed = rows.find(r=>!r[4][0][1]);
  custom=make(records.get(positive[0]));
  custom.effects=[[positive[4][0][0],12,0]];
  custom.payload=[[timed[4][0][0],0,6]];
  const prior = customRecipe();
  copyField(0,3,2);
  copyField(1,1,1);
  copyField(0,3,0);
  copyField(1,0,2);
  assert.equal(customRecipe(),prior);
  copyField(1,1,2);
  assert.deepEqual(custom.effects[0],[positive[4][0][0],12,6]);
  save();
  copyField(0,3,1);
  assert.deepEqual(custom.payload[0],[timed[4][0][0],12,6]);
  save();
  copyField(0,3,0);
  assert.deepEqual(custom.effects,custom.payload);
  save();
  // Exercise the shipped recipe, then copy an electrical effect into
  // the falling stones independently of the projectile that opens them.
  function useImported(source,prefix) {
    const row=document.createElement();
    importedParts(row,source);
    row.children.find(b=>b.text.startsWith(prefix)).onclick();
  }
  for (const {name,recipe} of disasters) {
    if (recipe?.field?.startsWith("Venom")) {
      assert(projectileDelivery(name,recipe.material)?.record[0].startsWith("Arc_Proj_Imported_d2_fx_drd_"),name);
    }
    if (recipe?.field?.startsWith("Cinder")) {
      assert(projectileDelivery(name,recipe.material)?.record[0].startsWith("Arc_Proj_Imported_d2_fx_ctk_"),name);
    }
    if (recipe?.field?.startsWith("Thorn")) {
      assert(projectileDelivery(name,recipe.material)?.record[0].startsWith("Arc_Proj_Imported_d2_fx_qr_"),name);
    }
    if (!recipe?.field?.startsWith("Baro")) continue;
    const delivery=projectileDelivery(name,recipe.material);
    assert(delivery?.record[0].startsWith("Arc_Proj_Imported_d2_fx_brm_"),name);
  }
  const allMods=new Set();
  for (const rules of Object.values(projectileFeatures.passives)) {
    assert.equal(new Set(rules.map(r=>r[0])).size,rules.length);
    rules.forEach(row=>allMods.add(row[0]));
  }
  assert.equal(allMods.size,228);
  const base={school:"Atmospherics",material:"mist",delivery:"touch",effects:[["Arc_MGEF_Contact",24,0],
    ["Arc_MGEF_Slow",17,3]],mod:[1,0,0,100,100],when:null,target:"actor",payload:null};
  for (const delivery of [{knife:"skewer"},{shape:"RiftPair",tune:["Z",100,100]}]) {
    custom={...structuredClone(base),...delivery};
    custom.passives=passiveRows(custom).map(r=>r[0]);
    assert(custom.passives.length);
    drawCustom();
    save();
  }
  for (const key of Object.keys(projectileFeatures.impacts)) {
    if (!projectileFeatures.passives[key]) continue;
    custom=structuredClone(hail);
    setTrigger(null);
    custom.impactShape=[key,100,100];
    custom.passives=passiveRows(custom).map(r=>r[0]);
    drawCustom();
    save();
  }
  for (const id of Object.keys(rows[0][8].projectiles).filter(k=>k.startsWith("Arc_Proj_Imported_d2_fx_akn_"))) {
    custom=structuredClone(hail);
    setTrigger(null);
    custom.record[0]=id;
    custom.passives=["KnifeJuggler"];
    drawCustom();
    assert.deepEqual(JSON.parse(customRecipe())[2].passives,custom.passives);
    save();
  }
  const disasterKeys=[];
  for (const {recipe} of disasters) {
    if (!recipe.field) continue;
    disasterKeys.push(recipe.field);
    const passives=passiveRows(recipe).map(row=>row[0]);
    if (passives.length) {
      custom={...structuredClone(recipe),passives};
      drawCustom();
      assert.deepEqual(JSON.parse(customRecipe())[2].passives,passives);
      save();
      custom=structuredClone(hail);
      setTrigger(null);
      useImported(recipe,"Add ");
      custom.passives=passives;
      custom.payload.push(["Arc_MGEF_Arc",9,0]);
      drawCustom();
      assert.deepEqual(JSON.parse(customRecipe())[2].passives,passives);
      save();
      setFollowTarget("actor");
      assert(!JSON.parse(customRecipe())[2].passives);
    }
    if (venomSummons.has(recipe.field)) {
      for (const mods of [1,2,3]) {
        custom={...structuredClone(recipe),venomMods:mods};
        assert.equal(venomTags(custom),3);
        drawCustom();
        save();
        custom=structuredClone(hail);
        setTrigger(null);
        useImported(recipe,"Add ");
        custom.venomMods=mods;
        drawCustom();
        save();
        custom.payload=[["Arc_MGEF_Arc",9,0]];
        assert.equal(venomTags(custom),1);
        assert.equal(JSON.parse(customRecipe())[2].venomMods || 0,mods&1);
        setFollowTarget("actor");
        assert(!JSON.parse(customRecipe())[2].venomMods);
      }
    }
    custom=structuredClone(recipe);
    drawCustom();
    save();
    const extra=recipe.field==="Thunderhead" ? ["Arc_MGEF_Decay",4,3] : ["Arc_MGEF_Arc",9,0];
    custom.effects.push(extra);
    copyField(custom.effects.length-1,0,-1);
    custom.effects.splice(recipe.effects.length,1);
    assert.deepEqual(custom.effects,[...recipe.effects,extra]);
    drawCustom();
    save();
    const effects=structuredClone(custom.effects);
    custom=structuredClone(hail);
    setTrigger(null);
    useImported(recipe,"Use ");
    assert.equal(custom.field,recipe.field);
    assert.deepEqual(custom.effects,hail.effects);
    assert(!custom.record);
    save();
    custom=structuredClone(hail);
    setTrigger(null);
    useImported(recipe,"Add ");
    assert.equal(custom.target,recipe.field);
    assert.deepEqual(custom.payload,recipe.effects);
    assert.deepEqual(custom.record,hail.record);
    save();
    custom.payload=structuredClone(effects);
    setFollowTarget("actor");
    useImported(recipe,"Borrow ");
    assert.deepEqual(custom.payload,effects);
    assert.equal(custom.target,recipe.field);
    drawCustom();
    save();
  }
  assert.equal(new Set(disasterKeys).size,185);
  assert.equal(disasterKeys.filter(key=>key.startsWith("Venom")).length,10);
  custom=structuredClone(hail);
  drawCustom();
  save();
  custom.effects.push(["Arc_MGEF_Arc",9,0]);
  copyField(1,3,-1);
  custom.effects.pop();
  assert.deepEqual(custom.payload,[...hail.payload,["Arc_MGEF_Arc",9,0]]);
  assert.deepEqual(custom.effects,hail.effects);
  custom.record[0]="Arc_Proj_Imported_d2_fx_drd_boulder_fx";
  drawCustom();
  save();
  const mix=structuredClone(custom.payload);
  custom={...make(records.get(positive[0])),effects:mix,when:null,payload:null,target:"actor"};
  assert(!placeField("Hailstorm",["v",120,80]));
  drawCustom();
  save();
  if (cellCosts.Air && cellCosts.CellG) {
    custom=make(positive ? records.get(positive[0]) : records.values().next().value);
    assert(selectShape("WaterJet"));
    custom.tune[1]=125;
    const base=customRecipe();
    for (const [rune,key] of [["form:Stillair","Air"],["form:Wellflip","CellG"]]) {
      const panel=document.createElement();
      donorActions(panel,rune);
      panel.children[1].children[0].onclick();
      assert.deepEqual(custom[key],[100,8]);
      assert.equal(cellPrice(key),records.get(rune).cost);
      save();
    }
    const controls=document.createElement();
    cellControls(controls);
    for (const [index,values] of [[1,[1,60]],[2,[65,1]]]) {
      values.forEach((value,i)=>{
        const input=controls.children[index].children[i].children[0];
        input.value=String(value);
        input.onchange();
      });
      save();
    }
    assert.deepEqual(custom.Air,[1,60]);
    assert.deepEqual(custom.CellG,[65,1]);
    for (const i of [1,2]) controls.children[i].children.at(-1).onclick();
    assert.equal(customRecipe(),base);
    for (const key of ["Air","CellG"]) {
      const rune=key==="Air" ? "form:Stillair" : "form:Wellflip";
      custom={...make(records.get(positive[0])),...presetDelivery(rune),[key]:[100,8]};
      assert.match(customRecipeError(customRecipe()),/duplicate/);
    }
    console.log("Independent air and gravity, duration limits, duplicate guards and removal passed");
  }
  assert.deepEqual(Object.keys(fieldCosts).sort(),[...disasterKeys,"EventHorizon","Hailstorm","MagneticTwister","MiniTwister","RiftCollapse","RiftSeed","ShadowVortex","SpatialCompression","SteelRain","Storm","TemporalFracture"].sort());
  custom=make(records.get(positive[0]));
  custom.when=[5,10,2,25,0];
  const original=customRecipe();
  for (const key of Object.keys(fieldCosts)) {
    setFollowTarget(key);
    if (passiveRows(custom).length) {
      custom.passives=passiveRows(custom).map(r=>r[0]);
      custom.payload=structuredClone(base.effects);
      drawCustom();
      save();
      delete custom.passives;
    }
    for (const size of [50,100,150]) {
      custom.fieldTune=["v",size,200-size];
      for (const payload of [
        [[positive[4][0][0],40,0]],
        [[timed[4][0][0],0,6]],
        [[positive[4][0][0],40,0],[timed[4][0][0],0,6],[positive[4][0][0],3,0]]
      ]) {
        custom.payload=payload;
        drawCustom();
        save();
      }
    }
  }
  setFollowTarget("actor");
  custom.payload=make(records.get(positive[0])).payload;
  assert.equal(customRecipe(),original);
  console.log(records.size,"deliveries,",switches,"compatible switches,",recipes.length,"recipes");
  console.log(split,"mixed spells,",pieces,"individual deliveries,",names.size,"distinct parts");
  assert.equal(mixed.size,[...records.values()].filter(r=>r.parts.length>1).length);
  console.log(profiles.size,"distinct profiles for",profiled.size,"donors,",single.size,"with single-key profiles");
  console.log(mixed.size,"mixed spells with reusable components");
  return recipes;
`);
const grid = require("../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json");
const disasters = grid.imports["D2R / DruidPoisonDisaster"];
for (const row of grid.imports["D2R / DruidEarthMagic"]) {
  if (["CrystalShards","JaggedEarth"].includes(row.recipe?.field)) disasters.push(row);
}
for (const row of grid.imports["D2R / DruidWeatherMagic"]) {
  if (["DiamondDust","LightningRod","SheetLightning","Rainfront","FreezingFog","HighSun","SolarFlare","WeatherFlashFreeze","StormCell","SunDog","Heatstroke","Whiteout","BreakingWeather","Weatherwise","EyeOfTheTempest","RainShadow","HeartOfTheTempest"].includes(row.recipe?.field)) disasters.push(row);
}
assert.equal(grid.imports["D2R / DruidHydromancy"].length,22);
disasters.push(...grid.imports["D2R / DruidHydromancy"], ...grid.imports["D2R / DruidBaromancy"], ...grid.imports["D2R / QuillRatDruid"]);
assert.equal(grid.imports["D2R / DruidCindertusk"].length,18);
disasters.push(...grid.imports["D2R / DruidCindertusk"]);
assert.equal(grid.imports["D2R / AmazonArcaneBallistics"].length,28);
disasters.push(...grid.imports["D2R / NecromancerAcidMagic"]);
disasters.push(...grid.imports["D2R / AmazonArcaneBallistics"],...grid.imports["D2R / AssassinAstralMagic"]);
const ice = grid.imports["D2R / DruidWeatherMagic"].find(row=>row.name==="Black Ice").recipe;
assert.equal(ice.target,"BlackIce");
disasters.push({recipe:{...disasters.find(row=>row.recipe?.field==="JaggedEarth").recipe,
  field:ice.target,tune:ice.fieldTune,effects:[ice.payload],school:ice.school,material:ice.material}});
const hail = disasters.find(row=>row.name==="Hailstorm").recipe;
fs.writeFileSync(process.argv[3], JSON.stringify(run(JSON.parse(fs.readFileSync(process.argv[2],"utf8")),assert,hail,disasters)));
