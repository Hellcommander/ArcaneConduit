"use strict";

const SIZE = 5;
const CX = 2;
const CY = 2;
const ROOT = { x: 1, y: 0 };
const SCALE = 52;
const NS = "http://www.w3.org/2000/svg";
const TYPES = { empty: 0, form: 1, element: 2, modifier: 3, trigger: 4, seal: 5 };
const TABS = [
  { id: "form", label: "Spell", type: TYPES.form },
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
    document.getElementById("hint").textContent = "There is no second grid yet. Set one in Templates (F8).";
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
  const parts = [nameOf(TYPES.form, root.index) || "Spell"];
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
  const rootPx = pixel(ROOT.x, ROOT.y);
  paintDock(docks, L, rootPx.x, rootPx.y, rootCell.type === TYPES.form ? (forms[activeIndex] || "Spell") : "No spell", true, sockets, (ev) => {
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
  for (let y = 0; y < SIZE; y++) {
    for (let x = 0; x < SIZE; x++) {
      if (isRoot(x, y)) continue;
      if (!onBoard(x, y)) continue;
      setCell(x, y, 0, -1);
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
  if (ev.key === "Escape" && picker) {
    ev.preventDefault();
    closePicker();
    return;
  }
  const typing = ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA");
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
    osfui.viewReady();
  });
});
