// Kitten Dock panel: charge, stored charge, hull and repair for the kitten on (or nearest to) its dock.
// Data comes from arc_robokitten_ui.PushDock as two view strings, asked for twice a second with the
// view action "dockRefresh" while the panel is open:
//   dockStatus = "state|reserve|rate|stored|storedMax|hull|hullMax|tailKind|name"   (MadScience.dll)
//                state 0 away from a dock, 1 walking to it, 2 charging on the pad, 3 on the pad and full, 4 wreck
//   dockExtra  = "level|xp|xpNext|bond|bondName|plating|blades|servos|optics|core|repairCost|titanium|hasDock"
// Buttons send dockRepair, dockSend / dockFollow, dockMenu (the dock's message-box menu) and dockClose.
"use strict";

const TAILS = ["Bare", "Blade", "Laser", "Flamer", "Siphon"];
const MARKS = ["I", "I", "II", "III", "IV"];
const STATES = [["Off the dock", ""], ["Heading to the dock", ""], ["Charging", "charging"], ["Fully charged", "full"], ["Wreck", "wreck"]];
const $ = (id) => document.getElementById(id);
const act = (name) => { if (window.osfui && osfui.action) osfui.action(name); };

let status = null, extra = null, focus = 0, moveAction = "dockSend";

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

function clock(seconds) {
  const s = Math.max(0, Math.ceil(seconds));
  return s >= 60 ? `${Math.floor(s / 60)} min ${s % 60} s` : `${s} s`;
}

function buttons() { return [...document.querySelectorAll("#buttons button")].filter((b) => !b.hidden); }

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
    const names = ["Plating", "Blades", "Servos", "Optics", "Core"];
    $("parts").textContent = names.map((n, i) => `${n} ${MARKS[e.marks[i]] || "I"}`).join(", ");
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
  mark();
}

$("bRepair").addEventListener("click", () => act("dockRepair"));
$("bMove").addEventListener("click", () => act(moveAction));
$("bMenu").addEventListener("click", () => act("dockMenu"));
$("bClose").addEventListener("click", () => act("dockClose"));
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
  render();
}
