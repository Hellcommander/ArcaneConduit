# Druid: Cindertusk

Arendeth's Soulash 2 skill **Cindertusk Magic** (`<Steam>\Soulash 2\data\mods\arendeth_cindertusk`)
as a Druid skill page: the boar magic of charge and impact. 18 skills on page 78, behind the
Summoning tab. Version 0.4.0 (own boar bodies and effect meshes; 0.3.0: own icons from the Soulash
mod's tiles). **Not yet seen in game.**

Why the Druid (0.1.0 was a Barbarian page behind Combat Skills): seven of the 18 skills are the
herd (Spirit Boar, Dire Boar, Call of the Herd, Detonate Herd, Herd Instinct, Primal Echo, Herd
Calling), and they mirror the Summoning tree's Spirit Wolf, Dire Wolf and Grizzly; the fire is the
Druid's own (Firestorm, Molten Boulder, Volcano); the damage grows with Energy; and the boar body
is the Druid's. Every skill works in any form (skills.txt `restrict` 1, as the Druid's summons), so
in **Wild Boar** form (Druid: Wild Boar Form) the boar itself charges, gores and bellows.
"+X to Summoning Skills" also raises the page.

## 0.4.0 (2026-11-29): own boar bodies and effect meshes

The user asked for the mod's own meshes ("Yes, build them"). Nothing in them comes from a stock
creature or from the Wild Boar form's body.

- **Spirit Boar and Dire Boar** have bodies of their own, made with the toolkit's local AI chain
  (`dev\make_boars_ai.py`): an SD 3.5 picture (seeds 7811 and 9103), a TRELLIS.2 mesh, a UniRig
  skeleton and skin, and eight clips fitted to Wan2.2 videos (idle, fidget, gallop, gore, hooking
  thrusts, flinch, collapse, rear and bellow). `dev\boar_body.py` repaints the near-black AI hide
  (charcoal with thin ember cracks and a mane of flame for the Spirit Boar; charred brown with molten
  seams and smouldering bristles for the Dire Boar) and adds walk, run and dead clips.
  `ScaledMonster.py` (`dev\bodies.json`, the Sand Leaper as file format only) puts them in the
  game's format. Then `dev\own_body_files.py` writes their own definition, variant table and
  state machine for all 15 modes, renames the template's strings in the Granny files, and draws
  their own **legacy sprites** (tokens K7 and K8, eight directions, from their own models and clips;
  the timing goes through AssetMerge's animdata rows). Their monstats2 rows (looks, ember light)
  and their voice row `ctkboar` are written from empty columns. The voice uses the Wild Boar
  form's own boar sounds when that mod is installed, otherwise the boars are quiet. Only the
  dire wolf's monstats row (the pet AI) is still used, which is behaviour, not looks.
- **Effect meshes** (`dev\meshes_own.py`, assembled into `dev\build_meshes.py`, all built from
  numbers): a torn burning tusk for Boar Blast's shrapnel, basalt ember clods for Cinder Quake, a
  bowed wall of flame tongues for Ember Bellow, a heaved hoof crater for the charges and Boar Blast's
  burst, and a crown of molten slabs for Cinder Quake. They are shown straight from the missile
  definition, as the stock javelin shows its javelin, and drawn only when the **Asset Merge**
  plugin lists them (rows in mod.js).
- **Herd variants** (the user: "borrow assets from Wild Boar Form for Druid to make variants for
  this mod"): two more members of the same herd, made from the Wild Boar form's own body (the
  user's AI boar with its long tusks and druid spirals) through the same steps, so they have files
  of their own (legacy tokens X5 and X6). The **Cinder Sow** (charred hide, the spirals burning
  ember) is the herd's shield: twice a Spirit Boar's life and armour, less damage, slower. Call of
  the Herd's second, fourth and sixth boar are Sows. The **Ember Runt** (a young ash-grey boar with
  gold spirals) is quick and fragile: Primal Echo's and Herd Calling's rolls call Runts. Both count
  toward the one herd cap, gore, burst into the Boar Blast when they fall and obey Detonate Herd.

## 0.3.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
2 missiles, 2 deal their damage again, 1 fly on through enemies: `ctkbulldozewave` (damage + pass), `ctkboargore` (damage).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Requirements

- D2RMM, Diablo II: Resurrected 3.x with D2RLoader. Reign of the Warlock compatible.
- **SkillTab4** plugin 0.7.0+ (page 78).
- **Astral** plugin 0.1.0 (`<game>\mods\Astral`): Momentum, Gored, the dashes, the shoves, the
  calls. Without it the skills only deal their damage. It is not imported in D2RMM yet.
- **PetAI** plugin 0.10.0 (option `petTactics`, on): the boars rush, gore and bellow, and Detonate
  Herd's order. Without it the boars only strike in melee and Detonate Herd does nothing.
- **Asset Merge** plugin: the boars' bodies and the effect meshes are only drawn when it lists them.
- Optional: **Druid: Wild Boar Form**, placed above this mod: the boars then use its boar sounds.
- **IconSheets** plugin 0.1.0 (`<game>\mods\IconSheets`, option `ownIcons`, on): the skills' own
  icons. Without it they show stock Druid icons.
- Use a new Druid: the class has 18 more skills in its save. With the other Druid page mods the
  Druid has over 255 class skills (311 with all of them), so its characters need the **Skill
  Limits** plugin 0.2.0+ (or ClasslessPages) to load, and +skills on items need it too.
- The page's label: Skill Tab Layout (last in the list) puts it in the tab column; the Druid then
  has 14 extra tabs, which scroll through 11 slots (SkillTab4 0.13.0+). Without Skill Tab Layout
  (large font) the label sits at the right end of the upper label row (x 1022, y 1328).

## Options

| Option | Default | What it does |
|---|---|---|
| Boars use their own abilities (`petTactics`) | on | Writes the PetAI rows and gives Detonate Herd the command routine (179). |
| Own skill icons (`ownIcons`) | on | The Soulash icons on the Druid's icon sheet 78 (needs the IconSheets plugin). |
| +Skill scaling for bigger trees (`plusSkillScaling`) | on | The shared SkillTab4 0.9.0 switch. |
| Testing: all skills at level 1 (`testMode`) | off | No level or prerequisite requirements. |

## Skills

| Cell | Skill | Level | What it does | Soulash |
|---|---|---|---|---|
| 1,1 | Boar Charge | 1 | You are moved next to the enemy under the cursor; a burst strikes around it (70% weapon + physical) and the enemies there are thrown 2 aside. 1 Momentum. 3 s delay. | Boar Charge |
| 1,2 | Bristle | 1 | Self buff: physical damage reduced, attackers take damage, replenish life. 1 Momentum. | Bristle |
| 1,3 | Tusk Gore | 1 | A weapon blow that knocks back; 1 Gored on the enemy. | Tusk Gore |
| 2,1 | Impact | 6 | Passive: +8% physical damage of charges and Rampage per level; crushing blow. | Impact |
| 2,2 | Thick Hide | 6 | Passive: defense, life, physical resistance. | Thick Hide |
| 2,3 | Ember Bellow | 6 | Fire around you (30% weapon + fire), terror, sixteen waves that hurl back. | Ember Bellow |
| 3,1 | Pinning Charge | 12 | Moved next to one enemy: struck (80% weapon + physical), held in place, 2 Gored. | Pinning Charge |
| 3,2 | Herd Instinct | 12 | Passive: boars +10% damage and +8% life per level, fire damage on their tusks. | Herd Instinct, Cinder Hide |
| 3,3 | Spirit Boar | 12 | Summons a Spirit Boar (1, +1 per 5 levels up to 4). | Spirit Boar |
| 4,1 | Bulldoze | 18 | A wave through a line (100% weapon + physical, knockback); you follow it to each enemy it strikes. 2 Momentum. | Bulldoze |
| 4,2 | Primal Echo | 18 | Passive: the charges and the quake may call an Ember Runt (12%, +2% per level). | Primal Echo |
| 4,3 | Cinder Quake | 18 | At the cursor: fire and physical in a wide area, stun, enemies thrown 3 aside and hurled outward. | Cinder Quake |
| 5,1 | Rolling Thunder | 24 | Passive: more damage per Momentum, a longer and stronger Rampage, stamina recovery. | Rolling Thunder |
| 5,2 | Boar Mastery | 24 | Passive: all attributes, 1% per level up to 25%. | Boar Mastery |
| 5,3 | Dire Boar | 24 | Summons the Dire Boar (one). It gores and bellows fire when crowded. | Dire Boar |
| 6,1 | Call of the Herd | 30 | Three Spirit Boars and three Cinder Sows at once; the herd holds 3 more from now on. 30 s delay. | Call of the Herd |
| 6,2 | Herd Calling | 30 | Passive: +1 boar in the herd per 5 levels; Tusk Gore and Detonate Herd may call an Ember Runt. | Herd Calling, Endless Herd |
| 6,3 | Detonate Herd | 30 | Every boar of yours dies and bursts: fire, eight pieces of shrapnel, knockback. | Detonate Herd |

- **Momentum** (you, up to 8, 10 s): +3% damage and +2% speed per stack. At 8 it is spent and you
  **Rampage** for 6 s+ (+40% damage, speed, attack speed, your blows knock back), and the cast that
  tipped it strikes every enemy around it.
- **Gored** (enemy, up to 4, 8 s): it bleeds and takes 4% more physical damage per stack. At 4 the
  stacks are spent in a **Gore Burst** around it. Your boars' gores add Gored too.
- Fire parts grow by 1% per 2 Energy; boar damage and life by 1% per 4 Energy.
- Boars burst in a **Boar Blast** whenever they die, not only on Detonate Herd.

Skill ids differ from the shown names for two skills, because the names are taken on other pages:
Impact is `Boar Impact`, Rolling Thunder is `Herd Thunder`.

## How it is built

- **Dashes** (Boar Charge, Pinning Charge, Bulldoze): the Astral plugin's `haul` (the game's
  teleport routine). It is an instant move, not a run.
- **Shove aside**: Astral's `side`. **Hurled back**: missiles with the stock knockback flag, flying
  outward in a ring or along the line.
- **Momentum / Rampage**: Astral self kind 11: a hidden buff run by stock routine 18 at level =
  stacks; at 8 the hidden Rampage buff. The Rampage strike is the rule's `strike` read from your
  stacks before the cast.
- **Gored / Gore Burst**: Astral enemy kind 12: a mark missile whose end runs the curse routine
  with the hidden Gored row at level = stacks; the burst is the kind's break missile.
- **Tusk Gore**: Bash's attack routine plus the row's own missile, a pulse that adds the stack.
- **Summons**: stock routine 119, direct for Spirit Boar and Dire Boar, run by Astral for Call of
  the Herd (a chain of six pulses) and for the passives' rolls.
- **Detonate Herd**: PetAI command routine 179, slot 0 (the boar dies as its own killer); the
  blast is a monprop `death-skill` at level 4 / 12 / 20 by difficulty, growing with the boar's level.
- Astral kind numbers are shared by all mods. This mod takes **11 and 12**; Assassin: Astral Magic
  has 1-4. Astral Magic's script was changed to keep other mods' rows, so either order works.

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 18 skills show **the Soulash mod's own icons** (its `assets\abilities.png` and
`passive_skills.png` tiles, picked by each Soulash entry's `image` number),
set into a skill icon frame by `dev\build_icons.py`; `dev\icons_sheet.png` shows them. The script
names each skill's Soulash entry and reads its `image` from the Soulash mod's JSON.

Every skill has its Soulash namesake's tile; the seven passives (Impact, Thick Hide, Herd
Instinct, Primal Echo, Rolling Thunder, Boar Mastery, Herd Calling) use the Soulash passive tiles.

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
the Druid's icon **sheet 78** (`hd\global\ui\spells\druid\drskillicon_s78.sprite`, 36 frames, two per
skill) and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet 78, frame 0-34).
The Druid's class icon atlas is **not touched**, so this works with the Custom Icon Pack (any
theme, DLC ones too) and Skill Page Icons (its sheets are numbered from 1). `IconCel` keeps a stock
Druid frame: without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`. Rebuild:
`python dev\build_icons.py` (CPU only).

## Left out or changed from Soulash

- **Rooting Momentum** (weapon attacks build Momentum): needs a hook on weapon attacks, which
  Astral does not have.
- **The nine amplifiers**: Astral has no table for conditional rule changes, so most of them
  (extra stacks, Alloc: Boar, Overrun, Run-Up) cannot be expressed yet.
- Boars are not timed. Boars calling boars became Herd Calling's rolls on your own skills.
- Dire Charge's piercing line is PetAI's plain rush.

## Not done yet

- No drawn effect looks yet (no `dev\build_effects.py`): the charge impact, Gore Burst, Ember
  Bellow's roar and the fuse still use stock particle effects beside the own meshes. Bulldoze's
  wave has no spectral charging boar yet.
- Cast sounds are the Druid's own stock ones. The Soulash mod's 23 own sounds are not carried over
  (they would have to be sealed). Without Druid: Wild Boar Form the boars have no voice.
- Balance numbers are first guesses. The bleed (`hpregen` on a monster) is the least certain value.

## In-game checklist

1. `astral.log`: the 18 Cindertusk pulse rows armed, kinds 11 and 12 loaded.
2. Boar Charge on an enemy: you land beside it, it is struck, neighbours move aside; a Momentum
   state appears. Eight casts (or with Bristle): Rampage, and a strike around that cast.
3. Tusk Gore four times on one enemy: Gore Burst.
4. Spirit Boar, Dire Boar: their own bodies (ember-cracked charcoal boar, huge charred matriarch) at
   the right size, facing where they run; clips for idle, run, gore, bellow (Dire), hit and death;
   the same in legacy graphics. They rush, the gore leaves Gored, the Dire Boar bellows.
   Boar Blast throws burning tusks, Cinder Quake ember clods and a molten ring, Ember Bellow a wall of flame.
5. Call of the Herd: three Spirit Boars and three Cinder Sows (bigger, slower, ember spirals), at the cursor.
   Primal Echo / Herd Calling rolls: an Ember Runt (small, ash-grey, gold spirals, fast).
6. Detonate Herd: every boar bursts; `petai.log` shows the command given and obeyed.
7. Kill a boar by other means: it also bursts.
8. In Wild Boar form: Boar Charge, Tusk Gore, Bristle and Ember Bellow can be cast and animate
   (the form's attack and cast clips).

## Rebuilding

- Page picture: `python SkillTreeArt.py draw --game <game> --class dr --spec dev\ctk_skill_page.json --out hd --name ctkskilltree`
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`
- Icons: `python dev\build_icons.py` (the Soulash tiles -> `icons\<look>\...\drskillicon_s78`)
- Effect meshes: `python dev\make_build_meshes.py`, `python dev\build_meshes.py`, then
  `python AssetMerge.py models --mod <this folder>`.
- Boar bodies (GPU stages one at a time, never while the game runs): `python dev\make_boars_ai.py
  ref|mesh|fix|anim --boar spirit|dire`, turn the fixed mesh to face +Z (`mesh_edit.py fix ...
  --center --floor --min-luma 100` to `<boar>_oriented.glb`), `python dev\boar_body.py`,
  `python dev\make_body_preset.py`, `python ScaledMonster.py --preset dev\bodies.json --out <this
  folder>`, `python dev\own_body_files.py`, then AssetMerge models again.
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>` (clean alone; with Druid: Wild Boar
  Form and Assassin: Astral Magic in both orders; with all Druid page mods: clean with Skill Tab
  Layout; without it the harness reports three label overlaps among the other Druid mods, none
  with this one).
