# Best Of (compatibility patch)

Version 3.0.0. Lets many mods be used together and keep what each of them adds: skills, items,
levels and the rest. Best Of contains no other mod. Every mod stays its own entry in D2RMM, and
Best Of goes at the **bottom** of the list, where it sees the tables as all the mods above left
them. It repairs what they leave clashing, and writes to the D2RMM log the clashes and order
mistakes it cannot repair.

(Version 1.0.0 was a bundle that ran every mod inside itself. That was not what was wanted, so it
is gone.)

Best Of has a second, small entry: **Best Of (early part)** (`mods\BestOfEarly`). It is only
needed for a few mods that stop on something another mod left behind (see `EARLY` below), and goes
right above the mod it helps. What it changes is written to `global\bestof-early.json`, and Best Of
puts it back at the bottom of the list.

## The rules

The order rules live in the toolkit's **ModOrder masterlist**
(`Tools\DiabloII\ModOrder\masterlist.json`), which knows every mod in this D2RMM folder. ModOrder
(`Sort-D2RMods.ps1`) sorts and checks a whole list by it, the way LOOT does. `node ModOrder.js
bestof-rules` writes the same rules into the block between `// RULES-BEGIN` and `// RULES-END` in
`mod.js`, so Best Of warns about them at install time and `dev\fix_order.js` can use them. Edit the
masterlist, then rerun `bestof-rules`; do not edit the block by hand.

| Rule list | Meaning |
|---|---|
| `FIRST` | Mods at the top, right below the whole-file mods: the masterlist's "top" group in its rule order (Classless, Necromancer_V1.6, then the converted data mods) |
| `WHOLE_FILE` | Mods that copy whole tables or string files ("whole-file" group); they go above everything, `FIRST` included, so every mod below patches their copy instead of being wiped by it (Better and New Unique Items, Better Body Armors, QoL Map & Waypoint) |
| `ORDER` | Pairs where the first has to come before the second, each with its reason |
| `CLASHES` | Mods that break each other when both are ticked; only reported, never unticked |
| `AFTER_BEST_OF` | Mods allowed below Best Of: the "final" group (Skill Tab Layout, HD Art Match, Classless (finish)) |
| `EARLY` | When Best Of (early part) is needed, and above which mod (Charming Vendors, with VanillaDeluxe) |

## Fixing your own list

Use ModOrder: `Sort-D2RMods.bat` (or `Sort-D2RMods.ps1 gui` for a window) in the toolkit's
`Tools\DiabloII`. It reads the list straight from D2RMM's storage, so D2RMM can be open or closed,
and shows what it would move and why, plus missing plugins and mods that break each other.
`Sort-D2RMods.ps1 apply` puts the sorted order in (it saves the old list in
`<D2RMM>\modorder-backups\` first; `Sort-D2RMods.ps1 restore <that file>` puts it back).

`dev\fix_order.js` still works the old way (D2RMM started with `--remote-debugging-port=9333`;
`--apply`, or `--from <saved list.json>` for a saved list).

## Checking what an order loses

`node dev\loss_audit.js <out folder> [best|nobestof|<ids.json>]` runs the toolkit's ModHarness
with `--trace` on a list. It lists, per mod, the table cells, string fields and files that a mod
**below** it overwrote ("lost -> overwritten by"), and mods that failed. `--all` also shows the
wanted overrides (Best Of, Skill Page Icons, Skill Tab Layout, HD Art Match, Classless Pages). The full
report is `<out>\trace.json`. Set `MOD_HARNESS` if the toolkit is somewhere else.

## The recommended mod list

`dev\order.json` is made by ModOrder from your list of 2026-11-16: 85 mods on, in the sorted order,
and the ones left off with the reason. In short:

- The **whole-file** mods first (Better Body Armors, Better and New Unique Items, QoL Map &
  Waypoint): they copy entire tables, so every mod below, the conversions included, patches their
  copy. Below Reimagined, Better and New Unique Items wiped about 48,000 of its unique item values.
- **Necromancer_V1.6** next: it looks up plain-game Necromancer skills by name (Confuse, Poison
  Dagger), which Reimagined replaces; above it, it finds them.
- **Reimagined**, then **Rebirth**, both on. Rebirth is converted with rows "keep" now (set its Load
  order > Rows to "keep"), so its new levels 138-141 move behind Reimagined's (288-291) at install
  time, with its level presets and portal recipes.
- **Quill Rat Druid**, then **Giant Raven**, then **Wild Boar**; **Dual Throw** after Alchemy Tools,
  Knife Arts and Quill Rat; **Item Dictionary** before its Loot Guide Companion.
- The skill page mods in the middle; **Skill Page Icons**, **Automatic Rifts** and **Classless
  Pages** after them; **Best Of**; then **Skill Tab Layout** and **HD Art Match** last.
- **Resistance Curve** on and **Remove Monster Immunities** off; **All Druid Vines** off (All Druid
  Spirits And Vines does the same and more).

To put the list into D2RMM: start D2RMM with `--remote-debugging-port=9333`, run
`node dev\set_order.js` (it saves the list before in `dev\previous_mod_list.<time>.json`), restart
D2RMM, Install Mods with the game closed.

`node dev\scan_scenarios.js <out folder> best` tests the list offline with the toolkit's
ModHarness. Other scenarios (on your newest saved list) are `all`, `reim`, `rebirth` and `noconv`.

## What it repairs

Each repair has its own switch in the settings:

| Setting | Problem | Repair |
|---|---|---|
| Resistances | Resistance Curve and Remove Monster Immunities both on lower monster resistances twice | Drops Resistance Curve's monster curve (players keep theirs) |
| Classic missile table | The HD client picks a missile's look by its row in the main missile table, also in classic-rules games, which take the missiles from the classic table. Mods that add missiles to only one of the two make the rows drift apart (Frankenstein, Enhanced effects, Necromancer_V1.6) | Puts the classic table in the main table's row order. A missile only the main table has gets an inert row there; weapon missile numbers move with their rows |
| Pet types | Revamped Synergies Necromancer adds its golem pet types once for every pet type already there (a bug in it), so with other mods there are dozens of copies | One row per pet type: the last mod's version, at the first row's place |
| Strings | Mods that add the same entry twice (Recall Allies, Item Dictionary, runeword mods) | Drops entries that repeat an earlier one word for word; gives a new id to entries whose id is taken. Same Key with different text is only reported |
| Items: give unnamed items a name | An item whose name string no mod wrote (or a later string file replaced) shows its raw key | Adds a name string from its table name |
| Affix rows: keep the unsaveable ones from rolling (3.1.0) | Items save a magic prefix, suffix or automagic as an 11-bit row number (rows 0-2046); a later row is saved as another affix. Charming Vendors' one-prefix-per-class-skill goes past it with the skill page mods | Keeps rows past the limit out of drops and shops. With the Affix Limits D2RLoader plugin (`<game>\mods\AffixLimits`, 16-bit affix ids) set "Affix rows items can save" to 32767 and they stay |
| Renamed stock skills (3.2.0) | Conversions keep the stock skill rows but may rename them (Reimagined: VampireFireball -> Temp2, Cycle of Life -> CoL, Inferno Sentry -> Flameburst Sentry). Mods lower in the list that name the stock skill then point at nothing: Endgame maps' monsters lose their attacks, page skill synergies their source | Points such references (formulas, reqskill / sumskill, monster skills, missile skills, item properties) at the skill now in the stock row, only when that row still does what the stock skill did; references to replaced skills (Confuse -> Corpse Field) are reported. The stock rows are in mod.js (`dev\make_stock_skills.js`; rerun after a game patch) |
| Items and monsters without a name string (monsters 3.2.0) | Raw keys in game | Adds the name string in `strings\`. Since 3.2.0 a key `strings\` has also counts for `strings-legacy\` (that folder only overrides; before, 2429 items got their raw key as legacy name) |
| Strings: ids (3.2.0) | Two string files using the same id | The id set is shared by all string files of a folder |
| Classic missile table (3.2.0) | Missiles only the classic table has sat past the end of the main one (no HD effect in classic games) | The main table gets an inert row with their name at the same number |
| (only when Best Of (early part) ran) | Class skills without a required level, which Charming Vendors stops on; the early part gives them one for a moment | Puts their old required level back, and keeps any charm affix for them out of shops and drops |
| Report | Clashing mods ticked together; mods in an order that breaks them (including Classless not first, Better and New Unique Items not right below it, the early part missing or too low) | Writes them to the D2RMM log |

## Tested

On 2026-11-20, your D2RMM list (94 ticked mods), offline with the toolkit's ModHarness. D2RMM had
installed 93 of 94 (Charming Vendors stopped at the 2047 affix rows; fixed by its local "Affix id
limit" option, see the Affix Limits plugin in `<game>\mods\AffixLimits`):

| | Your order | Sorted (dev\order.json, 3.1.0 rules) |
|---|---|---|
| Failed mods | none (after the Charming Vendors fix) | none |
| Changes overwritten by a later mod | 24,561 | 17,548 |

The sort moves Reimagined above Rebirth (its levels), the new late mods (Automatic Rifts, Classless
Pages, The Abyss, Page Balance) below the page mods, and Best Of below Skill Modifiers and Skill Page
Icons (only Skill Tab Layout after it). 14 page mods, Page Balance, The Abyss and seven others were added to the
ModOrder masterlist that day. Best Of's fixes on the sorted list: classic missile table, 2 pet type
rows, 204 repeated strings, names for items without one.

### Content loss check (3.2.0, 2026-11-20, 97 mods)

The harness trace now tells overwritten values apart: *reverted* (a later mod put the plain game's
value back, which means it copied stock rows over an earlier mod's), *removed*, and *changed* (a
deliberate tweak). On the applied order 1,115 values were reverted and 835 removed. Nearly all came
from Buffed Unique Items, Buffed Set Items, Revamped Charms and All Druid Spirits And Vines
rewriting rows by stock name below the conversions. They are now `stock-lookup` mods above the
conversions: reverted 1,115 -> 127, and the conversions keep their redesigned uniques, sets,
affixes and Druid skills while the buffs stay on the rest. Also found and fixed:

- Rebirth below Reimagined dropped every change to a row Reimagined had renamed (88 uniques,
  18 skills, 10 set items, 4 sets, Spirit3...). Fixed in the toolkit's converter and Rebirth
  reconverted; its Spirit3 is now a row of its own.
- 203 references to renamed stock skills (Endgame maps' monsters, page skill synergies, a missile)
  pointed at their new names; 10 replaced skills reported.
- Classic-only missiles got a placeholder in the main table (tables now line up).

What the harness still reports is cosmetic (`*hcIdx` / `*Id` comment columns, missile names with
trailing digits inside single mods).

### 2026-11-16

On 2026-11-16, your D2RMM list (86 ticked mods), offline with the toolkit's ModHarness:

| | Your order | First sort (Rebirth first) | Now (whole-file first, both conversions) |
|---|---|---|---|
| Failed mods | 9 | 7 | none |
| Changes overwritten by a later mod | 163,336 | 33,167 | 26,943 |

What fixed the failures: sorting (Alchemy Tools, Charming Vendors); Necromancer_V1.6 above the
conversions; the page mods updated for Reimagined (Warlock 0.4.5, Rathma 0.2.1, Oaths 0.2.1,
Elementalist 0.1.1, Spiritborn 0.1.1); Rebirth's levels renumbered behind Reimagined's. Best Of
reports no order mistakes on the sorted list. What is still overwritten is mostly the conversions
changing the whole-file mods' copies, which is wanted.

Earlier (2.x, with Classless and Frankenstein): the 2026-11-14 recommended list of 73 mods ran with
no failures; on 2026-11-15 the fixed order of a 76-mod list had none either.

Not seen in game yet.
