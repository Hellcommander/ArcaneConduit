"use strict";

// Brewing mode of the Spell Grid view (docs/BREWING.md).
// Data from arc_conduitcontroller.PublishBrewing:
//   brewAvailable "1"/"0"
//   brewReagents  ["index|name|count|rarity|t1|t2|t3|t4|failed", ...]  carried reagents only
//                 failed "x" = already failed to brew with a current pick
//   brewPicks     "a,b,c,d"  catalog indices, -1 = empty (two required)
//   brewPreview   "kind|title|effect;effect|toxicity|purify|habit;habit|problem"
//                 kind potion = drink (adds toxicity), poison = weapon coating
//                 purify 0 locked, 1 off, 2 on; habit "Substance:chance%"
//   brewStatus    "toxicity|toxicityMax|buff;buff|habit;habit"
//                 habit "Substance:dependence%:stage:tolerance%"
//   brewResult    count brewed by the last "brew" action
// Actions: brewRefresh, brewPick(slot, reagent), brewClear, brewPurify("1"/"0"), brew(count).
(() => {
  const PICKS = 4;
  const GRID_LEAD = document.getElementById("viewLead").textContent;
  const BREW_LEAD = "Two to four reagents. Traits two of them share become the brew; rarer reagents and a trait's place on them set its strength, and your Alchemy or Medicine skill (whichever is better) scales it.";
  const DUAL_LEAD = "Carry a second one-handed melee weapon in your left hand. It takes the Starborn power's slot: Alt+Z switches the slot between the weapon and your power, and Mouse 4 attacks with the weapon.";
  const ENCHANT_LEAD = "Take the effects out of modded weapons and armor, combine them into an enchantment of your own, and put it on any item with a free place for it.";

  let mode = "grid";
  let available = false;
  let reagents = [];          // { index, name, count, rarity, traits[], failed }
  let picks = [-1, -1, -1, -1];
  let preview = null;         // { kind, title, effects[], toxicity, purify, habits[], problem }
  let status = { toxicity: 0, max: 100, buffs: [], habits: [] };
  let filter = "";

  const $ = (id) => document.getElementById(id);

  function parseReagents(rows) {
    if (!Array.isArray(rows)) return [];
    return rows.filter(Boolean).map((row) => {
      const p = String(row).split("|");
      return {
        index: Number(p[0]),
        name: p[1] || "?",
        count: Number(p[2]) || 0,
        rarity: p[3] || "",
        traits: p.slice(4, 8),
        failed: p[8] === "x",
      };
    });
  }

  function parsePreview(text) {
    const p = String(text || "").split("|");
    return {
      kind: p[0] || "none",
      title: p[1] || "",
      effects: (p[2] || "").split(";").filter(Boolean),
      toxicity: Number(p[3]) || 0,
      purify: Number(p[4]) || 0,
      habits: (p[5] || "").split(";").filter(Boolean).map((h) => {
        const [name, chance] = h.split(":");
        return { name, chance: Number(chance) || 0 };
      }),
      problem: p.slice(6).join("|"),
    };
  }

  function parseStatus(text) {
    const p = String(text || "").split("|");
    return {
      toxicity: Number(p[0]) || 0,
      max: Number(p[1]) || 100,
      buffs: (p[2] || "").split(";").filter(Boolean),
      habits: (p[3] || "").split(";").filter(Boolean).map((h) => {
        const [name, dep, stage, tol] = h.split(":");
        return { name, dependence: Number(dep) || 0, stage: Number(stage) || 0, tolerance: Number(tol) || 0 };
      }),
    };
  }

  function byIndex(i) {
    return reagents.find((r) => r.index === i);
  }

  function pick(reagentIndex) {
    if (picks.includes(reagentIndex)) return;
    const slot = picks.indexOf(-1);
    if (slot < 0) return;
    picks[slot] = reagentIndex;
    osfui.action("brewPick", slot, reagentIndex);
    render();
  }

  function unpick(slot) {
    if (picks[slot] < 0) return;
    picks[slot] = -1;
    osfui.action("brewPick", slot, -1);
    render();
  }

  function traitChips(traits) {
    const box = document.createElement("div");
    box.className = "brew-traits";
    traits.forEach((t) => {
      if (!t || t === "-") return;
      const chip = document.createElement("span");
      chip.className = "brew-trait" + (t === "???" ? " is-unknown" : "");
      chip.textContent = t;
      box.appendChild(chip);
    });
    return box;
  }

  function riskWord(chance) {
    if (chance >= 30) return "high";
    if (chance >= 10) return "moderate";
    if (chance >= 3) return "low";
    return "slight";
  }

  function renderSockets() {
    const host = $("brewSockets");
    host.textContent = "";
    for (let s = 0; s < PICKS; s++) {
      const r = picks[s] >= 0 ? byIndex(picks[s]) : null;
      const b = document.createElement("button");
      b.type = "button";
      b.className = "brew-socket osf-card" + (r ? " is-filled" : "");
      b.setAttribute("aria-label", r ? `Remove ${r.name}` : `Empty socket ${s + 1}`);
      if (r) {
        const name = document.createElement("div");
        name.className = "brew-socket-name";
        name.textContent = r.name;
        b.appendChild(name);
        b.appendChild(traitChips(r.traits));
      } else {
        b.textContent = s < 2 ? "Reagent" : "Optional";
      }
      b.addEventListener("click", () => unpick(s));
      host.appendChild(b);
    }
  }

  function renderPreview() {
    const p = preview || parsePreview("");
    $("brewKind").textContent = p.kind === "poison" ? "Weapon coating" : p.kind === "potion" ? "Potion: drink" : "Result";
    $("brewTitle").textContent = p.title || "Pick two to four reagents";
    const list = $("brewEffects");
    list.textContent = "";
    p.effects.forEach((e) => {
      const li = document.createElement("li");
      li.textContent = e;
      if (e.endsWith("(harmful)")) li.className = "is-harmful";
      if (e.startsWith("Unknown effect")) li.classList.add("is-unknown");
      list.appendChild(li);
    });
    const problem = $("brewProblem");
    problem.hidden = !p.problem;
    problem.className = "osf-note";
    problem.textContent = p.problem;

    const meta = [];
    if (p.kind === "potion") {
      meta.push(`Adds ${p.toxicity} toxicity when drunk (now ${status.toxicity} of ${status.max}).`);
      if (p.habits.length) {
        meta.push("Habit-forming: " + p.habits.map((h) => `${h.name} (${riskWord(h.chance)}, ${h.chance}%)`).join(", ") + ".");
      }
    } else if (p.kind === "poison") {
      meta.push("Applied to your weapon, not drunk. Adds no toxicity.");
    }
    $("brewCooldown").textContent = meta.join(" ");

    const purify = $("brewPurify");
    purify.hidden = p.purify === 0;
    $("brewPurifyBox").checked = p.purify === 2;

    $("brewGo").disabled = !available || p.kind === "none" || !!p.problem;
  }

  function renderStatus() {
    const frac = status.max > 0 ? Math.min(1, status.toxicity / status.max) : 0;
    const bar = $("toxBar");
    bar.style.width = `${Math.round(frac * 100)}%`;
    bar.classList.toggle("is-high", frac >= 0.75);
    $("toxLabel").textContent = frac >= 1
      ? `Toxicity ${status.toxicity} / ${status.max}: overdosed, Essence will not refill`
      : `Toxicity ${status.toxicity} / ${status.max}`;
    $("brewStatus").textContent = status.buffs.length ? `Active: ${status.buffs.join(", ")}` : "No brew active.";

    const host = $("brewHabits");
    host.textContent = "";
    status.habits.forEach((h) => {
      const li = document.createElement("li");
      const parts = [];
      if (h.dependence > 0) parts.push(`dependent ${h.dependence}%`);
      if (h.stage > 0) parts.push(`withdrawal stage ${h.stage}`);
      if (h.tolerance > 0) parts.push(`tolerance ${h.tolerance}%`);
      li.textContent = `${h.name}: ${parts.join(", ")}`;
      if (h.stage > 0) li.className = "is-harmful";
      host.appendChild(li);
    });
    host.hidden = !status.habits.length;
  }

  function renderList() {
    const host = $("brewList");
    host.textContent = "";
    if (!available) {
      const p = document.createElement("p");
      p.className = "osf-note";
      p.textContent = "Brewing needs ArcaneConduit_Brewing.esm.";
      host.appendChild(p);
      return;
    }
    const q = filter.trim().toLowerCase();
    const shown = reagents.filter((r) => !q || r.name.toLowerCase().includes(q) ||
      r.traits.some((t) => t && t !== "???" && t.toLowerCase().includes(q)));
    if (!shown.length) {
      const p = document.createElement("p");
      p.className = "osf-note";
      p.textContent = reagents.length ? "No reagent matches." : "You carry no reagents. Harvest plants and creatures, or buy them.";
      host.appendChild(p);
      return;
    }
    shown.forEach((r) => {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "brew-reagent" + (picks.includes(r.index) ? " is-on" : "") + (r.failed ? " is-failed" : "");
      if (r.failed) b.title = "Already tried with a reagent in the sockets: they share nothing.";
      const head = document.createElement("div");
      head.className = "brew-reagent-head";
      const name = document.createElement("span");
      name.textContent = r.name;
      const meta = document.createElement("span");
      meta.className = "brew-reagent-meta";
      meta.textContent = `${r.rarity} x${r.count}`;
      head.append(name, meta);
      b.append(head, traitChips(r.traits));
      b.addEventListener("click", () => pick(r.index));
      host.appendChild(b);
    });
  }

  function render() {
    if (mode !== "brew") return;
    renderSockets();
    renderPreview();
    renderStatus();
    renderList();
  }

  function setMode(next) {
    mode = next;
    const brew = mode === "brew";
    const enchant = mode === "enchant";   // enchant.js draws it and hears "arcmode"
    const dual = mode === "dual";         // dualwield.js likewise
    $("gridMode").hidden = mode !== "grid";
    $("brewMode").hidden = !brew;
    $("enchantMode").hidden = !enchant;
    $("dualMode").hidden = !dual;
    $("gyreMode").hidden = mode !== "gyre";
    $("viewTitle").textContent = brew ? "Brewing" : enchant ? "Enchanting" : dual ? "Dual Wield" : "Spell Grid";
    $("viewLead").textContent = brew ? BREW_LEAD : enchant ? ENCHANT_LEAD : dual ? DUAL_LEAD : GRID_LEAD;
    document.dispatchEvent(new CustomEvent("arcmode", { detail: mode }));
    document.querySelectorAll("#mode .osf-segment").forEach((b) => {
      const on = b.dataset.mode === mode;
      b.classList.toggle("is-on", on);
      b.setAttribute("aria-selected", on ? "true" : "false");
    });
    if (brew && osfui.available()) osfui.action("brewRefresh");
    render();
  }

  document.querySelectorAll("#mode .osf-segment").forEach((b) => {
    b.addEventListener("click", () => setMode(b.dataset.mode));
  });
  $("brewSearch").addEventListener("input", (ev) => { filter = ev.target.value; renderList(); });
  $("brewClear").addEventListener("click", () => {
    picks = [-1, -1, -1, -1];
    osfui.action("brewClear");
    render();
  });
  $("brewPurifyBox").addEventListener("change", (ev) => {
    osfui.action("brewPurify", ev.target.checked ? "1" : "0");
  });
  $("brewGo").addEventListener("click", () => {
    const n = Math.max(1, Math.min(99, Number($("brewCount").value) || 1));
    osfui.action("brew", n);
  });

  osfui.data.on("brewAvailable", (v) => { available = String(v) === "1"; render(); });
  osfui.data.on("brewReagents", (v) => { reagents = parseReagents(v); render(); });
  osfui.data.on("brewPicks", (v) => {
    const p = String(v || "").split(",").map(Number);
    picks = [0, 1, 2, 3].map((i) => (Number.isFinite(p[i]) ? p[i] : -1));
    render();
  });
  osfui.data.on("brewPreview", (v) => { preview = parsePreview(v); render(); });
  osfui.data.on("brewStatus", (v) => { status = parseStatus(v); render(); });
  osfui.data.on("brewResult", (v) => {
    const n = Number(v) || 0;
    const p = $("brewProblem");
    if (n > 0) {
      p.hidden = false;
      p.className = "osf-note osf-note--info";
      p.textContent = `Brewed ${n}.`;
    }
  });

  // Preview without the game: a sample so the layout can be checked in a browser.
  if (!osfui.available()) {
    available = true;
    reagents = parseReagents([
      "30|Mana Crystal|3|Rare|Restore Essence|???|Essence Flow|???|",
      "31|Mana Conductor|5|Uncommon|Essence Flow|???|???|Burn Oxygen|",
      "36|Life Essence|2|Rare|???|???|Essence Flow|Restore Essence|",
      "12|Hallucinogen Leaf|4|Rare|???|???|???|???|x",
    ]);
    preview = parsePreview("potion|Draught of Restore Essence III|Restore Essence 38 over 10s;Unknown effect|31|1|Essence craving:24;Comfort habit:3|");
    status = parseStatus("64|100|Essence Flow 40s|Essence craving:45:1:12");
  }
})();
