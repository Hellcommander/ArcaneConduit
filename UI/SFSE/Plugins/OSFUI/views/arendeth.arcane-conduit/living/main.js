(() => {
  "use strict";
  const el = id => document.getElementById(id);
  const write = (id, text) => { el(id).textContent = text; };
  let expiry;
  function meters(id, entries) {
    const group = el(id);
    while (group.children.length > entries.length) group.lastChild.remove();
    entries.forEach(([name, amount, warn], i) => {
      let row = group.children[i];
      if (!row) {
        row = document.createElement("div");
        row.innerHTML = '<span></span><div class="track"><i></i></div><b></b>';
        group.appendChild(row);
      }
      const value = Math.round(Math.max(0, Math.min(100, +amount || 0)));
      row.className = (warn ?? value < 35) ? "row warn" : "row";
      row.children[0].textContent = name;
      row.children[1].firstChild.style.width = value + "%";
      row.children[2].textContent = value + "%";
    });
  }
  function render(raw) {
    clearTimeout(expiry);
    if (!raw) { document.body.hidden = true; return; }
    let d;
    try { d = JSON.parse(raw); } catch { document.body.hidden = true; return; }
    if (!d || !Array.isArray(d.plates)) { document.body.hidden = true; return; }
    const species = (d.family || "Biometal").replace(/^sc(?=[A-Z])/, "").replace(/([a-z])([A-Z])/g, "$1 $2");
    write("name", species[0].toUpperCase() + species.slice(1));
    const cap = d.levelCap > 0 ? "/" + d.levelCap : "";
    write("level", (d.unity > 0 ? "NG+ " : "") + "LV " + d.level + cap + (d.wake > 0 ? " / Wake " + d.wake : ""));
    write("mood", d.mood);
    write("bpm", d.bpm + " BPM");
    const vitals = [["Hunger",d.hunger,d.hunger >= 75],["Stamina",d.stamina,d.stamina <= 20]];
    if (Number.isFinite(d.xpGoal) && Number.isFinite(d.xp)) {
      vitals.unshift(d.xpGoal > 0
        ? ["XP", Math.min(99, Math.floor(100 * d.xp / d.xpGoal)), false]
        : ["XP MAX", 100, false]);
    }
    if (Number.isFinite(d.essence)) vitals.push(["Essence",d.essence,d.essence <= 10]);
    if (Number.isFinite(d.weaponPower)) vitals.push(["Power",d.weaponPower,d.weaponPower <= 10]);
    vitals.push(["Waste",d.waste,d.waste >= 80]);
    meters("meters", vitals);
    meters("plates", d.plates);
    write("action", d.waste < 100 ? "" : d.held ? "Holding fire · Shift+C to retarget" : "Discharge in " + d.seconds + "s · Shift+C to fire");
    el("action").className = "warn";
    const tail = d.joints && d.tailSections > 0 && Number.isFinite(d.tailMetres);
    write("joints", tail ? d.tailSections + (d.tailSections === 1 ? " section" : " sections") +
      " / +" + d.tailMetres.toFixed(1) + " m" : d.joints ? d.joints + " joints" : "No body link");
    const move = Math.abs(d.bank) > 12 ? (d.bank < 0 ? "Banking left" : "Banking right") : d.speed > 8 ? "Swimming" : "Resting";
    write("motion", d.joints ? [d.hit ? "Recoil" : tail && d.tailContact ? "Tail bracing" : move, d.tracking ? "Head tracking" : "Head centered"].join(" · ") : "");
    write("kitten", d.kitten ? "Robo-Kitten perched" : "");
    document.body.hidden = false;
    expiry = setTimeout(() => { document.body.hidden = true; }, 1800);
  }
  if (window.osfui) {
    osfui.data.on("animal", render);
    osfui.viewReady();
  }
})();
