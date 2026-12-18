const fs = require("fs"), vm = require("vm"), assert = require("node:assert/strict");
const source=fs.readFileSync(require("node:path").join(__dirname, "../UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/main.js"),"utf8");
const elements={}, callbacks={}, calls=[];
function el(){return { style:{},parentElement:{before(){}},append(item){elements[item.id]=item},after(){},value:"",get valueAsNumber(){return +this.value},checkValidity(){return this.valueAsNumber >=0 && this.valueAsNumber <= +this.max},addEventListener(key,fn){this[key]=fn},setAttribute(){},before(btn){this.previous=btn},replaceChildren(){},add(){}}}
const document={getElementById(k){return elements[k]??=el()},addEventListener(k,fn){fn()},createElement:el};
const osfui={available:()=>true,action:(...args)=>calls.push(args),data:{on(k,fn){callbacks[k]=fn}}};
vm.runInNewContext(source.slice(source.lastIndexOf("document.addEventListener",source.indexOf('byId("gunDesigner")'))),{document,Option:function(){},osfui});
const recipe=["Star",100,25,10,100,4];
const refresh=(rank,sources=[])=>callbacks.gunRecipes(JSON.stringify({rank,sources,budgets:[50,84,150,250,420],recipes:[recipe]}));
refresh(1); elements.gunRecipes.value="0"; elements.gunRecipes.change();
assert(elements.gunBuild.disabled); assert(!elements.gunBuild.previous.disabled);
assert.match(elements.gunCraftStatus.previous.textContent,/rank 4/);
elements.gunBuild.click(); assert.equal(calls.length,0);
elements.gunBuild.previous.click(); assert.deepEqual(JSON.parse(calls[0][1]),{save:recipe});
callbacks.gunCraftStatus("Saved"); refresh(4); assert(!elements.gunBuild.disabled);
elements.gunBuild.click(); assert.deepEqual(JSON.parse(calls[1][1]),recipe);
callbacks.gunCraftStatus("Ready");
refresh(1,[["a","Base"]]); elements.gunSource.value="a"; elements.gunSource.change();
assert(elements.gunBuild.disabled); elements.gunBuild.click(); assert.equal(calls.length,2);
elements.gunBuild.previous.click(); assert.deepEqual(JSON.parse(calls[2][1]),{save:recipe,source:"a"});
callbacks.gunCraftStatus("Saved"); refresh(4,[["a","Base"]]); assert(!elements.gunBuild.disabled);
assert.equal(elements.gunBuild.textContent,"Refit weapon");
elements.gunBuild.click(); assert.deepEqual(JSON.parse(calls[3][1]),{refit:"a",recipe});
callbacks.gunCraftStatus("Done"); refresh(4,[]); assert(elements.gunBuild.disabled);
elements.gunBuild.click(); assert.equal(calls.length,4);
elements.gunSource.value=""; elements.gunSource.change(); assert(!elements.gunBuild.disabled);
console.log("Refit rank lock, save only, refit, stale selection and new craft passed");
console.log("Designer: save-only, locked build, rank 4 unlock and exact recipe passed")

callbacks.gunRecipes(JSON.stringify({rank:4,sources:[],budgets:[50,84,150,250,420],recipes:[[...recipe,["omod:Optic"]]]}));
elements.gunRecipes.value="0"; elements.gunRecipes.change();
assert.match(elements.gunCraftStatus.previous.textContent,/missing mod/);
elements.gunBuild.click();
assert.deepEqual(JSON.parse(calls.at(-1)[1]),{recipe,design:"Star"});
console.log("Designer: saved attachment request uses only the design name and editable stats");
