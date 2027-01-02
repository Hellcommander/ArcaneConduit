// Exercise the shipped editor callbacks with the real native Catalog() rows.
const fs = require("node:fs"), path = require("node:path"), assert = require("node:assert/strict");
const source = fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"), "utf8");
function section(begin, end) {
  const i = source.indexOf(begin), j = source.indexOf(end, i);
  assert(i >= 0 && j > i);
  return source.slice(i, j);
}
const rows = JSON.parse(fs.readFileSync(process.argv[2], "utf8"));
const fields = {};
const el = id => fields[id] ||= {value:""};
const exercise = new Function("rows","el","assert","catalog", `
  const drawCustom = () => {};
  ${section("  const records = new Map();","  function control(")}
  ${section("  function recordError(", "  function recordPicker(")}
  ${section("  function passiveRows(", "  function passiveControls(")}
  ${section("  function venomTags(", "  function venomControls(")}
  ${section("  function customRecipe()","  function priceCustom()")}
  ${section('  el("unpack").onclick', '  el("newRecipe").onclick')}
  ${section("      records.clear();","      const select = el(\"schoolFilter\");")}
  const bolt = ["B",125,95,2,1,3];
  const bloom = ["L",85,100];
  assert.deepEqual(transferTuning(bolt,"L",bloom).values, ["L",85,125]);
  assert.deepEqual(bloom, ["L",85,100]);
  assert.equal(transferTuning(bolt,"V"), null);
  const clone = transferTuning(bolt,"B").values;
  assert.deepEqual(clone,bolt);
  clone[3] = 0;
  assert.equal(bolt[3],2);
  assert.deepEqual(projectileImpact({shape:"L",tune:["L",80,120]}),["Bloom",80,120]);
  for (const payload of ["Shadowphase","Bloom","Chain"]) {
    const mixed=projectileImpacts({pattern:["mixed",["Magitech","LobbingGrenade",payload]]});
    assert.deepEqual(mixed,[[payload,100,100],["LobbingGrenade",100,100]]);
  }
  const modifierKeys = ["GravityMatrix","DevouringChaos","EnergyLeach","Shrinkwarp","ChargedRunes","Wildmagic","Shadowphase","Bloom","ClusterBomb","Hydra","Forking","Saw","LightningOrb","MagmaOrb","Flail","ElectricOrb","ElectricCharge","ReflectEnergy","Chain","Stun","Irradiate","DragonBreath","FlameLance","VineOrb","ColdSpiral","Groundburst","Mortar","Meteorite","LobbingGrenade","Splitter","ChaosBalls","NeedleShower","Twining","RatSwarm","Embed","Cluster","Portal"];
  const weatherKeys = ["Storm","SteelRain","Hailstorm","MiniTwister","MagneticTwister","ShadowVortex"];
  for (const field of weatherKeys) {
    const source = {field,tune:["v",80,130],when:null};
    assert.deepEqual(projectileImpacts(source),[[field,80,130]]);
    // A legacy conversion already put the field in the follow-up slot.
    source.when=[1,1,1,25,0];
    assert.deepEqual(projectileImpacts(source),[]);
  }
  const voidRows=catalog.imports["D2R / WarlockVoidMagic"];
  assert.equal(voidRows.length,20);
  const bloodRows=catalog.imports["D2R / NecromancerSanguimancy"];
  assert.equal(bloodRows.length,12);
  const cinders=catalog.imports["Soulash 2 / Cinderstorm"];
  assert.equal(cinders.length,14);
  const astral=catalog.imports["Soulash 2 / Astral companions"];
  const stars=catalog.imports["Astral / Projectile impacts"];
  const thorns=catalog.imports["Thornblight / Projectile impacts"];
  const acids=catalog.imports["Acid / Projectile impacts"];
  assert.equal(astral.length,11);
  assert.equal(stars.length,20);
  assert.equal(thorns.length,8);
  assert.equal(acids.length,11);
  const bows=catalog.imports["Soulash 2 / Ballistics Bows"];
  const missiles=catalog.imports["Ballistics / Projectile impacts"];
  assert.equal(bows.length,8);
  assert.equal(missiles.length,31);
  const recipes = [];
  for (const entry of [...voidRows,...bloodRows,...cinders,...bows,...missiles,...astral,...stars,...thorns,...acids]) {
    custom=JSON.parse(JSON.stringify(entry.recipe));
    el("spellName").value=entry.name;
    const key=custom.field || custom.impactShape[0];
    assert(Object.hasOwn(projectileFeatures.impacts,key),key);
    assert.deepEqual(projectileImpact({field:key,tune:["v",80,135]}),[key,80,135]);
    assert.equal(customRecipeError(customRecipe()),"",entry.name);
    const ids=passiveRows(custom).map(row=>row[0]);
    if (key.startsWith("Astral") || key.startsWith("Acid") || key.startsWith("Thorn") || key.startsWith("Ballistic")) {
      if (key==="AstralFrostline") assert(ids.includes("AsmEcho") && ids.includes("AstralEchoAmp"));
      if (key.startsWith("Ballistic"))
      assert(ids.includes("ABAstralCharge") && !ids.includes("AstralChargeAmp"),key);
      assert.equal(new Set(ids).size,ids.length);
      if(custom.record) assert.equal(custom.delivery,"aimed");
      if (custom.record) {
        const [,speed,reach,gravity]=custom.record;
        const base=custom.effects.reduce((s,e)=>s+effectCost(e),0);
        recipes.push([customRecipe(),"",base+impactPrice(custom.impactShape)+motionPrice(custom.motion,base)+
          5+speed*.2+reach*.15+Math.abs(100-gravity)*.03]);
      }
    }
    if(key.startsWith("Cst")) assert.equal(ids.filter(id=>id.startsWith("Cst") || /^Storm.*Amp$/.test(id)).length,17,key);
    if (!key.startsWith("Thorn") && key!=="DeathCapBurst" && key!=="SoulDrain") assert(ids.length,key);
    for(const id of ids) {
      custom.passives=[id];
      assert.deepEqual(JSON.parse(customRecipe())[2].passives,[id]);
    }
  }
  console.log("Fourteen Cinderstorm, twenty Void and twelve blood imports, passive serialization and impact choices passed");
  console.log("Eleven companion fields, 20 Astral, eight Thornblight and eleven Acid missiles serialized");
  console.log("Eight bow fields and 31 Ballistics missiles serialized");
  let converted = 0, adjustable = 0, additional = 0;
  const modes = {};
  for (const [id, row] of records) {
    custom = null;
    draft = [[id,100,100]];
    el("spellName").value = "";
    el("unpack").onclick();
    assert.equal(custom.delivery,"aimed",id);
    assert(library.projectiles[custom.record[0]]);
    if (row.parts.includes("Spiral")) assert.deepEqual(custom.impactShape,["Spirally",100,100],id);
    for (const key of ["Air","CellG"]) if (row.parts.includes(key)) {
      assert.deepEqual(custom[key],[100,8],id);
      assert.equal(custom.cellImpact,true,id);
    }
    // Check the preset itself so removing a pair from the catalog cannot hide a lost behavior.
    const specialized = row.parts.filter(k=>Object.hasOwn(projectileFeatures.impacts,k) && !projectileFeatures.contacts.includes(k));
    if (specialized.length>1)
      assert.deepEqual([custom.impactShape?.[0],custom.paired?.[0]].sort(),specialized.sort(),id);
    for (const [primary,partner] of projectilePairs()) {
      if (row.parts.includes(primary) && row.parts.includes(partner)) {
        assert.deepEqual(custom.impactShape,[primary,100,100],id);
        assert.deepEqual(custom.paired,[partner,100,100],id);
      }
    }
    const additions=projectileImpacts({},id).slice(1).filter(([key])=>projectileFeatures.contacts.includes(key)).slice(0,2);
    assert.deepEqual(custom.contacts || [],additions,id);
    if (id==="form:Clockgrind") assert.deepEqual(custom.contacts,[["Embed",100,100]]);
    const abyss = row.parts.find(k=>"Tendril Maw Eye Mass Weave Wraith Seed Flesh Rift Parasite Flytrap".split(" ").includes(k));
    if (abyss) {
      assert.deepEqual(custom.impactShape,[abyss,100,100],id);
      assert.deepEqual(projectileImpact({pattern:[id,row.parts],tune:["U",80,135]}),[abyss,80,135]);
      assert.deepEqual(projectileImpact({shape:abyss,tune:["U",120,60]}),[abyss,120,60]);
      assert.deepEqual(projectileImpact({},id),[abyss,100,100]);
    }
    const grasp = row.parts.find(k=>["Lift","Crush","Throw","Slam","Gyre","Plate","Scatter","Restrain"].includes(k));
    const placed = row.parts.find(k=>Object.hasOwn(projectileFeatures.units,k));
    const waves = row.parts.filter(k=>["Beam","Push","Pull","Pulse"].includes(k));
    const device = id==="form:FluxDeployTurret" ? "Turret" :
      row.parts.find(k=>["Cograil","StarSpike","Turret","Mine","Drone"].includes(k));
    for (const key of row.parts.filter(k=>modifierKeys.includes(k))) {
      assert.equal(projectileImpacts({},id).filter(v=>v[0]===key).length,1,id);
      const tuned = projectileImpacts({pattern:[id,row.parts],tune:["j",70,135]});
      assert.deepEqual(tuned.filter(v=>v[0]===key),[[key,70,135]],id);
      if (row.parts.length===1 && key!=="Portal") assert.deepEqual(custom.impactShape,[key,100,100],id);
    }
    for (const key of row.parts.filter(k=>weatherKeys.includes(k))) {
      const choices = projectileImpacts({pattern:[id,row.parts],tune:["v",65,140]});
      assert.deepEqual(choices.filter(v=>v[0]===key),[[key,65,140]],id);
      assert.equal(projectileImpacts({},id).filter(v=>v[0]===key).length,1,id);
      if (row.parts.length===1) assert.deepEqual(custom.impactShape,[key,100,100],id);
    }
    const modes = {Field:"F",Cloak:"C",Ward:"W",Repair:"R",Host:"N",Well:"F",Spirally:"G",Liquid:"J",Imbue:"I",Dash:"K",SlowTime:"T"};
    for (const key of row.parts.filter(k=>Object.hasOwn(modes,k))) {
      const tuned = projectileImpacts({pattern:[id,row.parts],tune:[modes[key],65,140]});
      assert.deepEqual(tuned.filter(v=>v[0]===key),[[key,65,140]],id);
      assert.deepEqual(projectileImpact({shape:key,tune:[modes[key],75,125]}),[key,75,125],id);
      assert.equal(projectileImpacts({},id).filter(v=>v[0]===key).length,1,id);
      if (["Field","Ward","Cloak","Repair"].includes(key))
        assert.deepEqual(projectileImpact({shape:modes[key],tune:[modes[key],75,125]}),[key,75,125],id);
      if (row.parts.length===1) assert.deepEqual(custom.impactShape,[key,100,100],id);
    }
    const field = row.parts.find(k=>["AngelSeraph","AngelCherub","AngelOphanim","HostOfChains","CatchProjectile","BurgeoningGrowth","Extract","Regrow","Amalgam"].includes(k));
    if (field?.startsWith("Angel")) {
      const bodies = {AngelSeraph:"cm_starlance",AngelCherub:"swa_star_orb",AngelOphanim:"dm_eclipsesun"};
      assert(custom.record[0].endsWith(bodies[field]),id);
    }
    if (field) {
      const mode = field==="Amalgam" ? "M" : "Z";
      assert.deepEqual(projectileImpact({shape:field,tune:[mode,65,140]}),[field,65,140]);
      assert.deepEqual(projectileImpact({pattern:[id,row.parts],tune:[mode,145,55]}),[field,145,55],id);
      assert.deepEqual(custom.impactShape,[field,100,100],id);
      assert.equal(projectileImpacts({},id).filter(v=>v[0]===field).length,1,id);
    }
    const sway = row.parts.find(k=>k==="Calm" || k==="Frenzy");
    if (sway) {
      assert.deepEqual(projectileImpact({shape:sway,tune:["Z",80,135]}),[sway,80,135]);
      const choices=projectileImpacts({pattern:[id,row.parts],tune:["Z",145,75]});
      assert.deepEqual(choices.find(t=>t[0]===sway),[sway,145,75],id);
      assert([custom.impactShape,...additions].some(([key])=>key===sway),id);
      assert.equal(projectileImpacts({},id).filter(v=>v[0]===sway).length,1,id);
    }
    if (device) {
      const mode = {Mine:"m",Drone:"d",Turret:"D"}[device] || "Z";
      assert.deepEqual(projectileImpact({shape:device,tune:[mode,85,130]}),[device,85,130]);
      assert(projectileImpacts({},id).some(v=>v[0]===device),id);
      if (!grasp && !abyss && !placed && !waves.length) {
        assert.deepEqual(custom.paired?.[0]===device ? custom.paired : custom.impactShape,[device,100,100],id);
        const body = {Cograil:"sgm_needle",StarSpike:"cm_starlance",Mine:"ab_mine",Turret:"aat_shell",Drone:"ab_battery"};
        assert(custom.record[0].endsWith(body[device]),id);
      }
      if (row.parts.includes("Pierce")) assert(custom.motion[1]>0,id);
    }
    for (const wave of waves) {
      const mode = wave==="Pulse" ? "p" : "b";
      const tuned = projectileImpacts({pattern:[id,row.parts],tune:[mode,80,145]});
      assert.deepEqual(tuned.find(t=>t[0]===wave),[wave,80,145],id);
      assert.deepEqual(projectileImpact({shape:wave,tune:[mode,90,130]}),[wave,90,130]);
      assert([custom.impactShape,...additions].some(([key])=>key===wave),id);
    }
    if (placed) {
      const tuned = projectileImpacts({pattern:[id,row.parts],tune:["Z",75,125]});
      assert.deepEqual(tuned.find(t=>t[0]===placed),[placed,75,125],id);
      assert.deepEqual(projectileImpact({shape:placed,tune:["Z",120,80]}),[placed,120,80]);
      assert.deepEqual(custom.paired?.[0]===placed ? custom.paired : custom.impactShape,[placed,100,100],id);
    }
    if (grasp) {
      assert.deepEqual(custom.paired?.[0]===grasp ? custom.paired : custom.impactShape,[grasp,100,100],id);
      assert.deepEqual(projectileImpact({pattern:[id,row.parts],tune:["Q",80,135]}),[grasp,80,135]);
      assert.deepEqual(projectileImpact({shape:grasp,tune:["Q",120,60]}),[grasp,120,60]);
    }
    if (row.parts.includes("Portal") || row.parts.includes("DimRift")) {
      const key = id === "form:DimensionalRift" ? "DimRift" : id.slice(5);
      assert.deepEqual(custom.impactShape,[key,100,100],id);
    }
    assert(!custom.pattern && !custom.behavior && !custom.shape);
    assert.equal(customRecipeError(customRecipe()),"",id);
    const [,speed,reach,gravity] = custom.record;
    const effectsPrice=custom.effects.reduce((s,e)=>s+effectCost(e),0);
    recipes.push([customRecipe(),"",effectsPrice + (custom.Air ? cellPrice("Air") : 0) + (custom.CellG ? cellPrice("CellG") : 0) + impactPrice(custom.impactShape) + impactPrice(custom.paired) + additions.reduce((sum,c)=>sum+impactPrice(c),0) + motionPrice(custom.motion,effectsPrice) +
      (projectileFeatures.summons?.[custom.summon] || 0) +
      5 + speed*.2 + reach*.15 + Math.abs(100-gravity)*.03]);
    el("originalDelivery").onclick();
    assert(custom, id + " " + el("craftStatus").textContent);
    const recipe = customRecipe();
    assert.equal(customRecipeError(recipe), "", id);
    assert.deepEqual(custom.effects.map(([id,m,t]) => [id,Math.fround(m),t]), row.effects);
    if (custom.pattern) {
      ++converted;
      assert.deepEqual(custom.pattern,[id,row.parts]);
    }
    const price = () => behaviorCost()+custom.effects.reduce((s,e)=>s+effectCost(e),0);
    recipes.push([recipe,custom.pattern?.[0] || "",price()]);
    const flags = custom.pattern ? availableFlags(row.parts) : [];
    if (custom.pattern && deliveryControls[row.mode]) {
      modes[row.mode] = (modes[row.mode] || 0) + 1;
      if (!flags.length) ++additional;
      const t = custom.tune = defaultTuning(row.mode);
      assert.equal(tuningFactor(t),1);
      t[1] = row.mode === "V" ? 75 : 125;
      t[2] = 140;
      if (row.mode === "B") t.splice(3,3,2,1,3);
      assert.equal(customRecipeError(customRecipe()),"");
      recipes.push([customRecipe(),id,price()*tuningFactor(t),null,[...t]]);
      t[1] = 50;
      t[2] = 50;
      if (row.mode === "B") t.splice(3,3,1,2,0);
      recipes.push([customRecipe(),id,price()*tuningFactor(t),null,[...t]]);
      delete custom.tune;
      assert.equal(customRecipe(),recipe);
    }
    if (!flags.length) continue;
    ++adjustable;
    for (const group of [...flags.map(f=>[f]), ...(flags.length > 1 ? [flags] : [])]) {
      const expected = [...row.parts];
      for (const flag of group) {
        const on = row.parts.includes(flag);
        setFlag(custom.pattern,flag,!on);
        assert.equal(flagOn(custom.pattern,flag),!on);
        if (on) expected.splice(expected.indexOf(flag),1);
        else expected.push(flag);
      }
      assert.equal(customRecipeError(customRecipe()),"");
      recipes.push([customRecipe(),id,price(),["Arc_Rune",...expected.map(f=>"Arc_Behavior_"+f)]]);
      for (const flag of group) setFlag(custom.pattern,flag,row.parts.includes(flag));
      assert.equal(customRecipe(),recipe);
    }
  }
  assert.equal(converted, adjustable + additional, "Unmapped specialized profile");
  const ids = patterns.get(JSON.stringify(["Flux"]));
  assert(ids.length > 1);
  const effects = JSON.stringify(custom.effects);
  assert(selectPattern(ids[1]));
  assert.equal(JSON.stringify(custom.effects),effects);
  custom.pattern[1].push("Unknown");
  assert(customRecipeError(customRecipe()));
  assert(!selectPattern("missing"));
  const named = "Horology SteamCone Ratchet Cograil PilotSeal CryoCrust GravTether Umbra StarSpike Prism Stake Glyph WatchRune BreachMark TacticsDash TracerNet Lattice Lane SlowTime AngelSeraph AngelCherub AngelOphanim Frenzy Calm Liquid Imbue Dash Host Extract Regrow Amalgam Spirally HostOfChains CatchProjectile DimRift RiftPair BurgeoningGrowth".split(" ");
  const water = "WaterSplash WaterBolt WaterJet SplashStep GeyserBurst Undertow WaterVortex WhirlpoolBlast TidalWave Deluge Mistform BrineSkin Riptide FlashFreeze IceLance FogBank SteamBurst".split(" ");
  const portals = "ChaoticRift VoidMaw TemporalFracture PlasmaBreach NaniteGate".split(" ");
  const fields = "Lift Crush Throw Slam Gyre Plate Scatter Restrain".split(" ");
  const abyss = "Tendril Maw Eye Mass Weave Wraith Seed Flesh Rift Parasite Flytrap".split(" ");
  const devices = {Beam:"b",Push:"b",Pull:"b",Pulse:"p",Well:"F",Mine:"m",Drone:"d",Turret:"D"};
  assert.deepEqual(Object.keys(shapeCosts).sort(), [..."BEHFLCWR",...named,...water,...portals,...fields,...abyss,...Object.keys(devices)].sort());
  const expected = {RiftPair:"DimRift",B:"Flux",E:"Flux",H:"Flux",F:"Field",L:"Bloom",C:"Cloak",W:"Ward",R:"Repair"};
  for (const key of [...water,...portals]) {
    expected[key] = water.includes(key) ? "Hydro" : "Portal";
    const rune = "form:" + key;
    assert(selectPattern(rune));
    assert.equal(detachedShape(),key);
    assert.equal(shapeCosts[key],records.get(rune).cost);
  }
  el("spellName").value = "Standalone";
  for (const id of Object.keys(shapeCosts)) {
    const mode = shapeMode(id);
    assert(deliveryControls[mode]);
    assert(selectPattern(ids[0]));
    custom.tune = defaultTuning(mode);
    custom.tune[1] = 120;
    assert(selectShape(id));
    assert.equal(custom.shape,id);
    assert(!custom.pattern && !custom.behavior && custom.tune[1] === 120);
    assert.equal(JSON.stringify(custom.effects),effects);
    for (const amount of [50,100,150]) {
      custom.tune[1] = amount;
      custom.tune[2] = amount;
      if (mode === "B") custom.tune.splice(3,3,2,1,2);
      const text = customRecipe();
      assert(!text.includes("form:"));
      assert.equal(customRecipeError(text),"");
      const price = (custom.effects.reduce((sum,e) => sum+effectCost(e),0)+behaviorCost())*tuningFactor(custom.tune);
      recipes.push([text,"",price,["Arc_Rune","Arc_Behavior_"+(expected[id] || id)],[...custom.tune],id]);
      if (Object.hasOwn(devices,id)) {
        assert.equal(mode,devices[id]);
        const flags = profileFlags[id];
        assert(flags.length);
        for (const group of [...flags.map(k=>[k]),...(flags.length>1 ? [flags] : [])]) {
          applySwitches([...group].reverse());
          assert.deepEqual(enabledSwitches(),group);
          assert.equal(customRecipeError(customRecipe()),"");
          recipes.push([customRecipe(),"",price+group.length*switchCost*tuningFactor(custom.tune),
            ["Arc_Rune",...([id,...group].map(k=>"Arc_Behavior_"+k))],[...custom.tune],id]);
          delete custom.shapeFlags;
        }
      }
      if (fields.includes(id) || abyss.includes(id)) {
        const flag = abyss.includes(id) ? "Forking" : "EnergyLeach";
        assert.equal(mode,abyss.includes(id) ? "U" : "Q");
        applySwitches([flag]);
        assert.deepEqual(enabledSwitches(),[flag]);
        assert.equal(customRecipeError(customRecipe()),"");
        recipes.push([customRecipe(),"",price+switchCost*tuningFactor(custom.tune),
          ["Arc_Rune","Arc_Behavior_"+id,"Arc_Behavior_"+flag],[...custom.tune],id]);
        delete custom.shapeFlags;
      }
    }
  }
  assert(!selectShape("unknown"));
  assert(selectShape("Prism"));
  custom.tune[1] = 135;
  assert(selectShape("Glyph"));
  assert.equal(custom.tune[1],135);
  assert.equal(JSON.parse(customRecipe())[2].shape,"Glyph");
  console.log(Object.keys(shapeCosts).length, "standalone shapes and tuning transfer passed");
  console.log(converted, "profile recipes,", records.size-converted, "direct or switch recipes", adjustable, "switch profiles", additional, "tuning only", adjustable + additional - 188, "newly adjustable", converted-adjustable-additional, "remaining", modes);
  return recipes;
`);
const catalog=JSON.parse(fs.readFileSync(path.join(__dirname,
  "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/catalog.json"),"utf8"));
fs.writeFileSync(process.argv[3], JSON.stringify(exercise(rows,el,assert,catalog)));
