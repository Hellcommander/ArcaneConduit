"use strict";

// Dual Wield mode of the Spell Grid view: the screen for MadScience.dll's DualWield
// module (SFCoreFixes plugins/DualWield). brew.js owns the header switch and fires the
// document event "arcmode" with the new mode.
// Data from arc_conduitcontroller.PublishDualWield:
//   dwAvailable "1"/"0"   "0" = MadScience.dll has no DualWield (or the script is missing)
//   dwState     ["000:<text>", "001:<text>", ...]  pieces of one JSON text:
//     { available, enabled, ready, whyNot, key, hold, offhand, offhandName, main,
//       items: [{ key, name, count, equipped, damage, reach }], result, seq }
//     offhand = item key ("Plugin.esm:LLLLLL") of the chosen weapon, "" = none.
//     ready = a tap of the power key would swing now; whyNot says why not.
//     result = message of the last action ("" = it worked), seq counts actions.
// Actions: dwRefresh; dw(verb, key) with verb "set" or "clear".
(() => {
  const $ = (id) => document.getElementById(id);

  let active = false;
  let connected = true;
  let state = null;
  let seenSeq = -1;

  function el(tag, cls, text) {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function send(verb, key) {
    if (osfui.available()) osfui.action("dw", verb, key ?? "");
  }

  function note(text) {
    const p = $("dwProblem");
    p.hidden = !text;
    p.textContent = text || "";
  }

  function render() {
    if (!active) return;
    if (!connected) {
      $("dwTitle").textContent = "Dual wield is not available";
      $("dwMain").textContent = "";
      $("dwState").textContent = "MadScience.dll with the DualWield module and its scripts (sfcf_dualwield) are needed.";
      $("dwList").textContent = "";
      $("dwClear").hidden = true;
      return;
    }
    if (!state) {
      $("dwTitle").textContent = "Reading your weapons...";
      return;
    }
    const key = state.key || "the power key";
    const hold = (Math.round((state.hold || 0.3) * 100) / 100).toString();
    const attack = state.attackKey || "Mouse 4";
    $("dwHelp").textContent = `Hold Left Alt while you equip a one-handed melee weapon (inventory or favorites key) and it goes to your left hand, or pick it here. It stays in your inventory. Alt+${key} puts the left-hand weapon in the Starborn power slot (or the power back); while it is there ${attack} attacks with it and ${key} does nothing. The same weapon in both hands takes two of it.`;
    $("dwTitle").textContent = state.offhandName || (state.offhand ? state.offhand : "No off-hand weapon");
    $("dwMain").textContent = state.main ? `Right hand: ${state.main}` : "Right hand: nothing";
    $("dwState").textContent = !state.enabled ? "Switched off in DualWield.ini."
      : state.ready ? `Ready: ${state.attackKey || "Mouse 4"} attacks with the left-hand weapon (Alt+${key} puts the power back in the slot).` : state.whyNot;
    $("dwState").className = "osf-note" + (state.ready ? " osf-note--info" : "");
    $("dwClear").hidden = !state.offhand;

    const host = $("dwList");
    host.textContent = "";
    if (state.runeRight || state.runeLeft) {
      host.appendChild(el("p", "osf-note", "Weapon rune layouts: build a spell in the grid, then save it to a weapon. Load its saved layout to edit it, and save again when finished. Unassigned weapons use the shared grid. Left-hand charge spells use tap power; channel and placement need the right hand."));
      [ ["Right hand", state.runeRight], ["Left hand", state.runeLeft] ].forEach(([hand, weapon]) => {
        if (!weapon?.key) return;
        const row = el("div", "brew-reagent ench-item");
        row.appendChild(el("div", "brew-reagent-head", hand + ": " + weapon.name));
        row.appendChild(el("p", "osf-note", !weapon.caster ? "This weapon does not support Conduit spell casting." :
          weapon.assigned ? "Independent rune layout saved" : "Using shared grid"));
        const tools = el("div", "ench-item-tools");
        [ ["runesave", "Save current grid"], ["runeload", "Load for editing"], ["runeclear", "Use shared grid"] ].forEach(([verb, label]) => {
          const button = el("button", "osf-btn ench-mini", label);
          button.type = "button";
          button.disabled = !weapon.caster || (verb !== "runesave" && !weapon.assigned);
          button.addEventListener("click", () => {
            send(verb, weapon.key);
            if (verb === "runeload") setTimeout(() => osfui.action("refresh"), 250);
          });
          tools.appendChild(button);
        });
        row.appendChild(tools);
        host.appendChild(row);
      });
    }
    if (!state.items.length) {
      host.appendChild(el("p", "osf-note", "You carry no one-handed melee weapon."));
      return;
    }
    state.items.forEach((it) => {
      const chosen = it.key === state.offhand;
      const row = el("div", "brew-reagent ench-item" + (chosen ? " is-on" : ""));
      const head = el("div", "brew-reagent-head");
      head.appendChild(el("span", "", it.name + (it.count > 1 ? ` x${it.count}` : "")));
      const meta = [];
      if (it.equipped) meta.push("in right hand");
      meta.push(`${Math.round(it.damage)} damage`);
      head.appendChild(el("span", "brew-reagent-meta", meta.join(", ")));
      row.appendChild(head);
      const tools = el("div", "ench-item-tools");
      const b = el("button", "osf-btn ench-mini", chosen ? "In the off hand" : "Put in the off hand");
      b.type = "button";
      b.disabled = chosen;
      if (!chosen && it.equipped && it.count < 2) {
        b.title = "This one is in your right hand: you need a second one, or switch the right hand to another weapon.";
      }
      b.addEventListener("click", () => send("set", it.key));
      tools.appendChild(b);
      row.appendChild(tools);
      host.appendChild(row);
    });
  }

  function adopt(pieces) {
    if (!Array.isArray(pieces) || !pieces.length) return;
    const text = [...pieces].sort().map((p) => String(p).slice(4)).join("");
    let next;
    try { next = JSON.parse(text); } catch (e) {
      note("The game sent a state this screen could not read.");
      return;
    }
    state = next;
    if (state.seq !== seenSeq) {
      const firstLook = seenSeq < 0;
      seenSeq = state.seq;
      if (!firstLook) note(state.result);
    }
    render();
  }

  $("dwClear").addEventListener("click", () => send("clear", ""));

  document.addEventListener("arcmode", (ev) => {
    active = ev.detail === "dual";
    if (!active) return;
    if (osfui.available()) osfui.action("dwRefresh");
    render();
  });

  osfui.data.on("dwAvailable", (v) => { connected = String(v) !== "0"; render(); });
  osfui.data.on("dwState", adopt);

  // Preview without the game: a sample so the layout can be checked in a browser.
  if (!osfui.available()) {
    state = {
      available: true, enabled: true, ready: true, whyNot: "", key: "Z", hold: 0.3,
      offhand: "Starfield.esm:0001AB", offhandName: "Sample Tanto", main: "Sample Rescue Axe",
      items: [
        { key: "Starfield.esm:0001AB", name: "Sample Tanto", count: 1, equipped: false, damage: 24, reach: 1 },
        { key: "Starfield.esm:0001AC", name: "Sample Rescue Axe", count: 1, equipped: true, damage: 31, reach: 1 },
        { key: "Starfield.esm:0001AD", name: "Sample Cutter", count: 3, equipped: false, damage: 12, reach: 1 },
      ],
      result: "", seq: 0,
    };
    seenSeq = 0;
  }
})();

