# Sorceress: Elementalist

Diablo IV's Sorceress as inspiration for the Diablo II Sorceress (source:
https://diablo4.wiki.fextralife.com/Sorceress_Skills): three new skill pages, two season pages with
her own season powers, Enchantments, Diablo IV skill modifiers and optional upgrades of stock skills.
Version 0.1.8 (2026-11-29: modifiers by right-click; 0.1.7: own meshes and sounds; 0.1.6: casts show; 0.1.1: works below Reimagined; 0.1.2: skill modifiers; 0.1.3: assets;
0.1.4: Burning fix; 0.1.5: OnHit rules, below). **Not yet run in game**; checked with the toolkit's `Test-D2RMod.ps1` alone, with
every option changed, and with all skill-page mods together (Skill Tab Layout last).

| Page | Behind | SkillPage | Skills | Option |
|---|---|---|---|---|
| Pyromancy | Fire Spells (Arcane Spells is 7) | 65 | 10 | always |
| Shock | Lightning Spells (Poison Spells is 6) | 66 | 10 | always |
| Frost | Cold Spells (Wind Spells is 5) | 67 | 10 | always |
| Malignant Hearts | Fire Spells | 68 | 4 | `seasonMalignant` (season page) |
| Chaos Perks | Lightning Spells | 69 | 4 | `seasonChaos` (season page) |

The season pages hold only the powers Diablo IV gave the Sorceress herself (not the powers all
classes shared): her four Malignant Hearts (Season of the Malignant) and her four Chaos Perks
(Season of Infernal Chaos). The generic season powers of Witchcraft and Sins of the Horadrim are
on the Amazon: Spiritborn mod's pages.

The Sorceress then has 68 class skills (98 with Sorceress Second Pages), plus 69 hidden classless
modifier skills with `skillModifiers` on (not class skills since 0.1.8). Use a new Sorceress.

## 0.1.8 (2026-11-29): modifiers by right-click, no page nodes

Skill modifiers are now picked by **right-clicking the skill on the tree** (SkillModifiers 0.8.0+
with SkillTab4 0.16.0+ open a picker beside the skill with its modifiers). The modifier nodes in
columns 4-12 are gone: no node skilldesc rows, node strings or scrolled `selmgrid` page pictures
(`modart\` stays on disk, unused). The 69 modifier rows keep their names and rows but are now
classless with no skilldesc (the Sorceress has 69 fewer class skills); modifiers.txt is unchanged.
Alt+click on the skill still cycles the choice. With `skillModifiers` off the output is
byte-identical to 0.1.7. Harness-clean, **not seen in game**.

## 0.1.7 (2026-11-29): own meshes and sounds

In game the skills still showed stock bodies under the new colours: Firefly flew the Bone Spirit
skull, Lightning Spear the Finger Mage's spider, Fire Serpent the Frozen Orb, Comet the Fire Ball's
head, Ice Shards and Hail Squall the Ice Bolt. They now have their own models, built from numbers
and painted in `dev\build_meshes.py` (19 models, albedo / normal / ORM maps each, read back with
both Granny readers; previews in `dev\meshes\preview`):

| Model | Skill | Shown |
|---|---|---|
| `sel_firefly` | Firefly | a fire beetle, its abdomen a glowing coal; flies in place of the skull |
| `sel_comet` | Comet | a molten rock, white-hot front, trailing spurs; in place of the Fire Ball head |
| `sel_serpent` | Fire Serpent | an obsidian serpent coiled at the target, reared, lava in its scale seams, flaming crest and horns; in place of the orb (its polar ground layers now carry the serpent coils) |
| `sel_spear` | Lightning Spear | a storm-crystal javelin with a forked zig-zag head and frozen arcs; in place of the spider |
| `sel_iceshard` | Ice Shards | a jagged ice spike with splayed crystals; in place of the Ice Bolt |
| `sel_fuse` | Living Bomb | a burning sigil on the ground (rings, rune stones, thorns, a coal fuse) under the fuse effect |
| `sel_glacier` | Glacier | a cluster of ice spikes standing where each spike erupts (1.2 s) |
| `sel_hailstone` | Hail Squall | hailstones in the falling ice's mesh layer |
| `sel_iceblade` | Ice Blades | curved ice blades circling the spot for the skill's 6 s (the armour shrine's looping plate layer, stacked on the burst) |
| `sel_frostchip` | Ice Blades, Deep Freeze | ice slivers in the frozen-orb burst |
| `sel_glacierspike_a/b/c` | Glacier | spike clusters flung up by the ice break (its six chunk meshes) |
| `sel_omnibolt` | Omnipower | a bolt of three braided strands (fire, frost, storm) meeting in a crystal point; in place of the Fire Bolt's flame head |
| `sel_stormorb` | Ball Lightning, Crackling Energy, Unstable Currents | a dark geode split by lightning veins with crystal spikes breaking out, inside the crackling ball |
| `sel_flameplate` | Flame Shield | tongues of fire-glass circling her (state overlay) |
| `sel_iceplate` | Ice Armor | faceted lenses of clear ice circling her (state overlay) |
| `sel_stormshard` | Unstable Currents | jagged crystals of trapped lightning circling her (state overlay) |
| `sel_icetomb` | Deep Freeze | a shell of ice crystals round her (state overlay, the energy shield's orb layer) |

The first seven and Omnipower's / the balls' are shown straight from the missile definition (`OWN_MODELS` in mod.js, a
ModelDefinitionComponent as the stock javelin shows its javelin; the look hides the stock layer
with a transparent texture). The rest sit in stock effects' mesh layers for their motion.
mod.js can now stack several looks on one missile (`LOOKS` rows with the same missile) and take a
look from a state overlay (`'@common/shrine_armor'`, placed at `OVERLAY_Y`).

**Own state effects.** Every state of the pages showed a stock overlay (the burning flames, the
stun stars, Lower Resist's curse mark, Frozen Armor, Battle Command) or nothing at all (Unstable
Currents and Hail Squall: copies of Armageddon's state, which has no overlay). Each now has its
own overlay (`OVERLAYS` in mod.js: a stock overlay's row and HD definition as the carrier, this
mod's look from `dev\build_effects.py`):

| Overlay | State (skills) | Look |
|---|---|---|
| `selburnfx` | Burning (Firefly, Fire Bolt upgrade, the burn marks of the modifiers) | hellfire tongues in the mod's own flame art |
| `selflameshieldfx` | Flame Shield | `sel_flameplate` fire-glass tongues circling, fire-tinted glow |
| `selicearmorfx` | Ice Armor | `sel_iceplate` ice lenses circling, ice glow |
| `seljoltfx` | Jolted (Static Lash) | crackling arcs (`sel_crackle`) in the storm ramp round the head |
| `selelectrofx` | Electrocution | a drawn storm sigil (`sel_stormsigil`, two rings, six bolts) in violet |
| `selunstablefx` | Unstable Currents | `sel_stormshard` crystals circling, violet glow |
| `selhailfx` | Hail Squall | a frost storm (Shiver Armor's swirl, frost ramp) throwing drawn hailstones (`sel_hailbits`, 2x2 atlas) |
| `seldeepfreezefx` | Deep Freeze | `sel_icetomb` crystal shell in the shield orb's layer, ice skin, ice tint |
| `selexplosivefx` | Explosive Combinations | Battle Command's halo bands with a drawn band of flame, crystal and bolt runes (`sel_runeband`) in a fire-frost-storm ramp |

The overlay rows go into `overlay.txt` of both table folders; the HD definitions into
`hd\overlays\common\` / `hd\overlays\sorceress\` (where the game looks for the carrier's
Character).

**Needs the AssetMerge D2RLoader plugin** to draw the models (the 19 rows in the
`<assetmerge:models>` block of mod.js; rebuild with `AssetMerge.py models --mod <this folder>`
after `dev\build_meshes.py`). Without it those pieces are invisible; the effects still show.

Own sounds: see "Sounds" below. Harness-clean; **not seen in game**: model sizes and heights
(`OWN_MODELS` y / scale), whether a hidden layer leaves nothing behind, the blade ring's height
on a missile, and how the circling plates and the ice tomb sit on the Sorceress are first-test
items.

## Sounds (option `ownSounds`, 0.1.7)

14 cast sounds made for this mod by `dev\build_audio.py` (the toolkit's audio stage: Stable Audio
from the indexed library's AI-allowed references, three to five seeds each, the CLAP listener
picks the take, copy check against the library passed), sealed with the SealedAudio plugin
(`dev\sealed\sealedaudio-sorceresselementalist.zip`, copied to D2RMM's `d2rloader` folder for
import; nothing ships loose). Credits: Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM
(`dev\audio\credits.json`).

| Sound | Skills |
|---|---|
| `sel_firefly` | Firefly |
| `sel_flame_ward` | Flame Shield, Wreath of Fire |
| `sel_serpent` | Searing Trails, Fire Serpent |
| `sel_bomb` | Living Bomb, Explosive Combinations |
| `sel_comet` | Comet |
| `sel_lash` | Static Lash, Electrocution |
| `sel_spear` | Lightning Spear |
| `sel_ball` | Ball Lightning, Crackling Energy |
| `sel_thunder` | Thunderclap, Unstable Currents |
| `sel_shards` | Ice Shards, Ice Blades |
| `sel_ice_armor` | Ice Armor |
| `sel_frost_gale` | Cold Front, Hail Squall |
| `sel_freeze` | Glacier, Deep Freeze |
| `sel_omnipower` | Omnipower |

Off: the stock Sorceress cast sounds. Not heard in game.

### Ball Lightning: an orb of electricity (0.1.7, option `ballLightningArcs`)

The user's design (2026-11-29). Inspired by the Ball Lightning of Path of Exile (Grinding Gear
Games) and the ball-lightning spells of other games, but not a copy: Path of Exile's ball does not
collide, while this orb strikes what it touches, has lightning nodes bound to it that strike on
their own cooldowns, burns out faster the more foes it plows through and ends by releasing them.

- The orb flies slowly (150 frames, 6 s, at most), **passes through foes and strikes each one it touches**
  (its own collision, the skill's damage).
- **Nodes**: 3 lightning sub-missiles (+1 every 5 levels) are attached to it. Every node that is
  off its cooldown strikes the nearest foe in sight within 7 subtiles (the ready nodes take a foe
  each, nearest first) with an arc: a short fast bolt (own copy of Lightning Strike's missile) that
  strikes the first foe it meets. Then that node waits 12 frames (about half a second) on its own
  cooldown; a node with no foe in reach stays ready. Nodes are never used up. Ready nodes prefer new
  targets (foes no node struck in the last two cooldowns come first); with more ready nodes than
  foes the rest double up on the same foes (a shotgun).
- **Lightning goes for metal**: conductors count as 1.6 times closer and are reached 1.6 times
  further (pull 160 %). Conductors are monsters that show metal (a metal weapon or shield in hand,
  heavy armour, and Doom Knights: read from the install's monstats / monstats2, so
  converted mods' monsters count too) and foes under Electrocution or Jolted (Static Lash). A
  conductor an arc strikes **passes the charge on**: two frames later two arcs jump from it to the
  two foes nearest it within 5 subtiles (they do not spread again; once per conductor per tick).
- **Burnout**: every foe it touches (each once) cuts 5 frames from its life: plowing through ten foes
  costs a third of it, so it stays a piece of the fight; grazing a pack keeps it alive longest.
- **Release**: when its time is up it releases all its nodes at once as arcs, at the foes within
  8 subtiles (nearest first, round again), or out in a ring when none are there.

The arcs, burnout and release are the **Ballistics** D2RLoader plugin's (0.5.0: `orbs.txt`, see its
README); 0.5.0 is staged in D2RMM's `d2rloader` folder (imported at D2RMM's next start). Without
the plugin the orb only pierces. The skill modifiers' hexes (Overcharge, Jolting Burst) ride the
arcs (OnHit rule for the arc row). Option off: the old ball (shocks under it, bolts at its end).
**Its look is an effect written for this mod** (the toolkit's `EffectWriter.py`, the first one): six
layer groups of three game effects in a graph of their own (`dev\build_effects.py` WRITTEN
'ballorb', written to `dev\written`, not shipped), then the `pball` look puts the mod's own art on
every layer: a beaded charge ring and a corona of jagged rays on the glow cards (with the light),
own curling plasma in the mist (new white-blue ramp `pball`), own branching arcs and long crackles
(2x2 atlases, roots at the bottom as the game's arc atlases draw them), own contact flash, and the
own node crystals (`sel_stormnode`, white-hot core, violet-blue points) circling the orb in place of
the armour shrine's shields. Carriers of the layer groups (their motion): basic preset Root, the
Lightning Spire's ambient ball (orb glow, mist, core arcs, crackles), the armour shrine overlay
(circling layer). mod.js shows it through the `@written/ballorb` look (`WRITTEN`: it stands in the
Ball Lightning missile's definition). The geode core stays on Crackling Energy and Unstable
Currents. A written effect has **not been seen in the game yet**: whether the game loads it is the
first thing to check. Harness-clean with the option on and off;
**not seen in game**.

## 0.1.6 (2026-11-26): casts show again

Comet, Lightning Spear, Ball Lightning and Glacier (and their `selm ... hit` modifier rows) were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## 0.1.5 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
14 missiles, 13 deal their damage again, 10 fly on through enemies: `selffmonbonespirit` (damage), `selwfdiabwall` (damage + pass), `selwrdiabfire` (damage + pass), `selctfireball` (pass), `selfediabfire` (damage + pass), `selallightningstrike` (damage + pass), `sellsfingermagespider` (damage + pass), `selblcatapultchargedballbolt` (damage), `selcecatapultchargedball` (damage + pass), `seltcchargedbolt` (damage + pass), `seliafrozenorbbolt` (damage), `selibfrozenorbexplode` (damage + pass), `selcffrostnova` (damage + pass), `selomfirebolt` (damage).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## 0.1.4 (2026-11-20): Burning no longer takes Fire Bolt's damage

0.1.0-0.1.3 gave the plain game's `firebolt` missile server hit function 23 (run Fire Bolt's curse
routine 30 where it strikes). The game image shows that hit function 23 always answers "stop, no
damage", so with `burning` on (the default) **every Fire Bolt, the players' and the monsters', dealt
no damage**. Now the `firebolt` row keeps the plain game's values and the burn comes from an
**OnHit plugin** rule (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`: damage 1, stop 1,
routine 30 with Fire Bolt): the bolt deals its damage, ends on the first enemy as before, and the
enemy burns. Without OnHit, Fire Bolt is the plain game's (no burn). The other missiles of this mod
that run hit 23 (HEXING) have the same damage loss; their OnHit rows are proposed in the OnHit
audit and not written yet.

## 0.1.3 (2026-11-16): assets from the newer toolkit

- **Effects** are built by the toolkit's `EffectLooks.Builder` (the loop used to be a copy in
  `dev\build_effects.py`). Its atlas check found that Ice Blades and Deep Freeze had put a single
  drawn picture on two layers that read a 2x2 atlas (the game would show it in quarters); those
  layers get real 2x2 atlas sheets now. 10 new looks (21 in all): 32 of the 49 copied missiles
  have their own look (was 13). Details under Effects.
- **Effect audit fixes** (still renders by another session's audit, light < 0.3 = faint): the
  lightning looks lie on ribbon layers that stretch their art along the bolt, so they now use
  1024x256 strips with the bolt along X; the Fire Serpent's coil sits on a polar layer (across =
  angle), so it is drawn as diagonal bands that wrap into spiral arms, with its own crimson ramp;
  ice meshes (Ice Shards, Ice Blades, Deep Freeze, Hail Squall) get a tiling crystal skin instead
  of a lone picture; drawings that only reached smoke or ground meshes (Comet, Searing Trails)
  moved to the layers that show them; the gold and frost ramps were lifted. The audit now flags
  only Cold Front's core layer, which is as dark in stock.
- **Season page pictures**: Malignant Hearts and Chaos Perks show their own tree picture (drawn by
  the toolkit's `SkillTreeArt.py`), with frames only in their 4 cells and arrows only between
  their own skills, instead of the full Fire / Lightning tree with 6 empty frames and arrows
  leading nowhere. `TREES.<page>.art` names it; the specs are `dev\sel*_page.json`.
- **Icons**: the 38 skills have their own icons through the Skill Page Icons mod (briefs in its
  `dev\briefs.json`, painted with the toolkit's local SD 3.5). Place Skill Page Icons below this
  mod; without it the skills keep the borrowed stock icons.

## 0.1.1 (2026-11-16): converted total conversions

Reimagined already has a skill named Comet. When skills.txt already holds a skill of one of this
mod's names, the mod's skill gets the key `<name> SEL` (synergy calcs follow); the name shown in
game is unchanged, and the install log says which skill was renamed. Stock tables: no change.
Harness 2026-11-16: no throw alone, below Reimagined and below Rebirth.

## Requirements

- D2RLoader plugin **SkillTab4 0.7.0+** (draws pages 4-126). Without it the skills exist but no page shows them.
- For the `skillModifiers` option: the **SkillModifiers** plugin **0.8.0+** (`<game>\mods\SkillModifiers`)
  and SkillTab4 **0.16.0+** (right-click a skill on the tree to pick its modifiers; keeps
  modifiers out of the +skill scaling).
- **SkillLimits** (already installed) so item +skills can name class skills past row 511.
- For the `enchantments` option: the **Enchantments** plugin (`<game>\mods\Enchantments`, staged as
  `<D2RMM>\d2rloader\enchantments.zip`). Without it the helper rows and rules sit unused.
- Both rule sets are patched: `global\excel` (Reign of the Warlock) and `global\excel\base` (classic).
- Put it anywhere among the page mods; Skill Tab Layout stays last.

## Options

| Option | Default | What it does |
|---|---|---|
| `seasonMalignant` | on | Malignant Hearts page: Spite, Spellbreaking, Tal Rasha, Omnipower. |
| `seasonChaos` | on | Chaos Perks page: Explosive Combinations, Advanced Techniques, Mana Infused Conjurations, Mana Shield. |
| `enchantments` | on | D4's Enchantment slots: the 2 enchantable stock spells with the most hard points also cast themselves for free when you cast another skill (chance + cooldown per spell, table below). Needs the Enchantments plugin. |
| `burning` | on | Fire Bolt sets what it strikes burning for 3 s (3+3/level life per second). Monsters' Fire Bolt too. Needs the OnHit plugin 0.2.0+ (without it Fire Bolt stays the plain game's). |
| `iceArmor` | on | Frozen, Shiver and Chilling Armor also reduce all damage taken (1%/level, at most 15%). |
| `warmth` | on | Warmth also regenerates 1 life per second per level. |
| `skillModifiers` | on | Diablo IV skill upgrades for every active skill of the pages (section below). Right-click the skill on the tree to pick its modifiers; needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+. |
| `plusSkillScaling` | on | Row in SkillTab4's plusskills.txt (shared block of all page mods). |
| `testMode` | off | Every page skill at level 1 with no prerequisites. |

### Enchantments

| Stock spell | Chance per cast | Cooldown |
|---|---|---|
| Fire Bolt, Ice Bolt | 25% | 1 s |
| Charged Bolt | 20% | 1.5 s |
| Fire Ball, Lightning, Ice Blast | 15% | 2 s |
| Chain Lightning, Nova, Frost Nova, Glacial Spike | 12% | 3 s |
| Meteor, Static Field | 10% | 4 s |
| Fire Wall | 10% | 5 s |
| Blizzard, Frozen Orb | 8% | 5 s |

Each is a hidden helper row (`sel enchant <spell>`: no class, no cost, the stock row otherwise)
whose missiles are the stock ones, so the free cast does the stock spell's damage at your level in
it (hard points + bonuses), synergies included. Spells that only throw a missile get the fan
routine (8) with one missile; Fire Ball's helper throws a copy of its missile with a fixed
explosion radius of 4 (the stock one reads it from the casting skill's calc1). Casting an
enchanted spell itself does not roll its own enchantment. Rules: `global\excel[\base]\d2rloader\
enchantments\rules.txt` (the plugin's README has the columns).

## Skill modifiers (option `skillModifiers`)

Diablo IV's skill upgrades, through the **SkillModifiers** plugin. Each of the 23 active skills on
the pages (passives get none) has:
- an automatic **Enhanced** modifier (**Prime** on the three ultimates), on while the skill has
  **5 hard points**;
- a **choice** between two modifiers (group 1, one at a time, from the first point).

Modifiers are free: they cost no skill points, you can switch them any time (right-click the skill
on the tree to pick, or Alt+click the skill), and they never count as skills for +skills or
SkillTab4's +skill scaling. Each one is a hidden classless skill (`selm <key> e/a/b`, maxlvl 1, no
skilldesc, no page cell); the picker shows its modifiers.txt name and desc. Rows are appended to `global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt`, as
other mods' rows are. With the season pages off, Omnipower and Explosive Combinations drop out.

How each modifier changes its skill (see the comment above `MOD_SETS` in mod.js):
- **calc**: the skill's own calcs read `skill('<modifier>'.blvl)`: count, radius, duration,
  damage, chill length (`ELenSymPerCalc`), and the stats of its buff or curse.
- **hex** and **on hit**: where the skill's own missile copy strikes, it runs the curse routine
  (hit 23 -> 30, the way Firefly's burning works). The game runs that routine with the *missile* as
  the unit (game image, hit 23 = 0x4533C0), so calcs there cannot read a modifier's level. These
  modifiers are therefore **mode 3** rows (SkillModifiers plugin 0.2.0+): `selm <key> <a|b> hit`, a
  copy of the skill with the modifier's state and plain stats, which the plugin uses in place of the
  skill for its missiles' routines while the modifier is on. A hex skill's own row has a harmless
  1-frame state (`selmhexnone`) with no stats. On hit: Lingering Embers, Kindling Swarm (Firefly),
  Lingering Static, Grounding Lash (Static Lash) change the skill's own on-hit state; 19 modifiers
  in all.
- **buff / curse / spray / ring / fan**: mode 2. A hidden routine row (`selm <key> <a|b> do`) runs
  after the skill: a buff on you (18), a curse around the target (30), or a spray (17), ring (22)
  or fan (8) of missiles. The missiles deal the skill's damage and set `ClientSend` so clients see
  them. Thrown skills (Comet, Lightning Spear, Ball Lightning, Glacier) have no server routine, so
  their choices are calcs or hexes. Enhanced is never mode 2, because the plugin runs only one
  routine per skill.

| Skill | Enhanced (5 points) | Choice A | Choice B |
|---|---|---|---|
| Firefly | **Enhanced Firefly**: +2 fireflies. | **Lingering Embers** (on hit): Burning lasts twice as long (6 s). | **Kindling Swarm** (on hit): Burning enemies lose 10% fire resistance (+1% per level, at most 40%). |
| Flame Shield | **Enhanced Flame Shield**: The shield lasts 1 second longer. | **Wildfire Ward** (calc): The fire bursts around you reach twice as far (radius 6). | **Cinderstride** (calc): While shielded: +30% run/walk speed, 5 life per second (+1 per level). |
| Searing Trails | **Enhanced Searing Trails**: +2 lines of fire. | **Scorched Earth** (hex): Enemies in the burning ground are slowed by 20% (+1% per level, at most 50%). | **Trailblazer** (buff (18)): Casting gives you +30% run/walk speed (+1% per level, at most 60%) for 3 s. |
| Living Bomb | **Enhanced Living Bomb**: +30% damage. | **Volatile Mark** (curse (30)): Enemies near the bomb lose 10% fire resistance (+1% per level, at most 40%) for 4 s. | **Shrapnel Charge** (spray (17)): Casting also flings 3 burning shards (+1 per 6 levels, at most 6) toward the target. |
| Wreath of Fire | **Enhanced Wreath of Fire**: The wreath rolls 40% faster and farther. | **Double Wreath** (ring (22)): A second, faster ring of fire races out after the first. | **Smoldering Wreath** (hex): Enemies the wreath touches burn for 3 (+2 per level) life per second for 3 s. |
| Comet | **Enhanced Comet**: +30% damage. | **Searing Comet** (hex): Enemies the comet passes through burn for 4 (+2 per level) life per second for 3 s. | **Shattering Comet** (hex): Enemies the comet passes through lose 10% fire resistance (+1% per level, at most 35%) for 3 s. |
| Static Lash | **Enhanced Static Lash**: +2 arcs. | **Lingering Static** (on hit): The jolt lasts twice as long (2 s). | **Grounding Lash** (on hit): Jolted enemies lose 10% lightning resistance (+1% per level, at most 35%). |
| Lightning Spear | **Enhanced Lightning Spear**: +30% damage. | **Sapping Spear** (hex): Enemies the spear strikes deal 10% less damage (+1% per level, at most 30%) for 3 s. | **Charged Spear** (hex): Enemies the spear strikes lose 10% lightning resistance (+1% per level, at most 35%) for 3 s. |
| Electrocution | **Enhanced Electrocution**: Radius +2 yards. | **Arc Burn** (calc): Electrocuted enemies lose 4 (+2 per level) life per second. | **Static Snare** (calc): Electrocuted enemies are slowed by 40% instead of 20% and attack 25% slower. |
| Ball Lightning | **Enhanced Ball Lightning**: +30% damage. | **Overcharge** (hex): Enemies the arcs (the closing bolts with `ballLightningArcs` off) strike take 10% more damage (+1% per 2 levels, at most 25%) for 3 s. | **Jolting Burst** (hex): Enemies the arcs (the closing bolts with `ballLightningArcs` off) strike are slowed by 20% (+1% per level, at most 50%) and attack 20% slower for 3 s. |
| Crackling Energy | **Enhanced Crackling Energy**: +30% damage. | **Charged Ground** (curse (30)): Enemies near the target lose 10% lightning resistance (+1% per level, at most 40%) for 4 s. | **Sapping Orbs** (hex): The orbs slow what they pass through by 20% (+1% per level, at most 50%). |
| Thunderclap | **Enhanced Thunderclap**: +30% damage. | **Rolling Thunder** (spray (17)): Casting also sprays 3 sparks (+1 per 6 levels, at most 6) from you toward the target. | **Deafening Clap** (hex): Enemies the sparks strike deal 15% less damage (+1% per level, at most 40%) for 3 s. |
| Ice Shards | **Enhanced Ice Shards**: +2 shards. | **Bitter Shards** (calc): The chill lasts twice as long. | **Splintering Shards** (hex): Enemies the shards strike lose 10% cold resistance (+1% per level, at most 35%) for 3 s. |
| Ice Armor | **Enhanced Ice Armor**: The armor lasts 2 seconds longer. | **Glacial Shell** (calc): +10% damage reduced, and you cannot be frozen while armored. | **Flowing Frost** (calc): Twice the mana regeneration and +20% faster cast rate while armored. |
| Ice Blades | **Enhanced Ice Blades**: +30% damage. | **Vulnerable Blades** (hex): Enemies the blades cut take 10% more damage (+1% per 2 levels, at most 25%). | **Cutting Cold** (calc): The chill lasts 2.5 times as long. |
| Cold Front | **Enhanced Cold Front**: +3 frost waves. | **Numbing Front** (hex): Enemies the front strikes deal 15% less damage (+1% per level, at most 40%) for 3 s. | **Rime Guard** (buff (18)): Casting reduces the damage you take by 10% (+1% per level, at most 30%) for 3 s. |
| Glacier | **Enhanced Glacier**: +30% damage. | **Biting Glacier** (calc): The chill lasts three times as long. | **Glacial Mass** (calc): +1% damage per 10 mana you hold when you cast (at most 60%). |
| Hail Squall | **Enhanced Hail Squall**: The squall lasts 2 seconds longer. | **Gathering Storm** (calc): Hail falls over a wider area (radius 8). | **Eye of the Storm** (calc): While it rages: 10% less damage taken (+1% per level, at most 30%) and +20% run/walk speed. |
| Fire Serpent | **Prime Fire Serpent**: +30% damage. | **Hatchling Flames** (fan (8)): Casting also sends 3 streams of fire from you toward the target. | **Venom of Flame** (hex): Enemies the serpent strikes burn for 5 (+3 per level) life per second for 3 s. |
| Unstable Currents | **Prime Unstable Currents**: The storm lasts 2 seconds longer. | **Storm Surge** (calc): The orbs pop over a wider area (radius 10). | **Conduit** (calc): While it lasts: mana regeneration +50% (+5% per level) and +25% run/walk speed. |
| Deep Freeze | **Prime Deep Freeze**: The ice holds 1 second longer. | **Unbound Ice** (calc): You are no longer slowed while encased. | **Restorative Ice** (calc): While encased: 10 (+2 per level) life per second and doubled mana regeneration. |
| Omnipower | **Enhanced Omnipower**: +2 bolts (at most 14). | **Cinder Heart** (hex): The bolts set enemies burning for 4 (+2 per level) life per second for 3 s. | **Surging Heart** (buff (18)): After the volley: +20% faster cast rate (+1% per level, at most 40%) for 3 s. |
| Explosive Combinations | **Enhanced Explosive Combinations**: The priming lasts 2 seconds longer. | **Volatile Combination** (calc): While primed: +20% faster cast rate. | **Charged Combination** (calc): While primed: mana regeneration +50% (+5% per level). |

No page nodes since 0.1.8 (the scrolled `selmgrid` pictures and node cells are gone).

### In-game checklist (skill modifiers)

1. D2RMM: SkillModifiers 0.8.0+ and SkillTab4 0.16.0+. Tick this mod and Skill
   Modifiers, keep Skill Tab Layout last, and install. `d2rloader.log` should show
   `skillmodifiers: N classic and M RotW modifier rows`: 69 rows from this mod (72 with the Frost
   Nova example; 63 with both season pages off), and SkillTab4 `pages may use SkillColumn /
   SkillRow 1-127`.
2. New Sorceress, Pyromancy page: right-click a skill; the picker beside it lists its three
   modifiers with their names and texts.
3. Put Firefly at 5 points: Enhanced Firefly lights up by itself and 4-7 fireflies fly. Drop it to
   4 points (Ctrl+click): the modifier goes out. Unspent points never change while modifiers
   switch.
4. Choices: Alt+click a skill to cycle none / A / B; picking one in the right-click picker takes or drops it. The overlay
   box at the left lists them.
5. Calc modifiers: the tooltip numbers or the behaviour change. Examples: Wildfire Ward bursts out to radius 6, Enhanced Electrocution has +2 radius, Bitter
   Shards chills longer.
6. Hexes and on-hit modifiers (mode 3, plugin 0.2.0): with Searing Comet on, enemies the comet
   passes burn; with no choice taken nothing happens to them. Lingering Embers: Firefly's burning
   lasts 6 s. If a mode 3 modifier does nothing, check that `skillmodifiers` 0.2.0 loaded (log:
   no "unit owner" mismatch) and report it.
7. Variants: Shrapnel Charge (a spray of fire shards), Rolling Thunder (sparks), Double Wreath (a
   second ring), Hatchling Flames (3 streams), Volatile Mark and Charged Ground (a curse look on
   enemies at the target), Trailblazer, Rime Guard and Surging Heart (a buff after the cast). Are
   the missiles **seen** on the client, and do they deal the skill's damage? Does the base skill
   still cast normally?
8. Save, exit and reload: the modifiers stay. Akara's respec returns only real points.
9. The pages show only the tree (no node columns, no scroll arrows from this mod).

## How the skills work

- Damage is elemental (the skill's EType); synergies list same-page skills plus the page passive
  (Soulfire, Coursing Currents, Permafrost: +8%/level to every damaging skill of the page).
- **Burning** is a state with negative life regeneration (copy of Open Wounds with the stock
  `burning` look), put on by missile hit 23 -> curse routine 30 (not a curse slot).
- Cooldowns (`localdelay`) on the shields and ultimates follow D4.

## Pyromancy (page 65, Fire Spells)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Firefly | Fire Bolt | 2-5 homing fire motes; each sets its target burning | fan 8 of the seeking spirit (7) + hit 23 -> 30 |
| Inner Flames | Warmth | passive: fire resistance and max fire resistance | |
| Flame Shield | Inferno | 2-4 s: 40-75% less damage, cannot be frozen, fire bursts around you; 10 s cooldown | timed area 124 + bursts (area hit 1) |
| Searing Trails | Blaze | three wall makers run out in a fan and leave burning ground | fan 8 of Diablo's wall maker (12), ground fire twice a second |
| Living Bomb | Fire Ball | a fuse at the target detonates after 1.5 s (radius 4) | 28 + target-indicator missile, hit 1 at its end |
| Wreath of Fire | Fire Wall | a ring of fire rolls slowly outward from you | nova 22 of slow ground flames |
| Fiery Surge | Enchant | passive: mana after kill, mana regeneration | |
| Comet | Meteor | a comet flies through enemies dropping fire bursts along its path | thrown, missile function 26 + bursts |
| Soulfire | Fire Mastery | passive: fire absorb, +8%/lvl to the page | |
| Fire Serpent | Hydra | D4's Inferno: a coiled serpent at the target lashes out fire for 3 s, then bursts | 28 + standing spinner (15) + ring at its end (29) |

## Shock (page 66, Lightning Spells)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Static Lash | Charged Bolt | five short arcs; struck enemies are jolted (slowed) for 1 s | fan 8 + passing arcs + hit 23 -> 30 |
| Overflowing Energy | Static Field | passive: mana regeneration, faster cast | |
| Lightning Spear | Telekinesis | a spear that hunts from enemy to enemy for 6 s | thrown finger-mage wanderer (11), passing, re-hits |
| Electrocution | Nova | curse: -lightning resistance, -damage, slowed | curse 30 |
| Ball Lightning | Lightning | an orb of electricity: pierces and strikes each foe it touches, arcs to the nearest foes from the arcs it holds, burns out sooner per foe touched, releases every arc left at its end (option `ballLightningArcs`; off: shocks under it, bolts at its end) | thrown; Ballistics 0.5.0 fire device + orb row; arcs = own Lightning Strike copy |
| Crackling Energy | Chain Lightning | eight crackling orbs drift out from the target | 28 + spent ring (29) of slow passing orbs |
| Conduction | Teleport | passive: faster run/walk, lightning resistance | |
| Thunderclap | Thunder Storm | eight sparks skitter out from the target | 28 + spent, hit 2 (sliding sparks) |
| Coursing Currents | Energy Shield | passive: lightning absorb, +8%/lvl to the page | |
| Unstable Currents | Lightning Mastery | 8+ s: faster cast while charged orbs pop around you; 20 s cooldown | timed area 124 + bursting balls (38) |

## Frost (page 67, Cold Spells)

| Skill | Cell (stock) | What it is | Engine pieces |
|---|---|---|---|
| Ice Shards | Ice Bolt | 3-7 short shards in a fan | fan 8 |
| Ice Armor | Frozen Armor | 6+ s: 15-50% less damage, mana regeneration; 10 s cooldown | self buff 18 |
| Ice Blades | Frost Nova | whirling blades at the target cut for 6 s | 28 + standing missile |
| Icy Veil | Ice Blast | passive: cold resistance, cold absorb | |
| Cold Front | Shiver Armor | nine frost waves in a wide cone | fan 8 of passing waves |
| Glacier | Glacial Spike | a line of ice spikes erupts from your feet to the target | thrown unseen maker (function 6) + bursts |
| Hail Squall | Blizzard | a hailstorm follows you | timed area 124 dropping Blizzard's shards |
| Permafrost | Chilling Armor | passive: less damage, +8%/lvl to the page | |
| Deep Freeze | Frozen Orb | 3-5 s encased: 60-90% less damage, slow, ice bursts out; 30 s cooldown | timed area 124 + bursts |
| Glacial Heart | Cold Mastery | passive: mana %, mana regeneration | |

## Malignant Hearts (page 68, Fire Spells, option `seasonMalignant`)

| Skill | Heart | Cell (stock) | What it is |
|---|---|---|---|
| Spite | devious | Fire Bolt | passive: attackers take lightning damage, your hits slow, half freeze duration |
| Spellbreaking | brutal | Warmth | passive: fire, cold, lightning resistance and their maximums |
| Tal Rasha | vicious | Fire Ball | passive: fire/cold/lightning damage % (the masteries' stats) per element mastered (a hard point in Fire, Lightning or Cold Mastery) |
| Omnipower | wrathful | Hydra | fan 8 of fire bolts: one more per 30 mana you hold (3-12), 40 mana |

D4's hearts react to events (elemental damage taken, crowd control, elements dealt); tables cannot
see those, so they are passives with the same aim.

## Chaos Perks (page 69, Lightning Spells, option `seasonChaos`)

| Skill | Perk | Cell (stock) | What it is |
|---|---|---|---|
| Explosive Combinations | magic | Charged Bolt | cheap 4 s self buff: fire/cold/lightning damage % (primes the next spells) |
| Advanced Techniques | rare | Static Field | passive: elemental damage %, but slower mana regeneration |
| Mana Infused Conjurations | legendary | Nova | passive: +10%/lvl damage to Hydra (stock), Ice Blades, Lightning Spear, Fire Serpent; slower mana regeneration |
| Mana Shield | unique | Lightning Mastery | passive: -50% life, +mana %, mana regeneration, damage taken returns as mana (pairs with Energy Shield) |

## Effects

`dev\build_effects.py` (on the toolkit's `EffectLooks.Builder`, atlas check on; `ATLAS` lists the
two 2x2 sheets) draws 18 textures and 10 colour ramps (ember, hellfire, serpentflame, comet, storm,
stormcore, frost, omni, sear, gold) and builds 21 looks in 27 particle files (`AUTHORED` / `LOOKS`
in mod.js):

| Look | Missiles |
|---|---|
| firefly, serpent, comet, omni | Firefly; Fire Serpent's coil; Comet; Omnipower's bolts |
| searing, searingmaker | Searing Trails: the burning strips and the running heads (white-hot tongues) |
| wreath | Wreath of Fire and Double Wreath (a golden wreath of leaning flames) |
| serpentfire | Fire Serpent's streams and Hatchling Flames (scaled hellfire) |
| fuse | Living Bomb's fuse (a burning rune ring) |
| flare | the fire bursts of Flame Shield, Comet, Omnipower and Shrapnel Charge |
| lash, zap, spear, ball, spark | Static Lash; the zaps of Static Lash and Ball Lightning; Lightning Spear; the crackling ball (Ball Lightning, Crackling Energy, Unstable Currents); the sparks and bolts of Thunderclap, Rolling Thunder, Ball Lightning and Unstable Currents |
| shard, iceblades, shatter, glacier, coldfront, hail | Ice Shards; Ice Blades; Deep Freeze; Glacier; Cold Front; Hail Squall's hailstones |

Own models (0.1.7, `dev\build_meshes.py`): see the 0.1.7 section; the looks above hide the stock
meshes those models replace.

Still stock: the invisible logic missiles, Hail Squall's impacts, Living Bomb's leftover meteor
sub-missiles and the small lava rocks in its fuse effect, the stock cast flashes of the Sorceress's
hands, and the Fire Ball enchantment (the stock Fire Ball, on purpose). Preview: `dev\preview_textures.png`. Icons: Skill Page Icons (0.1.3 section).

## For developers

mod.js is the source. After changing slots or templates run, from the toolkit's
`Tools\DiabloII`: `TreePlacement.py --game <game> <mod>`, `StockRows.py --game <game> <mod>`, then
`Test-D2RMod.ps1 -GamePath <game> -Mod <mod>` (and with all page mods, Skill Tab Layout last).
Options for `ModHarness.js` go one per `--config key=value`. Skill names must not contain
apostrophes (they end up in `skill('<name>'.blvl)` calcs), so the heart is "Tal Rasha". The
harness warns that the enchantment helpers' missiles take their damage from the stock skills:
that is intended.

## Open

- Skill modifiers: the in-game checklist above (hexes reading the modifier's level, variants
  seen on the client, the right-click picker).

- In game: everything. First checks: the five tabs; burning ticking (Firefly, Fire Bolt);
  Enchantments (`d2rloader\logs\enchantments.log` lists rules and the first casts; does the free
  cast aim at the current target when it fires from the skill start); Tal Rasha's `>` in a
  passivecalc; Omnipower's `stat('mana'.accr)` count; missile functions 6 and 26 showing their
  sub-missiles on the client (ClientSend); the drawn looks.
