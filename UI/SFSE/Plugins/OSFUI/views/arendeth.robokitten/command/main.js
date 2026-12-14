// Robo-Kitten command wheel (Mass Effect style): four branches, each opening its orders.
// Picks go to Papyrus as osfui.action("command", code); arc_robokitten_ui hands the code to
// MadScience.dll (arc_kittenremote_native.Choose), where all the logic lives.
// Codes = RoboKitten.cpp Button enum: 0 Follow, 1 Hold, 2 Attack target, 3 Distract target,
// 4 Come back, 8 Stay hidden, 7 Free to engage (5 is the message-box toggle),
// stealth missions: 9 Scout ahead, 10 Snatch item, 11 Silent hunt, 12 Mission log; 13 Disarm, 14 Pounce, 15 Ride shoulder (toggle), 16 Spell relay (how-to; the relay itself is the Familiar Relay grid rune). Entries with code null are not built yet.
// CARE (SIKU comparison): 19 Pet, 20 Status, 17 Silent mode (toggle), 18 Send to dock; Rename (input: true) opens a
// text box and sends the view action "rename" with the name. 21 Compartment, 22 Journal.
// Dock panel (action: "dockPanel") opens the view arendeth.robokitten/dock: charge, hull, repair.
// TRICKS: 23 Chase tail, 24 Sit and stare, 25 Bat a toy, 26 Hop up.
// FREE SPOTS (CARE): 27 Use a spot (the creature furniture you aim at, else the nearest free one), 28 Free spots (count).
// RIDE A CREATURE (STEALTH branch, next to Ride shoulder): 29 the creature you aim at (its Mount_Saddle / Mount_BackCargo); again: hop down.
// TAIL (2026-12-09): 30 Tail shot (the fitted laser / flamer at the target you aim at; only ever on this order),
// fit a piece: 31 Blade, 32 Laser, 33 Flamer, 35 Siphon, 34 Bare (paid once from your resources, then swapped freely).
// Siphon (energy leech): contact only. Tail shot while the kitten climbs / rides a hostile plugs its tail in and drains
// shields (other mods' shield values) and machine power (EMP) into the kitten; its claws are charged meanwhile.
// 36 Supercharge (release / hold back the stored charge), 37 Hold power (toggle: store every drained point).
// 38 Check the noise (STEALTH): scouts the place where it last heard a hostile it has not seen.
"use strict";

const TREE = [
  { label: "MOVE", sub: "position", items: [
    { label: "Follow", code: 0 }, { label: "Hold here", code: 1 }, { label: "Come back", code: 4 } ] },
  { label: "ENGAGE", sub: "fight", items: [
    { label: "Attack target", code: 2 }, { label: "Distract target", code: 3 }, { label: "Free to engage", code: 7 } ] },
  { label: "STEALTH", sub: "unseen", items: [
    { label: "Stay hidden", code: 8 }, { label: "Scout ahead", code: 9 }, { label: "Check the noise", code: 38 }, { label: "Snatch item", code: 10 },
    { label: "Silent hunt", code: 11 }, { label: "Mission log", code: 12 }, { label: "Ride shoulder", code: 15 },
    { label: "Ride that creature", code: 29 } ] },
  { label: "TAIL", sub: "weapon", items: [
    { label: "Tail shot", code: 30 }, { label: "Fit blade tail", code: 31 }, { label: "Fit laser tail", code: 32 },
    { label: "Fit flamer tail", code: 33 }, { label: "Fit siphon tail", code: 35 }, { label: "Bare tail", code: 34 },
    { label: "Supercharge", code: 36 }, { label: "Hold power", code: 37 } ] },
  { label: "GADGETS", sub: "tricks", items: [
    { label: "Disarm", code: 13 }, { label: "Pounce", code: 14 }, { label: "Spell relay", code: 16 } ] },
  { label: "CARE", sub: "home", items: [
    { label: "Pet", code: 19 }, { label: "Status", code: 20 }, { label: "Rename", code: -1, input: true },
    { label: "Silent mode", code: 17 }, { label: "Send to dock", code: 18 },
    { label: "Dock panel", code: -2, action: "dockPanel" },
    { label: "Use a spot", code: 27 }, { label: "Free spots", code: 28 },
    { label: "Compartment", code: 21 }, { label: "Journal", code: 22 } ] },
  { label: "TRICKS", sub: "play", items: [
    { label: "Chase tail", code: 23 }, { label: "Sit and stare", code: 24 }, { label: "Bat a toy", code: 25 },
    { label: "Hop up", code: 26 } ] },
];

const svg = document.getElementById("wheel");
const hint = document.getElementById("hint");
const NS = "http://www.w3.org/2000/svg";
let branch = null;   // null = top ring, else index into TREE
let focus = 0;

function arc(r0, r1, a0, a1) {
  const p = (r, a) => [r * Math.cos(a), r * Math.sin(a)];
  const [x0, y0] = p(r1, a0), [x1, y1] = p(r1, a1), [x2, y2] = p(r0, a1), [x3, y3] = p(r0, a0);
  const big = a1 - a0 > Math.PI ? 1 : 0;
  return `M${x0},${y0} A${r1},${r1} 0 ${big} 1 ${x1},${y1} L${x2},${y2} A${r0},${r0} 0 ${big} 0 ${x3},${y3} Z`;
}

function entries() { return branch === null ? TREE : TREE[branch].items; }

function render() {
  svg.textContent = "";
  const list = entries();
  const n = list.length, gap = 0.04;
  list.forEach((e, i) => {
    const a0 = -Math.PI / 2 - Math.PI / n + (i * 2 * Math.PI) / n + gap;
    const a1 = a0 + (2 * Math.PI) / n - 2 * gap;
    const g = document.createElementNS(NS, "g");
    const off = branch !== null && e.code === null;
    g.setAttribute("class", "seg" + (i === focus ? " focus" : "") + (off ? " off" : ""));
    const path = document.createElementNS(NS, "path");
    path.setAttribute("d", arc(95, 270, a0, a1));
    g.appendChild(path);
    const mid = (a0 + a1) / 2, r = 185;
    const t = document.createElementNS(NS, "text");
    t.setAttribute("x", r * Math.cos(mid)); t.setAttribute("y", r * Math.sin(mid) - (branch === null ? 9 : 0));
    t.textContent = e.label;
    g.appendChild(t);
    const subText = branch === null ? e.sub : off ? "soon" : "";
    if (subText) {
      const s = document.createElementNS(NS, "text");
      s.setAttribute("class", "sub");
      s.setAttribute("x", r * Math.cos(mid)); s.setAttribute("y", r * Math.sin(mid) + (branch === null ? 14 : 20));
      s.textContent = subText;
      g.appendChild(s);
    }
    g.addEventListener("mouseenter", () => { focus = i; mark(); });
    g.addEventListener("click", () => { focus = i; choose(); });
    svg.appendChild(g);
  });
  const core = document.createElementNS(NS, "g");
  core.setAttribute("id", "core");
  const c = document.createElementNS(NS, "circle");
  c.setAttribute("r", 82);
  core.appendChild(c);
  const t = document.createElementNS(NS, "text");
  t.setAttribute("y", branch === null ? 0 : -10);
  t.textContent = "KITTEN";
  core.appendChild(t);
  if (branch !== null) {
    const b = document.createElementNS(NS, "text");
    b.setAttribute("class", "crumb"); b.setAttribute("y", 16);
    b.textContent = TREE[branch].label;
    core.appendChild(b);
  }
  core.addEventListener("click", back);
  svg.appendChild(core);
  hint.textContent = branch === null
    ? "Pick a branch \u2022 arrows / stick to move \u2022 Enter to open \u2022 Esc to close"
    : "Pick an order \u2022 Enter to send silently \u2022 Esc / centre to go back";
}

function mark() {
  [...svg.querySelectorAll(".seg")].forEach((g, i) => g.classList.toggle("focus", i === focus));
}

function close() {
  if (window.osfui && osfui.action) osfui.action("close");
}

function back() {
  if (branch === null) { close(); return; }
  focus = branch; branch = null; render();
}

function choose() {
  const list = entries();
  const e = list[focus];
  if (!e) return;
  if (branch === null) { branch = focus; focus = 0; render(); return; }
  if (e.code === null) return;            // not built yet
  if (e.input) { askName(); return; }
  if (e.action) { if (window.osfui && osfui.action) osfui.action(e.action); return; }
  if (window.osfui && osfui.action) osfui.action("command", String(e.code));
}

// Rename: a text box over the wheel; Enter sends it, Esc goes back to the wheel.
let naming = null;
function askName() {
  naming = document.createElement("input");
  naming.type = "text"; naming.maxLength = 24; naming.placeholder = "Kitten's name";
  naming.style.cssText = "position:absolute;left:50%;top:50%;transform:translate(-50%,-50%);font-size:26px;padding:8px 14px;" +
    "width:320px;background:#111;color:#fff;border:2px solid #c22;border-radius:6px;text-align:center;z-index:10";
  document.body.appendChild(naming);
  hint.textContent = "Type a name • Enter to rename • Esc to cancel";
  naming.addEventListener("keydown", (ev) => {
    ev.stopPropagation();
    if (ev.key === "Enter") {
      const name = naming.value.trim();
      endName();
      if (name && window.osfui && osfui.action) osfui.action("rename", name);
    } else if (ev.key === "Escape") { endName(); render(); }
  });
  naming.focus();
}
function endName() { if (naming) { naming.remove(); naming = null; } }

document.addEventListener("keydown", (ev) => {
  if (naming) return;
  const n = entries().length;
  if (ev.key === "ArrowRight" || ev.key === "ArrowDown") { focus = (focus + 1) % n; mark(); ev.preventDefault(); }
  else if (ev.key === "ArrowLeft" || ev.key === "ArrowUp") { focus = (focus + n - 1) % n; mark(); ev.preventDefault(); }
  else if (ev.key === "Enter" || ev.key === " ") { choose(); ev.preventDefault(); }
  else if (ev.key === "Escape" || ev.key === "Backspace") { back(); ev.preventDefault(); }
});

function open() { branch = null; focus = 0; render(); }
if (window.osfui && osfui.ready) {
  osfui.ready.then(() => { open(); if (osfui.viewReady) osfui.viewReady(); });
} else {
  open();
}
