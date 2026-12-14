// Kitten Dock panel: charge, stored charge, hull and repair for the kitten on (or nearest to) its dock.
// Data comes from arc_robokitten_ui.PushDock as two view strings, asked for twice a second with the
// view action "dockRefresh" while the panel is open:
//   dockStatus = "state|reserve|rate|stored|storedMax|hull|hullMax|tailKind|name"   (MadScience.dll)
//                state 0 away from a dock, 1 walking to it, 2 charging on the pad, 3 on the pad and full, 4 wreck
//   dockExtra  = "level|xp|xpNext|bond|bondName|plating|blades|servos|optics|core|repairCost|titanium|hasDock"
//   dockParts  = five rows "name|mark|next mark (0 = Mk IV)|level needed|skill needed 0/1|gate met 0/1|cost text|affordable 0/1"
//   dockGear     = five rows "slot|name|made 0/1|make cost|can pay 0/1|bone|on the kitten|tunes|tune ok 0/1"   (arc_kittengear)
//   dockGearOpts = rows "slot|family|familyName|index|name|fitted 0/1|cost|can pay 0/1|gate text|on the kitten"
//   Equipment rows are sent on "gearShow" and after each change only (not with the refresh). Actions: gearMake (slot),
//   gearFit (slot * 1000 + family * 100 + index), gearClear (slot * 10 + family), gearTune (slot).
// Buttons send dockRepair, dockSend / dockFollow, dockMenu (the dock's message-box menu) and dockClose; each part
// row has an Upgrade button that sends dockUpgrade with the slot (0 Plating, 1 Blades, 2 Servos, 3 Optics, 4 Core).
"use strict";

const TAILS = ["Bare", "Blade", "Laser", "Flamer", "Siphon"];
const MARKS = ["I", "I", "II", "III", "IV"];
const STATES = [["Off the dock", ""], ["Heading to the dock", ""], ["Charging", "charging"], ["Fully charged", "full"], ["Wreck", "wreck"]];
const $ = (id) => document.getElementById(id);
const act = (name, arg) => {
  if (!(window.osfui && osfui.action)) return;
  if (arg === undefined) osfui.action(name); else osfui.action(name, String(arg));
};

let status = null, extra = null, parts = [], focus = 0, moveAction = "dockSend";
let gear = [], gearOpts = [], gearOpen = false;
const picks = {};   // "slot:family" -> option index shown in the picker

function parseStatus(row) {
  const p = String(row || "").split("|");
  if (p.length < 9) return null;
  const n = (i) => Number(p[i]) || 0;
  return { state: Math.min(4, Math.max(0, n(0))), reserve: n(1), rate: n(2), stored: n(3), storedMax: n(4),
           hull: n(5), hullMax: n(6), tail: n(7), name: p.slice(8).join("|") };
}

function parseExtra(row) {
  const p = String(row || "").split("|");
  if (p.length < 13) return null;
  const n = (i) => Number(p[i]) || 0;
  return { level: n(0), xp: n(1), xpNext: n(2), bond: n(3), bondName: p[4], marks: [n(5), n(6), n(7), n(8), n(9)],
           cost: n(10), titanium: n(11), hasDock: n(12) > 0 };
}

function parseParts(rows) {
  return (Array.isArray(rows) ? rows : []).map((row, slot) => {
    const p = String(row).split("|");
    if (p.length < 8) return null;
    return { slot, name: p[0], mark: Number(p[1]) || 1, next: Number(p[2]) || 0, level: Number(p[3]) || 0,
             skill: p[4] === "1", gate: p[5] === "1", cost: p[6], affordable: p[7] === "1" };
  }).filter(Boolean);
}

// Rows are rebuilt only when their text changes, so a refresh twice a second does not steal the focus.
let partsKey = "";
function renderParts() {
  const box = $("partRows");
  const key = JSON.stringify(parts);
  if (key === partsKey) return;
  partsKey = key;
  box.textContent = "";
  for (const part of parts) {
    const row = document.createElement("div");
    row.className = "part";
    const what = document.createElement("div");
    what.className = "what";
    const b = document.createElement("b");
    b.textContent = part.name;
    what.append(b, ` Mk ${MARKS[part.mark] || "I"}`);
    const cost = document.createElement("div");
    cost.className = "cost";
    row.append(what);
    if (part.next > 0) {
      const btn = document.createElement("button");
      btn.type = "button";
      btn.textContent = `Upgrade to Mk ${MARKS[part.next]}`;
      const gateText = `needs level ${part.level}` + (part.skill ? " and the Robotics skill" : "");
      if (!part.gate) { cost.textContent = `Mk ${MARKS[part.next]} ${gateText}.`; cost.classList.add("short"); }
      else { cost.textContent = part.cost; if (!part.affordable) cost.classList.add("short"); }
      btn.disabled = !part.gate || !part.affordable;
      btn.addEventListener("click", () => act("dockUpgrade", part.slot));
      btn.addEventListener("mouseenter", () => { focus = buttons().indexOf(btn); mark(); });
      row.append(btn);
    } else {
      cost.textContent = "Fully upgraded.";
    }
    row.append(cost);
    box.append(row);
  }
  $("partsBox").hidden = parts.length === 0;
}

function parseGear(rows) {
  return (Array.isArray(rows) ? rows : []).map((row) => {
    const p = String(row).split("|");
    if (p.length < 9) return null;
    return { slot: Number(p[0]) || 0, name: p[1], made: p[2] === "1", cost: p[3], canPay: p[4] === "1", bone: p[5],
             gives: p[6], tunes: Number(p[7]) || 0, tuneOk: p[8] === "1" };
  }).filter(Boolean);
}

function parseGearOpts(rows) {
  return (Array.isArray(rows) ? rows : []).map((row) => {
    const p = String(row).split("|");
    if (p.length < 10) return null;
    return { slot: Number(p[0]) || 0, family: Number(p[1]) || 0, familyName: p[2], index: Number(p[3]) || 0, name: p[4],
             fitted: p[5] === "1", cost: p[6], canPay: p[7] === "1", gate: p[8], gives: p.slice(9).join("|") };
  }).filter(Boolean);
}

function button(text, onClick, disabled) {
  const b = document.createElement("button");
  b.type = "button";
  b.textContent = text;
  b.disabled = !!disabled;
  b.addEventListener("click", onClick);
  b.addEventListener("mouseenter", () => { focus = buttons().indexOf(b); mark(); });
  return b;
}

function div(cls, text) {
  const d = document.createElement("div");
  if (cls) d.className = cls;
  if (text !== undefined) d.textContent = text;
  return d;
}

// Equipment: per item a Make button, or what it gives the kitten and one picker per mod family (< name >, Fit, Off).
let gearKey = "";
function renderGear() {
  $("bGear").textContent = gearOpen ? "Hide equipment" : "Show equipment";
  $("gearRows").hidden = !gearOpen;
  const key = JSON.stringify([gear, gearOpts, picks, gearOpen]);
  if (key === gearKey) return;
  gearKey = key;
  const box = $("gearRows");
  box.textContent = "";
  if (!gear.length) { box.append(div("cost", "No equipment data (the kitten set needs the gear records and mods.txt).")); return; }
  for (const item of gear) {
    const row = div("gearItem");
    const title = div("title");
    const b = document.createElement("b");
    b.textContent = item.name;
    title.append(b);
    if (!item.made) {
      title.append(button("Make", () => act("gearMake", item.slot), !item.canPay));
      row.append(title, div("cost" + (item.canPay ? "" : " short"), item.cost));
      box.append(row);
      continue;
    }
    if (item.tuneOk || item.tunes > 0) {
      title.append(button(`Tune (${item.tunes})`, () => act("gearTune", item.slot), !item.tuneOk));
    }
    row.append(title, div("gives", item.gives ? `On the kitten: ${item.gives}` : "On the kitten: nothing fitted yet."));
    const fams = {};
    for (const o of gearOpts.filter((x) => x.slot === item.slot)) (fams[o.family] = fams[o.family] || []).push(o);
    for (const [family, opts] of Object.entries(fams)) {
      const k = `${item.slot}:${family}`;
      const fittedAt = opts.findIndex((o) => o.fitted);
      if (picks[k] === undefined || picks[k] >= opts.length) picks[k] = Math.max(0, fittedAt);
      const o = opts[picks[k]];
      const line = div("gearFam");
      line.append(div("fam", opts[0].familyName));
      line.append(button("<", () => { picks[k] = (picks[k] + opts.length - 1) % opts.length; renderGear(); mark(); }, opts.length < 2));
      line.append(div("pick" + (o.fitted ? " fitted" : ""), o.name + (o.fitted ? " (fitted)" : "")));
      line.append(button(">", () => { picks[k] = (picks[k] + 1) % opts.length; renderGear(); mark(); }, opts.length < 2));
      line.append(button("Fit", () => act("gearFit", item.slot * 1000 + Number(family) * 100 + o.index), o.fitted || !o.canPay || !!o.gate));
      line.append(button("Off", () => act("gearClear", item.slot * 10 + Number(family)), fittedAt < 0));
      const info = o.gate ? o.gate : (o.fitted ? "" : o.cost);
      line.append(div("info" + (o.gate || !o.canPay ? " short" : ""), (o.gives ? `kitten: ${o.gives}` : "kitten: no effect") + (info ? ` | ${info}` : "")));
      row.append(line);
    }
    box.append(row);
  }
}

function clock(seconds) {
  const s = Math.max(0, Math.ceil(seconds));
  return s >= 60 ? `${Math.floor(s / 60)} min ${s % 60} s` : `${s} s`;
}

function buttons() {
  return [...document.querySelectorAll("#partRows button, #gearBox button, #buttons button")].filter((b) => !b.hidden && b.offsetParent !== null);
}

function mark() {
  const list = buttons();
  if (focus >= list.length) focus = 0;
  if (list[focus] && list[focus].disabled) {
    const next = list.findIndex((b) => !b.disabled);
    if (next >= 0) focus = next;
  }
  list.forEach((b, i) => b.classList.toggle("focus", i === focus));
}

function render() {
  $("panel").hidden = !status;
  $("empty").hidden = !!status;
  if (!status) return;
  const s = status, e = extra;
  const [label, cls] = STATES[s.state];
  $("name").textContent = s.name || "Robo-Kitten";
  $("sub").textContent = e ? `Level ${e.level}` : "";
  $("state").textContent = label;
  $("state").className = "state" + (cls ? " " + cls : "");

  const pct = Math.min(100, Math.max(0, s.reserve));
  $("chargeText").textContent = `${Math.round(pct)} / 100`;
  $("chargeFill").style.width = pct + "%";
  $("mCharge").classList.toggle("charging", s.state === 2);
  $("chargeNote").textContent =
    s.state === 2 && s.rate > 0 ? `+${s.rate.toFixed(1)} per second from the dock, full in ${clock((100 - pct) / s.rate)}`
    : s.state === 3 ? "Topped up."
    : s.state === 1 ? "Charging starts when it is on the pad."
    : s.state === 4 ? "Offline."
    : "Not on a dock: recharges slowly on its own.";

  const sp = s.storedMax > 0 ? Math.min(100, (s.stored / s.storedMax) * 100) : 0;
  $("storedText").textContent = `${Math.round(s.stored)} / ${Math.round(s.storedMax)}`;
  $("storedFill").style.width = sp + "%";

  const hp = s.hullMax > 0 ? Math.min(100, Math.max(0, (s.hull / s.hullMax) * 100)) : 0;
  $("hullText").textContent = `${Math.round(s.hull)} / ${Math.round(s.hullMax)}`;
  const hf = $("hullFill");
  hf.style.width = hp + "%";
  hf.className = "fill " + (hp >= 75 ? "good" : hp >= 40 ? "warn" : "");

  $("tail").textContent = TAILS[s.tail] || "Bare";
  const repair = $("bRepair");
  if (e) {
    $("bond").textContent = `${e.bondName} (${e.bond} / 100)`;
    $("xp").textContent = e.xpNext > 0 ? `${e.xp} / ${e.xpNext} XP` : `${e.xp} XP (max level)`;
    if (e.cost <= 0) {
      repair.textContent = "Repair";
      repair.disabled = true;
      $("hullNote").textContent = "Undamaged.";
    } else {
      repair.textContent = `Repair (${e.cost} Titanium)`;
      repair.disabled = e.titanium < e.cost;
      $("hullNote").textContent = e.titanium < e.cost
        ? `Repair needs ${e.cost} Titanium; you carry ${e.titanium}.`
        : `Repair costs ${e.cost} Titanium; you carry ${e.titanium}.`;
    }
    $("bMenu").hidden = !e.hasDock;
  } else {
    repair.textContent = "Repair";
    repair.disabled = true;
  }
  const move = $("bMove");
  const onDock = s.state >= 1 && s.state <= 3;
  moveAction = onDock ? "dockFollow" : "dockSend";
  move.textContent = onDock ? "Hop down and follow" : "Send to dock";
  move.disabled = s.state === 4;
  renderParts();
  renderGear();
  mark();
}

$("bRepair").addEventListener("click", () => act("dockRepair"));
$("bMove").addEventListener("click", () => act(moveAction));
$("bMenu").addEventListener("click", () => act("dockMenu"));
$("bClose").addEventListener("click", () => act("dockClose"));
$("bGear").addEventListener("click", () => { gearOpen = !gearOpen; if (gearOpen) act("gearShow"); render(); });
buttons().forEach((b, i) => b.addEventListener("mouseenter", () => { focus = buttons().indexOf(b); mark(); }));

document.addEventListener("keydown", (ev) => {
  const list = buttons();
  const step = (d) => {
    for (let n = 0; n < list.length; n++) {
      focus = (focus + d + list.length) % list.length;
      if (!list[focus].disabled) break;
    }
    mark();
  };
  if (ev.key === "ArrowRight" || ev.key === "ArrowDown") { step(1); ev.preventDefault(); }
  else if (ev.key === "ArrowLeft" || ev.key === "ArrowUp") { step(-1); ev.preventDefault(); }
  else if (ev.key === "Enter" || ev.key === " ") { if (list[focus] && !list[focus].disabled) list[focus].click(); ev.preventDefault(); }
  else if (ev.key === "Escape" || ev.key === "Backspace") { act("dockClose"); ev.preventDefault(); }
});

if (window.osfui && osfui.data && osfui.data.on) {
  osfui.data.on("dockStatus", (v) => { status = parseStatus(v); render(); });
  osfui.data.on("dockExtra", (v) => { extra = parseExtra(v); render(); });
  osfui.data.on("dockParts", (v) => { parts = parseParts(v); render(); });
  osfui.data.on("dockGear", (v) => { gear = parseGear(v); render(); });
  osfui.data.on("dockGearOpts", (v) => { gearOpts = parseGearOpts(v); render(); });
}

function start() {
  render();
  act("dockRefresh");
  setInterval(() => act("dockRefresh"), 500);
}

if (window.osfui && osfui.ready) {
  osfui.ready.then(() => { start(); if (osfui.viewReady) osfui.viewReady(); });
} else {
  // Opened in a browser for a look: sample numbers.
  status = parseStatus("2|63.4|4.0|12|50|180|240|2|Robo-Kitten");
  extra = parseExtra("4|412|600|62|Loyal|2|1|1|3|1|1|9|1");
  parts = parseParts(["Plating|2|3|25|1|1|6 Titanium (have 9), 3 Tungsten (have 1), 1 Adaptive Frame (have 0)|0",
    "Blades|1|2|10|0|1|3 Titanium (have 9), 2 Tungsten (have 1)|0", "Servos|1|2|10|0|1|2 Zero Wire (have 4), 1 Isocentered Magnet (have 2), 3 Aluminum (have 12)|1",
    "Optics|3|4|40|1|0|2 Indicite Wafer (have 0), 1 Microsecond Regulator (have 0)|0", "Core|4|0|0|0|1||0"]);
  gearOpen = true;
  gear = parseGear(["0|Kitten Claws|1|2 Titanium (have 9), 3 Iron (have 4)|1|forepaws|claw damage +16 %, claw rate -20 %, speed -9, noise +15|0|0",
    "1|Kitten Collar|0|3 Aluminum (have 12), 1 Copper (have 0)|0|Clothing_Collar||0|0",
    "2|Kitten Barding|1|3 Titanium (have 9), 2 Aluminum (have 12)|1|Armor_Spine|hull +24, armor +16, energy resist +16, EM resist +16|0|0",
    "3|Kitten Paw Guards|0|2 Aluminum (have 12), 2 Fiber (have 3)|1|lower legs||0|0",
    "4|Kitten Pack|0|2 Aluminum (have 12), 3 Fiber (have 3)|1|Mount_BackCargo||0|0"]);
  gearOpts = parseGearOpts(["0|0|Blade|0|Alloyed Steel|0|4 Iron (have 4)|1||kitten: nothing",
    "0|0|Blade|1|High Carbon Steel|1|3 Iron (have 4)|1||claw damage +8 %",
    "0|1|Handle|0|Weighted|1|2 Iron (have 4)|1||claw damage +8 %, claw rate -20 %, speed -9, noise +15",
    "0|1|Handle|1|Lightweight|0|3 Structural (have 0)|0||claw damage -20 %, claw rate +20 %, speed +4, noise -11",
    "0|3|Module|0|Serrated Edge|0|2 Copper (have 0)|0|needs level 5|bleed +3.0/s",
    "2|0|Quality|1|Refined|1|3 Titanium (have 9)|1||hull +24, armor +16, energy resist +16, EM resist +16"]);
  render();
}
