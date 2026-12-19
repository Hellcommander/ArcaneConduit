# Sorceress: Spellwright 0.13.0

## Counterseal

Counterseal is in row 3, column 7 of the Spellwright page. It requires Inscribe and level 12 under normal progression. Use Inscribe or Branding Clause to put Cinder Brand or Rime Brand on an enemy, then cast Counterseal on it while holding Power, Focus, or Shock. The newest eligible glyph you cast takes priority. The cursor preview uses the loader's overlay service.

| Your glyph | Cinder Brand · next attack animation | Rime Brand · moves three yards from the seal |
|---|---|---|
| Power | **Backdraft** sends three piercing fire bolts behind the attacker, away from its victim. | **Calving Stone** sends a piercing ice slab from the original mark along the enemy's direction of travel. |
| Focus | **Hollow Stroke** grants the intended victim +50 physical resistance for 12 frames. An ember seeks that victim and grants one second of life regeneration on arrival. | **Cold Read** leaves a footprint for three seconds. Aim a Lesser Formula at the footprint to cast it at the marked enemy. |
| Shock | **Forked Sentence** strikes the nearest second enemy within 12 subtiles, then the attacker. An isolated attacker takes one strike. | **Faultwire** strikes the marked enemy and enemies on the segment from its starting point. |

The brand and glyph are spent when the marker spawns. Gear-granted keys are ineligible. An armed mark lasts six seconds. Recasting on the same enemy replaces your previous mark. Counterseal requires Spellwright plugin 0.14.0 and MoveSlots. In D2RMM, enable Spellwright and MoveSlots and run Install Mods to rebuild your selected mod set.


0.12.0 (2026-11-29): **lobs throw over cover** (DESIGN.md 2e; the user: "throw over cover sort of
thing so it could move in a different pathing"). Needs plugin **0.13.0**. The server tracks each lob's
height on the same curve the client draws:
- high, it passes over walls, doors and bodies, so you can lob into a room or behind cover a bolt
  cannot reach;
- low, just after the throw and just before it lands, a missile-blocking wall stops it, or the first
  enemy under it catches it, and the spell goes off there.

A far throw goes high; a short one stays low. Writes `d2rloader\spellwright\lobs.txt`: start height 30,
cover height 60 (to tune in game). Not seen in game.

0.11.0 (2026-11-29): **Lobbing throws on a true arc** (the user: "implement true lobbing arcs"). Needs
plugin **0.12.0**. The game draws arcs only on the client, so the plugin makes the arcing copy on your
client and the lob carriers keep ClientSend 0 (the server's flat copy is not drawn). Other players'
lobs are not drawn on your screen (their client is another process). Not seen in game.

0.10.0 (2026-11-29): batch C of DESIGN.md 2d. Needs plugin **0.11.0**, **MoveSlots**, **StrikeEvents**
and **OnKill**:

| Clause | Cell, casts | What it does |
|---|---|---|
| Hammer | 6,5, 2 (after Loosed) | A formula's spell is not cast: it is loaded into your weapon (Loaded Hammer, 10 s). Your next weapon blow sets it off on the enemy you strike. One at a time; a new one replaces it. |
| Cascading | 6,7, 2 (after Imprinting) | Every enemy Convergence's results strike is marked for 2 s. One that dies marked sets the same spell off again where it falls, marking those it reaches, up to 3 times per cast. |

The mod writes `d2rloader\strikeevents\rules.txt` (Loaded Hammer, `domeleedamage` -> the hammer
carrier) and `d2rloader\onkill\rules.txt` (Cascading Clause, the Cascade Mark state -> the cascade
carrier), and lists both carriers in MoveSlots' `rows.txt`. The page is complete: all 15 items of
DESIGN.md 2d are on it (three cells stay free, 1-3 of column 7). Not done: the Hammer blow does not
knock back. Icons are stand-ins. Offline only. **Not installed, not seen in game.**

0.9.0 (2026-11-29): batch B of DESIGN.md 2d, the delivery clauses of column 5. Needs plugin
**0.10.0** and **MoveSlots** (without it these clauses do nothing and keep their casts):

| Clause | Cell, casts | What it does |
|---|---|---|
| Lobbing | 1,5, 3 (after Inscribe) | The result is thrown from you, over walls and bodies, and goes off where it lands (a thrown glyph stone). |
| Shelled | 3,5, 3 | It rides a slow amber shell that walks to the nearest enemy and breaks on it; after 4 s it goes off where it is. |
| Orbiting | 4,5, 2 | A violet orb circles you and strikes the first 3 enemies it touches, weaker each time (6 s at most). |
| Loosed | 5,5, 3 | A wisp in Bedlam's colours wanders and goes off on the first thing it meets: an enemy (1 time in 5 that enemy also uses one of its own skills at its allies) or **you** (it goes off at your feet and you take Loosed Recoil: -20% fire, cold and lightning resistance and a life drain for 3 s). |

Ricocheting (2,5) now follows Lobbing, and White Heat (1,6) needs Lobbing. The carriers are listed in
`d2rloader\moveslots\rows.txt` (routine 55). Not done: Hammer (6,5) and Cascading (6,7), batch C.
A lob flies straight (no drawn arc). Icons are Fire-tab stand-ins. Offline only: harness clean, plugin
test on the built tables 0 refused. **Not installed, not seen in game.**

0.8.0 (2026-11-29): the page **grows to the right** (the user: "expand the page with scrollpages
diablo 4 like skill pages"): columns 5-7, scrolled by drag, arrow keys or wheel, with one picture per
window position (`spwgrid2`-`spwgrid4`). Batch A of DESIGN.md 2d (approved by the user). Needs
plugin **0.9.0** (rider modes 11-18, pierces.txt, delay carriers):

| Skill | Cell · casts | What it does |
|---|---|---|
| Ricocheting Clause | 2,5 · 2 | After the result, it jumps from the enemy it struck to one near it, up to 3 times, weaker each jump. |
| White Heat Clause | 1,6 · 3 | Just before the result, a 1 s sear: -20% (+1% per 2 levels) to the resistance of the result's own element, at the point and every copy target. |
| Siphoning Clause | 2,6 · 3 | 2 mana (+1 per 4 levels) back for the point and every enemy a copy reached. |
| Delayed Clause | 3,6 · 2 | The result is written as a gold rune that goes off 2.5 s later at +4 levels. |
| Inverted Clause | 4,6 · 2 | A harmful result mends you instead (Inverted Mend: strong regeneration for 3 s at the result's level). |
| Glyph Shifter | 5,6 | A Formula of one key: the key it takes becomes the next (power and focus trade; burn -> frost -> shock -> burn). |
| Wild Brimming | 6,6 · 20 s | Every 4th Formula cast sets off a brimming surge (mostly boons, +3 levels). Steadying holds it back. |
| Gathering Clause | 4,7 · 2 | Convergence and Bedlam pull the enemies within 10 to the point first (not bosses). |
| Imprinting Clause | 5,7 · 3 | Convergence and Bedlam leave each enemy one of the keys they drew. |

Not done: Lobbing, Shelled, Orbiting, Loosed (batch B), Hammer and Cascading (batch C); until Lobbing
exists, Ricocheting hangs off Bedlam. The sears show only a tint (at copy targets Bedlam's hex mark).
Icons are Fire-tab stand-ins (Gathering, Imprinting and Glyph Shifter share cels with older skills).
Offline only: harness clean, plugin test on the built tables 0 refused. **Not installed, not seen in
game.**

0.7.0 (2026-11-29): the **Transposing**, **Overcharging** and **Steadying Clauses** (DESIGN.md 2c,
approved by the user) on the page's last three cells. Needs plugin **0.8.0** (rider modes 8-10,
swaps.txt, the riders.txt `backlash` column). They change what a formula cast becomes, so they go
with every clause that changes where it goes:

| Clause | Cell, level, casts | What it does |
|---|---|---|
| Transposing | 4,4 · 18 · 3 (after Branding) | Before the formula reads its keys, one element key turns into the next: Burn -> Frost -> Shock -> Burn. Power + Burn makes Power + Frost's spell; a turn into keys with no recipe surges. The Branding Clause brands with the turned key. A draw with no element key spends no cast. |
| Overcharging | 5,4 · 24 · 2 | +8 levels (self boons too; with Amplifying +11). Every cast puts **Overcharged** on you for 4 s: -25 all resistances and your life drains (twice Catalyst's drain); a second cast starts its time over. |
| Steadying | 6,4 · 30 · 3 | Formulas cannot surge. A matched draw ignores its chaos roll; a draw that would surge (too few keys, no recipe) fizzles and your keys stay on you. Convergence: no surges, enemies keep unmatched keys; Bedlam: no surge on top. Spends a cast only when it stopped something. |

The scrolled page picture (`spwgrid`) has the three new cells and the Branding -> Transposing ->
Overcharging -> Steadying arrows. The page is now full. Icons 42, 44 and 46 are Fire-tab stand-ins;
the clause states have no look. Offline only. **Not installed, not seen in game.**

0.6.0 (2026-11-29): **Inscribe** and the **Branding Clause** (DESIGN.md 2b, approved by the user),
so you choose which keys are on an enemy instead of waiting for an ailment. Needs plugin **0.7.0**
(brands.txt). Five **brands**, each its own curse state tinted in its key's colour and an enemy key
for Bedlam and Convergence like the ailments. Your key becomes the enemy key that Bedlam's Steal
turns back:

| Your key | Brand | Enemy key | Also |
|---|---|---|---|
| Frost | Rime Brand | Chill | -15% (+1 per 2 levels) cold resistance, 10% slower |
| Burn | Cinder Brand | Burn | -15% (+) fire resistance, -10% damage |
| Shock | Galvanic Brand | Venom | -15% (+) lightning and poison resistance |
| Focus | Daze Brand | Daze | -25% (+1 per level) attack rating |
| Power | Hex Brand | Hex | -10% (+1 per 4 levels) damage resistance |

A brand lasts 4 s + 1 s per 4 levels, within 2 + level/5 of where it lands, enemies only.
- **Inscribe** (cell 1,4, level 1, 6 mana): a Formula that consumes ONE of your keys at random and
  casts that key's brand at the point (tables only: casts.txt keys 1, five formulas). No key: Wild Surge.
- **Branding Clause** (cell 3,4, level 12, after Bedlam, 3 casts): while it is on, a formula result
  also brands what it struck with one of the keys that cast consumed: at the point, and at every
  enemy a chain, split or nova copy went to (from the carrier, so Bedlam's hex mark shows there). A
  self boon or a cast whose keys have no brand spends no cast.
- Convergence gets **Venom Rupture** (named Blightburst until 2026-11-29: Reimagined has a skill of that name; Venom + Venom: Venom now has two states, poison and the Galvanic
  Brand): a large poison burst with the plague look.
- The scrolled page picture (`spwgrid`) has the two new cells and the Bedlam -> Branding arrow.

Not done: the brands have no particle look of their own yet (a tint only; a brand cast at the point
from you shows nothing else). Icons 38 and 40 are Fire-tab stand-ins. Offline only: harness clean,
plugin test on the built tables 0 refused, Inscribe 5/5 and Convergence 15/15 covered. **Not
installed, not seen in game.**

0.5.0 (2026-11-29): **Bedlam**, the chaos spell (DESIGN.md 2a, approved by the user), in a fourth
column (cell 2,4, level 6, after Galvanize; the page scrolls right: SkillTab4 0.13.0+, picture
`spwgrid` for the scrolled window). Needs plugin 0.6.0 (chaos.txt, chaosrecipes.txt). Cast at one
enemy: two afflictions on it are torn out and pick one of ten tables (`raw` for an enemy with
nothing on it; Chill, Burn, Venom, Daze, Hex alone; Chill+Burn, Chill+Daze, Venom+Hex, Daze+Hex);
a row by weight: its own monster spell turned on an ally (echo) or cast back at it (borrow), a
hex (Turncoat Hex = the game's confuse, Mirror Hex = its iron maiden), a contagion burst at it
and every enemy near it, a swap of places and a snare, a stolen glyph (the matching Formula key on
you), or a price (Wild Backlash, Mana Burn, Dizzy Spell, Feral Gift on the enemy). Bad rows lose 3%
weight per level (75% at most); 15% chance of one of Convergence's surges on top. Transmutation's
banes (Heat Haze, Fragility, Short Circuit, Scalding Steam) and the confuse / iron maiden curses now
count as Hex for Convergence and Bedlam. Own looks (dev\build_effects.py, EffectLooks, CPU only):
Bedlam's hex mark (shown wherever a curse is cast from a carrier, also a clause's copies) and the
frost / flame / plague contagions are stock bursts recut with drawn violet/magenta/acid ramps.
Offline only: harness clean (alone and with the Sorceress page mods: 255 sor class skills), plugin
test on the built tables 0 refused. **Not installed, not seen in game.**


0.4.1 (2026-11-21), after the first in-game test: every result was invisible because its missiles
had CelFile null, one frame and one direction (how the game marks an unseen missile); each result
missile now takes the sprite columns of the stock missile whose HD look it borrows (36 of 48; the
pulse emitters and carriers stay unseen on purpose). Tooltip lines without a value were hidden
(type 74 hides a 0 value) and are now type 34, plain text. Needs plugin 0.5.1 (clauses no longer
spend a cast on a result they cannot bury or echo). Seen in game 2026-11-21 with 0.4.0: glyphs,
formulas consuming keys, Chaining, Amplifying, Splitting, Radiant and Convergence's surges work
(plugin log + kills); point results, Echoing and Buried showed no effect; the sprite fix was seen
working on 2026-11-26: the Wild Surge ring is drawn and kills.


0.4.0 (2026-11-21) adds six **clauses**, the user's spell buffs that are spent per cast and
reshape what the formulas make. Needs the Spellwright plugin **0.5.0**. Casting a clause puts it on
you for 40 s + 1 s per level or its number of casts, whichever ends first; each formula result it
can shape spends one. Clauses combine (Amplifying raises the level of the copies too). A boon on
you only takes Amplifying; only one of Splitting / Radiant / Buried replaces a cast, the others wait.

| Clause | Cell | Level | Casts | What it does to formula spells |
|---|---|---|---|---|
| Amplifying Clause | 1,2 | 1 | 2 | +3 levels |
| Chaining Clause | 3,3 | 12 (after Galvanize) | 2 | also strikes 2 more enemies within 10 of the mark |
| Echoing Clause | 4,3 | 18 (after Chaining) | 2 | goes off again at the point about 1.5 s later |
| Buried Clause | 5,1 | 24 (after Resonant Formula) | 3 | lies buried at the point for 10 s until an enemy steps on it |
| Splitting Clause | 5,3 | 24 (after Echoing) | 1 | instead: 3 copies at 2/3 level at random enemies within 10 of the mark |
| Radiant Clause | 6,1 | 30 (after Buried) | 1 | instead: a copy at 2/3 level at every enemy within 8 of you |

Echo and trap carriers exist for ring, point and curse results (routines 22, 28, 30); a fan result
is not buried or echoed (it goes off as usual and the clause stays). The carriers are unseen with a
small glow; the clause states have no look yet; icons are stand-ins (Fire tab cels 24-34).

Checked: harness alone (no problems, 0 warnings) and with Weather Magic, the other Sorceress page
mods, Skill Modifiers and Skill Tab Layout (no problems; 254 Sorceress class skills: with Skill
Modifiers' save limit set to 255 instead of "beside", Enchant gets no modifiers); the plugin's
loader on the written tables: 6 riders, 7 carriers, 0 refused, every draw still covered. Not seen
in game.


0.3.0 (2026-11-21) adds **Convergence**, the last tier (cell 6,3, level 30, after Greater Formula),
the first piece of the user's additions (DESIGN.md). Needs the Spellwright plugin **0.4.0**.
Every enemy within 12 of the point: two of the afflictions ON it are torn out at random and their
pair is cast as a spell at that enemy; each enemy also has a 35% chance of a wild surge from its own
table, by weight: Mana Torrent, Arcane Cascade and Glyphic Mend help; Glitter Storm and Wild Surge
do little; Backlash and Mana Leak hurt you. Enemy keys (`targetkeys.txt`, only states the tables
have): Chill (cold, freeze, Weather Magic's wmrimed), Burn (burning, wmparched), Venom (poison),
Daze (stunned, wmsoaked), Hex (amplifydamage, decrepify, lowerresist, weaken). Recipes: the 10
pairs, plus a double for each key on two or more states: 12 without Weather Magic, 14 with it.

| Keys | Result | Keys | Result |
|---|---|---|---|
| Chill + Burn | Thermal Rupture (fire ring) | Burn + Hex | Hellbrand (fire and magic resist down) |
| Chill + Venom | Frostbite Bloom (cold ring) | Venom + Daze | Nerve Rot (slow, slow attacks) |
| Chill + Daze | Splinter Shock (freezing burst) | Venom + Hex | Plague Mark (poison resist down, life drain) |
| Chill + Hex | Rimecurse (cold and physical resist down) | Daze + Hex | Unhinged (to-hit and defence down) |
| Burn + Venom | Toxic Flare (fire burst) | Chill + Chill | Absolute Zero (huge freeze) |
| Burn + Daze | Flashpoint (stunning burst) | Burn + Burn | Wildfire Bloom (big fire ring) |
| Hex + Hex | Doom (all resists down) | Daze + Daze | Stormcall Verdict (big stunning lightning) |

Checked: harness alone (no problems, 0 warnings) and with Weather Magic, the Sorceress page mods,
Skill Modifiers and Skill Tab Layout (no problems); the plugin's loader on those tables: 0 refused,
Convergence 12/12 (14/14 with Weather Magic) combinations covered. Not seen in game; stand-in looks
and icon. Renamed before any install because other mods had the names: Second Wind -> Glyphic Mend,
Thunderstrike -> Stormcall Verdict, Madness -> Unhinged.


0.2.0 (2026-11-19) adds two Formula skills, Transmutation and Resonant Formula, with 20 more
results; the first 21 are unchanged. Their ideas are taken from the author's own Elin MagicPlus
(fusion types Catalyst / Transmute / Echo, element pairs with a status each, the delayed rune,
Elemental Anchor) and Soulash 2 Chaos Weaving.

Status 2026-11-19: passes the offline mod harness (alone, and with Sorceress Second Pages,
Sorceress Elementalist and Skill Tab Layout), and its four plugin tables pass through the
Spellwright plugin's real table loader offline (5 keys, 5 casts, 41 formulas, 5 wild rows kept,
none refused, every draw covered; `<game>\mods\Spellwright\test\run_test.bat` with the harness
`--out` folder as third argument). Enabled (after Sorceress: Elementalist) and installed with
D2RMM on 2026-11-19 16:42 together with the Spellwright plugin: 59/59 mods, no errors, and the
installed tables pass the same loader check. **Not launched yet: nothing seen in game.**

A spell crafter page behind the Sorceress's Fire tab (SkillTab4 page 32). Spells put keyed effects
on you; a Formula skill consumes a fixed number of them at random; the keys consumed, in any
order, pick a hand-authored result spell that exists only as that formula's outcome. A surge is
only the fallback when no result is set.

Needs two D2RLoader plugins: SkillTab4 (0.7.0 or later) and **Spellwright 0.3.0**
(`<game>\mods\Spellwright`, routine 184; its DLL is built but not yet dropped into D2RMM's
`d2rloader\` folder). Without the Spellwright plugin the three Formula skills do nothing.

## The page

| Skill | Cell | Level | What |
|---|---|---|---|
| Glyph of Power | 1,1 | 1 | key **Power**: fire, lightning and cold damage up; mana recovery -25% |
| Glyph of Focus | 1,3 | 1 | key **Focus**: faster cast rate, mana recovery up; defence -25% |
| Kindle | 2,1 | 6 | key **Burn**: enemy fire resistance pierced; your cold resistance -20% |
| Rime | 2,2 | 6 | key **Frost**: enemy cold resistance pierced; your fire resistance -20% |
| Galvanize | 2,3 | 6 | key **Shock**: enemy lightning resistance pierced, run faster; defence -15% |
| Lesser Formula | 3,2 | 12 | consumes 2 keys: a strike |
| Transmutation | 3,1 | 12 | consumes 2 keys: a condition (a boon on you or a bane on enemies) |
| Formula | 4,2 | 18 | consumes 3 keys: a strike or a boon |
| Resonant Formula | 4,1 | 18 | consumes 3 keys: a spell that repeats, lies in wait or lingers |
| Spellcraft | 5,2 | 24 | passive: +8% damage per level to every result; mana recovery |
| Greater Formula | 6,2 | 30 | consumes 5 keys |

A keyed effect lasts 20 s + 1 s per level. Each key sits on one state, so a key cannot come up
twice in a draw and every draw has a formula: 10 pairs and 10 triples, each with two results
(which one depends on the Formula skill you cast), and one set of five.

## The formulas

All 41 are the `FORMULAS` list in `mod.js`; the mod refuses to install if a combination is
missing or listed twice for a skill. The results are a first pass of mine, meant to be edited
there. The first table is Lesser Formula / Formula / Greater Formula; the second is the 0.2.0
skills.

| Keys | Result | What it does (stock routine) |
|---|---|---|
| Power + Focus | Arcane Lance | 3 piercing magic lances in a fan (8) |
| Power + Burn | Searing Truth | fire burst at the target point (28) |
| Power + Frost | Shatterpoint | cold burst that freezes (28) |
| Power + Shock | Thunder Verdict | lightning burst that stuns (28) |
| Focus + Burn | Ember Script | fan of 5-9 fire bolts (8) |
| Focus + Frost | Rime Script | fan of 5-9 cold bolts (8) |
| Focus + Shock | Spark Script | fan of 5-9 fast lightning bolts (8) |
| Burn + Frost | Steam Burst | slow, long-lived fire ring round you (22) |
| Burn + Shock | Plasma Ring | fast lightning ring (22) |
| Frost + Shock | Static Hail | chilling ring (22) |
| Power + Focus + Burn | Sunlance | large fire burst (28) |
| Power + Focus + Frost | Glacial Axiom | large freezing burst (28) |
| Power + Focus + Shock | Storm Axiom | large stunning lightning burst (28) |
| Power + Burn + Frost | Thermal Shock | cold ring (22) |
| Power + Burn + Shock | Fulminate | fan of 7-13 piercing fire lances (8) |
| Power + Frost + Shock | Supercell | fast lightning ring (22) |
| Focus + Burn + Frost | Equilibrium | you: fire, cold and lightning resistance, mana recovery (18) |
| Focus + Burn + Shock | Quickening | you: faster cast rate and run speed (18) |
| Focus + Frost + Shock | Still Mind | you: damage reduced, defence, faster hit recovery (18) |
| Burn + Frost + Shock | Prismatic Ruin | enemies round the target point: all three resistances down (30) |
| all five | Grand Theorem | very large magic burst that stuns (28) |
| too few keys | Wild Surge | a small magic ring; what was there is still consumed |

| Keys | Transmutation (2 keys) | What it does |
|---|---|---|
| Power + Focus | Catalyst | you: fire, lightning and cold damage far up, but your life drains |
| Power + Burn | Cauterize | you: fast life regeneration for 5 s; fire resistance -15% |
| Power + Frost | Glass Skin | you: damage reduced, cold absorbed; you move 20% slower |
| Power + Shock | Live Wire | you: attackers take lightning damage |
| Focus + Burn | Heat Haze | enemies round the point deal less damage |
| Focus + Frost | Fragility | enemies round the point: defence and physical resistance down |
| Focus + Shock | Short Circuit | enemies round the point attack and move slower |
| Burn + Frost | Scalding Steam | enemies in a wide area are blinded: chance to hit far down |
| Burn + Shock | Paralysis | a burst that stuns for a long time and does almost no damage |
| Frost + Shock | Rimelock | a burst that freezes for a long time and does almost no damage |

| Keys | Resonant Formula (3 keys) | What it does |
|---|---|---|
| Power + Focus + Burn | Pyre Refrain | a fire burst at the point that repeats about three times |
| Power + Focus + Frost | Winter Refrain | a freezing burst that repeats |
| Power + Focus + Shock | Thunder Refrain | a stunning lightning burst that repeats |
| Power + Burn + Frost | Fracture Rune | lies in wait 2.5 s, then a very large freezing burst |
| Power + Burn + Shock | Detonation Rune | lies in wait 2.5 s, then a very large fire burst |
| Power + Frost + Shock | Tempest Rune | lies in wait 2.5 s, then a very large stunning lightning burst |
| Focus + Burn + Frost | Mending Loop | you: life regeneration for 10 s |
| Focus + Burn + Shock | Mana Vortex | you: mana recovery far up for 8 s |
| Focus + Frost + Shock | Overwrite | you: +1 to all skills (+1 per 10 levels) for a few seconds |
| Burn + Frost + Shock | Elemental Anchor | a point that pulses magic damage every second for 6 s |

The repeating and lingering results are an unseen still missile at the point that sheds its burst
every 20 or 25 frames (missile movement function 15); the delayed runes are a burst that stands
62 frames before it goes off. Renamed before any install because other mods had the names:
Deep Freeze became Rimelock, Brittle became Fragility.

Results are hidden skill rows (no class, not in saves). The plugin runs them from the caster at
the Formula skill's level.

## Files written

`skills.txt`, `skilldesc.txt`, `missiles.txt`, `states.txt` (main and classic tables),
`hd\missiles\missiles.json`, the skills strings, the skill tree layout (`Tab32`), and the
plugin's four tables under `global\excel\d2rloader\spellwright\` (and `base\`): 5 keys rows,
3 casts rows, 21 formulas rows, 3 wild rows, all by name, appended to what other mods wrote.

## Not done in 0.1.0

- Effects are borrowed stock looks, sounds are stock, icons are stand-ins (Fire tab cels).
- The results are built from stock routines; none has an effect drawn for it yet.
- Balance numbers are untested.

## To check in game

1. `d2rloader\logs\spellwright.log`: 5 keys, 5 casts, 41 formulas, 5 wild rows, no "is not a name"
   lines, and "10 of 10" four times and "1 of 1" drawable combinations with a formula.
2. The page shows behind Fire with eleven skills; each glyph tints you and shows in the tooltip.
3. Two glyphs up, Lesser Formula: both effects (and their stats) are gone and the result is cast.
4. One glyph up, Lesser Formula: Wild Surge, and the glyph is gone.
5. Whether the result's missiles are visible (they are made on the server).

## Rebuild steps

- Stock rows: `python "<toolkit>\Tools\DiabloII\StockRows.py" --game <game> <this folder>`
- Page picture: `python "<toolkit>\Tools\DiabloII\SkillTreeArt.py" draw --game <game> --class so
  --spec dev\spw_skill_page.json --out hd --name spwskilltree`; the window scrolled one column
  right: the same with `--spec dev\spw_grid.json --name spwgrid`
- Own looks: `python dev\build_effects.py` (CPU only; rewrites the AUTHORED block in mod.js)
- Harness: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>`
