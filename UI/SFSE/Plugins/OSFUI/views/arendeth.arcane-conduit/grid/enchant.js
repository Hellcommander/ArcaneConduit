"use strict";

// Enchanting mode of the Spell Grid view: the screen for SFCF::ModAssembly
// (SFCoreFixes docs/MOD_ASSEMBLY.md). brew.js owns the header switch and fires
// the document event "arcmode" with the new mode.
// Data from arc_conduitcontroller.PublishEnchanting:
//   maAvailable "1"/"0"   "0" = MadScience.dll has no Mod Assembly
//   maState     ["000:<text>", "001:<text>", ...]  pieces of one JSON text:
//     { available, result, seq, rank, ranks, xp, nextXp, maxEffects, crossCategory,
//       slots:      [{ id, name, places, weapons, armor }],
//       effects:    [{ id, label, category, target, state }]      learned effects
//       assemblies: [{ id, name, slot, place, target, status, items,
//                      effects: [{ id, label, state }], cost: [{ name, count, have }] }],
//       items:      [{ key, name, kind, count, mods, equipped, assemblies: [id],
//                      modList: [{ key, name, point }] }] }       the object mods on it
//     Balance: effect.strength = the power it costs, assembly.power = their sum,
//     budget = the power one enchantment may hold at this rank, balance = "limit"
//     (over budget is refused), "scale" (numeric effects are weakened to fit;
//     assembly.scale < 1 then) or "off".
//     A slot with vanilla true ("ap:<attach point>") is an attach point items already
//     have: an enchantment there replaces the object mod sitting on it.
//     target / kind: 1 weapon, 2 armor. state: 0 active, 1 not learned, 2 source mod missing.
//     result = message of the last action ("" = it worked), seq counts actions.
// Actions: maRefresh; ma(verb, a, b, c) with the verbs of sfcf_modassembly.UiAction.
(() => {
  const $ = (id) => document.getElementById(id);
  const KIND = { 1: "weapon", 2: "armor" };
  const pw = (n) => (Math.round((Number(n) || 0) * 10) / 10).toString();

  let active = false;
  let connected = true;       // false: the script says there is no Mod Assembly
  let state = null;
  let selected = "";          // assembly id
  let filter = "";
  let seenSeq = -1;
  let armed = "";             // key of the button waiting for its second click

  function send(verb, a, b, c) {
    armed = "";
    if (osfui.available()) osfui.action("ma", verb, a ?? "", b ?? "", c ?? "");
  }

  function current() {
    return state ? state.assemblies.find((a) => a.id === selected) || null : null;
  }

  function note(text, info) {
    const p = $("enchProblem");
    p.hidden = !text;
    p.className = "osf-note" + (info ? " osf-note--info" : "");
    p.textContent = text || "";
  }

  // Destructive buttons ask for a second click.
  function twoStep(button, key, label, run) {
    button.textContent = armed === key ? "Click again to confirm" : label;
    button.classList.toggle("is-armed", armed === key);
    button.addEventListener("click", () => {
      if (armed === key) { run(); return; }
      armed = key;
      render();
    });
  }

  function el(tag, cls, text) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function renderSkill() {
    const rank = state.rank || 1;
    const top = state.nextXp < 0;
    const xp = Math.round(state.xp || 0);
    const cap = `up to ${state.maxEffects} effect${state.maxEffects === 1 ? "" : "s"} per enchantment` +
      (state.crossCategory ? ", from any attachment point" : ", all from one attachment point") +
      (state.balance && state.balance !== "off" ? `, ${pw(state.budget)} power` : "");
    $("enchRank").textContent = top
      ? `Rank ${rank} (highest): ${cap}`
      : `Rank ${rank}: ${cap}. ${xp} / ${Math.round(state.nextXp)} experience to rank ${rank + 1}`;
    $("enchXpBar").style.width = top ? "100%" : `${Math.round(Math.min(1, xp / Math.max(1, state.nextXp)) * 100)}%`;
  }

  function renderAssemblies() {
    const host = $("enchAssemblies");
    host.textContent = "";
    if (!state.assemblies.length) {
      host.appendChild(el("p", "osf-note", "No enchantments yet. Name one below and press Create."));
      return;
    }
    state.assemblies.forEach((a) => {
      const b = el("button", "brew-socket osf-card ench-chip" + (a.id === selected ? " is-filled" : ""));
      b.type = "button";
      b.appendChild(el("div", "brew-socket-name", a.name));
      const kind = KIND[a.target] ? `${KIND[a.target]}, ` : "";
      b.appendChild(el("div", "brew-reagent-meta", `${kind}${a.effects.length} effect${a.effects.length === 1 ? "" : "s"}, on ${a.items} item${a.items === 1 ? "" : "s"}`));
      b.addEventListener("click", () => { selected = a.id; armed = ""; render(); });
      host.appendChild(b);
    });
  }

  function renderCard() {
    const a = current();
    $("enchCard").hidden = !a;
    if (!a) return;
    const status = { ok: "", degraded: "some effects are unavailable and skipped", empty: "nothing in it can be applied", unknown: "" }[a.status] || "";
    $("enchKind").textContent = (KIND[a.target] ? `Enchantment for ${KIND[a.target]}s` : "Enchantment") + (status ? `: ${status}` : "");
    $("enchTitle").textContent = a.name;

    const slotBox = $("enchSlot");
    slotBox.textContent = "";
    state.slots.forEach((s) => {
      const o = el("option", "", s.name);
      o.value = s.id;
      o.selected = s.id === a.slot;
      slotBox.appendChild(o);
    });
    const slot = state.slots.find((s) => s.id === a.slot);
    const places = slot ? slot.places : 1;
    $("enchPlaceBox").hidden = places < 2;
    const placeBox = $("enchPlace");
    placeBox.textContent = "";
    for (let i = 0; i < places; i++) {
      const o = el("option", "", String(i + 1));
      o.value = String(i);
      o.selected = i === a.place;
      placeBox.appendChild(o);
    }

    const list = $("enchEffects");
    list.textContent = "";
    if (!a.effects.length) list.appendChild(el("li", "is-unknown", "No effects yet. Pick learned effects from the list on the right."));
    a.effects.forEach((e) => {
      const li = el("li", e.state === 2 ? "is-harmful" : e.state === 1 ? "is-unknown" : "");
      li.appendChild(el("span", "", e.label + (state.balance !== "off" && e.state === 0 ? ` (power ${pw(e.strength)})` : "") + (e.state === 2 ? " (its mod is not loaded: skipped)" : e.state === 1 ? " (not learned: skipped)" : "")));
      const x = el("button", "osf-btn osf-btn--ghost ench-mini", "Remove");
      x.type = "button";
      x.addEventListener("click", () => send("drop", a.id, e.id));
      li.appendChild(x);
      list.appendChild(li);
    });

    let power = "";
    if (state.balance && state.balance !== "off") {
      power = `Power ${pw(a.power)} of ${pw(state.budget)}. `;
      if (a.power > state.budget + 0.001) {
        power += state.balance === "scale"
          ? `Over your rank's limit: its numeric effects work at ${Math.round(a.scale * 100)}%. `
          : "Over your rank's limit: it cannot be applied until an effect is removed. ";
      }
    }
    $("enchCost").textContent = power + (a.cost.length
      ? "Applying costs " + a.cost.map((c) => `${c.count} ${c.name} (you carry ${c.have})`).join(", ") + "."
      : "Applying costs nothing.");

    const del = $("enchDelete");
    const fresh = del.cloneNode(false);   // drops the old listener
    del.replaceWith(fresh);
    twoStep(fresh, "delete:" + a.id, "Delete", () => send("delete", a.id));
  }

  function renderItems() {
    const host = $("enchItems");
    host.textContent = "";
    const a = current();
    const shown = state.items.filter((it) => !a || !a.target || it.kind === a.target || it.assemblies.length);
    if (!shown.length) {
      host.appendChild(el("p", "osf-note", "You carry no weapon or armor this applies to."));
      return;
    }
    const affordable = !a || a.cost.every((c) => c.have >= c.count);
    shown.forEach((it) => {
      const row = el("div", "brew-reagent ench-item");
      const head = el("div", "brew-reagent-head");
      head.appendChild(el("span", "", it.name + (it.count > 1 ? ` x${it.count}` : "")));
      const worn = it.equipped ? "equipped, " : "";
      head.appendChild(el("span", "brew-reagent-meta", `${worn}${it.mods} mod${it.mods === 1 ? "" : "s"}`));
      row.appendChild(head);

      const chips = el("div", "brew-traits");
      it.assemblies.forEach((id) => {
        const on = state.assemblies.find((x) => x.id === id);
        chips.appendChild(el("span", "brew-trait", on ? on.name : id));
      });
      row.appendChild(chips);

      const tools = el("div", "ench-item-tools");
      if (a) {
        const has = it.assemblies.includes(a.id);
        const b = el("button", "osf-btn ench-mini", has ? `Take ${a.name} off` : `Apply ${a.name}`);
        b.type = "button";
        if (has) {
          b.addEventListener("click", () => send("strip", it.key, a.id));
        } else {
          b.disabled = a.target !== it.kind || a.status === "empty" || !affordable;
          if (b.disabled) b.title = a.target !== it.kind ? "This enchantment is for another kind of item." : !affordable ? "You lack the materials." : "Nothing in it can be applied.";
          b.addEventListener("click", () => send("apply", it.key, a.id));
        }
        tools.appendChild(b);
      }
      row.appendChild(tools);

      // The object mods on the item: each can be used up to learn its effects,
      // or swapped out for the selected enchantment.
      (it.modList || []).forEach((m) => {
        const line = el("div", "ench-mod");
        const label = el("div", "ench-mod-name");
        label.appendChild(el("span", "", m.name));
        if (m.point) label.appendChild(el("span", "brew-reagent-meta", " " + m.point));
        line.appendChild(label);
        const btns = el("div", "ench-item-tools");
        const x = el("button", "osf-btn osf-btn--ghost ench-mini");
        x.type = "button";
        x.title = "Uses up this mod: it comes off the item and you learn its effects.";
        twoStep(x, `extract:${it.key}:${m.key}`, "Extract", () => send("extract", it.key, m.key));
        btns.appendChild(x);
        if (a && m.point && !it.assemblies.includes(a.id)) {
          const r = el("button", "osf-btn osf-btn--ghost ench-mini");
          r.type = "button";
          r.disabled = a.target !== it.kind || a.status === "empty" || !affordable || a.items > 0 && a.slot.toLowerCase() !== ("ap:" + m.point).toLowerCase();
          r.title = r.disabled
            ? (a.target !== it.kind ? "This enchantment is for another kind of item."
              : a.items > 0 ? "Other items carry this enchantment on another slot. Duplicate it to use it here."
              : !affordable ? "You lack the materials." : "Nothing in it can be applied.")
            : "Replaces this mod with the enchantment. The mod is lost.";
          twoStep(r, `swap:${it.key}:${m.key}`, `Replace with ${a.name}`, () => send("swap", it.key, a.id, m.point));
          btns.appendChild(r);
        }
        line.appendChild(btns);
        row.appendChild(line);
      });
      host.appendChild(row);
    });
  }

  function renderEffects() {
    const host = $("enchList");
    host.textContent = "";
    const a = current();
    const q = filter.trim().toLowerCase();
    const shown = state.effects.filter((e) => (e.target === 1 || e.target === 2) &&
      (!q || e.label.toLowerCase().includes(q) || e.category.toLowerCase().includes(q)));
    if (!shown.length) {
      host.appendChild(el("p", "osf-note", state.effects.length ? "No effect matches." : "You know no effects yet. Extract a modded weapon or armor piece."));
      return;
    }
    const full = a && a.effects.length >= state.maxEffects;
    shown.forEach((e) => {
      const inIt = !!a && a.effects.some((x) => x.id.toLowerCase() === e.id.toLowerCase());
      const wrongKind = !!a && !!a.target && a.target !== e.target;
      const b = el("button", "brew-reagent" + (inIt ? " is-on" : "") + (e.state !== 0 || wrongKind ? " is-failed" : ""));
      b.type = "button";
      const head = el("div", "brew-reagent-head");
      head.appendChild(el("span", "", e.label));
      head.appendChild(el("span", "brew-reagent-meta", KIND[e.target] + (state.balance !== "off" ? `, power ${pw(e.strength)}` : "")));
      b.appendChild(head);
      if (e.category) {
        const chips = el("div", "brew-traits");
        chips.appendChild(el("span", "brew-trait", e.category));
        b.appendChild(chips);
      }
      const tooStrong = !!a && state.balance === "limit" && a.power + e.strength > state.budget + 0.001;
      b.disabled = !a || inIt || wrongKind || full || tooStrong || e.state !== 0;
      b.title = !a ? "Select or create an enchantment first."
        : inIt ? "Already in this enchantment."
        : wrongKind ? `This enchantment is for ${KIND[a.target]}s.`
        : full ? `Your rank allows ${state.maxEffects} effect${state.maxEffects === 1 ? "" : "s"}.`
        : tooStrong ? `Too strong for your rank: needs ${pw(e.strength)} power, ${pw(Math.max(0, state.budget - a.power))} is left.`
        : e.state === 2 ? "The mod this effect comes from is not loaded." : "";
      b.addEventListener("click", () => send("add", a.id, e.id));
      host.appendChild(b);
    });
  }

  function render() {
    if (!active) return;
    if (!connected || !state || !state.available) {
      $("enchCard").hidden = true;
      ["enchAssemblies", "enchItems", "enchList"].forEach((id) => { $(id).textContent = ""; });
      note(!connected ? "Enchanting needs a MadScience.dll with Mod Assembly and the script sfcf_modassembly."
        : !state ? "Waiting for the game..." : "Enchanting needs ModAssembly.esm.");
      return;
    }
    if (!current()) selected = state.assemblies.length ? state.assemblies[0].id : "";
    renderSkill();
    renderAssemblies();
    renderCard();
    renderItems();
    renderEffects();
  }

  function adopt(pieces) {
    if (!Array.isArray(pieces) || !pieces.length) return;
    const text = pieces.map((p) => String(p).slice(4)).join("");
    let next = null;
    try {
      next = JSON.parse(text);
    } catch (err) {
      note(pieces.length >= 128 ? "Too many effects and items to show at once." : "The game sent a state this screen could not read.");
      return;
    }
    state = next;
    if (state.seq !== seenSeq) {
      const firstLook = seenSeq < 0;
      seenSeq = state.seq;
      if (!firstLook) note(state.result, false);
    }
    render();
  }

  $("enchNew").addEventListener("click", () => {
    const name = $("enchNewName").value.trim();
    if (!name) { note("Give the enchantment a name first."); return; }
    $("enchNewName").value = "";
    selected = "";            // the new one is picked when the state arrives
    pendingPick = name;
    send("create", name, "");
  });
  $("enchRenameGo").addEventListener("click", () => {
    const a = current();
    const name = $("enchRename").value.trim();
    if (!a || !name) return;
    $("enchRename").value = "";
    send("rename", a.id, name);
  });
  $("enchDuplicate").addEventListener("click", () => { const a = current(); if (a) send("duplicate", a.id); });
  $("enchExport").addEventListener("click", () => { const a = current(); if (a) send("export", a.id); });
  $("enchSlot").addEventListener("change", (ev) => { const a = current(); if (a) send("slot", a.id, ev.target.value, "0"); });
  $("enchPlace").addEventListener("change", (ev) => { const a = current(); if (a) send("slot", a.id, a.slot, ev.target.value); });
  $("enchSearch").addEventListener("input", (ev) => { filter = ev.target.value; if (state) renderEffects(); });
  ["enchNewName", "enchRename", "enchSearch"].forEach((id) => {
    $(id).addEventListener("keydown", (ev) => ev.stopPropagation());   // typing must not drive the grid
  });

  // A new enchantment is selected as soon as the game lists it.
  let pendingPick = "";
  const adoptAndPick = (pieces) => {
    adopt(pieces);
    if (pendingPick && state) {
      const made = [...state.assemblies].reverse().find((a) => a.name === pendingPick);
      pendingPick = "";
      if (made) { selected = made.id; render(); }
    }
  };

  document.addEventListener("arcmode", (ev) => {
    active = ev.detail === "enchant";
    armed = "";
    if (!active) return;
    if (osfui.available()) osfui.action("maRefresh");
    render();
  });

  osfui.data.on("maAvailable", (v) => { connected = String(v) !== "0"; render(); });
  osfui.data.on("maState", adoptAndPick);

  // Preview without the game: a sample so the layout can be checked in a browser.
  if (!osfui.available()) {
    state = {
      available: true, result: "", seq: 0, rank: 2, ranks: 5, xp: 130, nextXp: 300, maxEffects: 2, crossCategory: false, budget: 7, balance: "limit",
      slots: [
        { id: "enchantment", name: "Enchantment", places: 1, weapons: true, armor: true },
        { id: "rune", name: "Rune", places: 2, weapons: true, armor: false },
      ],
      effects: [
        { id: "SampleReceiverMod#0", label: "Sample Receiver: damage", category: "ap_gun_Receiver", target: 1, state: 0, strength: 4.2 },
        { id: "SampleReceiverMod#1", label: "Sample Receiver: fire rate", category: "ap_gun_Receiver", target: 1, state: 0, strength: 2.1 },
        { id: "SampleBarrelMod#0", label: "Sample Barrel: range", category: "ap_gun_Barrel", target: 1, state: 0, strength: 3.4 },
        { id: "SampleHelmetMod#0", label: "Sample Helmet Mod: carry weight", category: "ap_armor_Helmet", target: 2, state: 0, strength: 1.5 },
        { id: "GoneMod#0", label: "GoneMod#0", category: "", target: 1, state: 2, strength: 2 },
      ],
      assemblies: [
        { id: "a1", name: "Stormbreaker", slot: "enchantment", place: 0, target: 1, status: "ok", items: 1, power: 4.2, scale: 1,
          effects: [{ id: "SampleReceiverMod#0", label: "Sample Receiver: damage", state: 0, strength: 4.2 }],
          cost: [{ name: "Sample Material", count: 2, have: 5 }] },
        { id: "a2", name: "Old Import", slot: "rune", place: 1, target: 1, status: "degraded", items: 0, power: 5.4, scale: 1,
          effects: [{ id: "GoneMod#0", label: "GoneMod#0", state: 2 }, { id: "SampleBarrelMod#0", label: "Sample Barrel: range", state: 0 }],
          cost: [] },
      ],
      // (sample items below carry sample mods)
      items: [
        { key: "SampleRifle", name: "Sample Rifle", kind: 1, count: 1, mods: 2, equipped: true, assemblies: ["a1"],
          modList: [{ key: "SampleBarrelMod", name: "Sample Barrel", point: "ap_gun_Barrel" }, { key: "SampleReceiverMod", name: "Sample Receiver", point: "ap_gun_Receiver" }] },
        { key: "SamplePistol", name: "Sample Pistol", kind: 1, count: 2, mods: 1, equipped: false, assemblies: [],
          modList: [{ key: "SampleGripMod", name: "Sample Grip", point: "ap_gun_Grip" }] },
        { key: "SampleHelmet", name: "Sample Helmet", kind: 2, count: 1, mods: 1, equipped: true, assemblies: [] },
      ],
    };
    seenSeq = 0;
    selected = "a1";
  }
})();
