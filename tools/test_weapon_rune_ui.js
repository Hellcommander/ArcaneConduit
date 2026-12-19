const fs = require("fs"), vm = require("vm"), assert = require("assert");
const source = fs.readFileSync(process.argv[2], "utf8");
const elems = {}, actions = [], listeners = {}, data = {};
class Element {
  constructor(tag){this.tag=tag; this.children=[]; this.events={}; this.text="";}
  set textContent(v){this.text=v; this.children=[];}
  get textContent(){return this.text;}
  appendChild(e){this.children.push(e);}
  addEventListener(name,fn){this.events[name]=fn;}
}
const document = {
  getElementById:id => elems[id] ||= new Element("div"),
  createElement:tag => new Element(tag),
  addEventListener:(name,fn)=>listeners[name]=fn
};
const osfui = {available:()=>true, action:(...args)=>actions.push(args), data:{on:(key,fn)=>data[key]=fn}};
vm.runInNewContext(source,{document,osfui,setTimeout:fn=>fn()});
listeners.arcmode({detail:"dual"});
data.dwState(["000:"+JSON.stringify({enabled:true,ready:true,items:[],seq:1,
  runeRight:{key:"right",name:"Flame",caster:true,assigned:true},
  runeLeft:{key:"left",name:"Frost",caster:true,assigned:false}})]);
const buttons=[]; function walk(e){if(e.tag==="button")buttons.push(e);e.children.forEach(walk);}
walk(elems.dwList);
assert.deepStrictEqual(buttons.map(b=>b.disabled),[false,false,false,false,true,true]);
buttons[0].events.click(); buttons[3].events.click(); buttons[1].events.click(); buttons[2].events.click();
assert.deepStrictEqual(actions,[["dwRefresh"],["dw","runesave","right"],["dw","runesave","left"],["dw","runeload","right"],["refresh"],["dw","runeclear","right"]]);
console.log("PASS: independent right/left buttons, assignment state, load refresh and clear actions.");
