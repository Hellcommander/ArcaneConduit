"use strict";

const SIZE = 5;
const CX = 2;
const CY = 2;
const ROOT = { x: 1, y: 0 };
const SCALE = 52;
const NS = "http://www.w3.org/2000/svg";
const TYPES = { empty: 0, form: 1, element: 2, modifier: 3, trigger: 4, seal: 5 };
const TABS = [
  { id: "form", label: "Craft", type: TYPES.form },
  { id: "modifier", label: "Mod", type: TYPES.modifier },
  { id: "trigger", label: "Trigger", type: TYPES.trigger },
  { id: "element", label: "Element", type: TYPES.element },
];
// Echoes' opening silhouette: down the center, then a right branch.
const STARTER = [
  [1, 1],
  [2, 2],
  [2, 1],
  [3, 2],
];

let hydrating = false;
let catalog = { form: [], modifier: [], trigger: [], element: [] };
let tab = "form";
let pick = { type: TYPES.form, index: 0 };
let cells = Array.from({ length: SIZE * SIZE }, () => ({ type: 0, index: -1 }));
// Relay nodes on the links between sockets, keyed by relayKey. Published by
// arc_conduitcontroller as "gridRelays" ("x1,y1,x2,y2,type,index;...").
// A seal cuts its link; an element/modifier on a relay joins the branch that
// reaches it (even toward an empty socket); a trigger on a relay makes the
// far side a sub-spell without spending a socket on the trigger.
let relays = new Map();
// Spell indices the player hid from the spell list. Saved by
// arc_conduitcontroller ("hiddenSpells", ",3,17,"); indices, not names, since
// some spells share a display name. The spell in use is always listed.
let hidden = new Set();
let showHidden = false;

function hydrateHidden(value) {
  hidden = new Set(String(value || "").split(",").filter((v) => v !== "").map(Number).filter(Number.isFinite));
  if (picker) renderPicker(false);
  render();
}

function toggleHidden(i) {
  if (hidden.has(i)) hidden.delete(i);
  else hidden.add(i);
  if (!hidden.size) showHidden = false;
  if (osfui.available()) osfui.action("setHidden", hidden.size ? `,${[...hidden].sort((a, b) => a - b).join(",")},` : "");
}

function spellListed(i) {
  if (!hidden.has(i) || showHidden) return true;
  const root = cells[idx(ROOT.x, ROOT.y)];
  return root.type === TYPES.form && root.index === i;
}

function relayKey(x1, y1, x2, y2) {
  const a = idx(x1, y1);
  const b = idx(x2, y2);
  return a < b ? `${a}-${b}` : `${b}-${a}`;
}

function relayGet(x1, y1, x2, y2) {
  return relays.get(relayKey(x1, y1, x2, y2)) || { type: 0, index: -1 };
}

function setRelay(r, type, index) {
  const key = relayKey(r.x1, r.y1, r.x2, r.y2);
  if (type === TYPES.empty) relays.delete(key);
  else relays.set(key, { type, index });
  if (!hydrating) osfui.action("setRelay", r.x1, r.y1, r.x2, r.y2, type, index);
}

function hydrateRelays(value) {
  relays = new Map();
  for (const row of String(value || "").split(";")) {
    const n = row.split(",").map(Number);
    if (n.length < 6 || n.some((v) => !Number.isFinite(v))) continue;
    if (!n[4]) continue;
    relays.set(relayKey(n[0], n[1], n[2], n[3]), { type: n[4], index: n[5] });
  }
  render();
}

// Every link of the board once: [x1, y1, x2, y2].
function links() {
  const out = [];
  for (let y = 0; y < SIZE; y++) {
    for (let x = 0; x < SIZE; x++) {
      if (!onBoard(x, y)) continue;
      for (const [nx, ny] of neighbors(x, y)) {
        if (onBoard(nx, ny) && idx(nx, ny) > idx(x, y)) out.push([x, y, nx, ny]);
      }
    }
  }
  return out;
}
// The two combat grids, published by arc_conduitcontroller (PublishBanks):
// the live one is what the Conduit casts, the stored one is the second grid.
let activeBank = 0;
let storedBank = -1;
let banks = [];
// Which grid the board shows. null = the live one. Swap flips this; it never
// changes which grid the Conduit casts (SetActiveLoadout(100 + grid) only
// tells the plugin which grid this screen reads and edits).
let shownBank = null;
const SHOW = 100;

function idx(x, y) { return y * SIZE + x; }

function cube(col, row) {
  const q = col - (row - (row & 1)) / 2;
  const r = row;
  return { q, r, s: -q - r };
}

function cubeDist(a, b) {
  return (Math.abs(a.q - b.q) + Math.abs(a.r - b.r) + Math.abs(a.s - b.s)) / 2;
}

function onBoard(x, y) {
  return x >= 0 && y >= 0 && x < SIZE && y < SIZE &&
    cubeDist(cube(x, y), cube(CX, CY)) <= 2;
}

function isRoot(x, y) { return x === ROOT.x && y === ROOT.y; }

function pixel(x, y) {
  const c = cube(x, y);
  const o = cube(CX, CY);
  const q = c.q - o.q;
  const r = c.r - o.r;
  return {
    x: SCALE * (1.5 * q),
    y: SCALE * (Math.sqrt(3) * (q / 2 + r)),
  };
}

function neighbors(x, y) {
  return (y & 1) === 0
    ? [[x + 1, y], [x, y - 1], [x - 1, y - 1], [x - 1, y], [x - 1, y + 1], [x, y + 1]]
    : [[x + 1, y], [x + 1, y - 1], [x, y - 1], [x - 1, y], [x, y + 1], [x + 1, y + 1]];
}

function vertices() {
  const out = [];
  for (let y = 0; y < SIZE; y++) {
    for (let x = 0; x < SIZE; x++) {
      if (onBoard(x, y)) out.push([x, y]);
    }
  }
  return out;
}

function triangles() {
  const faces = [];
  for (const [x, y] of vertices()) {
    const e = [x + 1, y];
    const se = (y & 1) === 0 ? [x, y + 1] : [x + 1, y + 1];
    const ne = (y & 1) === 0 ? [x, y - 1] : [x + 1, y - 1];
    if (onBoard(e[0], e[1]) && onBoard(se[0], se[1])) faces.push([[x, y], e, se]);
    if (onBoard(e[0], e[1]) && onBoard(ne[0], ne[1])) faces.push([[x, y], e, ne]);
  }
  return faces;
}

function layout() {
  const pts = vertices().map(([x, y]) => pixel(x, y));
  let minX = Infinity;
  let minY = Infinity;
  let maxX = -Infinity;
  let maxY = -Infinity;
  for (const p of pts) {
    if (p.x < minX) minX = p.x;
    if (p.y < minY) minY = p.y;
    if (p.x > maxX) maxX = p.x;
    if (p.y > maxY) maxY = p.y;
  }
  const padX = 90;
  const padY = 110;
  return {
    minX, minY, maxX, maxY,
    ox: padX - minX,
    oy: padY - minY,
    w: maxX - minX + padX * 2,
    h: maxY - minY + padY + 70,
  };
}

function svg(name, attrs) {
  const el = document.createElementNS(NS, name);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v !== undefined && v !== null) el.setAttribute(k, String(v));
  }
  return el;
}

function nameOf(type, index) {
  const key = Object.keys(TYPES).find((k) => TYPES[k] === type);
  const list = catalog[key] || [];
  return list[index] || "";
}

function connected() {
  const live = new Set();
  const parent = new Map();
  const rootI = idx(ROOT.x, ROOT.y);
  if (cells[rootI].type !== TYPES.form) return { live, parent };
  const q = [[ROOT.x, ROOT.y]];
  live.add(rootI);
  while (q.length) {
    const [x, y] = q.shift();
    const at = idx(x, y);
    if (cells[at].type === TYPES.trigger && at !== rootI) continue;
    for (const [nx, ny] of neighbors(x, y)) {
      if (!onBoard(nx, ny)) continue;
      const ni = idx(nx, ny);
      if (live.has(ni) || cells[ni].type === TYPES.empty) continue;
      if (relayGet(x, y, nx, ny).type === TYPES.seal) continue;
      live.add(ni);
      parent.set(ni, at);
      if (cells[ni].type !== TYPES.trigger) q.push([nx, ny]);
    }
  }
  return { live, parent };
}

function socketCount(live) {
  let n = 0;
  for (const i of live) {
    const x = i % SIZE;
    const y = (i / SIZE) | 0;
    if (isRoot(x, y)) continue;
    n += 1;
  }
  // Relay runes take a node like sockets do; seals are free.
  for (const r of relays.values()) {
    if (r.type && r.type !== TYPES.seal) n += 1;
  }
  return n;
}

function setCell(x, y, type, index) {
  cells[idx(x, y)] = { type, index };
  if (!hydrating) osfui.action("setCell", x, y, type, index);
}

// Click-to-pick: a click on a socket (or the north hex) opens a small menu
// beside it listing what can go there. One click on an entry places it, so
// nothing has to be selected first and carried over to the board.
const SOCKET_TABS = TABS.filter((t) => t.id !== "form");
let picker = null; // { x, y, tab, filter }

function openPicker(x, y) {
  if (isRoot(x, y) && designer.ready()) {
    tab = "form";
    closePicker();
    render();
    document.getElementById("presetQuery").focus();
    return;
  }
  const cell = cells[idx(x, y)];
  let pickTab = "form";
  if (!isRoot(x, y)) {
    const byCell = SOCKET_TABS.find((t) => t.type === cell.type);
    const byPick = SOCKET_TABS.find((t) => t.type === pick.type);
    pickTab = (byCell || byPick || SOCKET_TABS[0]).id;
  }
  picker = { x, y, tab: pickTab, filter: "" };
  renderPicker(true);
}

function openRelayPicker(x1, y1, x2, y2) {
  const cur = relayGet(x1, y1, x2, y2);
  const byCell = SOCKET_TABS.find((t) => t.type === cur.type);
  const byPick = SOCKET_TABS.find((t) => t.type === pick.type);
  picker = {
    x: x1, y: y1,
    relay: { x1, y1, x2, y2 },
    tab: (byCell || byPick || SOCKET_TABS[0]).id,
    filter: "",
  };
  renderPicker(true);
}

function picked() {
  if (!picker) return { type: 0, index: -1 };
  if (picker.relay) {
    const r = picker.relay;
    return relayGet(r.x1, r.y1, r.x2, r.y2);
  }
  return cells[idx(picker.x, picker.y)];
}

function closePicker() {
  if (!picker) return;
  picker = null;
  renderPicker(false);
}

function choose(type, index) {
  if (!picker) return;
  const { x, y } = picker;
  if (type === TYPES.form) designer.clearCurrent();
  if (picker.relay) setRelay(picker.relay, type, index);
  else setCell(x, y, type, index);
  pick = { type, index };
  tab = TABS.find((t) => t.type === type).id;
  closePicker();
  render();
}

function renderPickerList() {
  const list = document.getElementById("picker-list");
  if (!list || !picker) return;
  list.textContent = "";
  const t = TABS.find((x) => x.id === picker.tab);
  const cur = picked();
  const needle = picker.filter.trim().toLowerCase();
  let shown = 0;
  (catalog[picker.tab] || []).forEach((label, i) => {
    if (needle && !String(label).toLowerCase().includes(needle)) return;
    const spells = t.type === TYPES.form;
    if (spells && !spellListed(i)) return;
    const b = document.createElement("button");
    b.type = "button";
    b.textContent = label;
    if (cur.type === t.type && cur.index === i) b.classList.add("is-on");
    b.addEventListener("click", (ev) => { ev.stopPropagation(); choose(t.type, i); });
    if (spells) {
      const row = document.createElement("div");
      row.className = "picker-row" + (hidden.has(i) ? " is-hidden" : "");
      const h = document.createElement("button");
      h.type = "button";
      h.className = "picker-hide";
      h.textContent = hidden.has(i) ? "Unhide" : "Hide";
      h.title = hidden.has(i) ? "Show this spell in the list again" : "Hide this spell from the list";
      h.addEventListener("click", (ev) => {
        ev.stopPropagation();
        toggleHidden(i);
        renderPicker(false);
        render();
      });
      row.append(b, h);
      list.appendChild(row);
    } else {
      list.appendChild(b);
    }
    shown += 1;
  });
  if (!shown) {
    const none = document.createElement("div");
    none.className = "picker-empty";
    none.textContent = needle ? "Nothing matches." : "Nothing to place here yet.";
    list.appendChild(none);
  }
}

function placePicker() {
  const host = document.getElementById("picker");
  if (!host || !picker) return;
  const L = layout();
  let p = pixel(picker.x, picker.y);
  if (picker.relay) {
    const a = pixel(picker.relay.x1, picker.relay.y1);
    const b = pixel(picker.relay.x2, picker.relay.y2);
    p = { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
  }
  const left = ((p.x + L.ox) / L.w) * 100;
  const top = ((p.y + L.oy) / L.h) * 100;
  host.style.left = `${left}%`;
  host.style.top = `${Math.min(80, Math.max(20, top))}%`;
  host.classList.toggle("flip", left > 55);
}

function renderPicker(focus) {
  const host = document.getElementById("picker");
  if (!host) return;
  host.textContent = "";
  if (!picker) {
    host.hidden = true;
    return;
  }
  host.hidden = false;
  const relay = !!picker.relay;
  const root = !relay && isRoot(picker.x, picker.y);
  const cur = picked();

  const head = document.createElement("div");
  head.className = "picker-head";
  const title = document.createElement("div");
  title.className = "picker-title";
  if (relay) {
    title.textContent = cur.type === TYPES.seal
      ? "Relay: sealed link"
      : (cur.type ? `Relay: ${nameOf(cur.type, cur.index)}` : "Empty relay");
  } else {
    title.textContent = root ? "Spell" : (cur.type ? `Socket: ${nameOf(cur.type, cur.index)}` : "Empty socket");
  }
  const close = document.createElement("button");
  close.type = "button";
  close.className = "picker-close";
  close.textContent = "×";
  close.title = "Close (Esc)";
  close.addEventListener("click", (ev) => { ev.stopPropagation(); closePicker(); });
  head.append(title, close);
  host.appendChild(head);

  if (!root) {
    const tabs = document.createElement("div");
    tabs.className = "picker-tabs";
    for (const t of SOCKET_TABS) {
      const b = document.createElement("button");
      b.type = "button";
      b.textContent = t.label;
      if (picker.tab === t.id) b.classList.add("is-on");
      b.addEventListener("click", (ev) => {
        ev.stopPropagation();
        picker.tab = t.id;
        renderPicker(true);
      });
      tabs.appendChild(b);
    }
    host.appendChild(tabs);
  }

  if (relay && cur.type !== TYPES.seal) {
    const seal = document.createElement("button");
    seal.type = "button";
    seal.className = "picker-remove";
    seal.textContent = "Seal this link";
    seal.title = "Cut the flow between these two sockets. Free.";
    seal.addEventListener("click", (ev) => {
      ev.stopPropagation();
      setRelay(picker.relay, TYPES.seal, -1);
      closePicker();
      render();
    });
    host.appendChild(seal);
  }

  const search = document.createElement("input");
  search.type = "search";
  search.className = "picker-search";
  search.placeholder = root ? "Search spells" : `Search ${TABS.find((t) => t.id === picker.tab).label.toLowerCase()}s`;
  search.value = picker.filter;
  search.addEventListener("input", () => { picker.filter = search.value; renderPickerList(); });
  host.appendChild(search);

  const list = document.createElement("div");
  list.className = "picker-list";
  list.id = "picker-list";
  host.appendChild(list);
  renderPickerList();

  if (root && hidden.size) {
    const sh = document.createElement("button");
    sh.type = "button";
    sh.className = "picker-remove";
    sh.textContent = showHidden ? "Leave hidden spells out" : `Show hidden spells (${hidden.size})`;
    sh.addEventListener("click", (ev) => {
      ev.stopPropagation();
      showHidden = !showHidden;
      renderPicker(false);
    });
    host.appendChild(sh);
  }

  if (!root && cur.type) {
    const rm = document.createElement("button");
    rm.type = "button";
    rm.className = "picker-remove";
    rm.textContent = cur.type === TYPES.seal ? "Unseal" : `Remove ${nameOf(cur.type, cur.index)}`;
    rm.addEventListener("click", (ev) => {
      ev.stopPropagation();
      if (picker.relay) setRelay(picker.relay, 0, -1);
      else setCell(picker.x, picker.y, 0, -1);
      closePicker();
      render();
    });
    host.appendChild(rm);
  }

  placePicker();
  if (focus) search.focus();
}

function place(x, y) {
  openPicker(x, y);
}

function shown() { return shownBank === null ? activeBank : shownBank; }

function otherGrid() {
  if (storedBank < 0 || storedBank === activeBank) return -1;
  return shown() === activeBank ? storedBank : activeBank;
}

// The spell of a grid, from the plugin's own one-line description of it.
function bankLabel(bank) {
  const row = String(banks[bank] || "");
  if (!row || /place a form rune/i.test(row)) return "Empty grid";
  return row.replace(/^\s*\d+\s*[:.)-]\s*/, "").replace(/\s*\(.*$/, "").split(/\s*(?:->|\+)\s*/)[0] || "Second grid";
}

function gridNote() {
  const el = document.getElementById("hint");
  if (!el) return;
  el.textContent = shown() === activeBank
    ? "Showing the grid the Conduit casts. E shows your second grid."
    : "Showing your second grid. The Conduit still casts the first. E goes back.";
}

// Swap: flip the board to the other grid. (It used to step to the next spell
// of the catalog list, which read as a random spell.)
function showOtherGrid() {
  const other = otherGrid();
  if (other < 0) {
    document.getElementById("hint").textContent = "There is no second grid yet. Set one in Templates (End).";
    return;
  }
  closePicker();
  shownBank = other === activeBank ? null : other;
  if (osfui.available()) {
    osfui.action("setBank", SHOW + other);
    osfui.action("refresh");
  }
  gridNote();
  render();
}

function summary(live) {
  const root = cells[idx(ROOT.x, ROOT.y)];
  if (root.type !== TYPES.form) return "Dock a spell on the north edge.";
  const parts = [designer.equipped() || nameOf(TYPES.form, root.index) || "Spell"];
  for (const i of live) {
    const x = i % SIZE;
    const y = (i / SIZE) | 0;
    if (isRoot(x, y)) continue;
    const n = nameOf(cells[i].type, cells[i].index);
    if (n) parts.push(n);
  }
  for (const [x1, y1, x2, y2] of links()) {
    const r = relayGet(x1, y1, x2, y2);
    if (!r.type || r.type === TYPES.seal) continue;
    if (!live.has(idx(x1, y1)) && !live.has(idx(x2, y2))) continue;
    const n = nameOf(r.type, r.index);
    if (n) parts.push(`${n} (relay)`);
  }
  return parts.join(" + ");
}

function renderTabs() {
  const tabs = document.getElementById("tabs");
  tabs.textContent = "";
  for (const t of TABS) {
    const b = document.createElement("button");
    b.type = "button";
    b.className = "osf-segment" + (tab === t.id ? " is-on" : "");
    b.textContent = t.label;
    b.addEventListener("click", () => {
      tab = t.id;
      pick = { type: t.type, index: 0 };
      render();
    });
    tabs.appendChild(b);
  }
}

function renderPalette() {
  const designing = tab === "form" && designer.ready();
  document.getElementById("designer").hidden = !designing;
  document.getElementById("palette").hidden = designing;
  document.getElementById("hint").hidden = designing;
  if (designing) return;
  const box = document.getElementById("palette");
  box.textContent = "";
  const list = catalog[tab] || [];
  list.forEach((label, i) => {
    if (tab === "form" && !spellListed(i)) return;
    const b = document.createElement("button");
    b.type = "button";
    b.textContent = label;
    if (pick.type === TABS.find((t) => t.id === tab).type && pick.index === i) b.classList.add("is-on");
    b.addEventListener("click", () => {
      pick = { type: TABS.find((t) => t.id === tab).type, index: i };
      if (tab === "form") {
        designer.clearCurrent();
        setCell(ROOT.x, ROOT.y, TYPES.form, i);
      }
      render();
    });
    box.appendChild(b);
  });
}

function defs() {
  const d = svg("defs");
  // User-space region: with the default bounding-box units a perfectly
  // vertical (or horizontal) line has a zero-size box, so the filter drew
  // nothing and those flow lines vanished.
  const glow = svg("filter", {
    id: "glow",
    filterUnits: "userSpaceOnUse",
    x: "-2000", y: "-2000", width: "4000", height: "4000",
  });
  glow.appendChild(svg("feGaussianBlur", { stdDeviation: "3.5", result: "b" }));
  const merge = svg("feMerge");
  merge.appendChild(svg("feMergeNode", { in: "b" }));
  merge.appendChild(svg("feMergeNode", { in: "SourceGraphic" }));
  glow.appendChild(merge);
  d.appendChild(glow);

  const pat = svg("pattern", {
    id: "topo",
    width: "48",
    height: "48",
    patternUnits: "userSpaceOnUse",
  });
  pat.appendChild(svg("rect", { width: "48", height: "48", fill: "#120c1c" }));
  for (const r of [8, 14, 20, 28]) {
    pat.appendChild(svg("circle", {
      cx: "24",
      cy: "24",
      r: String(r),
      fill: "none",
      stroke: "rgba(168, 130, 220, 0.11)",
      "stroke-width": "1",
    }));
  }
  d.appendChild(pat);
  return d;
}

function chevron(x1, y1, x2, y2) {
  const mx = (x1 + x2) / 2;
  const my = (y1 + y2) / 2;
  const dx = x2 - x1;
  const dy = y2 - y1;
  const len = Math.hypot(dx, dy) || 1;
  const ux = dx / len;
  const uy = dy / len;
  const px = -uy;
  const py = ux;
  const s = 7;
  const g = svg("polygon", {
    points: [
      mx + ux * s, my + uy * s,
      mx - ux * s + px * s, my - uy * s + py * s,
      mx - ux * s - px * s, my - uy * s - py * s,
    ].join(" "),
    fill: "#ff8a30",
    filter: "url(#glow)",
  });
  return g;
}

function renderBoard() {
  const mesh = document.getElementById("mesh");
  const docks = document.getElementById("docks");
  mesh.textContent = "";
  docks.textContent = "";
  const L = layout();
  mesh.setAttribute("viewBox", `0 0 ${L.w} ${L.h}`);
  mesh.appendChild(defs());

  const world = svg("g", { transform: `translate(${L.ox} ${L.oy})` });
  const { live, parent } = connected();

  for (const face of triangles()) {
    const pts = face.map(([x, y]) => {
      const p = pixel(x, y);
      return `${p.x},${p.y}`;
    }).join(" ");
    world.appendChild(svg("polygon", {
      points: pts,
      fill: "url(#topo)",
      stroke: "rgba(90, 70, 120, 0.45)",
      "stroke-width": "1",
    }));
  }

  const rim = vertices().map(([x, y]) => ({ ...pixel(x, y), x, y }));
  const hull = convexHull(rim);
  if (hull.length) {
    world.appendChild(svg("polygon", {
      points: hull.map((p) => `${p.x},${p.y}`).join(" "),
      fill: "none",
      stroke: "rgba(70, 52, 96, 0.9)",
      "stroke-width": "3",
    }));
  }

  const ghostEdges = [
    [[ROOT.x, ROOT.y], [1, 1]],
    [[1, 1], [2, 2]],
    [[1, 1], [2, 1]],
    [[2, 1], [3, 2]],
  ];
  for (const [fromCell, toCell] of ghostEdges) {
    const destFilled = cells[idx(toCell[0], toCell[1])].type !== TYPES.empty;
    const srcFilled = isRoot(fromCell[0], fromCell[1]) ||
      cells[idx(fromCell[0], fromCell[1])].type !== TYPES.empty;
    if (destFilled && srcFilled) continue;
    const a = pixel(fromCell[0], fromCell[1]);
    const b = pixel(toCell[0], toCell[1]);
    world.appendChild(svg("line", {
      x1: a.x,
      y1: a.y,
      x2: b.x,
      y2: b.y,
      stroke: "rgba(255, 138, 48, 0.28)",
      "stroke-width": "3",
      "stroke-linecap": "round",
    }));
  }

  for (const [child, par] of parent) {
    const c = pixelFromIdx(child);
    const p = pixelFromIdx(par);
    // Through a trigger relay the far side is a sub-spell: dashed.
    const viaTrigger = relayGet(par % SIZE, (par / SIZE) | 0, child % SIZE, (child / SIZE) | 0).type === TYPES.trigger;
    world.appendChild(svg("line", {
      x1: p.x,
      y1: p.y,
      x2: c.x,
      y2: c.y,
      stroke: "#ff8a30",
      "stroke-width": "4",
      "stroke-linecap": "round",
      "stroke-dasharray": viaTrigger ? "2 9" : undefined,
      filter: "url(#glow)",
    }));
    world.appendChild(chevron(p.x, p.y, c.x, c.y));
  }

  for (const [x1, y1, x2, y2] of links()) {
    const a = pixel(x1, y1);
    const b = pixel(x2, y2);
    const mx = (a.x + b.x) / 2;
    const my = (a.y + b.y) / 2;
    const r = relayGet(x1, y1, x2, y2);
    const lit = live.has(idx(x1, y1)) || live.has(idx(x2, y2));

    const hit = svg("circle", { class: "node-hit", cx: mx, cy: my, r: "9", fill: "transparent" });
    hit.addEventListener("click", (ev) => { ev.stopPropagation(); openRelayPicker(x1, y1, x2, y2); });
    world.appendChild(hit);

    if (r.type === TYPES.seal) {
      // A bar across the link.
      const dx = b.x - a.x;
      const dy = b.y - a.y;
      const len = Math.hypot(dx, dy) || 1;
      const px = (-dy / len) * 9;
      const py = (dx / len) * 9;
      world.appendChild(svg("line", {
        x1: mx - px, y1: my - py, x2: mx + px, y2: my + py,
        stroke: "#8a3b4c", "stroke-width": "4", "stroke-linecap": "round",
        "pointer-events": "none",
      }));
      continue;
    }

    const s = r.type ? 7 : 3;
    let fill = "rgba(120, 100, 140, 0.25)";
    let stroke = "rgba(150, 125, 175, 0.35)";
    if (r.type === TYPES.modifier) { fill = "#dfa63d"; stroke = "#ffd27a"; }
    if (r.type === TYPES.trigger) { fill = "#cf5b3f"; stroke = "#ffb08a"; }
    if (r.type === TYPES.element) { fill = "#7aa0b8"; stroke = "#c9e4f2"; }
    if (r.type && !lit) { fill = "#4a4054"; stroke = "#2a2430"; }
    const diamond = svg("polygon", {
      points: `${mx},${my - s} ${mx + s},${my} ${mx},${my + s} ${mx - s},${my}`,
      fill,
      stroke,
      "stroke-width": r.type ? "2" : "1",
      "pointer-events": "none",
    });
    if (r.type && lit) diamond.setAttribute("filter", "url(#glow)");
    if (r.type) {
      const tip = svg("title", {});
      tip.textContent = nameOf(r.type, r.index);
      diamond.appendChild(tip);
    }
    world.appendChild(diamond);
  }

  for (const [x, y] of vertices()) {
    if (isRoot(x, y)) continue;
    const p = pixel(x, y);
    const cell = cells[idx(x, y)];
    const i = idx(x, y);
    const suggested = STARTER.some(([sx, sy]) => sx === x && sy === y);
    const isLive = live.has(i);
    const r = cell.type ? 11 : (suggested ? 8 : 4.5);
    const node = svg("circle", {
      class: "node-hit",
      cx: p.x,
      cy: p.y,
      r: String(r + 10),
      fill: "transparent",
    });
    node.addEventListener("click", (ev) => { ev.stopPropagation(); place(x, y); });
    world.appendChild(node);

    let fill = "rgba(80, 70, 96, 0.35)";
    let stroke = "rgba(120, 100, 140, 0.35)";
    if (suggested && !cell.type) {
      fill = "#1a1010";
      stroke = "rgba(255, 138, 48, 0.55)";
    }
    if (cell.type === TYPES.modifier) { fill = "#dfa63d"; stroke = "#ffd27a"; }
    if (cell.type === TYPES.trigger) { fill = "#cf5b3f"; stroke = "#ffb08a"; }
    if (cell.type === TYPES.element) { fill = "#7aa0b8"; stroke = "#c9e4f2"; }
    if (cell.type && isLive) {
      fill = "#ff8a30";
      stroke = "#ffd2a0";
    } else if (cell.type && !isLive) {
      fill = "#4a4054";
      stroke = "#2a2430";
    }

    const dot = svg("circle", {
      cx: p.x,
      cy: p.y,
      r: String(r),
      fill,
      stroke,
      "stroke-width": cell.type || suggested ? "2.5" : "1",
      "pointer-events": "none",
    });
    if (isLive && cell.type) dot.setAttribute("filter", "url(#glow)");
    world.appendChild(dot);

    if (cell.type) {
      const label = svg("text", {
        x: p.x,
        y: p.y + r + 12,
        fill: isLive ? "#f2efe9" : "#828a93",
        "font-size": "9",
        "font-family": "Bahnschrift, Segoe UI, sans-serif",
        "text-anchor": "middle",
        "pointer-events": "none",
      });
      label.textContent = nameOf(cell.type, cell.index);
      world.appendChild(label);
    }
  }

  mesh.appendChild(world);

  const forms = catalog.form || [];
  const rootCell = cells[idx(ROOT.x, ROOT.y)];
  const activeIndex = rootCell.type === TYPES.form ? rootCell.index : 0;
  const sockets = socketCount(live);
  const title = designer.equipped() || (rootCell.type === TYPES.form ? forms[activeIndex] : "") || "No spell";
  document.getElementById("equippedName").textContent = "Grid " + (shown() + 1) + "   /   " + title;
  const rootPx = pixel(ROOT.x, ROOT.y);
  paintDock(docks, L, rootPx.x, rootPx.y, title, true, sockets, (ev) => {
    ev.stopPropagation();
    openPicker(ROOT.x, ROOT.y);
  });
  if (otherGrid() >= 0) {
    paintDock(docks, L, rootPx.x + SCALE * 2.4, rootPx.y + SCALE * 0.35, bankLabel(otherGrid()), false, 0, showOtherGrid);
  }

  document.getElementById("summary").textContent = summary(live);
}

function pixelFromIdx(i) {
  return pixel(i % SIZE, (i / SIZE) | 0);
}

function convexHull(points) {
  const pts = points.slice().sort((a, b) => a.x === b.x ? a.y - b.y : a.x - b.x);
  if (pts.length < 3) return pts;
  const cross = (o, a, b) => (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
  const lower = [];
  for (const p of pts) {
    while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], p) <= 0) lower.pop();
    lower.push(p);
  }
  const upper = [];
  for (let i = pts.length - 1; i >= 0; i--) {
    const p = pts[i];
    while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], p) <= 0) upper.pop();
    upper.push(p);
  }
  lower.pop();
  upper.pop();
  return lower.concat(upper);
}

function paintDock(host, L, px, py, label, on, sockets, onClick) {
  const dock = document.createElement("button");
  dock.type = "button";
  dock.className = "dock" + (on ? " is-on" : "");
  dock.style.left = `${((px + L.ox) / L.w) * 100}%`;
  dock.style.top = `${((py + L.oy) / L.h) * 100}%`;
  if (on) {
    const prompt = document.createElement("div");
    prompt.className = "dock-prompt";
    const kbd = document.createElement("kbd");
    kbd.textContent = "E";
    const swap = document.createElement("span");
    swap.textContent = "Swap";
    prompt.append(kbd, swap);
    dock.appendChild(prompt);
  }
  const hex = document.createElement("div");
  hex.className = "dock-hex";
  hex.textContent = label || "";
  dock.appendChild(hex);
  const row = document.createElement("div");
  row.className = "dock-sockets";
  const n = on ? 4 : 5;
  for (let i = 0; i < n; i++) {
    const pip = document.createElement("span");
    if (on && i < Math.min(4, sockets)) pip.className = "is-lit";
    row.appendChild(pip);
  }
  dock.appendChild(row);
  dock.addEventListener("click", onClick);
  host.appendChild(dock);
}

function render() {
  renderTabs();
  renderPalette();
  renderBoard();
  placePicker();
}

document.getElementById("clear").addEventListener("click", () => {
  const keep = cells[idx(ROOT.x, ROOT.y)];
  relays.clear();
  for (let y = 0; y < SIZE; y++) {
    for (let x = 0; x < SIZE; x++) {
      if (isRoot(x, y)) continue;
      if (!onBoard(x, y)) continue;
      cells[idx(x,y)] = {type:0, index:-1};
    }
  }
  if (keep.type !== TYPES.form) setCell(ROOT.x, ROOT.y, TYPES.form, 0);
  osfui.action("clearRings");
  render();
});

// A click anywhere outside the open picker closes it.
document.addEventListener("click", (ev) => {
  const host = document.getElementById("picker");
  if (picker && host && !host.contains(ev.target)) closePicker();
});

document.addEventListener("keydown", (ev) => {
  if (document.getElementById("gridMode").hidden) return;
  if (ev.key === "Escape" && picker) {
    ev.preventDefault();
    closePicker();
    return;
  }
  const typing = ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA" || ev.target.tagName === "SELECT");
  if (!typing && (ev.key === "e" || ev.key === "E")) {
    ev.preventDefault();
    showOtherGrid();
  }
});

async function loadCatalog() {
  try {
    const res = await fetch("catalog.json");
    if (res.ok) catalog = await res.json();
  } catch (_) { /* preview without catalog still paints the board */ }
  if (!(catalog.form && catalog.form.length)) {
    catalog = {
      form: ["Gravlance", "Emberlance", "Rimeshard"],
      modifier: ["Amplify", "Orbiting", "Lossy"],
      trigger: ["OnImpact", "Echoing", "OnSpawn"],
      element: ["Fire", "Frost", "Shock"],
    };
  }
}

osfui.applyAccent(document.documentElement, "#7B5CFF");

function hydrateCells(values) {
  if (!Array.isArray(values) || values.length < SIZE * SIZE) return;
  hydrating = true;
  for (let i = 0; i < SIZE * SIZE; i++) {
    const parts = String(values[i] || "0,-1").split(",");
    const type = Number(parts[0]) || 0;
    const index = parts.length > 1 ? Number(parts[1]) : -1;
    cells[i] = { type, index: Number.isFinite(index) ? index : -1 };
  }
  const root = cells[idx(ROOT.x, ROOT.y)];
  if (tab === "form" && root.type === TYPES.form && root.index >= 0) {
    pick = { type: TYPES.form, index: root.index };
  }
  hydrating = false;
  render();
}

// The form editor works in stable SpellDB rune ids. Only the DLL owns the form pool.
const designer = (() => {
  const el = id => document.getElementById(id);
  const records = new Map();
  const effectsPerStage = 12, recipeBytes = 4096;
  let equipped = "";
  let draft = [];
  let target = 0;
  const status = message => { el("craftStatus").textContent = message; };
  const effectName = id => id.replace(/^Arc_MGEF_/, "").replace(/([a-z])([A-Z])/g, "$1 $2");
  const pretty = value => String(Math.round(value * 100) / 100);

  let custom = null;
  let knifeMask = 0, modKnives = [], bombChoices = [];
  const previousDraft = new WeakMap();
  function astralDraft() {
    return {school:"Pyrolysis", material:"ember", delivery:"touch", effects:[],
      mod:[1,0,0,100,100], astral:[1,100,100,100,100,0,0]};
  }
  function astralQuote(spec) {
    const a = spec.astral, lo=[1,50,75,75,0,0,0], hi=[1,150,125,150,200,1,1];
    if (projectileFeatures.astral!==1 || !Array.isArray(a) || a.length!==7 ||
        a.some((v,i)=>!Number.isInteger(v) || v<lo[i] || v>hi[i]) ||
        spec.school!=="Pyrolysis" || spec.material!=="ember" || spec.delivery!=="touch" ||
        JSON.stringify(spec.mod)!=="[1,0,0,100,100]" || JSON.stringify(spec.effects)!=="[]" ||
        Object.keys(spec).length!==6)
      return {error:"Restore the Astral Fire components or select a different delivery."};
    const [,speed,width,separation,spin]=a;
    const gap=(45*separation-30*width)/50;
    if (gap<12) return {error:"Increase separation or reduce width to leave a 12 cm gap."};
    const extra=[speed,width,width,separation,spin].reduce((sum,v)=>sum+Math.max(0,v-100),0);
    return {error:"",cost:32+Math.ceil(extra/10),gap,speed:speed*.16};
  }

  function bombQuote(slot) {
    const row = bombChoices.find(b => b[0] === slot[0]);
    if (!row) return {error:"Carry the selected bomb and reopen the grid to refresh stacks."};
    const [, , count, tier, rank] = row;
    const mode = slot[1];
    if (!["direct","lob","salvo"].includes(mode)) return {error:"Choose a throw style."};
    const units = mode === "salvo" ? 3 : 1;
    const required = Math.min(5, tier + units - 1);
    const cost = units * (4 + 4*tier*tier + (mode === "direct" ? 0 : 4)) + (units === 3 ? 8 : 0);
    const error = rank < required ? "Requires Conduit rank " + required + "." :
      count < units ? "Need " + units + " bombs in this stack." : "";
    return {cost, required, units, error};
  }
  const knifeModels = [
    ["skewer","Energy skewer"], ["arborondagger","Osmium Knife"],
    ["barrowknife","Barrow Knife"], ["combatknife","Combat Knife"],
    ["painblade","Painblade"], ["tanto","Tanto"]
  ];
  function knifeChoices(mask, selected, extra = []) {
    const options = knifeModels.flatMap(([key,label],i) => mask & (2 << i) ? [[key,label]] :
      key === selected ? [[key,label + " (missing, using skewer)"]] : []);
    options.push(...extra);
    if (/^mod_[a-f0-9]{24}$/.test(selected) && !extra.some(([key]) => key === selected))
      options.push([selected,"Mod knife unavailable (using skewer)"]);
    return options;
  }
  function useKnife(recipe) {
    for (const k of ["record","motion","summon","impactShape","paired","mix","contacts","cellImpact","pattern","shape","shapeFlags","behavior","field","tune","flight","traits"])
      delete recipe[k];
    recipe.delivery = "touch";
    recipe.knife = "skewer";
    if (recipe.cargo) recipe.cargo[2] = 0;
  }
  function fillKnife(recipe, percent) {
    if (percent) recipe.cargo = [percent, recipe.cargo?.[1] || 2, 0];
    else delete recipe.cargo;
  }
  function cargoCost([fill,radius], [count,bounce,seek,speed]) {
    return 5 + fill * (.10 + .12 * (speed / 100) ** 2) + radius * 2 + (count-1)*2 + bounce + seek*.04;
  }
  let shapeCosts = {}, shapeModes = {};
  let cellCosts = {};
  let fieldCosts = {};
  function setFollowTarget(value) {
    custom.target = value;
    if (Object.hasOwn(fieldCosts,value)) custom.fieldTune ||= ["v",100,100];
    else delete custom.fieldTune;
  }
  const cellLabels = {Air:"Air density", CellG:"Gravity"};
  const cellPrice = key => {
    const [amount,seconds] = custom[key];
    return cellCosts[key] * (.5 + amount / 200) * (.5 + seconds / 16);
  };
  let library = null;
  let projectileFeatures = {};
  let cores = {}, coreCost = 0, switchCost = 0, patternVersion = 0, profileFlags = {};
  const patterns = new Map();
  function indexPatterns() {
    patterns.clear();
    if (patternVersion !== 1) return;
    for (const [id, {parts}] of records) {
      if (!parts.length || (parts.length === 1 && parts[0] === "Self")) continue;
      const key = JSON.stringify(parts);
      if (!patterns.has(key)) patterns.set(key, []);
      patterns.get(key).push(id);
    }
    for (const ids of patterns.values())
      ids.sort((a,b) => records.get(a).name.localeCompare(records.get(b).name));
  }
  function selectPattern(id) {
    const row = records.get(id);
    if (!row || !patterns.get(JSON.stringify(row.parts))?.includes(id)) return false;
    // Preserve switches across variants of the same pattern.
    delete custom.shape; delete custom.shapeFlags;
    const prior = custom.pattern;
    if (custom.tune && custom.tune[0] !== row.mode) delete custom.tune;
    custom.pattern = [id, [...row.parts]];
    if (prior?.[2] && JSON.stringify(prior[1]) === JSON.stringify(row.parts))
      custom.pattern.push([...prior[2]]);
    delete custom.behavior;
    return true;
  }
  function availableFlags(parts) {
    return profileFlags[parts.join("+")] || profileFlags[parts[0]] || [];
  }
  function flagOn(pattern, flag) {
    return pattern[1].includes(flag) !== !!pattern[2]?.includes(flag);
  }
  function setFlag(pattern, flag, on) {
    const changed = new Set(pattern[2] || []);
    if (on !== pattern[1].includes(flag)) changed.add(flag);
    else changed.delete(flag);
    const ordered = availableFlags(pattern[1]).filter(k => changed.has(k));
    if (ordered.length) pattern[2] = ordered;
    else pattern.length = 2;
  }
  const deliveryControls = {
    B:["Bolt","Speed","Lifetime"], F:["Field","Radius","Duration"],
    E:["Beam","Reach","Width"], H:["Breath","Reach","Cone angle"],
    L:["Bloom","Radius","Speed"], C:["Cloak","Radius","Duration"],
    W:["Ward","Absorption","Window"], R:["Repair","Radius","Duration"],
    S:["Summon","Leash","Lifetime"], Y:["Hydro","Radius","Soak"],
    A:["Lane","Radius","Duration"], P:["Portal","Radius","Duration"],
    T:["Slow time","Radius","Duration"], I:["Imbue","Hit rate","Duration"],
    Z:["Area","Radius","Duration"], K:["Boost","Wake radius","Duration"],
    J:["Liquid","Speed","Impact radius"], N:["Colony","Contact radius","Pursuit"],
    M:["Amalgam","Gather radius","Forge strength"], V:["Environment","Effect strength","Duration"],
    G:["Spiral","Speed","Lifetime"], D:["Turret","Range","Hull"],
    O:["Construct order","Selection radius","Duration"], X:["Detonation","Radius","Damage"],
    Q:["Telekinesis","Grab range","Duration"], U:["Abyssal","Reach","Duration"],
    b:["Force beam","Reach","Width"], p:["Pulse","Radius","Speed"],
    m:["Mine","Radius","Duration"], d:["Drone","Speed","Lifetime"]
  };
  const defaultTuning = mode => mode === "B" ? [mode,100,100,0,0,0] : [mode,100,100];
  // Editor-session clipboard. Recipes store actual values, never a link to
  // the copied profile. Match by parameter name even when its position differs.
  let copiedTuning = null;
  function transferTuning(source, mode, current) {
    const from = deliveryControls[source?.[0]], to = deliveryControls[mode];
    if (!from || !to) return null;
    if (source[0] === mode) return {values:[...source], names:[to[0] + " tuning"]};
    const values = current?.[0] === mode ? [...current] : defaultTuning(mode);
    const names = [];
    for (const index of [1,2]) {
      const slot = from.indexOf(to[index], 1);
      if (slot < 1) continue;
      values[index] = source[slot];
      names.push(to[index]);
    }
    return names.length ? {values,names} : null;
  }
  function tuningFactor(t) {
    if (!t) return 1;
    const [mode,x,y,homing,burst,pierce] = t;
    return Math.max(1,x/100) ** 2 * Math.max(1,y/100) *
      (mode === "B" ? 1 + .25 * (pierce + Number(homing === 2) + Number(burst === 2)) : 1);
  }
  const partName = key => key.replace(/([a-z])([A-Z])/g, "$1 $2");
  const shapeMode = id => shapeModes[id] || id;
  const standaloneFlags = id => profileFlags[id] || [];
  const shapeName = id => id === "Beam" ? "Channeled Beam" :
    id.length === 1 ? deliveryControls[id][0] : partName(id);
  function selectShape(id) {
    const mode = shapeMode(id);
    if (!Object.hasOwn(shapeCosts, id) || !deliveryControls[mode]) return false;
    const tuned = transferTuning(custom.tune, mode);
    const keep = standaloneFlags(id).filter(flag => enabledSwitches().includes(flag));
    delete custom.shapeFlags;
    if (keep.length) custom.shapeFlags = keep;
    delete custom.pattern;
    delete custom.behavior;
    delete custom.traits;
    custom.mod = [1,0,0,100,100];
    custom.shape = id;
    custom.tune = tuned?.values || defaultTuning(mode);
    return true;
  }
  function shapeForPart(key, mode, rune = "") {
    if (key === "Hydro" || key === "Portal") {
      const id = rune.replace(/^form:/,"");
      const expected = key === "Hydro" ? "Y" : "P";
      return mode === expected && shapeModes[id] === expected ? id : "";
    }
    // Flux's dispatcher delegates these modes to existing native handlers.
    // Summons and construct orders still require the original spell identity.
    if (key === "Flux")
      return mode === "D" && rune === "form:FluxDeployTurret" ? "Turret" :
        ["B","E","H","F","L","C","W","R"].includes(mode) ? mode : "";
    return ({Field:"F", Bloom:"L", Cloak:"C", Ward:"W", Repair:"R"})[key] || key;
  }
  // A tuning code alone cannot identify a dispatcher (e.g. Prism and
  // Glyph both use Z). Only detach exact, single-handler profiles.
  function detachedShape() {
    if (!custom.pattern || custom.delivery !== "touch" || custom.flight || custom.cargo ||
        custom.traits || custom.mod.some((v,i) => v !== [1,0,0,100,100][i])) return "";
    const [id, parts, changes] = custom.pattern;
    const record = records.get(id);
    if (!record || !parts.length || JSON.stringify(record.parts) !== JSON.stringify(parts)) return "";
    const key = parts[0];
    const shape = shapeForPart(key,record.mode,id);
    const allowed = standaloneFlags(shape);
    if (![...parts.slice(1),...(changes || [])].every(flag =>
        allowed.includes(flag) && availableFlags(parts).includes(flag))) return "";
    return Object.hasOwn(shapeCosts, shape) && shapeMode(shape) === record.mode &&
      (!custom.tune || custom.tune[0] === record.mode) ? shape : "";
  }

  // Copy only enabled secondary hooks. Preserve destination-only switches
  // and serialize in the order advertised by the native decoder.
  let copiedSwitches = [];
  function switchParts() {
    if (custom.shape) return standaloneFlags(custom.shape);
    if (custom.pattern) return availableFlags(custom.pattern[1]);
    return cores[custom.behavior?.[0]] || [];
  }
  function enabledSwitches() {
    if (custom.shape) return custom.shapeFlags || [];
    return switchParts().filter(k => custom.pattern ? flagOn(custom.pattern,k) : custom.behavior.includes(k));
  }
  function missingSwitches() {
    const active = enabledSwitches();
    return switchParts().filter(k => copiedSwitches.includes(k) && !active.includes(k));
  }
  function mergeSwitches(core, active, add) {
    const flags = new Set([...active, ...add]);
    if (core === "Saw") {
      if (add.includes("Embed")) {
        flags.delete("Bounce");
        flags.delete("Pierce");
      } else if (add.includes("Bounce") || add.includes("Pierce")) flags.delete("Embed");
    }
    return [core,...cores[core].filter(k => flags.has(k))];
  }
  function applySwitches(add = missingSwitches()) {
    if (!add.length) return;
    if (custom.shape) {
      const selected = switchParts().filter(flag => add.includes(flag) || enabledSwitches().includes(flag));
      if (selected.length) custom.shapeFlags = selected;
      return;
    }
    if (custom.pattern) {
      for (const key of add) setFlag(custom.pattern, key, true);
    } else {
      custom.behavior = mergeSwitches(custom.behavior[0],custom.behavior.slice(1),add);
    }
  }
  const behaviorCost = () => custom.field ? fieldCosts[custom.field] || 0 :
    custom.shape ? (shapeCosts[custom.shape] || 0) + (custom.shapeFlags?.length || 0) * switchCost : custom.pattern ?
    Math.max(records.get(custom.pattern[0])?.cost || 0, coreCost + (custom.pattern[1].length - 1) * switchCost) +
      (custom.pattern[2] || []).filter(k => !custom.pattern[1].includes(k)).length * switchCost :
    custom.behavior ? coreCost + (custom.behavior.length - 1) * switchCost : 0;
  const events = ["None", "Impact", "Kill", "Take damage", "Delay", "Periodic", "Low essence", "Cast",
    "Distance", "Tension", "Speed", "Construct breaks", "Held mass", "Potential", "Low durability"];
  const routes = {touch:"Conduit bolt", actor:"Target actor", self:"Self"};
  const timedOnly = new Set();
  // Keep recipe and storage checks aligned with SpellLimits.h and spell_db.py.
  let maxMagnitude = 100000;
  let maxLayerPower = 10000;
  let craftRank = "";
  const validEffect = ([id,m,t]) => t >= 0 && t <= 60 &&
    ((m >= .01 && m <= maxMagnitude) || (m === 0 && t > 0 && timedOnly.has(id)));
  const components = () => [...new Set([...records.values()].flatMap(r => r.effects.map(e => e[0])))].sort();
  const distinct = key => [...new Set([...records.values()].map(r => r[key]).filter(Boolean))].sort();

  // Each row names a catalog PROJ donor and specifies m/s, metres and gravity %.
  // These are independent projectile versions. The authored delivery remains
  // selectable for mechanics that require a simulation or a caster-bound aura.
  const projectileBodies = {
    "Acid Dart":["acd_dart",45,40,0],
    "Acid Gag":["acd_gob",45,40,0],
    "Armor Melt":["acd_meltglob",45,40,0],
    "Hemolysis":["acd_hemoglob",45,40,0],
    "Cryothermic Catalyst":["acd_glass_a",45,40,0],
    "Etch":["acd_etch",45,40,0],
    "Thermotoxic Spray":["acd_spraydrop",45,40,0],
    "Acid Pool":["acd_sludge",45,40,0],
    "Volatile Reaction":["acd_flask",45,40,0],
    "Total Dissolution":["acd_crown",45,40,0],
    "Neutralize":["acd_salt_a",45,40,0],
    "Fuming Aura":["acd_bubbles",45,40,0],
    "Alembic Ward":["acd_salt_b",45,40,0],
    "Vitriol Step":["acd_glass_b",45,40,0],
    "Catalysis":["acd_glass_c",45,40,0],
    "Storm Burst Charge":["asm_shard_s",55,40,0],
    "Storm Cyclone Burst":["asm_shard_s",55,40,0],
    "Gale Thrust":["asm_lance",55,40,0],
    "Gust Cut":["asm_shard",55,40,0],
    "Pebble Toss":["asm_chip_a",55,40,0],
    "Ember Flick":["asm_chip_b",55,40,0],
    "Static Shove":["asm_shard_s",55,40,0],
    "MiniCyclone":["asm_shard_s",55,40,0],
    "Backlash Surge":["asm_soulgem",55,40,0],
    "Astral Frost Aura":["asm_soulgem",55,40,0],
    "Sense Magic":["asm_soulgem",55,40,0],
    "Astral Frostline":["asm_lance",55,40,0],
    "Astral Riftchain":["asm_shard_s",55,40,0],
    "Astral Collapse":["asm_shard",55,40,0],
    "Summon Astral Wisp Swarm":["asm_soulgem",55,40,0],
    "Wisp Powered Swap":["asm_chip_a",55,40,0],
    "Astral Mantle":["asm_mantleplate",55,40,0],
    "Astral Recrystallization":["asm_soulgem",55,40,0],
    "Astral Discharge":["asm_chip_b",55,40,0],
    "Astral Frost Charge":["asm_lance",55,40,0],
    "Astral Crystal Cage":["asm_cagebar",55,40,0],
    "Astral Windstorm Barrier":["asm_shard_s",55,40,0],
    "Omega Astral Wisp":["asm_soulgem",55,40,0],
    "Astral Soul Rend":["asm_soulgem",55,40,0],
    "Arc Arrow":["ab_arrow",55,40,0],
    "Arc Beam":["ab_arrow",55,40,0],
    "Arc Bolt Volley":["ab_arrow",55,40,0],
    "Arc Flare Trap":["ab_flare",55,40,0],
    "Astral Volley":["ab_arrow",55,40,0],
    "Ballistic Infusion Arcane":["ab_arrow",55,40,0],
    "Ballistic Infusion Astral":["ab_arrow",55,40,0],
    "Ballistic Infusion Frost":["ab_arrow",55,40,0],
    "Ballistic Infusion Void":["ab_arrow",55,40,0],
    "Coil Turret":["ab_coil",55,40,0],
    "Electric Battery Turret":["ab_battery",55,40,0],
    "Electric Mine":["ab_mine",55,40,0],
    "Electric Rail Shot":["ab_arrow",55,40,0],
    "Electric Singularity Trap":["ab_singularity",55,40,0],
    "Electric Snare Trap":["ab_snare",55,40,0],
    "Mag-Charged Shot":["ab_shell",55,40,0],
    "Capacitor Burst":["ab_shell",55,40,0],
    "Coil Barrage":["ab_shell",55,40,0],
    "Corrosive Slug":["ab_shell",55,40,0],
    "Glacial Lance":["ab_arrow",55,40,0],
    "Lensed Volley":["ab_arrow",55,40,0],
    "Magnetic Draw":["ab_arrow",55,40,0],
    "Resonant Rend":["ab_arrow",55,40,0],
    "Venom Bolt":["ab_arrow",55,40,0],
    "Magnetic Snare Arrow":["ab_arrow",55,40,0],
    "Pulse Coil":["ab_pulsecoil",55,40,0],
    "Rail Ballista":["ab_ballista",55,40,0],
    "Shatterfrost Lance":["ab_arrow",55,40,0],
    "Static Shot":["ab_arrow",55,40,0],
    "Storm Burst Arrow":["ab_shell",55,40,0],
    "Storm Cannon":["ab_cannon",55,40,0],
    "Tesla Mortar":["ab_mortar",55,40,0],
    "Tri-Node Deployment":["ab_coil",55,40,0],
    "Turret Overclock":["ab_coil",55,40,0],
    "Twin Coil Deployment":["ab_coil",55,40,0],
    "Void Piercer":["ab_arrow",55,40,0],
    "Thorn Bloom":["drd_thorn",55,40,0],
    "Gas Spore":["drd_venomglob",34,40,0],
    "Witherbloom":["drd_witherseed",34,40,0],
    "Larva Brood":["drd_witherseed",34,40,0],
    "Itch Swarm":["drd_venomglob",34,40,0],
    "Serpent Guard":["drd_venomjav",46,40,0],
    "Bog Toads":["drd_venomglob",34,40,0],
    "Venom Hulk":["drd_venomglob",34,40,0],
    "Toxic Blood":["drd_venomglob",34,40,0],
    "Blight Mastery":["drd_venomjav",46,40,0],
    "Boar Charge":["ctk_hoof_crater",40,40,0],
    "Boar Mastery":["ctk_ember_crescent",42,40,0],
    "Bristle":["ctk_tusk_shard",55,40,0],
    "Bulldoze":["ctk_hoof_crater",40,40,0],
    "Call of the Herd":["ctk_ember_crescent",42,40,0],
    "Cinder Quake":["ctk_quake_rim",35,40,0],
    "Detonate Herd":["ctk_ember_chunk",42,40,0],
    "Dire Boar":["ctk_ember_crescent",42,40,0],
    "Ember Bellow":["ctk_ember_crescent",42,40,0],
    "Herd Calling":["ctk_ember_crescent",42,40,0],
    "Herd Instinct":["ctk_ember_chunk",42,40,0],
    "Impact":["ctk_hoof_crater",40,40,0],
    "Pinning Charge":["ctk_tusk_shard",55,40,0],
    "Primal Echo":["ctk_ember_crescent",42,40,0],
    "Rolling Thunder":["ctk_quake_rim",35,40,0],
    "Spirit Boar":["ctk_ember_crescent",42,40,0],
    "Thick Hide":["ctk_ember_chunk",42,40,0],
    "Tusk Gore":["ctk_tusk_shard",55,40,0],
    "Thornbear":["qr_bear_spike",42,40,0],
    "Harrying Volley":["qr_bear_spike",42,40,0],
    "Bristling Charge":["qr_bear_spike",42,40,0],
    "Goring Rush":["qr_bear_spike",42,40,0],
    "Driving Spine":["qr_bramble",42,40,0],
    "Bristle Burst":["qr_bear_spike",42,40,0],
    "Quill Storm":["qr_spikecoat_dart",65,40,0],
    "Festering Barbs":["qr_quill_shard",42,40,0],
    "Bramble Snare":["qr_bramble",42,40,0],
    "Cowing Roar":["qr_bramble",42,40,0],
    "Sporeburst Pod":["qr_bramble",42,40,0],
    "Quillbloom":["qr_quill_shard",42,40,0],
    "Quill Pack":["qr_spikecoat_dart",65,40,0],
    "Spring the Ambush":["qr_bear_spike",42,40,0],
    "Barbed Hide":["qr_bear_spike",42,40,0],
    "Ambush Tactics":["qr_bramble",42,40,0],
    "Alpha of the Pack":["qr_spikecoat_dart",65,40,0],
    "Lie in Wait":["qr_spikecoat_dart",65,40,0],
    "Flank the Prey":["qr_spikecoat_dart",65,40,0],
    "Hold Them Off":["qr_spikecoat_dart",65,40,0],
    "Split Quills":["qr_quill_shard",42,40,0],
    "Stampede":["qr_bear_spike",42,40,0],
    "Zephyr Step":["brm_swoosh",36,40,0],
    "Wind Veil":["brm_cell_back",36,40,0],
    "Summon Air Elemental":["brm_vortex_front",36,40,0],
    "Calm Cell":["brm_cell_base",36,40,0],
    "Living Gale":["brm_vortex_front",36,40,0],
    "Summon Storm Elemental":["brm_skybolt",36,40,0],
    "Gale Claw":["brm_swoosh",54,40,0],
    "Jetstream":["brm_jet",54,40,0],
    "Inhale":["brm_vortex_back",36,40,0],
    "Shear Nova":["brm_cell_front",36,40,0],
    "Needling Winds":["brm_needle",54,40,0],
    "Uplift":["brm_vortex_front",36,40,0],
    "Slipstream":["brm_jet",36,40,0],
    "Heart of the Gale":["brm_cell_base",36,40,0],
    "Aerodynamic Flow":["brm_leaf_green",36,40,0],
    "Gale Instinct":["brm_leaf_amber",36,40,0],
    "Stormborn Reflexes":["brm_skybolt",36,40,0],
    "Unleash Momentum":["brm_cell_front",36,40,0],
    "Pressure Mastery":["brm_lance",36,40,0],
    "Shear Barrier":["brm_cell_back",36,40,0],
    "Collapse Shear":["brm_vortex_back",36,40,0],
    "Baromancy Mastery":["brm_leaf_green",36,40,0],
    "Air Slice":["brm_swoosh",48,42,0],
    "Cyclone Grip":["brm_vortex_back",36,35,0],
    "Gust Push":["brm_jet",42,40,0],
    "Mini Tornado":["brm_vortex_front",32,35,0],
    "Sky Collapse":["brm_skybolt",50,45,0],
    "Tempest":["brm_cell_front",40,40,0],
    "Wind Lance":["brm_lance",55,50,0],
    "Breaking Weather":["sel_stormorb",45,45,5],
    "Eye of the Tempest":["sel_stormorb",45,45,5],
    "Heart of the Tempest":["sel_stormorb",45,45,5],
    "Storm Cell":["sel_stormorb",45,45,5],
    "Weatherwise":["sel_stormorb",45,45,5],
    "Rain Shadow":["hyd_drop_a",36,40,12],
    "Rainfront":["hyd_drop_a",36,40,12],
    "Sun Dog":["wm_sundog",44,45,0],
    "Cinderstorm":["ctk_ember_chunk",39,32,2],
    "Meteorite Fragment Storm":["ctk_ember_chunk",39,32,2],
    "Raining Men":["sel_firefly",39,32,2],
    "Heatwave":["wm_sundog",39,32,2],
    "Virulent Haze":["drd_venomglob",39,32,2],
    "Cinderstorm Blast":["ctk_ember_chunk",39,32,2],
    "Cinderstorm Ward":["sel_firefly",39,32,2],
    "Ember Breath":["ctk_ember_crescent",39,32,2],
    "Eye of the Storm":["sel_firefly",39,32,2],
    "Ionic Thunderstorm":["sel_stormorb",39,32,2],
    "Sear the Wound":["sel_firefly",39,32,2],
    "Fire Rain":["ctk_ember_chunk",39,32,2],
    "Ring of Pitch":["sel_flameplate",39,32,2],
    "Venom to Embers":["drd_venomglob",39,32,2],
    "Heatstroke":["wm_sundog",44,45,0],
    "Solar Flare":["wm_sundog",44,45,0],
    "High Sun":["wm_sundog",44,45,0],
    "Whiteout":["wm_sleetball",38,40,10],
    "Freezing Fog":["wm_sleetball",38,40,10],
    "Flash Freeze":["wm_icicle",48,45,4],
    "Brine Skin":["hyd_waterorb",40,40,4],
    "Fluid Body":["hyd_waterorb",40,40,4],
    "Pressurized Core":["hyd_waterorb",40,40,4],
    "Water Bolt":["hyd_waterorb",40,40,4],
    "Hydromancy Mastery":["hyd_waterorb",40,40,4],
    "Water Jet":["hyd_jetlance",55,50,0],
    "Hydraulic Pressure":["hyd_jetlance",55,50,0],
    "Geyser Burst":["hyd_geyser",36,35,10],
    "Waterfall Blast":["hyd_waterfall",34,38,14],
    "Great Deluge":["hyd_waterfall",34,38,14],
    "Tide Pact":["hyd_wavecrest",38,38,8],
    "Ebb and Flow":["hyd_wavecrest",38,38,8],
    "Splash Step":["hyd_wavecrest",38,38,8],
    "Undertow":["hyd_whirlpool",36,35,4],
    "Whirlpool Blast":["hyd_whirlpool",36,35,4],
    "Deep Saturation":["hyd_droplets",35,35,12],
    "Soaked Ground":["hyd_droplets",35,35,12],
    "Water Splash":["hyd_droplets",35,35,12],
    "Fog Bank":["hyd_droplets",35,35,12],
    "Mistform":["hyd_droplets",35,35,12],
    "Summon Water Elemental":["hyd_crown",34,40,10],
    "Summon Greater Water Elemental":["hyd_crown",34,40,10],
    "Circle of Steel":["akn_crescent",38,35,8],
    "Hunting Blade":["akn_knife_hunt",42,45,5],
    "Peacock Fan":["akn_knife_peacock",40,35,10],
    "Razor Wake":["akn_razor_disc",38,38,4],
    "Skewer":["akn_knife_skewer",60,50,5],
    "Skittering Blades":["akn_kunai",34,35,20],
    "Crystal Shards":["em_shard",45,38,8],
    "Jagged Earth":["drd_stonespike",36,35,15],
    "Earth Tremor":["em_chunk1",36,30,25],
    "Deluge":["drd_floodslug",32,35,12],
    "Earthquake":["drd_quakeridge",34,35,25],
    "Flash Flood":["drd_floodwave",40,40,5],
    "Hailstorm":["drd_hail_a",42,40,20],
    "Landslide":["drd_slideboulder",36,36,25],
    "Rockfall":["drd_slideboulder",32,35,35],
    "Thunderhead":["sel_stormorb",45,45,5],
    "Tremor":["drd_stonespike",36,35,15],
    "Wildfire":["drd_scorch",36,35,10],
    "Diamond Dust":["wm_icicle",28,35,10],
    "Lightning Rod":["wm_lightningrod",48,45,0],
    "Sheet Lightning":["wm_lightningrod",55,48,0],
    "Gale Burst":["ab_pulsecoil",45,38,0],
    "Dimensional Collapse":["rat_riftcore",42,45,0],
    "Event Horizon":["rat_rift",42,45,0],
    "Reality Fracture":["swa_rift_blades",48,45,0],
    "Rift Bolt":["rog_bolt",50,50,0],
    "Rift Pair":["brm_vortex_front",38,40,0],
    "Spatial Compression":["spb_vortex",45,45,0]
  };
  function projectileDelivery(name, material, behavior) {
    // Preset unpacking chooses an existing missile. Borrowing a component
    // alone leaves the custom spell's current projectile body untouched.
    const deviceBodies = {
      AngelSeraph:["cm_starlance",50,45,0], AngelCherub:["swa_star_orb",36,40,0],
      AngelOphanim:["dm_eclipsesun",38,40,0],
      Cograil:["sgm_needle",52,45,0], StarSpike:["cm_starlance",48,45,0],
      Mine:["ab_mine",32,35,18], Turret:["aat_shell",38,40,12], Drone:["ab_battery",42,40,5]
    };
    const body = (Object.hasOwn(projectileBodies,name) && projectileBodies[name]) ||
      (Object.hasOwn(deviceBodies,behavior) && deviceBodies[behavior]);
    const art = body ? body[0] : ({
      ice:"wm_icicle",slush:"wm_sleetball",water:"hyd_waterorb",seawater:"drd_floodslug",
      plasma:"brm_skybolt",alloy:"sgm_needle",iron:"akn_knife_heavy",gel:"rat_orb",
      slime:"drd_venomglob",sludge:"drd_venomglob",tar:"rog_arrow_shadow",mist:"sel_stormorb",
      prismatic_solvent:"em_crystal",caustic_vapor:"drd_venomjav"
    })[material];
    const base = art ? "Arc_Proj_Imported_d2_fx_" + art : "Arc_Proj_Fireburst";
    const record = [base,...(body ? body.slice(1) : [40,40,0]),"",0,0,"",0,0];
    return library && Object.hasOwn(library.projectiles,base) ? {delivery:"aimed",record} : null;
  }
  function projectileMotion(parts, mod, flight, bolt) {
    const has = (...keys) => keys.some(key => parts?.includes(key));
    return [mod?.[2] || (has("Homing","Seeking") || bolt?.[0] === 2 ? 75 : 0),
      Math.min(3,bolt?.[2] || (has("Pierce","Piercing") ? 1 : 0)),
      has("Orbit") ? 10 : 0, Math.min(5,Math.max(mod?.[1] || 0,flight?.[2] || 0,has("Bounce") ? 1 : 0))];
  }
  function motionPrice(m, effects) {
    return m ? m[0]*.10 + m[1]*(4+effects) + m[2]*.8 + m[3]*5 : 0;
  }
  function donorMotion(rune, donor) {
    if (donor.mode === "B" && typeof catalog !== "undefined" && catalog.imports) {
      for (const group of Object.values(catalog.imports)) {
        const entry=group.find(e=>e.rune===rune);
        if (entry?.bolt) return projectileMotion(donor.parts,null,null,entry.bolt);
      }
    }
    return projectileMotion(donor.parts);
  }
  function projectileImpacts(source, rune, parts) {
    const id = source.pattern?.[0] || rune || "";
    // Preset IDs such as Masslift and Vicegrip differ from their component IDs.
    const profile = source.pattern?.[1] || (id && typeof records !== "undefined" && records.get(id)?.parts);
    const components = profile || parts || source.behavior;
    const component = Array.isArray(components) && components.find(k =>
      Object.hasOwn(projectileFeatures.impacts || {},k) && typeof shapeModes !== "undefined" && ["Q","U"].includes(shapeModes[k]));
    // Preserve existing telekinesis and Abyssal defaults on mixed donors.
    const standalone = ({F:"Field",C:"Cloak",W:"Ward",R:"Repair",L:"Bloom"})[source.shape];
    const primary = standalone || source.shape || component || (id === "form:DimensionalRift" ? "DimRift" : id.replace(/^form:/,""));
    const units = Array.isArray(components) ? components.filter(k=>Object.hasOwn(projectileFeatures.units || {},k)) : [];
    const waves = Array.isArray(components) ? components.filter(k=>["Beam","Push","Pull","Pulse"].includes(k)) : [];
    const devices = Array.isArray(components) ? components.filter(k=>["Cograil","StarSpike","Turret","Mine","Drone"].includes(k)) : [];
    if (id==="form:FluxDeployTurret") devices.push("Turret");
    // Keep Mine as Packmark's primary and apply Frenzy on contact.
    const sway = Array.isArray(components) ? components.filter(k=>k==="Calm" || k==="Frenzy") : [];
    const fields = Array.isArray(components) ? components.filter(k=>
      ["AngelSeraph","AngelCherub","AngelOphanim","HostOfChains","CatchProjectile","BurgeoningGrowth","Extract","Regrow","Amalgam"].includes(k)) : [];
    const kinetic = Array.isArray(components) ? components.filter(k=>["Host","Well","Spirally","Liquid","Imbue","Dash","SlowTime"].includes(k)) : [];
    const auras = Array.isArray(components) ? components.filter(k=>["Field","Cloak","Ward","Repair"].includes(k)) : [];
    const weather = Array.isArray(components) ? components.filter(k=>
      ["Storm","SteelRain","Hailstorm","MiniTwister","MagneticTwister","ShadowVortex"].includes(k)) : [];
    // Converting a placed field already moved it to the follow-up slot.
    // Borrowing it separately should leave the current follow-up intact.
    if (source.field && source.field !== "Possess" && !source.when) weather.push(source.field);
    const modifiers = Array.isArray(components) ? components.filter(k=>
      ["GravityMatrix","DevouringChaos","EnergyLeach","Shrinkwarp","ChargedRunes","Wildmagic","Shadowphase","Bloom","ClusterBomb","Hydra","Forking","Saw","LightningOrb","MagmaOrb","Flail","ElectricOrb","ElectricCharge","ReflectEnergy","Chain","Stun","Irradiate"].includes(k)) : [];
    // Existing mixed grenade imports keep their selected payload first.
    const ballistics = Array.isArray(components) ? components.filter(k=>
      ["DragonBreath","FlameLance","VineOrb","ColdSpiral","Groundburst","Mortar","Meteorite","LobbingGrenade"].includes(k)) : [];
    // Named portals and existing mixed modes keep priority over the generic component.
    const groups = Array.isArray(components) ? components.filter(k=>
      ["Splitter","ChaosBalls","NeedleShower","Twining","RatSwarm","Embed","Cluster","Portal"].includes(k)) : [];
    const spiral = Array.isArray(components) && components.includes("Spiral") ? ["Spirally"] : [];
    const choices = [...new Set([primary,...units,...waves,...devices,...sway,...fields,...kinetic,...auras,...weather,...modifiers,...ballistics,...groups,...spiral])].filter(k=>Object.hasOwn(projectileFeatures.impacts || {},k))
      .map(key=>[key,source.tune?.[1] ?? 100,source.tune?.[2] ?? 100]);
    // Reserve the primary slot for a behavior that cannot run as a contact.
    // Keep relative priority within each group and explicit standalone picks.
    if (!source.shape && projectileFeatures.contacts) {
      const index=choices.findIndex(([key])=>!projectileFeatures.contacts.includes(key));
      if (index>0) choices.unshift(...choices.splice(index,1));
    }
    return choices;
  }
  function projectileImpact(source, rune, parts) {
    return projectileImpacts(source,rune,parts)[0];
  }
  function impactPrice(impact) {
    if (!Array.isArray(impact)) return 0;
    const [key,extent,secondary] = impact;
    return (projectileFeatures.impacts?.[key] || 0) * Math.max(1,extent/100)**2 * Math.max(1,secondary/100);
  }
  const duringFlight = key => key==="Cograil" || key==="StarSpike" || key==="Spirally" || key==="ChargedRunes" || key==="Shadowphase" || ["Bloom","Forking","Saw","LightningOrb","MagmaOrb","Flail","ElectricOrb","DragonBreath","FlameLance","VineOrb","ColdSpiral","Mortar","Meteorite","LobbingGrenade","Splitter","Twining","ChaosBalls"].includes(key);
  // Accept both single partners and lists from the native catalog.
  function projectilePairs() {
    return Object.entries(projectileFeatures.pairs || {}).flatMap(([base,keys])=>
      [keys].flat().map(key=>[base,key]));
  }
  function pairPartners(key) {
    const pairs=projectilePairs();
    return pairs.filter(([a,b])=>a===key || b===key).map(([a,b])=>a===key ? b : a);
  }
  const chainParts = {lash:"ChainLash",hook:"GrappleChain",shackle:"ShackleVolley",coil:"ChainBind",
    cuffs:"SwapLinks",whirlarc:"ChainWhirl",anchor:"AnchorChain",sickle:"SeveringChain",cage:"IronGaol"};
  function chainChoice(recipe) {
    return [recipe.impactShape,...(recipe.mix || [])].find(row=>Object.values(chainParts).includes(row?.[0]))?.[0];
  }
  function canMix(recipe,key) {
    if (Object.values(chainParts).includes(key) && chainChoice(recipe)) return false;
    return projectileFeatures.mix && recipe.impactShape && key!==recipe.impactShape[0] &&
      recipe.paired?.[0]!==key && !recipe.contacts?.some(c=>c[0]===key) && !recipe.mix?.some(c=>c[0]===key);
  }
  function removeMixed(recipe,key) {
    if (!recipe.mix) return;
    recipe.mix=recipe.mix.filter(c=>c[0]!==key);
    if (!recipe.mix.length) delete recipe.mix;
  }
  function pairImpact(recipe, companion) {
    const current=recipe.impactShape;
    if (!current || !companion || !pairPartners(current[0]).includes(companion[0])) return;
    removeMixed(recipe,companion[0]);
    if (projectilePairs().some(([a,b])=>a===current[0] && b===companion[0])) recipe.paired=[...companion];
    else {
      recipe.paired=[...current];
      recipe.impactShape=[...companion];
    }
  }
  function selectImpact(impact) {
    if (impact?.[0]!==custom.impactShape?.[0]) delete custom.paired;
    if (!impact) { delete custom.impactShape; delete custom.mix; return; }
    if (Object.values(chainParts).includes(impact[0]) && chainChoice(custom))
      removeMixed(custom,chainChoice(custom));
    removeMixed(custom,impact[0]);
    custom.impactShape=[...impact];
    if (custom.contacts) {
      custom.contacts=custom.contacts.filter(c=>c[0]!==impact[0]);
      if (!custom.contacts.length) delete custom.contacts;
    }
  }
  function borrowImpact(row, impact) {
    if (impact && canMix(custom,impact[0]))
      importPart(row,"Add " + impact[0] + " to projectile",() => { (custom.mix ||= []).push([...impact]); });
    if (impact && pairPartners(custom.impactShape?.[0]).includes(impact[0]))
      importPart(row,"Pair with " + impact[0],() => { pairImpact(custom,impact); });
    if (impact && !custom.mix?.some(c=>c[0]===impact[0]) && projectileFeatures.contacts?.includes(impact[0]) && custom.impactShape?.[0]!==impact[0] &&
        (custom.contacts?.length || 0)<2 && !custom.contacts?.some(c=>c[0]===impact[0]))
      importPart(row,"Add " + impact[0] + " on impact",() => {
        (custom.contacts ||= []).push([...impact]);
      });
    if (impact) importPart(row,"Use " + impact[0] + (duringFlight(impact[0]) ? " during flight" : " on impact"),() => { selectImpact(impact); });
  }
  function applyProjectileParts(next, motion, rune, parts) {
    const [impact,...others] = projectileImpacts(next,rune,parts);
    if (impact) {
      next.impactShape=impact;
      pairImpact(next,others.find(([key])=>pairPartners(impact[0]).includes(key)));
    }
    const contacts=others.filter(c=>projectileFeatures.contacts?.includes(c[0])).slice(0,2);
    if (contacts.length) next.contacts=contacts;
    if (projectileFeatures.motion !== 1) return;
    const profile = next.pattern?.[1] || (rune && typeof records !== "undefined" && records.get(rune)?.parts) || parts;
    if (projectileFeatures.cellImpact && Array.isArray(profile)) {
      for (const key of ["Air","CellG"]) if (profile.includes(key) && !next[key]) {
        next[key] = [100,8];
        next.cellImpact = true;
      }
    }
    if (motion.some(Boolean)) next.motion = motion;
    if (rune && Object.hasOwn(projectileFeatures.summons,rune)) next.summon = rune;
  }
  function presetDelivery(id) {
    const {parts} = records.get(id);
    if (parts.length === 1 && parts[0] === "Self") return {delivery:"self"};
    const core = parts.find(k => Object.hasOwn(cores, k)) ||
      (parts.length && parts.every(k => cores.Flight?.includes(k)) ? "Flight" : "");
    if (!parts.length) return {delivery:"touch"};
    if (core && parts.every(k => k === core || cores[core].includes(k)))
      return {delivery:"touch", behavior:[core, ...cores[core].filter(k => parts.includes(k))]};
    if (patterns.get(JSON.stringify(parts))?.includes(id))
      return {delivery:"touch", pattern:[id, [...parts]]};
    return null;
  }
  function control(host, title, value, options, change, redraw = true) {
    const label = document.createElement("label");
    label.textContent = title;
    const select = document.createElement("select");
    const fill = term => {
      select.options.length = 0;
      for (const [key, name] of options)
        if (key === String(value) || !term || (name + " " + key).toLowerCase().includes(term))
          select.add(new Option(name, key));
      select.value = String(value);
    };
    fill("");
    if (options.length > 32) {
      const search = document.createElement("input");
      search.type = "search";
      search.placeholder = "Filter " + title.toLowerCase();
      search.oninput = () => fill(search.value.trim().toLowerCase());
      label.appendChild(search);
    }
    select.value = String(value);
    select.onchange = () => { change(select.value); if (redraw) drawCustom(); };
    label.appendChild(select);
    host.appendChild(label);
    return label;
  }

  function number(host, title, tuple, index, min, max, fractional = false, update = () => {}) {
    const label = document.createElement("label");
    label.textContent = title;
    const input = document.createElement("input");
    input.type = "number";
    input.min = min;
    input.max = max;
    input.step = fractional ? "any" : 1;
    input.value = tuple[index];
    const set = () => {
      if (input.value === "" || !Number.isFinite(Number(input.value))) return;
      const entered = Number(input.value);
      const value = fractional ? entered : Math.round(entered);
      tuple[index] = Math.max(min, Math.min(max, value));
      update();
      priceCustom();
    };
    input.oninput = set;
    input.onchange = () => {
      set();
      input.value = tuple[index];
    };
    label.appendChild(input);
    host.appendChild(label);
  }

  function line(parent) {
    const row = document.createElement("div");
    row.className = "craft-row component";
    parent.appendChild(row);
    return row;
  }

  // Extract only keywords with their own native dispatch or Flight flag.
  // A mixed profile's mode describes the whole spell, never its subparts.
  function individualDeliveries(donor) {
    const choices = [];
    if (donor.parts.length < 2) return choices;
    for (const key of new Set(donor.parts)) {
      const shape = shapeForPart(key);
      if (Object.hasOwn(shapeCosts,shape) && deliveryControls[shapeMode(shape)]) {
        choices.push([shapeName(shape), shapeCosts[shape], {shape,tune:defaultTuning(shapeMode(shape))}]);
        const flags = standaloneFlags(shape).filter(flag => donor.parts.includes(flag));
        if (flags.length)
          choices.push([[shapeName(shape), ...flags.map(partName)].join(" + "),
            shapeCosts[shape] + flags.length * switchCost,
            {shape,tune:defaultTuning(shapeMode(shape)),shapeFlags:flags}]);
      } else if (Object.hasOwn(cores,key) && key !== "Flight")
        choices.push([partName(key), coreCost, {behavior:[key]}]);
      else if (cores.Flight?.includes(key))
        choices.push([partName(key), coreCost + switchCost, {behavior:["Flight",key]}]);
      else if (key === "Embed" && cores.Saw?.includes(key))
        choices.push(["Embed on Saw", coreCost + switchCost, {behavior:["Saw",key]}]);
    }
    return choices;
  }
  // A profile carries a real dispatch rune. Offer each exact variant by
  // name and price, without guessing a handler from the tuning code.
  function profileComponents(donor) {
    const options = [];
    if (donor.parts.length < 2) return options;
    for (const key of new Set(donor.parts)) {
      if (Object.hasOwn(shapeCosts,shapeForPart(key)) || Object.hasOwn(cores,key) ||
          cores.Flight?.includes(key)) continue;
      if (key === "Embed" && cores.Saw?.includes(key)) continue;
      const parts = key === "Embed" ? ["Saw","Embed"] : [key];
      if (JSON.stringify(parts) === JSON.stringify(donor.parts)) continue;
      for (const id of patterns.get(JSON.stringify(parts)) || []) {
        const row = records.get(id);
        const price = Math.max(row.cost || 0, coreCost + (parts.length - 1) * switchCost);
        const label = key === "Embed" ? "Embed on Saw" : partName(key);
        options.push([id, label + " / " + row.name + " (" + row.school + ", +" + price + ")", price]);
      }
    }
    // Keep the broad Magitech family below specific choices.
    return options.sort(([a],[b]) => {
      const rank = id => {
        const row = records.get(id);
        return (row.parts[0] === "Magitech" ? 2 : 0) + Number(row.school !== donor.school);
      };
      return rank(a) - rank(b);
    });
  }
  function borrowDelivery(delivery, name) {
    if (custom.field) return status("Switch from a placed field to a Conduit bolt first.");
    const t = custom.traits;
    if (custom.record || custom.flight || custom.cargo || t && (t.hitscan || t.blast || t.range !== 100 ||
        t.containment || t.volley > 1) || custom.mod.some((v,i) => v !== [1,0,0,100,100][i])) {
      status("Reset custom projectile settings before borrowing a delivery.");
      return;
    }
    for (const key of ["shape","shapeFlags","tune","behavior","pattern","traits"]) delete custom[key];
    delete custom.knife;
    Object.assign(custom, {delivery:"touch"}, delivery);
    status("Using " + name + " delivery with your effects.");
  }
  function cellControls(host) {
    if (!Object.keys(cellCosts).length && !custom.Air && !custom.CellG) return;
    const actions = line(host);
    for (const [key,label] of Object.entries(cellLabels)) {
      if (!custom[key]) {
        if (cellCosts[key] && !custom.pattern?.[1].includes(key))
          componentAction(actions,"Reduce " + label.toLowerCase() + " (+" + cellCosts[key] + ")",
            () => { custom[key] = [100,8]; });
        continue;
      }
      const row = line(host), price = document.createElement("span");
      const update = () => { price.textContent = cellCosts[key] ? "+" + pretty(cellPrice(key)) + " essence" : "Unavailable"; };
      number(row,label + " reduction %",custom[key],0,1,100,false,update);
      number(row,"Duration (s)",custom[key],1,1,60,false,update);
      update();
      row.appendChild(price);
      componentAction(row,"Remove " + label.toLowerCase(),() => {
        delete custom[key];
        if (!custom.Air && !custom.CellG) delete custom.cellImpact;
      });
    }
    if (custom.Air || custom.CellG) {
      const note = document.createElement("span");
      if (custom.record && projectileFeatures.cellImpact)
        control(actions,"Cell effects",custom.cellImpact ? "hit" : "cast",
          [["cast","On cast"],["hit","First impact"]],value => {
            if (value === "hit") custom.cellImpact = true;
            else delete custom.cellImpact;
          });
      note.textContent = custom.record && custom.cellImpact ?
        "First impact in your cell affects the whole cell. Gravity changes apply indoors." :
        "Affects the whole cell on cast. Gravity changes apply indoors. Recasting resets the timer.";
      actions.appendChild(note);
    }
  }
  function placeField(field, tune = ["v",100,100]) {
    if (custom.when || custom.Air || custom.CellG || custom.cargo || custom.flight || custom.traits ||
        custom.mod.some((n,i) => n !== [1,0,0,100,100][i]))
      return "Reset triggers, cell changes and projectile settings before using a placed field.";
    for (const key of ["shape","shapeFlags","pattern","behavior","knife","record","motion","summon","impactShape","paired","mix","contacts","cellImpact"]) delete custom[key];
    custom.delivery = "touch";
    custom.field = field;
    custom.tune = [...tune];
  }
  function donorActions(host, id) {
    const donor = records.get(id);
    if (!donor?.parts) return;
    const row = line(host);
    const shot = projectileDelivery("",donor.material,projectileImpact({},id)?.[0]);
    const delivery = presetDelivery(id);
    if (delivery) {
      const mode = delivery.pattern && deliveryControls[donor.mode]?.[0];
      const label = donor.parts.map(k => k === "Flux" && mode ? mode : partName(k)).join(" + ") || "Standard projectile";
      componentAction(row, "Use delivery: " + label, () => borrowDelivery(delivery, donor.name));
    }
    if (shot) importPart(row,custom.record ? "Use projectile body for " + donor.material :
      "Replace delivery with aimed projectile",() => {
      if (custom.record) custom.record[0] = shot.record[0];
      else return convertProjectile(custom,shot);
    });
    if (custom.record && projectileFeatures.motion === 1) {
      borrowMotion(row,donorMotion(id,donor));
      for (const impact of projectileImpacts({},id)) borrowImpact(row,impact);
      if (Object.hasOwn(projectileFeatures.summons,id))
        importPart(row,"Assign summon " + donor.name,() => { custom.summon=id; });
    }
    if (donor.parts.length === 1 && donor.parts[0] === "Flux" && !custom.field) {
      const shape = shapeForPart("Flux", donor.mode, id);
      if (Object.hasOwn(shapeCosts,shape) && shapeMode(shape) === donor.mode)
        componentAction(row,"Use standalone " + shapeName(shape) + " (+" + shapeCosts[shape] + ")",
          () => borrowDelivery({shape,tune:defaultTuning(donor.mode)},shapeName(shape)));
    }
    for (const field of donor.parts.filter(key => Object.hasOwn(fieldCosts,key))) {
      const label = partName(field) + " (+" + fieldCosts[field] + ")";
      if (custom.when)
        importPart(row,"Use follow-up field " + label,() => setFollowTarget(field));
      else if (custom.record)
        importPart(row,"Add impact field " + label,() => {
          if (!donor.effects.length || donor.effects.length > effectsPerStage || !donor.effects.every(validEffect))
            return "Choose up to 12 valid follow-up effects.";
          setTrigger([1,1,1,25,0]);
          setFollowTarget(field);
          custom.payload = donor.effects.map(e => [...e]);
        });
      else
        importPart(row,"Use placed field " + label,() => placeField(field));
    }
    // A fixed keyword on the donor can be optional on the destination.
    // Match the exact keyword, preserving distinctions like Pierce/Piercing.
    for (const flag of switchParts())
      if (donor.parts.includes(flag) && !enabledSwitches().includes(flag))
        componentAction(row, "Add " + partName(flag), () => applySwitches([flag]));
    if (donor.material && donor.material !== custom.material)
      componentAction(row, "Use material: " + donor.material, () => { custom.material = donor.material; });
    if (donor.school && donor.school !== custom.school)
      componentAction(row, "Use school: " + donor.school, () => { custom.school = donor.school; });
    const pieces = individualDeliveries(donor);
    const key = donor.parts[0];
    if (donor.parts.length === 1 && cellCosts[key] && !custom[key] && !custom.pattern?.[1].includes(key))
      componentAction(line(host),"Add " + donor.name + (custom.record && custom.cellImpact ? " on impact (+" : " on cast (+") + cellCosts[key] + ")",
        () => { custom[key] = [100,8]; });
    if (pieces.length) {
      const separate = line(host);
      for (const [name,cost,part] of pieces)
          componentAction(separate, "Use " + name + " (+" + cost + ")", () => borrowDelivery(part,name));
    }
    const variants = profileComponents(donor);
    if (variants.length) {
      const separate = line(host);
      let selected = variants[0][0];
      control(separate,"Component profile",selected,variants, v => { selected = v; },false);
      componentAction(separate,"Use profile", () => {
        const part = presetDelivery(selected);
        if (part?.pattern) borrowDelivery(part, records.get(selected).name);
      });
      if (donor.parts.includes("Mortar")) {
        const note = document.createElement("span");
        note.textContent = cores.Mortar ? "Mortar drops your effects at the landing point. Use the full delivery for a water column." :
          "Use the full delivery for Mortar + Hydro. Hydro alone removes the mortar.";
        separate.appendChild(note);
      }
    }
  }
  // Imported families are a browsing index. Use live runes and capabilities
  // for every selection, never a template's position in the catalog.
  let importGroup = "", importIndex = 0, importCell = 0;
  function importSources(entry) {
    if (entry.recipe) return [entry.recipe];
    if (entry.rune) return records.has(entry.rune) ? [entry.rune] : [];
    return entry.forms.map(name => {
      const matches = [...records].filter(([,r]) => r.name === name);
      return matches.length === 1 ? matches[0][0] : null;
    });
  }
  function convertProjectile(next, shot, parts = next.behavior, bolt, rune) {
    if (!shot) return "The required projectile is missing from the component catalog.";
    if (next.cargo || next.bomb) return "Remove the carried payload before converting to a projectile.";
    // Move a storm onto the projectile's impact. Split the original damage
    // between the direct hit and the field instead of applying it twice.
    if (next.field && !next.when) {
      const [first,...rest] = next.effects;
      if (!first || first[1] < .02 || rest.length >= effectsPerStage)
        return "A field projectile needs a divisible first effect and at most 12 effects total.";
      const hit = Math.round(first[1] * 50) / 100;
      next.effects = [[first[0],hit,first[2]]];
      next.when = [1,1,1,25,0];
      next.target = next.field;
      next.fieldTune = [...next.tune];
      next.payload = [[first[0],first[1]-hit,first[2]],...rest];
      // The flask makes contact. Its contents stay intact for acid resistance
      // and caster-only buffs, including when the first row is a heal.
      if (next.target.startsWith("Acid")) {
        next.effects = [["Arc_MGEF_Contact",1,0]];
        next.payload = [first,...rest];
      }
    }
    applyProjectileParts(next,projectileMotion(parts,next.mod,next.flight,bolt),rune,parts);
    for (const key of ["shape","shapeFlags","pattern","behavior","knife","field","tune","traits","flight"])
      delete next[key];
    next.mod = [1,0,0,100,100];
    next.delivery = "aimed";
    next.record = [...shot.record];
  }
  function editImport(entry, source, deliveryOnly, projectile = false) {
    const live = typeof source === "string" ? records.get(source) : null;
    const donor = live ? {...presetDelivery(source),school:live.school,material:live.material,
      effects:live.effects,mod:[1,0,0,100,100],when:null,payload:null,target:"actor"} : source;
    if (!donor?.delivery) return status("This delivery requires its original Grid template.");
    const next = JSON.parse(JSON.stringify(donor));
    if (next.when) next.payload = followEffects(next);
    const before = custom, oldName = el("spellName").value;
    if (deliveryOnly) {
      for (const key of ["effects","school","material","when","target","payload","fieldTune","Air","CellG","cellImpact"]) {
        delete next[key];
        if (before[key] !== undefined) next[key] = before[key];
      }
    }
    if (projectile && !next.record) {
      const error = convertProjectile(next,projectileDelivery(live ? "" : entry.name,donor.material,projectileImpact(next,entry.rune)?.[0]),
        live?.parts || next.behavior,live?.mode === "B" ? entry.bolt : null,entry.rune);
      if (error) return status(error);
    }
    if (!deliveryOnly) el("spellName").value = live?.name || entry.name;
    custom = next;
    const known = new Set(components());
    const error = [...next.effects,...(next.payload || [])].some(e => !known.has(e[0]) || !validEffect(e))
      ? "This effect is unavailable." : customRecipeError(customRecipe());
    if (error) {
      custom = before;
      el("spellName").value = oldName;
      return status(error);
    }
    status(projectile ? "Aimed projectile with copied effects. Original movement and caster abilities are separate." :
      deliveryOnly ? "Replaced delivery and motion. Kept your effects and trigger." :
      "Editing a copy. Apply to save it to the Grid.");
  }
  function importPart(actions,label,change) {
    componentAction(actions,label,() => {
      const before = custom;
      custom = JSON.parse(JSON.stringify(before));
      const error = change() || customRecipeError(customRecipe());
      if (error) custom = before;
      status(error || "Applied " + label);
    });
  }
  function followEffects(source) {
    return typeof source.payload?.[0] === "string" ? [source.payload] : source.payload || [];
  }
  function importedParts(actions,source) {
    // A field can be borrowed without replacing either stage's effects.
    if (source.field === "Possess" && Object.hasOwn(fieldCosts,source.field)) {
      if (!custom.when) importPart(actions,"Borrow companion form (effects apply to you)",() => placeField(source.field,source.tune));
    } else if (source.field && Object.hasOwn(fieldCosts,source.field)) {
      const label = partName(source.field);
      if (!custom.when) {
        importPart(actions,"Use " + label + " as placed field",() => placeField(source.field,source.tune));
        if (custom.record && source.effects.length <= effectsPerStage) {
          importPart(actions,"Add " + label + " on impact",() => {
            setTrigger([1,1,1,25,0]);
            setFollowTarget(source.field);
            custom.fieldTune = [...source.tune];
            custom.payload = source.effects.map(e => [...e]);
          });
        }
      } else {
        importPart(actions,"Borrow " + label + " field",() => {
          setFollowTarget(source.field);
          custom.fieldTune = [...source.tune];
        });
      }
    }
    if (source.when && !custom.field) {
      const effects = followEffects(source);
      function borrowPayload() {
        const known = new Set(components());
        if (!effects.length || effects.length > effectsPerStage || !effects.every(e => known.has(e[0]) && validEffect(e)))
          return "The follow-up effects are unavailable.";
        custom.payload = effects.map(e => [...e]);
      }
      importPart(actions,"Replace entire follow-up",() => {
        setTrigger([...source.when]);
        setFollowTarget(source.target);
        if (source.fieldTune) custom.fieldTune = [...source.fieldTune];
        return borrowPayload();
      });
      if (custom.when) {
        importPart(actions,"Borrow trigger condition",() => setTrigger([...source.when]));
        importPart(actions,"Replace follow-up effects",borrowPayload);
      }
    }
    if (source.behavior) {
      for (const flag of source.behavior.slice(1))
        if (switchParts().includes(flag) && !enabledSwitches().includes(flag))
          importPart(actions,"Borrow " + partName(flag),() => applySwitches([flag]));
    }
    if (source.record && custom.record) {
      // Borrow a chain's reaction separately from its appearance and flight pattern.
      const chain=chainParts[source.record[0]?.split("Arc_Proj_Imported_d2_fx_chm_")[1]];
      if (chain && !chainChoice(source) && Object.hasOwn(projectileFeatures.impacts || {},chain))
        borrowImpact(actions,[chain,100,100]);
      if (source.impactShape && Object.hasOwn(projectileFeatures.impacts || {},source.impactShape[0]))
        borrowImpact(actions,source.impactShape);
      if (source.paired) borrowImpact(actions,source.paired);
      for (const extra of [...(source.mix || []),...(source.contacts || [])]) borrowImpact(actions,extra);
      importPart(actions,"Borrow projectile body",() => { custom.record[0] = source.record[0]; });
      for (const part of recordParts) {
        if (!source.record[part.slots[0]]) continue;
        importPart(actions,"Borrow " + part.name,() => {
          for (const slot of part.slots) custom.record[slot] = source.record[slot];
        });
      }
    }
    if (source.fieldTune && custom.field) {
      importPart(actions,"Use " + partName(source.target) + " as placed field",
        () => placeField(source.target,source.fieldTune));
    } else if (source.fieldTune && custom.when) {
      importPart(actions,"Borrow " + partName(source.target) + " field",() => {
        custom.target = source.target;
        custom.fieldTune = [...source.fieldTune];
      });
    }
    if (source.delivery !== "touch" || custom.delivery !== "touch" || custom.shape || custom.field ||
        custom.knife || custom.pattern || custom.behavior) return;
    for (const part of motionParts) {
      const values = part.read(source.mod,source.traits || defaultTraits(),source.flight || [100,0,0]);
      const defaults = part.read([1,0,0,100,100],defaultTraits(),[100,0,0]);
      if (!validMotion(part,values) || values.every((v,i) => v === defaults[i])) continue;
      importPart(actions,"Borrow " + part.name,() => writeMotion(part,values));
    }
  }
  function importPicker(host) {
    if (!catalog.imports) return;
    const row = line(host);
    control(row,"Imported spells",importGroup,[["","Choose a family"],
      ...Object.keys(catalog.imports).map(k => [k,partName(k)])], key => {
        importGroup = key; importIndex = importCell = 0;
      });
    const entries = catalog.imports[importGroup];
    if (!entries) return;
    control(row,"Spell",importIndex,entries.map((e,i) => [i,e.name || records.get(e.rune)?.name || e.rune]),
      v => { importIndex = Number(v); importCell = 0; });
    const entry = entries[importIndex], sources = importSources(entry);
    if (entry.forms) {
      control(row,"Grid form",importCell,entry.forms.map((name,i) => [i,name]),v => { importCell = Number(v); });
      const note = document.createElement("span");
      note.textContent = "Original Grid links: " + entry.links.join(", ") + ". Edit one form at a time.";
      row.appendChild(note);
    }
    const source = sources[importCell];
    if (!source) return;
    const live = typeof source === "string" ? records.get(source) : null;
    const actions = line(host);
    const cosmicSelf=source.delivery==="self" && source.passives?.some(id=>id.startsWith("Cosmic"));
    if (importGroup==="D2R / WarlockRiftcaller" && !source.record) {
      componentAction(actions,"Replace draft with spacetime spell",() => editImport(entry,source,false));
      componentAction(actions,"Convert to projectile variant",() => editImport(entry,source,false,true));
    } else {
      if (!source.record && !cosmicSelf)
        componentAction(actions,"Replace draft with projectile effects",() => editImport(entry,source,false,true));
      componentAction(actions,cosmicSelf ? "Replace draft with self spell" : source.record ? "Replace draft with projectile" : "Use original spell delivery",
        () => editImport(entry,source,false));
    }
    if (entry.recipe) {
      if (!source.record && !cosmicSelf && custom.record) {
        for (const impact of projectileImpacts(source)) borrowImpact(actions,impact);
        borrowMotion(actions,projectileMotion(source.behavior,source.mod,source.flight));
        const shot = projectileDelivery(entry.name,source.material);
        if (shot) importPart(actions,"Borrow projectile body and trajectory",() => {
          custom.record.splice(0,4,...shot.record.slice(0,4));
        });
      }
      componentAction(actions,"Select effects for copying",() => { donorSchool = "@import"; });
      componentAction(actions,"Replace delivery and motion",() => editImport(entry,source,true));
      importedParts(actions,source);
    }
    if (live) donorActions(host,source);
    if (live?.mode === "B" && entry.bolt && shapeCosts.B && !custom.field) {
      const [homing,burst,pierce] = entry.bolt;
      componentAction(actions,"Standalone bolt with imported switches",() =>
        borrowDelivery({shape:"B",tune:["B",100,100,homing,burst,pierce]},live.name));
      if (custom.shape === "B") {
        for (const [i,label] of ["Homing","Groundburst","Pierces"].entries()) {
          const value = entry.bolt[i];
          importPart(actions,label + " " + (i === 2 ? value : value === 2 ? "on" : "off"),
            () => { custom.tune[i+3] = value; });
        }
      }
    }
    const effects = (live || source).effects;
    for (const effect of effects) {
      if (!validEffect(effect)) continue;
      componentAction(actions,"Add " + effectName(effect[0]) + " (" + effect[1] + ", " + effect[2] + " s)",() => {
        if (!components().includes(effect[0]) || custom.effects.length >= effectsPerStage)
          return status("Check the effect catalog and available slots.");
        custom.effects.push([...effect]);
        const error = customRecipeError(customRecipe());
        if (error) { custom.effects.pop(); status(error); }
      });
    }
  }

  // Keep the selected source outside the serialized recipe.
  let donorId = "";
  let donorSchool = "";
  function effectPicker(host, imported) {
    const row = line(host);
    const schools = distinct("school");
    const selected = "@import";
    if (imported?.recipe) schools.unshift(selected);
    if (!schools.includes(donorSchool)) donorSchool = "";
    control(row, "Take effect from", donorSchool,
      [["", "Current spell"], ...schools.map(s => [s, s === selected ? "Imported / " + imported.name : s])],
      value => { donorSchool = value; });
    const choices = [];
    function collect(name, effects, rune = "") {
      effects.forEach((effect, i) => {
        if (!validEffect(effect)) return;
        const [id, magnitude, duration] = effect;
        // Numeric inputs edit in place. Refer to live slots by position
        // so changing their values never leaves stale numbers in the menu.
        const label = donorSchool ? name + " / " + effectName(id) + " (" + magnitude + ", " +
          (duration ? duration + " s" : "instant") + ")" : name + " " + (i + 1) + " / " + effectName(id);
        choices.push([label, effect, rune]);
      });
    }
    if (donorSchool === selected) {
      const known = new Set(components());
      collect("Main", imported.recipe.effects.filter(e => known.has(e[0])));
      collect("Follow-up", followEffects(imported.recipe).filter(e => known.has(e[0])));
    } else if (donorSchool) {
      for (const [rune, record] of records)
        if (record.school === donorSchool) collect(record.name, record.effects, rune);
      choices.sort(([a], [b]) => a.localeCompare(b));
    } else {
      collect("Main", custom.effects);
      if (custom.when) collect("Follow-up", custom.payload);
    }
    if (!choices.length) return;
    // Rebuild both lists after a copy so a removed slot cannot be targeted.
    const slots = [];
    function destinations(name, effects, limit) {
      if (effects.length < limit) slots.push(["Add to " + name, effects, effects.length]);
      effects.forEach((e, i) => slots.push(["Replace " + name + " " + (i + 1) +
        " / " + effectName(e[0]), effects, i]));
    }
    destinations("main", custom.effects, effectsPerStage);
    if (custom.when) destinations("follow-up", custom.payload, effectsPerStage);
    const copy = document.createElement("button");
    let slot = slots.findIndex(([, effects, index]) => index === effects.length);
    let source = Math.max(0, choices.findIndex(c => c[2] === donorId));
    const actions = document.createElement("div");
    function refreshActions() {
      donorId = choices[source][2];
      actions.textContent = "";
      if (donorId) donorActions(actions, donorId);
    }
    const options = slots.map(([name], i) => [i, name]);
    if (slot < 0) options.unshift([-1, "Choose a slot to replace"]);
    control(row, "Effect to copy", source, choices.map(([name], i) => [i, name]),
      value => { source = Number(value); refreshActions(); }, false);
    let field = -1;
    function updateCopy() {
      const replace = slot >= 0 && slots[slot][1].length > slots[slot][2];
      copy.disabled = slot < 0 || (field >= 0 && !replace);
      copy.title = field >= 0 && !replace ? "Choose an existing effect to change one value." : "";
    }
    control(row, "Destination", slot, options,
      value => { slot = Number(value); updateCopy(); }, false);
    control(row, "Copy", field, [[-1,"Whole effect"],[0,"Effect type"],[1,"Magnitude"],[2,"Duration"]],
      value => { field = Number(value); updateCopy(); }, false);
    updateCopy();
    copy.textContent = "Copy effect";
    copy.onclick = () => {
      if (copy.disabled) return;
      const [, effects, index] = slots[slot];
      const selected = choices[source][1];
      const next = field < 0 ? [...selected] : [...effects[index]];
      if (field >= 0) next[field] = selected[field];
      if (!validEffect(next)) {
        status("Zero magnitude requires a duration-only effect with a positive duration.");
        return;
      }
      effects[index] = next;
      drawCustom();
    };
    row.appendChild(copy);
    if (donorSchool) {
      host.appendChild(actions);
      refreshActions();
    }
  }

  // Recipes contain plain values. They never depend on the copied parts.
  const recordParts = [
    {name:"Trajectory", slots:[1,2,3], describe:([speed,range,g]) =>
      speed + " m/s, " + range + " m, " + g + "% gravity"},
    {name:"Explosion", slots:[4,8,9], describe:([id,radius,damage]) =>
      library.explosions[id] + ", " + radius + " m, " + damage + " peak"},
    {name:"Fragments", slots:[5,6,7], describe:([count,angle,id]) =>
      count + " x " + library.projectiles[id] + ", " + angle + " deg"}
  ].map(part => ({...part, saved:new Map()}));

  function recordError(r) {
    const within = (i,lo,hi) => Number.isInteger(r[i]) && r[i] >= lo && r[i] <= hi;
    if (!Array.isArray(r) || r.length !== 10 || ![0,4,7].every(i => typeof r[i] === "string") ||
        !within(1,5,75) || !within(2,5,60) || !within(3,0,200) || !within(5,0,4) ||
        !within(6,0,90) || !within(8,0,8) || !within(9,0,100))
      return "Check projectile speed, range, gravity and impact values.";
    if (!library || !Object.hasOwn(library.projectiles,r[0]) ||
        (r[4] && !Object.hasOwn(library.explosions,r[4])) ||
        (r[7] && !Object.hasOwn(library.projectiles,r[7])))
      return "This recipe requires a missing component.";
    if (r[4] ? !r[8] : r[8] || r[9] || r[5]) return "Choose an explosion with a radius first.";
    if (r[5] ? !r[7] : r[6] || r[7]) return "Check fragment count, body and spread.";
    return "";
  }

  const motionLabels = ["Homing %","Pierce count","Orbit × 0.1 s","Wall bounces"];
  const motionLimits = [100,3,20,5];
  const savedImpacts = new Map();
  const savedProjectileParts = [...motionLabels,"Summon"].map(()=>new Map());
  function borrowMotion(row, values) {
    if (projectileFeatures.motion !== 1) return;
    values.forEach((v,i) => {
      if (v) importPart(row,"Borrow " + motionLabels[i] + " (" + v + ")",() => {
        custom.motion ||= [0,0,0,0];
        custom.motion[i]=v;
      });
    });
  }
  function projectileControls(host) {
    if (projectileFeatures.motion !== 1) return;
    const row=line(host), values=custom.motion || [0,0,0,0];
    motionLabels.forEach((label,i) => number(row,label,values,i,0,motionLimits[i],false,() => {
      if (values.some(Boolean)) custom.motion=values;
      else delete custom.motion;
    }));
    const options=Object.entries(projectileFeatures.summons).map(([key,cost]) =>
      [key,(records.get(key)?.name || key) + " (+" + pretty(cost) + ")"]).sort((a,b)=>a[1].localeCompare(b[1]));
    if (custom.summon && !Object.hasOwn(projectileFeatures.summons,custom.summon))
      options.unshift([custom.summon,"Unavailable summon"]);
    control(line(host),"Summon on first impact",custom.summon || "",[["","None"],...options],id=>{
      if (id) custom.summon=id;
      else delete custom.summon;
    });
    if (!projectileFeatures.impacts) return;
    const effects = Object.entries(projectileFeatures.impacts).sort().map(([id,cost]) =>
      [id,id.replace(/([a-z])([A-Z])/g,"$1 $2") + (duringFlight(id) ? " in flight" : "") + " (+" + pretty(cost) + ")"]);
    const impact = custom.impactShape;
    const group = line(host);
    control(group,"Flight or first impact",impact?.[0] || "",[["","None"],...effects],key=>{
      selectImpact(key ? [key,100,100] : null);
    });
    function tuneComponent(group,impact) {
      const extentLabel = ({Splitter:"Split angle %",ChaosBalls:"Scatter %",NeedleShower:"Needle spread %",Twining:"Pair radius %",RatSwarm:"Swarm size %",Embed:"Grind radius %",Cluster:"Cluster spread %",Portal:"Portal radius %",DragonBreath:"Cone width %",FlameLance:"Burst radius %",VineOrb:"Vine reach %",ColdSpiral:"Spiral radius %",Groundburst:"Terrain radius %",Mortar:"Apex height %",Meteorite:"Crater radius %",LobbingGrenade:"Launch angle %",ElectricOrb:"Pulse radius %",ElectricCharge:"Jump range %",ReflectEnergy:"Intercept radius %",Chain:"Link range %",Stun:"EM radius %",Irradiate:"Exposure radius %",ClusterBomb:"Spread %",Hydra:"Seek range %",Forking:"Spread %",Flail:"Chain length %",LightningOrb:"Arc reach %",Shadowphase:"Phase rate %",Shrinkwarp:"Range %",Ward:"Absorption %",Host:"Contact radius %",Liquid:"Splash speed %",Imbue:"Hit rate %",Dash:"Wake radius %"})[impact[0]] ||
        {Q:"Grab range %",U:"Reach %",b:"Reach %",D:"Range %",d:"Speed %"}[shapeMode(impact[0])] || "Radius %";
      number(group,extentLabel,impact,1,50,150);
      const secondary = ({Splitter:"Split distance",ChaosBalls:"Ball count",NeedleShower:"Needle count",Twining:"Twist rate",RatSwarm:"Swarm lifetime",Embed:"Embed duration",Cluster:"Fragment count",Portal:"Portal duration",DragonBreath:"Heat",FlameLance:"Combustion",VineOrb:"Constrict time",ColdSpiral:"Spin rate",Groundburst:"Burst energy",Mortar:"Splash radius",Meteorite:"Shard count",LobbingGrenade:"Fuse time",ElectricOrb:"Pulse rate",ElectricCharge:"Charge level",ReflectEnergy:"Field duration",Chain:"Link count",Stun:"EM damage",Irradiate:"Radiation dose",Bloom:"Fuel lifetime",ClusterBomb:"Fragment count",Hydra:"Head count",Forking:"Branch count",Saw:"Spin",LightningOrb:"Arc rate",MagmaOrb:"Pool duration",Flail:"Swing speed",Shadowphase:"Solid time",Shrinkwarp:"Speed",Wildmagic:"Mutation chance multiplier",ChargedRunes:"Charge rate",Host:"Pursuit",Spirally:"Spin rate",Liquid:"Splash radius",CatchProjectile:"Hold time",Amalgam:"Forge strength"})[impact[0]] ||
        projectileFeatures.units?.[impact[0]] || ({Y:"Soak",b:"Width",p:"Speed",D:"Hull",d:"Lifetime"}[shapeMode(impact[0])] || "Duration");
      number(group,secondary + " %",impact,2,50,150);
    }
    if (impact) tuneComponent(group,impact);
    const partners=pairPartners(impact?.[0]);
    if (partners.length) {
      const row=line(host);
      control(row,"Preset pairing",custom.paired?.[0] || "",[["","None"],
        ...partners.map(key=>[key,key+" (+"+pretty(projectileFeatures.impacts[key])+")"])],key=>{
          if (key) pairImpact(custom,[key,100,100]);
          else delete custom.paired;
        });
      if (custom.paired) {
        const labels={Shadowphase:["Phase rate %","Solid time %"],Cluster:["Cluster spread %","Fragment count %"],
          Ward:["Absorption %","Ward window %"],Mine:["Trigger radius %","Mine duration %"],
          Turret:["Turret range %","Turret hull %"],Field:["Field radius %","Field duration %"],
          Well:["Well radius %","Well duration %"],Repair:["Repair radius %","Repair duration %"],
          Bloom:["Bloom radius %","Fuel lifetime %"],Storm:["Storm radius %","Storm duration %"],
          Cloak:["Cloak radius %","Cloak duration %"],SlowTime:["Time radius %","Time duration %"],Imbue:["Hit rate %","Coating duration %"],
          Slam:["Grab range %","Hold duration %"],Restrain:["Grab range %","Hold duration %"],
          Chain:["Link range %","Link count %"],Liquid:["Splash speed %","Splash radius %"]}[custom.paired[0]] ||
          (projectileFeatures.units?.[custom.paired[0]] ? ["Radius %",projectileFeatures.units[custom.paired[0]]+" %"] : null);
        if (labels) labels.forEach((label,i)=>number(row,label,custom.paired,i+1,50,150));
      }
    }
    if (!projectileFeatures.contacts?.length) return;
    const extra = custom.contacts || [];
    for (let i=0; i<Math.min(2,extra.length+1); ++i) {
      const row=line(host), current=extra[i];
      const choices=effects.filter(([key])=>projectileFeatures.contacts.includes(key) &&
        key!==impact?.[0] && !custom.mix?.some(c=>c[0]===key) && !extra.some(([id],j)=>j!==i && key===id));
      control(row,"Additional impact " + (i+1),current?.[0] || "",[["","None"],...choices],key=>{
        if (key) extra[i]=[key,100,100];
        else extra.splice(i,1);
        if (extra.length) custom.contacts=extra;
        else delete custom.contacts;
      });
      if (current) {
        const key=current[0];
        number(row,["Push","Pull","Pulse","Beam"].includes(key) ? "Reach %" : "Radius %",current,1,50,150);
        const label=({Push:"Width",Pull:"Width",Beam:"Width",Pulse:"Speed",Stun:"EM dose",Irradiate:"Dose",
          ElectricCharge:"Strength",Wildmagic:"Mutation chance"})[key] || "Duration";
        number(row,label+" %",current,2,50,150);
      }
    }
    // Free composition is independent of the legacy preset and contact shortcuts.
    if (!projectileFeatures.mix || !impact) return;
    const mix=custom.mix || [];
    for (let i=0; i<=mix.length; ++i) {
      const current=mix[i];
      const choices=effects.filter(([key])=>current?.[0]===key || canMix(custom,key));
      if (!choices.length) break;
      const row=line(host);
      control(row,current ? "Added component "+(i+1) : "Add any component",current?.[0] || "",
        [["",current ? "Remove" : "Choose behavior"],...choices],key=>{
          if (key) mix[i]=[key,100,100];
          else mix.splice(i,1);
          if (mix.length) custom.mix=mix;
          else delete custom.mix;
        });
      if (current) tuneComponent(row,current);
    }
  }
  function recordPicker(host, r) {
    const row = line(host);
    componentAction(row, "Copy projectile parts", () => {
      const error = recordError(r);
      if (error) return status(error);
      const copied = [];
      for (const part of recordParts) {
        const values = part.slots.map(i => r[i]);
        if (!values[0]) continue;
        rememberPart(part.saved,values,values);
        copied.push(part.name);
      }
      if (projectileFeatures.motion === 1) {
        if (custom.paired) {
          rememberPart(savedImpacts,custom.paired,[...custom.paired]);
          copied.push(custom.paired[0]);
        }
        for (const extra of [...(custom.mix || []),...(custom.contacts || [])]) {
          rememberPart(savedImpacts,extra,[...extra]);
          copied.push(extra[0]);
        }
        if (custom.impactShape && Object.hasOwn(projectileFeatures.impacts || {},custom.impactShape[0])) {
          rememberPart(savedImpacts,custom.impactShape,[...custom.impactShape]);
          copied.push("Impact behavior");
        }
        [...(custom.motion || [0,0,0,0]),custom.summon].forEach((value,i)=>{
          if (!value) return;
          rememberPart(savedProjectileParts[i],[value],value);
          copied.push(motionLabels[i] || "Summon");
        });
      }
      saveParts(copied.join(", "));
    });
    const impacts = [...savedImpacts].filter(([,v]) => Object.hasOwn(projectileFeatures.impacts || {},v[0]));
    if (impacts.length) control(row,"Reuse Impact","",[["","Keep current"],
      ...impacts.map(([key,[id,r,s]])=>[key,id + " (" + r + "% / " + s + "%)"])],key=>{
      if (savedImpacts.has(key)) selectImpact(savedImpacts.get(key));
    });
    const additions=impacts.filter(([,v])=>canMix(custom,v[0]));
    if (additions.length) control(row,"Add saved component","",[["","Choose component"],
      ...additions.map(([key,[id,r,s]])=>[key,id+" ("+r+"% / "+s+"%)"])],key=>{
      const v=savedImpacts.get(key);
      if (v && canMix(custom,v[0])) (custom.mix ||= []).push([...v]);
    });
    const compatible=impacts.filter(([,v])=>pairPartners(custom.impactShape?.[0]).includes(v[0]));
    if (compatible.length) control(row,"Reuse paired behavior","",[["","Keep current"],
      ...compatible.map(([key,[id,r,s]])=>[key,id+" ("+r+"% / "+s+"%)"])],key=>{
      if (savedImpacts.has(key)) pairImpact(custom,savedImpacts.get(key));
    });
    if (projectileFeatures.motion === 1) savedProjectileParts.forEach((list,i)=>{
      const choices=[["","Keep current"]];
      for (const [key,value] of list) {
        if (i===4 && !Object.hasOwn(projectileFeatures.summons,value)) continue;
        choices.push([key,i===4 ? records.get(value)?.name || value : String(value)]);
      }
      if (choices.length<2) return;
      control(row,"Reuse " + (motionLabels[i] || "Summon"),"",choices,key=>{
        if (!list.has(key)) return;
        if (i===4) custom.summon=list.get(key);
        else {
          custom.motion ||= [0,0,0,0];
          custom.motion[i]=list.get(key);
        }
      });
    });
    for (const part of recordParts) {
      const options = [["", "Keep current"]];
      for (const [key, values] of part.saved) {
        const next = [...r];
        part.slots.forEach((slot,i) => { next[slot] = values[i]; });
        if (!recordError(next)) options.push([key, part.describe(values)]);
      }
      if (options.length > 1) control(row, "Reuse " + part.name, "", options, key => {
        const values = part.saved.get(key);
        if (!values) return;
        const next = [...r];
        part.slots.forEach((slot,i) => { next[slot] = values[i]; });
        const error = recordError(next);
        if (error) return status(error);
        custom.record = next;
        status("Applied " + part.name + ". Other components were kept.");
      });
    }
  }

  // Separate snapshots keep conditions independent of fields and effects.
  const triggerParts = {conditions:new Map(), deliveries:new Map(), effects:new Map()};
  function triggerLabel([kind,delay,repeats,threshold,energy]) {
    const label = [events[kind]];
    if ([4,5].includes(kind)) label.push(delay / 10 + " s");
    if ([5,8].includes(kind)) label.push(repeats + "x");
    if ([6,14].includes(kind)) label.push("below " + threshold + "%");
    if ([8,9,10,12,13].includes(kind)) label.push("threshold " + threshold);
    label.push(energy + "% energy");
    return label.join(", ");
  }
  // Tags are inferred from the delivery and its own effect list.
  let passiveProgress="";
  const passiveRanks=new Map();
  function updatePassiveRanks(columns) {
    const next=columns.join(",");
    if (next===passiveProgress) return false;
    passiveProgress=next;
    passiveRanks.clear();
    for (const pair of columns.slice(2)) {
      const [id,n]=pair.split("=");
      const rank=Number(n),limit=Number(columns[id==="Venom" ? 1 : 0]);
      if (id && Number.isSafeInteger(rank) && Number.isSafeInteger(limit) && rank>=0 && rank<=limit)
        passiveRanks.set(id,rank ? " [Rank "+rank+"/"+limit+"]" : " [Disabled]");
    }
    return true;
  }
  function passiveRows(spec) {
    const key=spec.when && spec.fieldTune ? spec.target : spec.knife ? "Knife" : spec.field || spec.shape ||
      spec.impactShape?.[0] || (spec.record?.[0]?.startsWith("Arc_Proj_Imported_d2_fx_akn_") ? "Knife" : "");
    const tag=spec.when && spec.fieldTune ? key : spec.record?.[0]?.startsWith("Arc_Proj_Imported_d2_fx_cm_")
      ? "Cosmic" : spec.delivery==="self" ? "CosmicSelf" : key;
    const chain=chainChoice(spec) || chainParts[spec.record?.[0]?.split("Arc_Proj_Imported_d2_fx_chm_")[1]];
    const useChain=chain && !spec.fieldTune && !spec.knife && tag!=="Cosmic" && spec.delivery==="aimed";
    return projectileFeatures.passives?.[useChain ? chain : tag] || [];
  }
  function chosenPassives(spec) {
    return passiveRows(spec).filter(([id])=>Array.isArray(spec.passives) && spec.passives.includes(id));
  }
  function normalizePassives(spec) {
    const ids=chosenPassives(spec).map(row=>row[0]);
    if (ids.length) spec.passives=ids;
    else delete spec.passives;
  }
  function passiveCost(spec) {
    return chosenPassives(spec).reduce((sum,row)=>sum+row[3],0);
  }
  const pressureArt = {
    TuskFarChargeAmp: ["ctk_spirit_boar_idle", "+2 range."],
    TuskMomentumBuildAmp: ["ctk_spirit_boar_idle", "+8% damage and 1 extra Momentum."],
    TuskHeavyTusksAmp: ["ctk_spirit_boar_idle", "+1 knockback, and knocked-back enemies take 20% more collision damage."],
    TuskGoreAmp: ["ctk_spirit_boar_idle", "Applies 1 Gored and bleeding."],
    TuskCinderTusksAmp: ["ctk_spirit_boar_idle", "Convert pressure into a four-second Cinder burn."],
    TuskRunUpAmp: ["ctk_spirit_boar_idle", "More damage the further you travel before you hit."],
    TuskAllocBoarAmp: ["ctk_spirit_boar_idle", "Recruit a Spirit Boar on the first hit. Up to four active Spirit Boars."],
    TuskHerdPressureAmp: ["ctk_spirit_boar_idle", "More damage for every Spirit Boar nearby, and +5% damage."],
    TuskOverrunAmp: ["ctk_spirit_boar_idle", "Trade pressure damage for Momentum. Overrides Cinder Tusks."],
    StormCinderReachAmp: ["wm_boltstreak", "Extend storm reach by two metres."],
    StormBankedCoalsAmp: ["wm_clear", "Recover two oxygen after placing the storm."],
    StormSearingHeatAmp: ["wm_corona", "Ignite the target for seven seconds."],
    StormWiderStormAmp: ["wm_eyewall", "Extend the storm radius by one metre."],
    StormLingeringStormAmp: ["wm_fogbank", "Extend the storm by two seconds."],
    StormSmolderingAmp: ["wm_dropglint", "Convert half of instant Contact and Arc damage to Cinders. Twenty stacks erupt."],
    StormEmberFuryAmp: ["wm_boltheavy", "Deals 20% more damage to burning targets."],
    StormAshtoBreathAmp: ["wm_cloudglow", "Consume remaining Cinder burn to heal."],
    StormQuickenedStormAmp: ["wm_forks", "Reduce time between storm pulses by 20%."],
    StormPyroclasmAmp: ["wm_corona", "Add half your effective rank in damage over the field budget."],
    AcidCorrosiveCoatingAmp: ["acd_pits", "Add melting acid and an extra Corrosion stack. Each stack lowers armor against pressure by two."],
    AcidFumingMixtureAmp: ["acd_fumes", "Add a separate poison exposure of two per second for four seconds."],
    AcidUnleashCatalysisAmp: ["acd_glints", "Deal 2 extra damage per Catalysis stack on the caster."],
    AcidCatalystAmp: ["acd_bubblepool", "Turn half the hit into Corrosion stacks."],
    AcidVolatileCatalystAmp: ["acd_sludgepool", "Consume existing Corrosion for a shove, then apply fresh stacks."],
    AcidRunawayReactionAmp: ["acd_pits", "Spend existing Corrosion to increase vulnerability."],
    AcidNeutralizingSaltsAmp: ["acd_wardglass", "Gain four acid resistance while the delivery is active."],
    AcidResidualPoolAmp: ["acd_bubblepool", "Leave 3 short-lived acid puddles at the impact."],
    AcidLungBurnAmp: ["acd_fumes", "Drain four oxygen."],
    AcidAcidarasBrandAmp: ["acd_glints", "Lower acid resistance by 60% for ten seconds. Convert 60% of melt damage into Rime."],
    AcidAquaRegiaAmp: ["acd_sludgepool", "Increase reach by one metre and apply two extra Corrosion stacks."],
    AcidFleshSolventAmp: ["acd_wardglass", "Consume open pressure cuts and heal a quarter of one bleed tick."],
    AcidAlkaliCrashAmp: ["acd_bubblepool", "Spend remaining Fume Kiss or Fuming Mixture poison in one hit."],
    AcidOleumAmp: ["acd_fumes", "Extend melting and venom constructs by three seconds."],
    AcidFumeKissAmp: ["acd_fumes", "A whiff of poison on the acid hit."],
    AcidEtchReachAmp: ["acd_glints", "The jet stretches. +1 range."],
    AcidStingAmp: ["acd_fumes", "Drain two oxygen."],
    AcidQuickPourAmp: ["acd_glints", "Shorten water and acid delivery time or pulse intervals by 15%, or reduce the initial summon delay."],
    AcidSplashbackAmp: ["acd_sludgepool", "The jet kicks the target back 1 tile."],
    AcidDripAmp: ["acd_bubblepool", "Extend melting and venom constructs by one second."],
    AcidDiluteAmp: ["acd_wardglass", "Recover one oxygen on cast."],
    AcidMagicMastery: ["acd_glints", "Gain 10% acid power, reach, aim tolerance, Catalysis duration and ward strength."],
    AcidChainReaction: ["acd_fumes", "On death, pass remaining fume or spray poison to one visible hostile within 6 m."],
    AcidCatalyticBurst: ["acd_glints", "30% chance to launch an extra acid dart on contact."],
    AcidLingeringCorrosion: ["acd_sludgepool", "Double melting, silence, ward and sustained field time. Neutralize blocks new fumes for 2 seconds."],
    AcidCorrosiveExposure: ["acd_pits", "Pierce 10 points of acid resistance."],
    AcidTissueDegradation: ["acd_fumes", "Add 0.5 damage per open pressure cut before consumption."],
    AcidCorrosivePrimer: ["acd_bubblepool", "25% chance to add another layer of melting Corrosion."],
    AcidLabSafety: ["acd_wardglass", "While deployed, resist 20% acid and heal 10% of acid damage taken."],
    AcidChemicalRecycling: ["acd_wardglass", "Recover 6 oxygen per Corrosion layer consumed and refund 10% of base field essence on deployment."],
    AcidCatalyticWake: ["acd_glints", "15% chance to gain an extra Catalysis stack."],
    AcidaraReagent: ["acd_pits", "Gain 12% acid damage and pierce 15 points of acid resistance."],
    AcidWeakUnleashAmp: ["acd_glints", "Deal 1 extra damage per stack"],
    HydroPinprickBleedAmp: ["hyd_streak", "Trade 33% of base pressure for cuts based on damage dealt."],
    HydroDewfallAmp: ["hyd_drop", "Apply one extra Soak stack."],
    HydroWaterPowerAmp: ["hyd_burst", "Add half your effective rank as physical pressure."],
    HydroHydraulicLacerationAmp: ["hyd_streak", "Open two cuts and pierce with Water Bolt."],
    HydroSoakedGroundAmp: ["hyd_ripple", "Apply two extra Soak stacks for lightning and pressure."],
    HydroCrushingCurrentAmp: ["hyd_wavefront", "Shove and gain two pressure per wet stack."],
    HydroSaturationBurstAmp: ["hyd_burst", "Gain two pressure per wet stack, including rain."],
    HydroUndertowSupportAmp: ["hyd_swirl", "Pull with two units of force."],
    HydroFlowSwapAmp: ["hyd_spray", "Carry the water payload to two nearby visible foes per cast."],
    HydroMistguardAmp: ["hyd_mist", "Recover up to five more health after a hit while warded."],
    HydroHydrostaticSustainAmp: ["hyd_drop", "Extend the field or summon by one second."],
    HydroTidalExpansionAmp: ["hyd_ripple", "Expand the affected area by one metre."],
    HydroBrineThornsAmp: ["hyd_brine", "Return six physical pressure on ward retaliation."],
    HydroRiptideDetonationAmp: ["hyd_burst", "Spend wet stacks for a stronger one-second dazzle."],
    HydroMaelstromSocketAmp: ["hyd_swirl", "Pull with three units of force and widen the area."],
    HydroLightPullAmp: ["hyd_swirl", "Pull with one unit of force."],
    HydroSprayAmp: ["hyd_spray", "Push with one unit of force."],
    HydroRivuletAmp: ["hyd_streak", "Extend reach by one metre."],
    HydroEddyAmp: ["hyd_spray", "Carry the water payload to one nearby visible foe per cast."],
    HydroSlowCurrentAmp: ["hyd_wavefront", "Shorten the delivery by 0.1 seconds."],
    HydroSoakLingerAmp: ["hyd_mist", "Extend Soak and water constructs by one second."],
    HydroTricklePowerAmp: ["hyd_drop", "Add 0.15 pressure per effective rank."],
    BaroShearEdgeAmp: ["brm_crescent", "Add a shove to the air strike."],
    BaroWallCollisionAmp: ["brm_grit", "Add 20% pressure on a detected wall or body slam."],
    BaroLightCollisionAmp: ["brm_grit", "Add 10% pressure on a detected wall or body slam."],
    BaroUnleashMomentumAmp: ["brm_momentumsigil", "Gain 5% pressure per Momentum stack."],
    BaroShearTickAmp: ["brm_shearsigil", "Add Shear and stir spray on wet targets."],
    BaroSustainedCellAmp: ["brm_calmband", "Extend the cell or construct by two seconds."],
    BaroLingerDraftAmp: ["brm_billow", "Extend the wind field by one second."],
    BaroGaleReachAmp: ["brm_streaks", "Extend reach by two metres."],
    BaroDraftReachAmp: ["brm_streaks", "Extend reach by one metre."],
    BaroQuickCutAmp: ["brm_crescent", "Shorten delivery by 0.1 seconds."],
    BaroMomentumSparkAmp: ["brm_momentumsigil", "Add Momentum and reinforce active Shear."],
    BaroLightPierceAmp: ["brm_rake", "Pierce one additional target."],
    BaroCollapseShearAmp: ["brm_shearsigil", "Open two cuts per Shear stack."],
    BaroOverpressureAmp: ["brm_galering", "Increase physical air pressure by 20%."],
    BaroOverbreezeAmp: ["brm_shearwake", "Add knockback to air strikes."],
    BaroPierceWindsAmp: ["brm_rake", "Pierce two additional targets."],
  };
  const spellModNotes = {
    VdmMastery:"Increase direct field damage by 10%.",
    VdmResonance:"Add two field power and two percentage points to the critical roll.",
    VdmHunger:"Recover six oxygen if the poisoned victim dies within two seconds.",
    VdmDetonation:"Field criticals add three seconds of decay. Base critical chance is 5%.",
    VdmVigil:"For ten seconds gain 20 poison and 15 magic resistance.",
    VdmEthereal:"For ten seconds gain 25 frost, 15 magic and 15 poison resistance.",
    VdmStep:"Gain ten movement speed for three seconds.",
    VdmWard:"Caps share their poison ward with you on arrival and expiry within two metres.",
    VdmAscend:"Raise poison resistance by 100 for ten seconds.",
    VdmDeath:"Convert direct damage to Arc and amplify subsequent Void hits by 30% for six seconds.",
    VdmOver:"Gain 25% damage and two strain. Strain delays closing. Ten strain erupts around you.",
    VdmPressure:"Convert direct damage to Arc and expose targets to 10% extra Void damage for six seconds.",
    SgmVascular:"40% chance of a second bleed pulse.",
    SgmIntense:"Increase bleed damage by 15%.",
    SgmRebound:"Restore two oxygen on bleed consumption and four on pressure release.",
    SgmTap:"Add four bleed and 30% of direct power as bleed.",
    SgmHeart:"Stagger the victim for one second.",
    SgmSiphon:"Recover 4% of direct health loss.",
    SgmFeedback:"1% chance for bleeding victims to suffer another direct hit.",
    SgmCascade:"25% stronger bleed and five oxygen on direct bleeding kills.",
    SgmFortitude:"Below half health gain resistance and recover health over time.",
    SgmPact:"50% chance of a secondary Pressure Spike missile.",
    SgmMastery:"10% more direct blood power.",
    SgmOrgan:"Expose victims to 15% stronger blood strikes for six seconds.",
    SgmChain:"Two extra blood missiles and one bleed plus 30% of power.",
    SgmExecute:"10% more damage below half health and 10% chance of double power.",
    SgmWeave:"Gain six elemental resistance for six seconds.",
    SgmPierce:"Add half power as bleed and send a missile beyond the impact.",
    SgmThrombus:"Suppress movement for three seconds.",
    SgmBurst:"Spend pressure for three extra damage per stack.",
    SgmTick:"Build one extra pressure.",
    SgmCut:"Add six bleed.",
    SgmLeech:"Leech 2% of direct health loss.",
    SgmShallow:"5% stronger hits below half health.",
    SgmReach:"Extend blood missile search and contact reach by one metre.",
    SgmLinger:"Expand the impact by one metre.",
    SgmJump:"One extra missile. Convert 70% of power into wounds and add 20% as bleed.",
    SgmAscension:"Each impact builds 3% power for six seconds up to ten stacks. Extend blood constructs and ward by twelve seconds.",
    SgmTrickle:"Recover three oxygen and one health on impact.",
    WindMomentumOverflow:"Recover three oxygen when Wind Lance spends Momentum.",
    WindTurbulenceField:"Slow struck enemies by ten percent for two seconds.",
    WindShearReflex:"Return five percent of weapon damage as health and inflict Shear on the attacker.",
    WindPressurePulse:"Add a short shove to wind hits.",
    WindCycloneHeart:"Five percent extra pressure strike chance and faster Jetstream or Zephyr Step.",
    WindDraftShield:"Recover five percent of incoming weapon damage during this aura.",
    WindShearResonance:"Two percent more pressure per existing Shear stack.",
    WindMomentumSurge:"Gain two percent dash speed per Momentum stack on your strongest recent wind target.",
    AsmAnalysis:"Expose hit targets and slow them for three seconds.",
    AsmRecovery:"Recover one oxygen and one health on cast.",
    AsmGlide:"Refund two oxygen on a movement spell.",
    AsmEcho:"Eight percent chance of one repeat with fatigue.",
    AsmNexus:"Extra swarm slot, stronger frost and a 15% Riftchain arc.",
    AsmInsight:"Increase wisp attack power by half.",
    AsmEmpower:"Ten percent extra power per active wisp, up to five.",
    AsmPerception:"Flash visible foes and friendly wisps within 22 metres.",
    AsmStorm:"Prefer a Flux StormWisp body for this wisp. First equipped type in list order wins.",
    AsmDoll:"Prefer a Flux AnimatedConstruct body for this wisp. First equipped type in list order wins.",
    AsmAir:"Prefer a Flux ScoutWisp body for this wisp. First equipped type in list order wins.",
    AsmArmor:"Prefer a Flux DeathKnight body for this wisp. First equipped type in list order wins.",
    AsmIron:"Prefer a Flux GraniteGolem body for this wisp. First equipped type in list order wins.",
    AsmChain:"Prefer a Flux SkeletonWarrior body for this wisp. First equipped type in list order wins.",
    AsmBone:"Prefer a Flux BoneGolem body for this wisp. First equipped type in list order wins.",
    AsmScale:"Prefer a Flux CrystalSkeleton body for this wisp. First equipped type in list order wins.",
    AsmFire:"Prefer a Flux FireElemental body for this wisp. First equipped type in list order wins.",
    AsmEarth:"Prefer a Flux StoneGolem body for this wisp. First equipped type in list order wins.",
    AsmFriend:"Prefer a Flux PrismaticWisp body for this wisp. First equipped type in list order wins.",
    AsmPixie:"Prefer a Flux LightningChargedDragonfly body for this wisp. First equipped type in list order wins.",
    AsmFlame:"Wisps ignite opponents.",
    AsmWind:"Wisps slow opponents.",
    AsmThunder:"Wisps dazzle opponents.",
    AsmStone:"Wisps push opponents away.",
    ABAstralCharge:"Astral hits, lenses and infusions add one charge. Three release an Astral Wisp missile.",
    ABArcaneCharge:"Gain a charge on electric hits or matching infusions. Three charges in two seconds launch a missile.",
    ABFrostCharge:"Gain a charge on cold hits or matching infusions. Three charges in two seconds launch a missile.",
    ABVoidCharge:"Gain a charge on void hits or matching infusions. Three charges in two seconds launch a missile.",
    CstFlesh:"Gain 25 fire resistance for five seconds on weather contact.",
    CstFeed:"Increase burn stacks by 20% rounded up.",
    CstKindling:"Add 10% of weather damage as burn stacks.",
    CstMeteor:"Release a falling ember barrage at twenty stacks.",
    CstMastery:"Deal an extra 10% of weather damage on contact.",
    CstSpread:"Add one cinder per weather damage contact.",
    CstHeart:"Heal for 20% of direct damage against burning targets.",
    SgmReserve:"Recover two oxygen on impact.",
    VdmSpread:"Send two extra guided spores from impact. Add one poison.",
    VdmAffinity:"10% more immediate Void field and closing poison damage.",
    VdmEmpowered:"Caps gain one poison damage per nearby cap you own.",
    VdmPower:"Bursts gain two damage plus one for each nearby cap.",
    VdmMend:"Each burst has a 35% chance to heal you for 6 within 2 m.",
    VdmSurge:"Raise three extra caps, up to ten per owner.",
    VdmReaction:"Closing bursts have a 50% chance to prime your caps within 3 m.",
    VdmEternal:"12% chance to raise two 80-second caps. Ten-second recovery.",
    VdmFeed:"Convert half the field's direct power into Death Cap stacks.",
    VdmChoir:"One stack per cast. Nearby caps increase direct field power.",
    ...Object.fromEntries([1,2,3,4,5].map(i=>["VdmLife"+i,"Add 2.5 seconds to ordinary cap life before duration scaling."])),

    ChmWeapon:"Armed hits gain a Link and have a 5% chance to deal bonus weapon damage.",
    ChmUnbroken:"Shattering restores 10 O2. Chain bonus kills restore 10% of maximum O2.",
    ChmCrush:"20% extra impact damage on shoves, grapples and swaps.",
    ChmLight:"Restore 2 O2 on launch.",
    ChmWeighted:"Shove struck enemies away from you.",
    ChmSpectral:"Turn instant Contact into Arc damage and double the mastery bonus.",
    ChmForged:"Turn instant Arc into Contact and use equipped weapon damage for the bonus.",
    ChmDrain:"Recover 4% of estimated chain damage as health.",
    ChmLong:"Add 2 m to missile reach, up to 60 m.",
    ChmQuick:"Add 10 to missile speed, up to 75.",
    ChmForge:"Trade half of direct damage for Shackled stacks.",
    ChmMomentum:"Gain one Link and recover one Essence on launch.",
    ChmSoul:"Gain a Link and use full homing. Cover still blocks missiles.",
    ChmLock:"Knock down, briefly pin and add two shackles for 20% less direct damage.",
    ChmLattice:"Two extra branches, wider cage and anchor, 10% more direct damage.",
    VdmEcho:"8% chance to repeat the closing hit.",
    VdmFlesh:"15% stronger closing poison.",
    VdmTempo:"Close 25% sooner and recover one Essence.",
    VdmReach:"Expand the field by one metre before scaling.",
    VdmConverge:"Widen the field and convert half of direct damage into corrosion.",
    TuskRooting:"Add Momentum on a successful attack.",
    TuskHide:"Spirit, dire and exploding boars ignite targets.",
    TuskEndless:"Call a spirit boar on Rampage (50%), Gore Burst (30%) or Detonate Herd (60%)."
  };
  function passiveControls(host) {
    normalizePassives(custom);
    let row;
    passiveRows(custom).forEach(([id,label,tag,price],i)=>{
      if (!(i%2)) row=line(host);
      const fieldLabel=control(row,tag+" / "+label+" (+"+price+")"+(passiveRanks.get(id)||""),custom.passives?.includes(id)?"1":"0",
        [["0","Off"],["1","On"]],v=>{
          const ids=new Set(custom.passives);
          if (v==="1") {
            // One displacement tier per axis and one trigger per echo.
            for (const family of [
              ["ChmSpectral","ChmForged"],
              ["CosmicMoltenDescentAmp","CosmicAstralInfusionAmp","CosmicCryoCometAmp","CosmicThunderstrikeAmp","CosmicVoidfallAmp"],
              ["AstralChargeAmp","AstralCharge5Amp","AstralBackstepAmp"],
              ["AstralSidestepAmp","AstralSidestep2Amp","AstralSidestep3Amp","AstralSidestep4Amp"],
              ["AstralChallengerIAmp","AstralChallengerIIAmp"],
              ["AstralEchoAmp","AstralOverdrawnAmp"]
            ]) if (family.includes(id)) family.forEach(other=>ids.delete(other));
            ids.add(id);
          } else ids.delete(id);
          custom.passives=[...ids];
          normalizePassives(custom);
        });
      if (spellModNotes[id] && fieldLabel) {
        fieldLabel.title=spellModNotes[id];
        const detail=document.createElement("small");
        detail.textContent=spellModNotes[id];
        detail.style.cssText="display:block;white-space:normal;line-height:1.25;color:#b6dce7";
        fieldLabel.appendChild(detail);
      }
      if (pressureArt[id] && fieldLabel) {
        const [art,description]=pressureArt[id];
        const icon=document.createElement("img");
        icon.src="pressure/"+art+".png";
        icon.alt="";
        icon.width=icon.height=24;
        icon.style.cssText="vertical-align:middle;margin-right:6px;object-fit:contain";
        fieldLabel.insertBefore(icon,fieldLabel.firstChild);
        fieldLabel.title=description;
        const detail=document.createElement("small");
        detail.textContent=(id.startsWith("Acid") ? "Adds melting acid. " : "")+description;
        detail.style.cssText="display:block;white-space:normal;line-height:1.25;color:#b6dce7";
        fieldLabel.appendChild(detail);
      }
    });
  }
  const venomSummons = new Set(["VenomThornBloom","VenomGasSpore","VenomWitherbloom","VenomLarvaBrood","VenomItchSwarm","VenomSerpentGuard","VenomBogToads","VenomVenomHulk"]);
  function venomTags(spec) {
    const field=spec.field || (spec.when && spec.fieldTune && spec.target);
    if (!venomSummons.has(field)) return 0;
    const effects=spec.field ? spec.effects : spec.payload;
    const poison=effects?.[0]==="Arc_MGEF_Decay" || effects?.some(e=>e?.[0]==="Arc_MGEF_Decay");
    return poison ? 3 : 1;
  }
  function venomCost(spec) {
    const mods=(spec.venomMods || 0)&venomTags(spec);
    return (mods&1 ? 14 : 0)+(mods&2 ? 25 : 0);
  }
  function venomControls(host) {
    const tags=venomTags(custom);
    if (custom.venomMods) custom.venomMods&=tags;
    if (!custom.venomMods) delete custom.venomMods;
    if (!tags) return;
    const row=line(host);
    row.title="Toxic Blood guards the caster while the summon lasts. Blight Mastery boosts only Decay. Matching buffs use the stronger rank.";
    for (const [bit,label] of [[1,"Venom summon / Toxic Blood (+14)"],[2,"Poison / Blight Mastery (+25)"]]) {
      if (tags&bit) control(row,label+(passiveRanks.get("Venom")||""),String((custom.venomMods&bit) ? 1 : 0),[["0","Off"],["1","On"]],v=>{
        const mask=custom.venomMods || 0;
        custom.venomMods=v==="1" ? mask|bit : mask&~bit;
      });
    }
  }
  const deliveryLabel = ([target,tune,mods,both]) => tune ? partName(target) + " / " + tune[1] +
    "% radius, " + tune[2] + "% lifetime" + (Array.isArray(mods) ? " / "+mods.join(", ")+(both&1 ? " / Toxic Blood" : "")+(both&2 ? " / Blight Mastery" : "") : (mods&1 ? " / Toxic Blood" : "") + (mods&2 ? " / Blight Mastery" : "")) : partName(target);
  const payloadLabel = payload => payload.map(([id,m,t]) =>
    effectName(id) + " (" + m + ", " + (t ? t + " s" : "instant") + ")").join(" + ");

  // A Conduit bolt uses relative modifiers, unlike an aimed record's
  // absolute speed and reach. Only the impact tuple is shared with hitscan.
  const motionParts = [
    {name:"Volley", limits:[[1,6],[1,4],[0,200]],
      read:(m,t,f) => [m[0],t.volley || 1,f[0]],
      write:(m,t,f,v) => { [m[0],t.volley,f[0]] = v; },
      label:([n,v,s]) => n + " bolts x " + v + " shards, " + s + "% spread"},
    {name:"Motion", limits:[[25,250],[25,300],[25,175],[0,100]],
      read:(m,t,f) => [m[3],m[4],t.range,f[1]],
      write:(m,t,f,v) => { [m[3],m[4],t.range,f[1]] = v; },
      label:([s,z,r,p]) => s + "% speed, " + z + "% size, " + r + "% range, " + p + "% spiral"},
    {name:"Targeting", limits:[[0,5],[0,100],[0,3]],
      read:(m,t,f) => [m[1],m[2],f[2]],
      write:(m,t,f,v) => { [m[1],m[2],f[2]] = v; },
      label:([b,s,r]) => b + " bounces, " + s + "% seek, " + r + " ricochets"},
    {name:"Impact", hitscan:true, limits:[[0,8],[0,8]],
      read:(m,t) => t.blast || [0,0],
      write:(m,t,f,v) => { t.blast = v[0] ? [...v] : null; },
      label:([r,n]) => r ? r + " m, up to " + n + " targets" : "Direct hit"},
    {name:"Material charge", limits:[[0,100]],
      read:(m,t) => [t.containment],
      write:(m,t,f,v) => { t.containment = v[0]; },
      label:([c]) => c + "% charge"}
  ].map(part => ({...part,saved:new Map()}));

  function validMotion(part, values) {
    return Array.isArray(values) && values.length === part.limits.length &&
      part.limits.every(([lo,hi],i) => Number.isInteger(values[i]) && values[i] >= lo && values[i] <= hi) &&
      (!part.hitscan || !!values[0] === !!values[1]) &&
      (part.name !== "Volley" || values[0]*values[1] > 1 || values[2] === 100);
  }

  function writeMotion(part,values) {
    const flight = [...(custom.flight || [100,0,0])];
    custom.traits ||= defaultTraits();
    part.write(custom.mod,custom.traits,flight,values);
    if (flight[0] !== 100 || flight[1] || flight[2]) custom.flight = flight;
    else delete custom.flight;
  }
  function motionPicker(host, route) {
    const parts = motionParts.filter(p => route === "touch" || p.hitscan);
    const row = line(host);
    componentAction(row, route === "touch" ? "Copy bolt parts" : "Copy impact", () => {
      const error = customRecipeError(customRecipe());
      if (error) return status(error);
      for (const p of parts) {
        const v = p.read(custom.mod,custom.traits || defaultTraits(),custom.flight || [100,0,0]);
        if (validMotion(p,v)) rememberPart(p.saved,v,p.label(v));
      }
      saveParts(parts.map(p => p.name).join(", "));
    });
    const choices = [];
    for (const p of parts) for (const [key,label] of p.saved)
      choices.push({part:p,key,label:p.name + " / " + label});
    if (!choices.length) return;
    control(row, "Reuse part", "", [["","Keep current"], ...choices.map((c,i) => [i,c.label])], value => {
      if (value === "") return;
      const {part,key,label} = choices[Number(value)];
      const before = custom;
      custom = {...before,mod:[...before.mod],traits:{...(before.traits || defaultTraits())}};
      writeMotion(part,JSON.parse(key));
      const error = customRecipeError(customRecipe());
      if (error) custom = before;
      status(error || "Applied " + label);
    });
  }

  // UI-local preferences, not a character inventory. Persist only tuples
  // and rebuild the display strings from the active catalog.
  const partsKey = "arendeth.arcane-conduit.grid.parts.v1";
  const partLists = [...recordParts.map(p => p.saved), ...Object.values(triggerParts),
    ...motionParts.map(p => p.saved), ...savedProjectileParts,savedImpacts];
  // One copy of each impact and trigger delivery already exceeds 64.
  const partLimit = list => list === triggerParts.deliveries ? 256 : list === savedImpacts ? 128 : 64;
  function rememberPart(list,values,label) {
    const key = JSON.stringify(values);
    list.delete(key);
    list.set(key,label);
    if (list.size > partLimit(list)) list.delete(list.keys().next().value);
  }
  function restoreParts() {
    let groups;
    try {
      const raw = window.localStorage.getItem(partsKey);
      if (!raw || raw.length > 512 * 1024) return;
      groups = JSON.parse(raw);
    } catch (_) { return; }
    const nativeStart = 6 + motionParts.length;
    if (!Array.isArray(groups) || ![6,nativeStart,nativeStart+savedProjectileParts.length,partLists.length].includes(groups.length)) return;
    const int = (n,a,b) => Number.isInteger(n) && n >= a && n <= b;
    const id = s => typeof s === "string" && s.length > 0 && s.length <= 256;
    const validators = [
      ([s,r,g]) => int(s,5,75) && int(r,5,60) && int(g,0,200),
      ([key,r,d]) => id(key) && int(r,1,8) && int(d,0,100),
      ([n,a,key]) => int(n,1,4) && int(a,0,90) && id(key),
      ([k,d,n,t,e]) => int(k,1,14) && int(d,1,300) && int(n,1,[5,8].includes(k)?8:1) &&
        int(t,1,[6,14].includes(k)?100:10000) && int(e,0,100),
      ([target,t,mods,both]) => (both===undefined || (Array.isArray(mods) && venomSummons.has(target) && int(both,1,3))) && (mods===undefined || (Array.isArray(mods) && Array.isArray(t) && mods.length>0 && mods.length<=512 && mods.every(id) && new Set(mods).size===mods.length) || (venomSummons.has(target) && int(mods,1,3))) && id(target) && (["actor","self"].includes(target) ? t === null :
        Array.isArray(t) && t.length === 3 && t[0] === "v" && int(t[1],50,150) && int(t[2],50,150)),
      payload => payload.every(e => Array.isArray(e) && e.length === 3 && id(e[0]) &&
        Number.isFinite(e[1]) && (e[1] === 0 ? e[2] > 0 : e[1] >= .01 && e[1] <= 10000000) && int(e[2],0,60))
    ];
    groups.forEach((group,i) => {
      if (!Array.isArray(group)) return;
      for (const tuple of group.slice(-partLimit(partLists[i]))) {
        if (partLists[i] === savedImpacts) {
          if (Array.isArray(tuple) && tuple.length===3 && id(tuple[0]) &&
              int(tuple[1],50,150) && int(tuple[2],50,150)) rememberPart(savedImpacts,tuple,tuple);
          continue;
        }
        if (i >= nativeStart) {
          const j=i-nativeStart;
          if (Array.isArray(tuple) && tuple.length===1 &&
              (j===4 ? id(tuple[0]) : int(tuple[0],1,motionLimits[j])))
            rememberPart(savedProjectileParts[j],tuple,tuple[0]);
          continue;
        }
        if (i >= 6) {
          const part = motionParts[i-6];
          if (validMotion(part,tuple)) rememberPart(part.saved,tuple,part.label(tuple));
          continue;
        }
        if (!Array.isArray(tuple) || !(i === 5 ? int(tuple.length,1,effectsPerStage) :
            (i===4 && (tuple.length===3 || tuple.length===4)) || tuple.length === [3,3,3,5,2][i]) || !validators[i](tuple)) continue;
        const label = i < 3 ? tuple : [triggerLabel,deliveryLabel,payloadLabel][i-3](tuple);
        partLists[i].set(JSON.stringify(tuple),label);
      }
    });
  }
  function saveParts(description, clearing = false) {
    try {
      const groups = partLists.map(list => [...list.keys()].slice(-partLimit(list)).map(key => JSON.parse(key)));
      const raw = JSON.stringify(groups);
      if (raw.length > 512 * 1024) throw Error("Parts too large");
      window.localStorage.setItem(partsKey,raw);
      status("Saved locally across characters. " + description + ". Keeps 128 impacts, 256 deliveries and 64 per other category.");
    } catch (_) {
      status(clearing ? "Cleared this session only. Saved copies may return when the Grid reopens." :
        "Copied for this Grid session only. Local storage unavailable.");
    }
  }
  function manageParts(host) {
    if (!partLists.some(list => list.size)) return;
    const row = line(host);
    const names = ["Trajectories","Explosions","Fragments","Conditions","Deliveries","Follow-up effects",
      ...motionParts.map(p => p.name), ...motionLabels,"Summon","Impact behaviors"];
    let selected = -1;
    const clear = document.createElement("button");
    clear.type = "button";
    clear.textContent = "Clear copies";
    clear.disabled = true;
    control(row, "Copied parts", "", [["","Select category"], ...partLists.flatMap((list,i) =>
      list.size ? [[i,names[i] + " (" + list.size + ")"]] : [])], value => {
      selected = value === "" ? -1 : Number(value);
      clear.disabled = selected < 0;
    },false);
    clear.onclick = () => {
      if (selected < 0) return;
      partLists[selected].clear();
      saveParts("Cleared " + names[selected], true);
      drawCustom();
    };
    row.appendChild(clear);
  }
  restoreParts();
  function setTrigger(when) {
    custom.when = when;
    if (when) custom.payload ||= [[components()[0], 10, 0]];
    else {
      custom.payload = null;
      if (custom.fieldTune) setFollowTarget("actor");
    }
  }
  function triggerPicker(host) {
    const {conditions,deliveries,effects} = triggerParts;
    if (!custom.when && !conditions.size) return;
    const row = line(host);
    if (custom.when) componentAction(row, "Copy trigger parts", () => {
      const {when,target,fieldTune,payload} = custom;
      rememberPart(conditions,when,triggerLabel(when));
      const part=[target,fieldTune];
      if (fieldTune && chosenPassives(custom).length) part.push(chosenPassives(custom).map(r=>r[0]));
      if (custom.venomMods) part.push(custom.venomMods);
      rememberPart(deliveries,part,deliveryLabel(part));
      rememberPart(effects,payload,payloadLabel(payload));
      saveParts("Condition, delivery and effects");
    });
    function menu(title, items, apply) {
      if (!items.size) return;
      control(row, title, "", [["","Choose a part"], ...items], key => {
        if (!items.has(key)) return;
        const before = custom;
        custom = {...before};
        const error = apply(JSON.parse(key)) || customRecipeError(customRecipe());
        if (error) custom = before;
        status(error || "Applied " + items.get(key));
      });
    }
    menu("Reuse condition", conditions, setTrigger);
    if (!custom.when) return;
    menu("Reuse delivery", deliveries, ([target,tune,mods,both]) => {
      if (Array.isArray(mods)) custom.passives=mods.slice(); else delete custom.passives;
      if (both || (mods && !Array.isArray(mods))) custom.venomMods=both || mods; else delete custom.venomMods;
      setFollowTarget(target);
      if (tune) custom.fieldTune = tune;
    });
    menu("Replace follow-up effects", effects, payload => {
      const known = new Set(components());
      if (!payload.every(effect => known.has(effect[0]) && validEffect(effect)))
        return "A copied effect is unavailable in the current catalog.";
      custom.payload = payload;
    });
  }

  function componentAction(actions, caption, run) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "osf-btn osf-btn--ghost";
    button.textContent = caption;
    button.onclick = () => { run(); drawCustom(); };
    actions.appendChild(button);
  }

  function effectRow(parent, effects, index, label, minimum = 0) {
    const effect = effects[index];
    const row = line(parent);
    control(row, label + " " + (index + 1), effect[0],
      components().map(id => [id, effectName(id)]), id => {
        if (!effect[1] && !timedOnly.has(id)) effect[1] = 1;
        effect[0] = id;
      });
    const details = document.createElement("span");
    const updateCost = () => {
      details.textContent = pretty(effectCost(effect)) + " base essence";
    };
    if (effect[1] === 0) {
      const toggle = document.createElement("button");
      toggle.textContent = "Duration only • Add magnitude";
      toggle.onclick = () => { effect[1] = 1; drawCustom(); };
      row.appendChild(toggle);
    } else number(row, "Magnitude", effect, 1, 0.01, maxMagnitude, true, updateCost);
    number(row, "Duration (s)", effect, 2, effect[1] === 0 ? 1 : 0, 60, false, updateCost);
    updateCost();
    row.appendChild(details);
    const variants = new Map();
    for (const record of records.values()) {
      for (const [id, mag, seconds] of record.effects) {
        if (id !== effect[0] || !validEffect([id,mag,seconds])) continue;
        const key = JSON.stringify([mag, seconds]);
        if (!variants.has(key)) variants.set(key, record.name);
      }
    }
    if (variants.size) {
      const choices = [...variants].map(([key, name]) => {
        const [mag, seconds] = JSON.parse(key);
        return [key, mag + " / " + (seconds ? seconds + " s" : "instant") + " (" + name + ")"];
      });
      control(row, "Copy effect values", "", [["", "Choose spell values"], ...choices], key => {
        if (key) [effect[1], effect[2]] = JSON.parse(key);
      });
    }
    const instant = document.createElement("button");
    instant.textContent = "Make instant";
    instant.title = "Set duration to zero";
    instant.onclick = () => { effect[2] = 0; drawCustom(); };
    if (effect[1] > 0) {
      row.appendChild(instant);
      if (timedOnly.has(effect[0])) {
        const zero = document.createElement("button");
        zero.textContent = "Duration only";
        zero.onclick = () => { effect[1] = 0; effect[2] ||= 1; drawCustom(); };
        row.appendChild(zero);
      }
    }
    if (effects.length > minimum) {
      const remove = document.createElement("button");
      remove.textContent = "x";
      remove.title = "Remove " + label.toLowerCase();
      remove.onclick = () => { effects.splice(index, 1); drawCustom(); };
      row.appendChild(remove);
    }
  }

  function customRecipe() {
    const name = el("spellName").value.trim() || (custom.astral ? "Astral Fire" : "Custom spell");
    const payload = custom.payload?.length === 1 ? custom.payload[0] : custom.payload;
    const out={ ...custom, payload };
    if (!out.record || !(out.Air || out.CellG)) delete out.cellImpact;
    normalizePassives(out);
    if (out.venomMods) out.venomMods&=venomTags(custom);
    if (!out.venomMods) delete out.venomMods;
    return JSON.stringify([name, [], out]);
  }

  function customRecipeError(recipe) {
    if (custom.astral) return astralQuote(custom).error;
    if (custom.effects?.length > effectsPerStage || custom.payload?.length > effectsPerStage)
      return "Use up to 12 main effects and 12 follow-up effects.";
    const impactShape = custom.impactShape;
    if (impactShape !== undefined && (custom.delivery !== "aimed" || !Array.isArray(impactShape) ||
        impactShape.length !== 3 || typeof impactShape[0] !== "string" ||
        !Object.hasOwn(projectileFeatures.impacts || {},impactShape[0]) ||
        impactShape.slice(1).some(n=>!Number.isInteger(n) || n<50 || n>150)))
      return "Select an available projectile impact behavior and set both percentages between 50 and 150.";
    const paired=custom.paired;
    if (paired!==undefined && (!impactShape || !Array.isArray(paired) || paired.length!==3 ||
        typeof paired[0]!=="string" || !projectilePairs().some(([a,b])=>a===impactShape[0] && b===paired[0]) ||
        paired.slice(1).some(n=>!Number.isInteger(n) || n<50 || n>150)))
      return "Choose a compatible paired behavior and set both percentages between 50 and 150.";
    if (custom.mix !== undefined) {
      if (!projectileFeatures.mix || !impactShape || !Array.isArray(custom.mix) || !custom.mix.length)
        return "Choose a first projectile behavior before adding components.";
      const used=new Set([impactShape[0],paired?.[0]]);
      for (const c of custom.mix) {
        if (!Array.isArray(c) || c.length!==3 || typeof c[0]!=="string" ||
            !Object.hasOwn(projectileFeatures.impacts || {},c[0]) || used.has(c[0]) ||
            c.slice(1).some(n=>!Number.isInteger(n) || n<50 || n>150))
          return "Choose distinct projectile components and set each percentage between 50 and 150.";
        used.add(c[0]);
      }
    }
    if (custom.contacts !== undefined) {
      const seen=new Set([impactShape?.[0],...(custom.mix || []).map(c=>c[0])]);
      if (custom.delivery!=="aimed" || !Array.isArray(custom.contacts) || !custom.contacts.length || custom.contacts.length>2)
        return "Choose up to two additional effects on an aimed projectile.";
      for (const c of custom.contacts) {
        if (!Array.isArray(c) || c.length!==3 || !projectileFeatures.contacts?.includes(c[0]) || seen.has(c[0]) ||
            c.slice(1).some(n=>!Number.isInteger(n) || n<50 || n>150))
          return "Choose distinct additional impacts with both percentages between 50 and 150.";
        seen.add(c[0]);
      }
    }
    if ((custom.motion || custom.summon) && (custom.delivery !== "aimed" || projectileFeatures.motion !== 1))
      return "Projectile components require aimed delivery and an updated runtime.";
    if (custom.motion && (!Array.isArray(custom.motion) || custom.motion.length !== 4 ||
        custom.motion.some((v,i)=>!Number.isInteger(v) || v<0 || v>motionLimits[i])))
      return "Check projectile motion limits.";
    if (custom.summon && !Object.hasOwn(projectileFeatures.summons,custom.summon))
      return "Select an available summon.";
    if (custom.bomb) return bombQuote(custom.bomb).error;
    if (custom.field && (!Object.hasOwn(fieldCosts,custom.field) || custom.delivery !== "touch" ||
        custom.tune?.[0] !== "v" || custom.shape || custom.pattern || custom.behavior || custom.traits ||
        custom.flight || custom.cargo || custom.Air || custom.CellG || custom.when ||
        custom.mod.some((v,i) => v !== [1,0,0,100,100][i])))
      return "Placed fields require neutral modifiers and no trigger or cell changes.";
    if (custom.behavior && (!Object.hasOwn(cores,custom.behavior[0]) ||
        custom.behavior.slice(1).some(k => !cores[custom.behavior[0]].includes(k))))
      return "This behavior requires an updated runtime.";
    if (custom.knife && (!knifeMask || !knifeChoices(knifeMask,custom.knife,modKnives).some(([k]) => k === custom.knife) ||
        custom.delivery !== "touch" || custom.record || custom.shape || custom.pattern || custom.behavior || custom.field || custom.tune))
      return "Choose a supported knife delivery.";
    if (custom.cargo && (!custom.material || custom.flight?.[2] || custom.traits?.blast || custom.traits?.containment))
      return "Filled carriers need a material and direct impact.";
    if (custom.when && !["actor","self"].includes(custom.target) &&
        (!Object.hasOwn(fieldCosts,custom.target) || custom.fieldTune?.[0] !== "v"))
      return "Choose an available follow-up delivery.";
    if (custom.shapeFlags && (!custom.shape || !Array.isArray(custom.shapeFlags) || !custom.shapeFlags.length ||
        JSON.stringify(custom.shapeFlags) !== JSON.stringify(switchParts().filter(k => custom.shapeFlags.includes(k)))))
      return "Reset the incompatible delivery switch.";
    for (const [key,label] of Object.entries(cellLabels)) {
      if (!custom[key]) continue;
      if (!cellCosts[key]) return label + " requires an updated MadScience runtime.";
      if (custom.pattern?.[1].includes(key)) return label + " is already the primary delivery. Remove the duplicate reduction.";
    }
    if (custom.pattern && !patterns.get(JSON.stringify(custom.pattern[1]))?.includes(custom.pattern[0]))
      return "The saved behavior profile has changed or is unavailable. Choose a new behavior.";
    if (custom.shape && (!Object.hasOwn(shapeCosts,custom.shape) || !custom.tune || custom.pattern || custom.behavior))
      return "This standalone delivery is unavailable. Choose a behavior again.";
    if (!custom.field && custom.tune && custom.tune[0] !== (custom.shape ? shapeMode(custom.shape) : records.get(custom.pattern?.[0])?.mode))
      return "This delivery mode has changed. Reset tuning before applying.";
    if (custom.pattern?.[2]) {
      const changes = custom.pattern[2];
      const allowed = availableFlags(custom.pattern[1]);
      if (!changes.length || JSON.stringify(changes) !== JSON.stringify(allowed.filter(k => changes.includes(k))))
        return "A behavior switch is unavailable. Reset the behavior to continue.";
    }
    if (custom.record || custom.delivery === "aimed") {
      const error = recordError(custom.record);
      if (error) return error;
    }
    if (custom.flight) {
      const [spread,,redirects] = custom.flight;
      if (redirects && (custom.traits?.blast || custom.traits?.containment))
        return "Ricochets require direct impact and zero material charge.";
      if (spread !== 100 && custom.mod[0] * (custom.traits?.volley || 1) === 1)
        return "Spread needs multiple bolts or Volleyfire. Use 100% for one bolt.";
    }
    const encoder = new TextEncoder();
    const name = el("spellName").value.trim();
    if (/[\x00-\x1f]/.test(name) || encoder.encode(name).length > 96) {
      return "Use a shorter spell name without control characters.";
    }
    return encoder.encode(recipe).length > recipeBytes ? "This recipe is too large. Shorten the name or remove an effect." : "";
  }

  const defaultTraits = () => ({ range: 100, hitscan: 0, containment: 0, blast: null });

  const effectCost = effect => (4 + effect[1] * .4) * (1 + effect[2] * .15);

  function priceCustom() {
    if (custom.astral) {
      const q = astralQuote(custom);
      el("balance").textContent = q.error || q.cost + " Essence | " + pretty(q.speed) +
        " m/s | " + pretty(q.gap) + " cm clear gap";
      el("craftApply").disabled = !!q.error || !osfui.available();
      el("craftApply").title = q.error;
      return;
    }
    if (custom.bomb) {
      const q = bombQuote(custom.bomb);
      el("balance").textContent = (q.cost ? q.cost + " essence | Rank " + q.required +
        " | Uses " + q.units + " per cast  " : "") + q.error;
      el("craftApply").disabled = !!q.error || !osfui.available();
      el("craftApply").title = q.error;
      return;
    }
    const [count, bounce, seek, speed, size] = custom.mod;
    const load = (count - 1) * .75 + bounce * .35 + seek * .005 +
      Math.max(0, speed - 100) * .002 + Math.max(0, size - 100) * .001;
    const effects = custom.effects.reduce((sum, e) => sum + effectCost(e), 0);
    const traits = custom.traits || defaultTraits();
    const blast = traits.blast ? 6 + traits.blast[0] * 3 + traits.blast[1] * 4 : 0;
    let delivery = traits.hitscan
      ? 7 * effects + 55 + 1.5 * traits.hitscan
      : effects * load + .12 * Math.max(0, traits.range - 100) + .2 * traits.containment + 4 * ((traits.volley || 1) - 1);
    if (custom.flight) {
      const [spread, spiral, redirects] = custom.flight;
      delivery += .04 * Math.abs(100 - spread) + .08 * spiral + redirects * (4 + .65 * (effects + delivery + blast));
    }
    if (custom.record) {
      const [,speed,reach,gravity,impact,count,angle,,radius,damage] = custom.record;
      const projectile = 5 + speed * .2 + reach * .15 + Math.abs(100-gravity) * .03;
      const explosion = (impact ? 4 : 0) + count*2 + angle*.02 + damage*(.08+.015*radius);
      const extras = impactPrice(custom.impactShape) + impactPrice(custom.paired) + [...(custom.mix || []),...(custom.contacts || [])].reduce((sum,c)=>sum+impactPrice(c),0) + motionPrice(custom.motion,effects) + (projectileFeatures.summons?.[custom.summon] || 0);
      delivery += projectile + explosion + extras;
      el("nativePoints").textContent = "Effects " + pretty(effects) + " | Projectile " + pretty(projectile) +
        " | Projectile components " + pretty(extras) + " | Explosion " + pretty(explosion) + (impact ? " | " + damage + " center, " + pretty(damage/4) + " edge, 0 beyond " + radius + " m" : "");
    }
    if (custom.cargo) delivery += cargoCost(custom.cargo, custom.mod);
    let cost = (effects + blast + delivery + behaviorCost()) * tuningFactor(custom.tune);
    for (const key of Object.keys(cellLabels)) if (custom[key] && cellCosts[key]) cost += cellPrice(key);
    if (!custom.fieldTune) cost+=passiveCost(custom);
    if (custom.field) cost+=venomCost(custom);
    let capacity = 0;
    let heat = 1 + load * .3;
    if (custom.when) {
      const follow = (custom.payload.reduce((sum, effect) => sum + effectCost(effect), 0) +
        (fieldCosts[custom.target] || 0)) * tuningFactor(custom.fieldTune)+venomCost(custom)+(custom.fieldTune ? passiveCost(custom) : 0);
      const repeats = custom.when[2];
      cost += follow * repeats * 1.15;
      capacity = 40 + 20 * repeats + Math.ceil(follow * .5);
      heat += repeats * .1;
    }
    el("balance").textContent = pretty(cost) + " essence   ·   " + capacity + " capacity   ·   ×" + pretty(heat) + " heat";
    if (custom.traits) el("traitPoints").textContent =
      "Effect points " + pretty(effects) + " | Delivery " + pretty(delivery) +
      " | Explosion " + pretty(blast) + (custom.when ? " | Trigger " + pretty(cost - effects - delivery - blast) : "");
    if (!traits.hitscan && (traits.volley || 1) > 1) {
      const multiplier = traits.volley;
      const magnitude = Math.floor(20 / multiplier) * 5;
      el("traitPoints").textContent += " | " + count * multiplier + " shards at " + magnitude +
        "% strength each, " + Math.round(100 / Math.cbrt(multiplier)) + "% size, " +
        Math.round(100 / Math.sqrt(multiplier)) + "% blast radius";
    }
    const error = customRecipeError(customRecipe());
    if (custom.flight && custom.traits && error) el("traitPoints").textContent += " | " + error;
    el("craftApply").disabled = !!error || !custom.effects.length || !osfui.available();
    el("craftApply").title = error;
  }

  function drawCustom() {
    el("designer").classList.toggle("custom", !!custom);
    const host = el("components");
    host.hidden = !custom;
    if (!custom) return;
    host.textContent = "";
    if (craftRank) line(host).textContent = craftRank + " / Magnitude limit " + maxMagnitude.toLocaleString();
    const base = line(host);
    const route = custom.astral ? "astral" : custom.bomb ? "bomb" : custom.field ? "field" : custom.knife ? "knife" : custom.traits?.hitscan ? "hitscan" : custom.delivery;
    const routeChoices = [...Object.entries(routes), ["hitscan", "Hitscan (highest points)"]];
    if (library) routeChoices.push(["aimed","Aimed projectile (PROJ)"]);
    if (knifeMask || custom.knife) routeChoices.push(["knife","Hollow voxel knife"]);
    if (Object.keys(fieldCosts).length) routeChoices.push(["field","Placed field"]);
    if (projectileFeatures.astral===1 || custom.astral) routeChoices.push(["astral","Astral Fire"]);
    routeChoices.push(["bomb","Alchemy / bomb stack"]);
    control(base, "Delivery", route, routeChoices, v => {
      if (custom.bomb || custom.astral) {
        custom = previousDraft.get(custom) || {school:custom.school, material:custom.material,
          delivery:"touch", effects:[], mod:[1,0,0,100,100]};
      }
      if (v === "astral") {
        const draft = custom;
        custom = astralDraft();
        previousDraft.set(custom,draft);
        return;
      }
      if (v === "bomb") {
        const draft = custom;
        custom = {school:draft.school, material:draft.material, delivery:"touch", effects:[],
          mod:[1,0,0,100,100], bomb:[bombChoices[0]?.[0] || "", "direct"]};
        previousDraft.set(custom,draft);
        return;
      }
      if (v === "field") {
        const error = placeField(Object.keys(fieldCosts)[0]);
        if (error) status(error);
        return;
      }
      if (custom.field) { delete custom.field; delete custom.tune; }
      if (v === "knife") return useKnife(custom);
      if (custom.knife) { delete custom.knife; delete custom.cargo; }
      if (v === "aimed") custom.record ||= [Object.keys(library.projectiles)[0],32,30,100,"",0,0,"",0,0];
      else { delete custom.paired; delete custom.mix; delete custom.contacts; delete custom.cellImpact; delete custom.record; delete custom.motion; delete custom.summon; delete custom.impactShape; }
      custom.delivery = v === "hitscan" ? "actor" : v;
      if (v !== "touch") { delete custom.shape; delete custom.shapeFlags; delete custom.tune; delete custom.pattern; delete custom.behavior; delete custom.flight; custom.mod = [1,0,0,100,100]; }
      if (v === "hitscan") {
        custom.traits ||= defaultTraits();
        custom.traits.hitscan = custom.traits.hitscan || 25;
        custom.traits.range = 100;
        custom.traits.containment = 0;
        if (custom.traits.volley) custom.traits.volley = 1;
      } else if (custom.traits) {
        custom.traits.hitscan = 0;
        if (v !== "touch") delete custom.traits;
      }
    });
    if (custom.astral) {
      const a=custom.astral;
      const tune=(row,label,index,choices)=>control(row,label,a[index],
        choices.map(v=>[String(v),v+"%"]),v=>{a[index]=Number(v);});
      const geometry=line(host);
      tune(geometry,"Speed",1,[50,75,100,125,150]);
      tune(geometry,"Lobe width",2,[75,90,100,110,125]);
      tune(geometry,"Separation",3,[75,90,100,125,150]);
      const modes=line(host);
      tune(modes,"Rotation",4,[0,50,100,150,200]);
      control(modes,"Leading side",a[5],[["0","Cryonic"],["1","Ember"]],v=>{a[5]=Number(v);});
      control(modes,"Light",a[6],[["0","Smooth glow"],["1","Radiant pulses"]],v=>{a[6]=Number(v);});
      line(host).textContent="Cryonic Flame takes heat from surfaces. Astral Ember returns stored heat. Light uses 35% of collected heat. Use this form alone on the grid.";
      el("addLayer").disabled=true;
      priceCustom();
      return;
    }
    if (custom.bomb) {
      const choices = bombChoices.map(([id,name,n,tier]) => [id,name + " x" + n + " | Tier " + tier]);
      if (!choices.some(([id]) => id === custom.bomb[0]))
        choices.unshift([custom.bomb[0],custom.bomb[0] ? custom.bomb[0] + " (missing)" : "No bombs carried"]);
      control(base,"Bomb stack",custom.bomb[0],choices,id => {custom.bomb[0]=id;});
      control(base,"Throw",custom.bomb[1],[["direct","Direct"],["lob","High arc"],["salvo","Salvo x3"]],
        mode => {custom.bomb[1]=mode;});
      line(host).textContent = "Uses the bomb’s explosion against a hostile target. Each cast consumes inventory.";
      el("addLayer").disabled = true;
      priceCustom();
      return;
    }
    for (const key of ["school", "material"]) {
      control(base, key === "school" ? "School" : "Material", custom[key],
        distinct(key).map(v => [v,v]), v => { custom[key] = v; });
    }
    if (route === "knife") {
      const row = line(host);
      control(row, "Knife pattern (reusable)", custom.knife, knifeChoices(knifeMask,custom.knife,modKnives),
        key => { custom.knife = key; });
      const levels = [...new Set([0,10,25,50,75,100,custom.cargo?.[0] || 0])].sort((a,b) => a-b);
      control(row, "Material fill", custom.cargo?.[0] || 0,
        levels.map(n => [String(n), n ? n + "%" : "Empty"]), v => fillKnife(custom,+v));
      if (custom.cargo) number(row,"Spill radius (m)",custom.cargo,1,1,6);
      row.title = "Replaces the previous delivery. Uses the knife shape only. Filled blades release material on impact.";
    }
    if (route === "aimed" && custom.record) {
      if (!library) {
        status("Component catalog unavailable. Reopen after restoring components.json.");
        el("craftApply").disabled = true;
        return;
      }
      const r = custom.record, body = line(host), impact = line(host);
      control(body, "Projectile", r[0], Object.entries(library.projectiles), v => { r[0] = v; });
      number(body,"Speed (m/s)",r,1,5,75);
      number(body,"Range (m)",r,2,5,60);
      number(body,"Gravity %",r,3,0,200);
      control(impact, "Explosion", r[4], [["","None"],...Object.entries(library.explosions)], v => {
        if (v && !r[4]) { r[8]=3; r[9]=20; }
        if (!v) r.splice(5,5,0,0,"",0,0);
        r[4]=v;
      });
      if (r[4]) {
        number(impact,"Radius (m)",r,8,1,8);
        number(impact,"Peak damage",r,9,0,100);
        control(impact,"Fragments",r[5],[0,1,2,3,4].map(i=>[i,String(i)]), v => {
          r[5]=Number(v);
          if (!r[5]) { r[6]=0; r[7]=""; }
          else if (!r[7]) { r[7]=r[0]; r[6]=20; }
        });
        if (r[5]) {
          control(impact,"Fragment body",r[7],Object.entries(library.projectiles),v=>{ r[7]=v; });
          number(impact,"Spread (degrees)",r,6,0,90);
        }
      }
      recordPicker(host, r);
      projectileControls(host);
      line(host).id="nativePoints";
    }
    if (route === "touch" && Object.keys(cores).length) {
      const core = custom.behavior?.[0] || "";
      const active = custom.pattern && JSON.stringify(custom.pattern[1]);
      const choices = [...patterns.keys()].map(k => [k, JSON.parse(k).map(partName).join(" + ")])
        .sort((a,b) => a[1].localeCompare(b[1]));
      const shapes = Object.entries(shapeCosts).filter(([id]) => deliveryControls[shapeMode(id)])
        .map(([id,cost]) => ["shape:" + id, "Standalone " + shapeName(id) + " (+" + cost + ")"])
        .sort((a,b) => a[1].localeCompare(b[1]));
      control(base, "Behavior", custom.shape ? "shape:" + custom.shape : active || core,
        [["", "Standard projectile"], ...shapes, ...Object.keys(cores).map(k =>
        [k, partName(k) + " (+" + coreCost + ")"]), ...choices], key => {
        if (!key) { delete custom.shape; delete custom.shapeFlags; delete custom.tune; delete custom.pattern; delete custom.behavior; return; }
        const t = custom.traits;
        if (custom.flight || t && (t.blast || t.range !== 100 || t.containment || t.volley > 1)) {
          status("Reset flight, range, material charge, explosion and Volleyfire before changing behavior.");
          return;
        }
        if (key.startsWith("shape:")) {
          if (custom.mod.some((v,i) => v !== [1,0,0,100,100][i])) {
            status("Reset bolts, bounces, seek, speed and size before switching to standalone delivery.");
            return;
          }
          if (selectShape(key.slice(6)))
            status("Standalone delivery uses its own defaults. Matching tuning and your effects are kept.");
          return;
        }
        delete custom.traits;
        if (patterns.has(key)) {
          const ids = patterns.get(key);
          selectPattern(ids.find(id => records.get(id).school === custom.school) || ids[0]);
          return;
        }
        delete custom.shape; delete custom.shapeFlags; delete custom.tune; delete custom.pattern;
        custom.behavior = [key, ...(custom.behavior || []).slice(1).filter(k => cores[key].includes(k))];
        if (key === "Flight" && custom.behavior.length === 1) custom.behavior.push("Spiral");
        status("Choose how the spell moves and reacts. Each switch adds " + switchCost + " points.");
      });
      if (custom.shape || (active && patterns.has(active))) {
        const row = line(host);
        if (!custom.shape) control(row, "Behavior profile", custom.pattern[0], patterns.get(active).map(id => {
          const r = records.get(id);
          return [id, r.name + " (" + [r.school, deliveryControls[r.mode]?.[0]].filter(Boolean).join(" / ") + ")"];
        }), selectPattern);
        const points = document.createElement("span");
        points.textContent = "Behavior +" + pretty(behaviorCost());
        row.appendChild(points);
        const mode = custom.shape ? shapeMode(custom.shape) : records.get(custom.pattern[0])?.mode;
        const labels = deliveryControls[mode];
        if (labels || custom.tune) {
          const panel = line(host);
          if (!custom.shape) control(panel, (labels?.[0] || "Delivery") + " tuning", custom.tune ? "1" : "0",
            [["0","Profile defaults"],["1","Custom"]], value => {
              if (value === "1" && labels) custom.tune = defaultTuning(mode);
              else delete custom.tune;
            });
          const t = custom.tune;
          const transfer = transferTuning(copiedTuning, mode, t);
          if (labels && (transfer || t?.[0] === mode)) {
            const actions = line(host);
            if (t?.[0] === mode) componentAction(actions, "Copy tuning", () => {
              copiedTuning = [...t];
              status("Copied " + labels[0] + " tuning. Choose another spell to reuse matching settings.");
            });
            if (transfer) componentAction(actions, "Paste " + transfer.names.join(" + "), () => {
              custom.tune = transfer.values;
              status("Applied " + transfer.names.join(" and ") + ". Other components were kept.");
            });
          }
          if (t && labels && t[0] === mode) {
            if (custom.shape) {
              const title = document.createElement("span");
              title.textContent = shapeName(custom.shape) + " tuning";
              panel.appendChild(title);
            }
            number(panel, labels[1] + " %", t, 1, 50, mode === "V" ? 100 : 150);
            number(panel, labels[2] + " %", t, 2, 50, 150);
            if (mode === "B") {
              const impacts = line(host);
              for (const [i,label] of [[3,"Homing"],[4,"Groundburst"]])
                control(impacts,label,t[i],[["0",custom.shape ? "Default (off)" : "Inherit"],["1","Off"],["2","On"]],v => { t[i] = Number(v); });
              number(impacts,"Extra pierces",t,5,0,3);
            }
          }
        }
        const flags = switchParts();
        if (flags.length) {
          const switches = line(host);
          for (const flag of flags) {
            const included = custom.pattern?.[1].includes(flag);
            control(switches, partName(flag), enabledSwitches().includes(flag) ? "1" : "0",
              [["0","Off"], ["1", included ? "On (included)" : "On (+" + switchCost + ")"]],
              value => {
                if (custom.pattern) setFlag(custom.pattern, flag, value === "1");
                else if (value === "1") applySwitches([flag]);
                else {
                  custom.shapeFlags = enabledSwitches().filter(k => k !== flag);
                  if (!custom.shapeFlags.length) delete custom.shapeFlags;
                }
              });
          }
        }
      }
      if (core) {
        const row = line(host);
        const points = document.createElement("span");
        points.textContent = "Behavior +" + behaviorCost() +
          (core === "Flight" && custom.behavior.includes("Bounce") && custom.behavior.includes("Cluster")
            ? " | Shatter on bounce" : "");
        row.appendChild(points);
        for (const part of cores[core] || []) {
          control(row, partName(part), custom.behavior.includes(part) ? "1" : "0",
            [["0","Off"], ["1","On (+" + switchCost + ")"]], v => {
              const enabled = new Set(custom.behavior.slice(1));
              if (v === "1") enabled.add(part); else enabled.delete(part);
              if (core === "Flight" && !enabled.size) {
                delete custom.behavior;
                status("All motion and contact options are off. Using standard projectile.");
              } else custom.behavior = mergeSwitches(core, enabled, v === "1" ? [part] : []);
            });
        }
      }
    }
    if (route === "touch" && (custom.pattern || custom.behavior || custom.shape)) {
      const shape = detachedShape();
      const enabled = enabledSwitches(), add = missingSwitches();
      if (shape || enabled.length || add.length) {
        const actions = line(host);
        if (shape) componentAction(actions, "Use standalone " + shapeName(shape) + " (+" + shapeCosts[shape] + ")", () => {
          if (selectShape(shape))
            status("Removed the profile link. Standalone defaults and pricing now apply. Custom tuning was kept.");
        });
        if (enabled.length) componentAction(actions, "Copy switches", () => {
          copiedSwitches = enabled;
          status("Copied " + enabled.map(partName).join(", ") + ". Choose a compatible behavior to add them.");
        });
        if (add.length) componentAction(actions, "Add " + add.map(partName).join(" + "), applySwitches);
      }
    }
    importPicker(host);
    effectPicker(host, catalog.imports?.[importGroup]?.[importIndex]);
    passiveControls(host);
    venomControls(host);
    if (!custom.field) cellControls(host);
    custom.effects.forEach((_, i) => effectRow(host, custom.effects, i, "Effect"));
    if (custom.field) {
      const row = line(host);
      control(row,"Field",custom.field,Object.entries(fieldCosts).map(([id,cost]) =>
        [id,partName(id)+" (+"+cost+")"]),v => { custom.field = v; });
      if (custom.field === "Possess") {
        const note = document.createElement("div");
        note.textContent = "Aim at your summon, deployed Xeno companion or Robo Kitten. All added effects apply to you.";
        host.appendChild(note);
      }
      number(row,custom.field === "Possess" ? "Reach %" : "Field radius %",custom.tune,1,50,150);
      number(row,"Lifetime %",custom.tune,2,50,150);
    }
    if (!custom.field && !custom.shape && custom.delivery === "touch") {
      const mods = line(host);
      ["Bolts", "Bounces", "Seek %", "Speed %", "Size %"].forEach((name,i) =>
        number(mods, name, custom.mod, i, [1,0,0,25,25][i], [6,5,100,250,300][i]));
    }
    if (!custom.shape && !custom.pattern && !custom.behavior && (route === "touch" || route === "hitscan")) {
      motionPicker(host,route);
      const traits = custom.traits;
      const traitRow = traits ? line(host) : base;
      if (route === "hitscan") {
        const range = [traits.hitscan];
        number(traitRow, "Hitscan reach (m)", range, 0, 5, 60, false, () => { traits.hitscan = range[0]; });
      } else if (traits) {
        const values = [traits.range, traits.containment];
        number(traitRow, "Range %", values, 0, 25, 175, false, () => { traits.range = values[0]; });
        number(traitRow, "Material charge %", values, 1, 0, 100, false, () => { traits.containment = values[1]; });
        control(traitRow, "Volleyfire", traits.volley || 1,
          [[1, "Off"], [2, "×2 shards"], [3, "×3 shards"], [4, "×4 shards"]],
          v => { traits.volley = Number(v); });
        const flight = custom.flight || [100, 0, 0];
        const updateFlight = () => {
          if (flight[0] === 100 && !flight[1] && !flight[2]) delete custom.flight;
          else custom.flight = flight;
        };
        const motion = line(host);
        number(motion, "Spread %", flight, 0, 0, 200, false, updateFlight);
        number(motion, "Spiral %", flight, 1, 0, 100, false, updateFlight);
        number(motion, "Actor ricochets", flight, 2, 0, 3, false, updateFlight);
        const hint = document.createElement("span");
        hint.textContent = "Ricochets prefer new targets. A surface bounce can return a weaker shot.";
        motion.appendChild(hint);
      }
      if (!traits) {
        const add = document.createElement("button");
        add.textContent = "Customize projectile and explosion";
        add.onclick = () => { custom.traits = defaultTraits(); drawCustom(); };
        traitRow.appendChild(add);
      } else {
        control(traitRow, "Impact", traits.blast ? "blast" : "direct",
          [["direct", "Direct hit"], ["blast", "Explosion"]], v => { traits.blast = v === "blast" ? [3, 3] : null; });
        if (traits.blast) {
          number(traitRow, "Blast radius (m)", traits.blast, 0, 1, 8);
          number(traitRow, "Max targets", traits.blast, 1, 1, 8);
        }
        const points = document.createElement("span");
        points.id = "traitPoints";
        traitRow.appendChild(points);
      }
    }
    if (!custom.field) drawTrigger(host);
    manageParts(host);
    el("spellName").placeholder = "Name your spell";
    el("addLayer").disabled = custom.effects.length >= effectsPerStage;
    priceCustom();
  }

  function drawTrigger(host) {
    const trigger = line(host);
    const kind = custom.when?.[0] || 0;
    control(trigger, "Trigger", kind, events.map((v,i) => [i,v]), v => {
      const nextKind = Number(v);
      const [, delay, repeats, threshold, energy] = custom.when || [0, 10, 1, 25, 0];
      if (nextKind) {
        const repeatable = [5, 8].includes(nextKind);
        const maxThreshold = [6, 14].includes(nextKind) ? 100 : 10000;
        setTrigger([nextKind, delay, repeatable ? repeats : 1, Math.min(threshold, maxThreshold), energy]);
      } else setTrigger(null);
    });
    triggerPicker(host);
    if (kind) {
      if ([4,5].includes(kind)) number(trigger,"Delay × 0.1s",custom.when,1,1,300);
      if ([5,8].includes(kind)) number(trigger,"Repeats",custom.when,2,1,8);
      if ([6,8,9,10,12,13,14].includes(kind)) {
        const fraction = [6,14].includes(kind);
        number(trigger, fraction ? "Below %" : "Threshold",custom.when,3,1,fraction ? 100 : 10000);
      }
      number(trigger, "Energy %",custom.when,4,0,100);
      control(trigger,"Follow-up",custom.target,[["actor","Actor"],["self","Self"],
        ...Object.entries(fieldCosts).filter(([id]) => id !== "Possess").map(([id,cost])=>[id,partName(id)+" (+"+cost+")"])],setFollowTarget);
      if (custom.fieldTune) {
        const row = line(host);
        number(row,"Field radius %",custom.fieldTune,1,50,150);
        number(row,"Lifetime %",custom.fieldTune,2,50,150);
        const hint = document.createElement("span");
        hint.textContent = "Each damage tick delivers part of the instant effects. Timed effects start on the first hit per actor.";
        row.appendChild(hint);
      }
      custom.payload.forEach((_, i) => effectRow(host, custom.payload, i, "Follow-up effect", 1));
      const addFollow = document.createElement("button");
      addFollow.id = "addFollowEffect";
      addFollow.textContent = "+ Add follow-up effect";
      addFollow.disabled = custom.payload.length >= effectsPerStage;
      addFollow.onclick = () => {
        if (custom.payload.length >= effectsPerStage) return;
        custom.payload.push([components()[0], 10, 0]);
        drawCustom();
      };
      line(host).appendChild(addFollow);
    }
  }

  el("unpack").onclick = () => unpack(true);
  el("originalDelivery").onclick = () => unpack(false);
  function unpack(projectile) {
    if (!draft.length) return;
    const base = records.get(draft[0][0]);
    const effects = draft.flatMap(([id, strength, time]) =>
      records.get(id).effects.map(([effect, magnitude, seconds]) => [
        effect, Number((magnitude * strength / 100).toFixed(5)), seconds > 0 ? Math.max(1, Math.round(seconds * time / 100)) : 0
      ]));
    if (effects.length > effectsPerStage || effects.some(e => !validEffect(e))) {
      status("These values exceed the component editor limits. Use preset controls to preserve them.");
      return;
    }
    const delivery = projectile ? projectileDelivery("",base.material,projectileImpact({},draft[0][0])?.[0]) : presetDelivery(draft[0][0]);
    if (!delivery) {
      status(projectile ? "The required projectile is missing from the catalog." : "Original delivery unavailable.");
      return;
    }
    custom = {school:base.school || distinct("school")[0], material:base.material || distinct("material")[0],
      ...delivery, effects, mod:[1,0,0,100,100], when:null, payload:null, target:"actor"};
    if (projectile) applyProjectileParts(custom,donorMotion(draft[0][0],base),draft[0][0]);
    if (!el("spellName").value) el("spellName").value = base.name;
    drawCustom();
    status(projectile ? "Copied effects and supported components to an aimed projectile." :
      "Editing the original delivery and effects.");
  };
  el("newRecipe").onclick = () => {
    const shot = projectileDelivery("",distinct("material")[0]);
    if (!shot) return status("Restore the projectile catalog to create an aimed spell.");
    custom = {school: distinct("school")[0], material: distinct("material")[0], ...shot,
      effects:[], mod:[1,0,0,100,100], when:null, payload:null, target:"actor"};
    el("spellName").value = "";
    drawCustom();
    status("Add effects. Costs update before grid modifiers. Zero seconds means instant.");
  };
  el("showPresets").onclick = () => {
    custom = null;
    draft = [];
    target = 0;
    el("spellName").value = "";
    drawCustom();
    renderDraft();
    status("Choose an existing spell to start from its original values.");
  };

  function storedRecipe() {
    if (records.has(equipped)) return ["", [[equipped, 100, 100]]];
    try {
      const recipe = JSON.parse(equipped);
      if (recipe[2] || recipe[1].length && recipe[1].every(layer => records.has(layer[0]))) return recipe;
    } catch (_) { /* A new bank can be empty. */ }
    return null;
  }

  function reset() {
    const recipe = storedRecipe();
    draft = recipe ? recipe[1] : [];
    el("spellName").value = recipe ? recipe[0] : "";
    status(recipe ? "Editing the equipped recipe." : "Start a new spell or choose a preset.");
    target = 0;
    if (!recipe) return el("newRecipe").onclick();
    custom = recipe[2] || null;
    if (custom?.when && typeof custom.payload?.[0] === "string") {
      custom.payload = [custom.payload];
    }
    drawCustom();
    if (!custom) renderDraft();
  }

  function browse() {
    const query = el("presetQuery").value.trim().toLowerCase().split(/\s+/);
    const school = el("schoolFilter").value;
    const list = el("presets");
    const fragment = document.createDocumentFragment();
    el("recipeTarget").textContent = target ? "Choose effect " + (target + 1) : "Choose base preset";
    for (const [id, record] of records) {
      if (school && record.school !== school) continue;
      if (!query.every(word => record.search.includes(word))) continue;
      const b = document.createElement("button");
      b.type = "button";
      b.className = "preset";
      b.setAttribute("aria-pressed", String(draft[target]?.[0] === id));
      const label = document.createElement("strong");
      label.textContent = record.name;
      const info = document.createElement("small");
      info.textContent = record.school + " · " + record.effects.map(e => effectName(e[0])).join(" + ");
      const price = document.createElement("span");
      price.textContent = pretty(record.cost);
      b.append(label, info, price);
      b.title = id + " / " + record.material;
      b.onclick = () => {
        draft[target] = [id, 100, 100];
        renderDraft();
        status(target ? "Added the effect only. The base still controls delivery." : "The base controls behavior, delivery and material.");
      };
      fragment.appendChild(b);
    }
    list.textContent = fragment.childNodes.length ? "" : "No matching presets";
    list.appendChild(fragment);
  }

  function updatePreview() {
    let total = 0;
    draft.forEach(([id, power, time], i) => {
      const record = records.get(id);
      let durationCost = 1;
      el("effect" + i).textContent = record.effects.map(([effect, magnitude, seconds]) => {
        const duration = seconds > 0 ? Math.max(1, Math.round(seconds * time / 100)) : 0;
        if (seconds > 0) durationCost = Math.max(durationCost, duration / seconds);
        return effectName(effect) + "  " + pretty(magnitude * power / 100) + (duration ? " · " + duration + " s" : " · instant");
      }).join("  +  ");
      total += record.cost * Math.max(1, power / 100) * durationCost;
    });
    el("essencePreview").textContent = pretty(total) + " base essence";
    el("craftApply").disabled = !draft.length || !osfui.available();
  }

  function renderDraft() {
    const host = el("layers");
    host.textContent = "";
    if (craftRank) line(host).textContent = craftRank + " / Power limit " + maxLayerPower.toLocaleString() + "%";
    draft.forEach((layer, i) => {
      const record = records.get(layer[0]);
      const panel = document.createElement("section");
      panel.className = "spell-layer" + (target === i ? " selected" : "");
      const heading = document.createElement("div");
      heading.className = "craft-row";
      const choose = document.createElement("button");
      choose.textContent = (i ? "Effect " + (i + 1) : "Base") + "   /   " + record.name;
      choose.title = "Choose a replacement from the list";
      choose.onclick = () => { target = i; renderDraft(); };
      heading.appendChild(choose);
      if (i) {
        const remove = document.createElement("button");
        remove.textContent = "Remove";
        remove.onclick = () => { draft.splice(i, 1); target = 0; renderDraft(); };
        heading.appendChild(remove);
      }
      const numbers = document.createElement("div");
      numbers.id = "effect" + i;
      numbers.className = "effect-values";
      panel.append(heading, numbers);
      if (!i) {
        const parts = document.createElement("div");
        parts.className = "effect-values";
        parts.textContent = [record.school, record.material, ...record.parts.map(partName)].filter(Boolean).join(" / ");
        panel.appendChild(parts);
      }
      const controls = document.createElement("div");
      controls.className = "craft-row";
      for (const [k, title] of [[1, "Power"], [2, "Duration"]]) {
        if (!record.effects.some(e => e[k] !== 0)) continue;
        const label = document.createElement("label");
        const slider = document.createElement("input");
        slider.type = "range";
        slider.min = "25";
        slider.max = "200";
        slider.step = "5";
        // Keep the fine 25-200% slider. Allow exact late-game power above it.
        slider.value = Math.min(200, layer[k]);
        const exact = document.createElement("input");
        if (k === 1) {
          exact.type = "number";
          exact.min = "25";
          exact.max = String(maxLayerPower);
          exact.step = "1";
          exact.value = layer[k];
          exact.title = "Power in percent (25 to " + maxLayerPower + ")";
          exact.oninput = () => {
            if (!Number.isFinite(exact.valueAsNumber)) return;
            layer[k] = Math.max(25, Math.min(maxLayerPower, Math.round(exact.valueAsNumber)));
            slider.value = Math.min(200, layer[k]);
            value.textContent = title + " " + layer[k] + "%";
            updatePreview();
          };
          exact.onchange = () => { exact.value = layer[k]; };
        }
        const value = document.createElement("span");
        value.textContent = title + " " + layer[k] + "%";
        slider.oninput = () => {
          layer[k] = Number(slider.value);
          if (k === 1) exact.value = layer[k];
          value.textContent = title + " " + layer[k] + "%";
          updatePreview();
        };
        label.append(value, slider);
        if (k === 1) label.appendChild(exact);
        controls.appendChild(label);
      }
      panel.appendChild(controls);
      host.appendChild(panel);
    });
    el("unpack").disabled = !draft.length;
    el("originalDelivery").disabled = !draft.length;
    el("addLayer").disabled = !draft.length || draft.length >= 3;
    el("spellName").placeholder = draft.length ? records.get(draft[0][0]).name : "Name your spell";
    updatePreview();
    browse();
  }

  el("editCraft").onclick = () => openPicker(ROOT.x, ROOT.y);
  el("presetQuery").oninput = browse;
  el("spellName").oninput = () => { if (custom) priceCustom(); };
  el("schoolFilter").onchange = browse;
  el("addLayer").onclick = () => {
    if (custom) {
      custom.effects.push([components()[0],10,0]);
      drawCustom();
      return;
    }
    target = draft.length;
    el("presetQuery").value = "";
    el("schoolFilter").value = "";
    renderDraft();
    el("presetQuery").focus();
    status("Choose another preset to borrow its magic effect.");
  };
  el("revertRecipe").onclick = () => { reset(); status("Restored the equipped recipe."); };
  el("craftApply").onclick = () => {
    if (custom) {
      if ((!custom.bomb && !custom.astral && !custom.effects.length) || !osfui.available()) return;
      const recipe = customRecipe();
      const error = customRecipeError(recipe);
      if (error) { status(error); return; }
      osfui.action("craftApply", "craft:new", recipe);
      return;
    }
    if (!draft.length || !osfui.available()) return;
    const recipe = JSON.stringify([el("spellName").value.trim(), draft]);
    status("Applying recipe…");
    osfui.action("craftApply", draft[0][0], recipe);
  };
  osfui.data.on("craftProgress", raw => {
    const columns=String(raw).split(",");
    const [level, cycles, magnitude, power] = columns.slice(0,4).map(Number);
    if (![level,cycles,magnitude,power].every(Number.isSafeInteger) ||
        magnitude < 100000 || magnitude > 10000000 || power < 10000 || power > 100000) return;
    const rank = "Level " + level + " / NG+" + cycles;
    if (!updatePassiveRanks(columns.slice(4)) && rank === craftRank && magnitude === maxMagnitude && power === maxLayerPower) return;
    maxMagnitude = magnitude;
    maxLayerPower = power;
    craftRank = rank;
    if (records.size) {
      if (custom) drawCustom();
      else renderDraft();
    }
  });
  osfui.data.on("craftStatus", message => status(String(message || "")));
  osfui.data.on("craftCurrent", value => {
    const next = String(value || "");
    if (next === equipped) return;
    equipped = next;
    if (records.size) { reset(); render(); }
  });
  osfui.data.on("craftRows", chunks => {
    try {
      const rows = JSON.parse(chunks.slice().sort().map(s => s.slice(4)).join(""));
      if (!rows.length) throw Error("empty");
      const liveMods = rows[0][9];
      if (Array.isArray(liveMods) && liveMods.length && liveMods.every(x => typeof x === "string")) {
        catalog.modifier = liveMods;
        if (picker) renderPickerList();
        render();
      }
      records.clear();
      timedOnly.clear();
      library = rows[0][8] || null;
      projectileFeatures = rows[0][7]?.[10] || {};
      knifeMask = rows[0][10] || 0;
      modKnives = rows[0][11] || [];
      bombChoices = rows[0][12] || [];
      [cores, coreCost, switchCost, patternVersion = 0, profileFlags = {}] = rows[0][7] || [{},0,0];
      shapeCosts = rows[0][7]?.[6] || {};
      cellCosts = rows[0][7]?.[8] || {};
      fieldCosts = rows[0][7]?.[9] || {};
      shapeModes = rows[0][7]?.[7] || {};
      const modeCodes = rows[0][7]?.[5] || "";
      let modeIndex = 0;
      for (const [id, name, school, cost, effects, material, parts = []] of rows) {
        const mode = modeCodes[modeIndex++];
        const search = [name, id, school, material, ...parts.map(partName), ...effects.map(e => effectName(e[0]))].join(" ").toLowerCase();
        for (const [key, amount, duration] of effects)
          if (amount === 0 && duration > 0) timedOnly.add(key);
        records.set(id, {name, school, cost, effects, material, search, parts, mode});
      }
      indexPatterns();
      const select = el("schoolFilter");
      select.length = 1;
      for (const school of [...new Set(rows.map(r => r[2]))].filter(Boolean).sort()) select.add(new Option(school, school));
      reset();
      render();
    } catch (_) {
      fieldError();
    }
  });
  function fieldError() {
    document.getElementById("hint").textContent = "SpellDB could not load. Reopen the grid to retry.";
  }
  return {
    ready: () => records.size > 0,
    clearCurrent: () => { equipped = ""; },
    equipped: () => {
      const recipe = storedRecipe();
      return recipe ? recipe[0] || (recipe[2] ? "Custom spell" : records.get(recipe[1][0][0]).name) : "";
    }
  };
})();

osfui.data.on("gridCells", hydrateCells);
osfui.data.on("gridRelays", hydrateRelays);
osfui.data.on("hiddenSpells", hydrateHidden);
osfui.data.on("activeBank", (v) => {
  activeBank = Number(v) || 0;
  if (shownBank === activeBank) shownBank = null;
  render();
});
osfui.data.on("storedBank", (v) => { storedBank = Number.isFinite(Number(v)) ? Number(v) : -1; render(); });
osfui.data.on("banks", (v) => { banks = Array.isArray(v) ? v : []; render(); });

// Other mods bound to the key that opened this menu get a button each. Rows:
// "kind;;mod;;action;;key;;our setting". kind "dll" = the press was kept from
// that mod and only the button reaches it; "osf" = it fired on the press too.
function renderKeyConflicts(rows) {
  const box = document.getElementById("keyConflicts");
  const list = document.getElementById("keyConflictsList");
  if (!box || !list) return;
  const mine = [];
  (Array.isArray(rows) ? rows : []).forEach((row, index) => {
    const [kind, mod, action, key, setting] = String(row).split(";;");
    if (mod && setting === "OpenGridKey") mine.push({ index, kind, mod, action, key });
  });
  list.textContent = "";
  box.hidden = mine.length === 0;
  if (!mine.length) return;
  document.getElementById("keyConflictsLabel").textContent = `Also on ${mine[0].key}`;
  for (const item of mine) {
    const button = document.createElement("button");
    button.type = "button";
    button.className = "osf-btn osf-btn--ghost key-conflict";
    button.textContent = item.mod;
    button.title = item.kind === "dll"
      ? `${item.mod} reads ${item.key} itself. The press was kept from it; this button passes it on.`
      : `${item.mod}: ${item.action}. It shares ${item.key} and fired with this menu; this button fires it again on its own. Rebind one of the two in OSF Settings to separate them.`;
    if (item.kind !== "dll") button.classList.add("is-shared");
    button.addEventListener("click", () => osfui.action("replayKey", item.index));
    list.appendChild(button);
  }
}
osfui.data.on("keyConflicts", renderKeyConflicts);

loadCatalog().then(() => {
  if (!osfui.available()) {
    setCell(ROOT.x, ROOT.y, TYPES.form, 0);
    pick = { type: TYPES.form, index: 0 };
    render();
    return;
  }
  render();
  osfui.ready.then(() => {
    osfui.action("setBank", SHOW + 99);
    osfui.action("refresh");
    osfui.action("craftRefresh");
    osfui.viewReady();
  });
});

document.addEventListener("DOMContentLoaded", () => {
  const byId = id => document.getElementById(id);
  const panel = byId("gunDesigner");
  const name = byId("gunName");
  const form = byId("gunForm");
  const family = byId("gunFamily"), chamber = byId("arc7Ammo");
  const pack = byId("arc7Pack"), quantity = byId("arc7Count");
  const sling = () => family.value === "arc7";
  const fuse = document.createElement("select");
  fuse.id = "arc7Fuse";
  const fuseRow = document.createElement("div");
  fuseRow.className = "craft-row";
  const fuseLabel = document.createElement("label");
  fuseLabel.append("Capsule fuse ", fuse);
  fuse.add(new Option("Standard - 1.0 s", ""));
  for (let ms = 100; ms <= 5000; ms += 100)
    fuse.add(new Option("Timed - " + (ms / 1000).toFixed(1) + " s", String(ms)));
  fuseRow.append(fuseLabel);
  const fuseHelp = document.createElement("p");
  fuseHelp.className = "osf-note";
  fuseHelp.textContent = "Detonates on contact or when the fuse expires, whichever comes first. Each sling has its own fuse.";
  byId("arc7Panel").append(fuseRow, fuseHelp);
  const parts = document.createElement("div");
  byId("arc7Panel").append(parts);
  function showPatterns(patterns) {
    const note = document.createElement("p");
    note.className = "osf-note";
    note.textContent = "Choose an unlocked modification for each empty slot. Crafting consumes the original recipe materials. Save the finished sling to capture parts.";
    parts.replaceChildren(note);
    const slots = new Map();
    for (const [key, label, point, slotName] of patterns) {
      if (!slots.has(point)) {
        const row = document.createElement("div");
        row.className = "craft-row";
        const field = document.createElement("select");
        field.style.maxWidth = "100%";
        field.add(new Option(slotName + " � No new part", ""));
        row.append(field);
        parts.append(row);
        slots.set(point, field);
      }
      slots.get(point).add(new Option(label, key));
    }
    if (!slots.size) note.textContent = "No modifications unlocked. Check research, perk ranks and Blacksite blueprints.";
  }
  let rounds = [];
  const formHelp = byId("gunFormHelp");
  const descriptions = [
    "",
    "Launches spell-filled grenades that release their payload on impact.",
    "Casts custom Spell Grid spells with Starborn power tags.",
    "Fires smaller, compressed spells in quick succession at reduced strength.",
    "Energy arrows leave damaging spell trails and burst on impact.",
    "Pack one carried bomb per round. Craft or refit a pistol for the selected ammunition. Each new sling needs two Caelumite. Dual Wield can assign an optional spell grid to each hand."
  ];
  const inputs = ["gunDamage", "gunRate", "gunReload", "gunCapacity"].map(byId);
  const select = byId("gunRecipes");
  const price = byId("gunPrice");
  const status = byId("gunCraftStatus");
  const button = byId("gunBuild");
  const sourceRow = document.createElement("label");
  sourceRow.className = "craft-row";
  sourceRow.textContent = "Build or refit";
  const source = document.createElement("select");
  source.id = "gunSource";
  source.style.maxWidth = "68%";
  sourceRow.append(source);
  sourceRow.hidden = true;
  price.parentElement.before(sourceRow);
  const hint = document.createElement("p");
  sourceRow.after(hint);
  let available = [];
  let stale = false;
  const save = document.createElement("button");
  save.type = "button";
  save.textContent = "Save design";
  button.before(save);
  const gate = document.createElement("p");
  gate.setAttribute("aria-live", "polite");
  status.before(gate);
  let rank = 0;
  let budgets = [], design = "";
  let recipes = [];
  let pending = false;
  const stats = () => inputs.map(input => input.valueAsNumber);
  function update() {
    const [damage, rate, reload, capacity] = stats();
    const valid = inputs.every(input => Number.isInteger(input.valueAsNumber) && input.checkValidity());
    const formIndex = sling() ? 5 : Number(form.value);
    byId("arc7Panel").hidden = !sling();
    byId("gunFormRow").style.display = sling() ? "none" : "";
    const round = rounds.find(r => r[0] === chamber.value);
    byId("arc7Stock").textContent = round ? round[2]+" loose bombs · "+round[4]+" packed rounds · "+round[0] : "No supported bombs loaded.";
    pack.disabled = !sling() || !round || pending || !osfui.available() ||
      !quantity.checkValidity() || !Number.isInteger(quantity.valueAsNumber) || quantity.valueAsNumber > round[2];
    const hasUpgrade = damage + rate + reload + capacity > 0 || formIndex !== 0;
    formHelp.textContent = descriptions[formIndex] || "";
    formHelp.hidden = !formHelp.textContent;
    price.textContent = valid && hasUpgrade
      ? (12 + damage + 2 * rate + reload + Math.ceil(capacity / 10)) + " fuse cells"
      : "Choose an improvement";
    const cost = 12 + damage + 2 * rate + reload + Math.ceil(capacity / 10);
    const locked = budgets.length > 0 && !(cost <= budgets[rank - 1]);
    const needed = budgets.findIndex(limit => limit >= cost);
    gate.textContent = !valid || !hasUpgrade || !budgets.length ? "" :
      locked ? (needed < 0 ? "Above current progression limits. You can still save this design." :
        "Requires Conduit rank " + (needed + 1) + ". Current rank " + rank + ". You can still save this design.") :
        "Conduit rank " + rank + " | " + cost + " of " + budgets[rank - 1] + " build points";
    const blocked = pending || !valid || !hasUpgrade || !name.value.trim() || !osfui.available();
    const savedCount = recipes.find(r => r[0] === (design || name.value.trim()))?.[6]?.length || 0;
    if (savedCount) gate.textContent += " | " + savedCount + " saved mods. Each missing mod costs its crafting ingredients.";
    const chosen = available.find(s => s[0] === source.value);
    button.textContent = chosen ? "Refit weapon" : "Craft gun";
    fuse.options[0].text = chosen && chosen[2] ? "Keep installed - " + ((chosen[3] || 1000) / 1000).toFixed(1) + " s" : "Standard - 1.0 s";
    source.disabled = family.disabled = chamber.disabled = fuse.disabled = pending;
    for (const option of source.options) {
      const row = available.find(s => s[0] === option.value);
      option.hidden = !!row && Boolean(row[2]) !== sling();
    }
    hint.textContent = stale ? "That weapon is no longer available. Select another weapon or choose Craft new." :
      chosen ? "Replaces " + chosen[1] + ". Compatible mods transfer. Unsupported mods return their crafting materials. Save captures this weapon’s current mods." :
      available.length ? "Choose an unequipped Conduit to replace it instead of making another." :
      sourceRow.hidden ? "" : "Carry one unequipped Conduit to refit. Remove favorites first. Compatible mods transfer.";
    if (sling() && !stale && !chosen) hint.textContent = "Select an unequipped ARC-7 to change its chamber. The original weapon is replaced.";
    button.disabled = blocked || locked || stale || (sling() && !round);
    save.disabled = blocked || stale || !budgets.length;
  }
  panel.addEventListener("toggle", () => {
    if (panel.open && osfui.available()) osfui.action("gunCraftRefresh");
    update();
  });
  source.addEventListener("change", () => {
    fuse.value = "";
    stale = source.value === "missing";
    update();
  });
  family.addEventListener("change", () => {
    fuse.value = "";
    source.value = select.value = design = "";
    stale = false;
    name.value = sling() ? "ARC-7" : "Custom Conduit";
    update();
  });
  chamber.addEventListener("change", update);
  quantity.addEventListener("input", update);
  pack.addEventListener("click", () => {
    if (pack.disabled) return;
    pending = true;
    update();
    osfui.action("gunCraftApply", JSON.stringify({packRound:chamber.value, count:quantity.valueAsNumber}));
  });
  form.addEventListener("change", update);
  [name, ...inputs].forEach(input => input.addEventListener("input", update));
  function submit(saveOnly) {
    if ((saveOnly ? save : button).disabled) return;
    pending = true;
    status.textContent = saveOnly ? "Saving design..." : source.value ? "Refitting..." : "Crafting...";
    update();
    const recipe = [name.value.trim(), ...stats()];
    if (sling()) recipe.push(5);
    else if (Number(form.value) !== 0) recipe.push(Number(form.value));
    const selected = available.find(s => s[0] === source.value);
    const request = saveOnly ? {save: recipe} : selected ? {refit: selected[0], recipe} : design || sling() ? {recipe} : recipe;
    if (sling() && !saveOnly) {
      request.chamber = chamber.value;
      if (fuse.value) request.fuseMs = Number(fuse.value);
      const keys = Array.from(parts.querySelectorAll("select"), el => el.value).filter(Boolean);
      if (keys.length) request.patterns = keys;
    }
    if (design) request.design = design;
    if (saveOnly && selected) {
      request.source = selected[0];
      // Subsequent builds should use the newly captured attachments.
      design = "";
    }
    osfui.action("gunCraftApply", JSON.stringify(request));
  }
  button.addEventListener("click", () => submit(false));
  save.addEventListener("click", () => submit(true));
  osfui.data.on("gunCraftStatus", message => {
    pending = false;
    status.textContent = String(message || "");
    update();
  });
  osfui.data.on("gunRecipes", value => {
    try { recipes = JSON.parse(String(value)); } catch (_) { recipes = []; }
    showPatterns(Array.isArray(recipes?.patterns) ? recipes.patterns : []);
    const keep = chamber.value;
    rounds = Array.isArray(recipes?.rounds) ? recipes.rounds : [];
    rounds.sort((a,b) => Number(b[2]+b[4]>0)-Number(a[2]+a[4]>0) || a[1].localeCompare(b[1]));
    chamber.replaceChildren(...rounds.map(([id,label,n,,ready]) => new Option(label+" · "+n+" loose / "+ready+" packed",id)));
    if (rounds.some(r => r[0]===keep)) chamber.value = keep;
    const previous = source.value;
    available = Array.isArray(recipes?.sources) ? recipes.sources : [];
    sourceRow.hidden = !Array.isArray(recipes?.sources);
    source.replaceChildren(new Option("Craft new", ""));
    available.forEach(([key, label]) => source.add(new Option(label, key)));
    stale = Boolean(previous) && !available.some(s => s[0] === previous);
    if (stale) source.add(new Option("Select a weapon", "missing"));
    source.value = stale ? "missing" : previous;
    budgets = Array.isArray(recipes?.budgets) ? recipes.budgets : [];
    rank = Number(recipes?.rank || 0);
    if (budgets.length) {
      [10000, 10000, 90, 1000000].forEach((limit, i) => { inputs[i].max = String(limit); });
      recipes = recipes.recipes;
    }
    if (!Array.isArray(recipes)) recipes = [];
    update();
    select.replaceChildren(new Option("Saved recipes", ""));
    recipes.forEach((recipe, i) => select.add(new Option(recipe[0] + (recipe[6]?.length ? " (" + recipe[6].length + " mods)" : ""), String(i))));
    const active = recipes.findIndex(r => r[0] === (design || name.value.trim()));
    select.value = active < 0 ? "" : String(active);
  });
  select.addEventListener("change", () => {
    if (select.value === "") { design = ""; update(); return; }
    const recipe = recipes[Number(select.value)];
    if (!recipe) return;
    design = recipe[6]?.length ? recipe[0] : "";
    name.value = recipe[0];
    fuse.value = "";
    family.value = recipe[5] === 5 ? "arc7" : "conduit";
    source.value = "";
    stale = false;
    form.value = sling() ? "0" : String(recipe[5] ?? 0);
    inputs.forEach((input, i) => { input.value = recipe[i + 1]; });
    update();
  });
  update();
});
