# Sorceress: Cosmic Magic

**0.3.1 (2026-11-29):** the 13 modifiers are no page nodes any more: right-click a meteor skill or
Umbra Well on the tree to pick them (needs SkillModifiers 0.8.0+ and SkillTab4 0.16.0+). Their rows
are classless hidden skills (names unchanged), so the Sorceress has 13 class skills fewer, and the
page no longer scrolls. Harness-clean, not seen in game.

Ten extra Sorceress skills and thirteen modifiers on **page 72**, another page of the
**Fire** tab: falling stone, starfire, gravity and void-cold. The design is the user's Soulash 2 school *Cosmic Magic*
(`Soulash 2\data\mods\arendeth_cosmic_magic`): its abilities, its Cosmic Charge stacks and its
meteor payloads. Version 0.3.0, 2026-11-29 (own meshes; 0.2.1: OnHit rules; 0.2.0: own icons from the Soulash mod's tiles). **Not yet seen in game.**

Needs the SkillTab4 D2RLoader plugin and, for the payloads and Gravity Pin, SkillModifiers 0.8.0+
with SkillTab4 0.16.0+; for the own icons (option `ownIcons`, on)
the IconSheets D2RLoader plugin 0.1.0 (`<game>\mods\IconSheets`; without it: stock Sorceress icons). Use a new Sorceress: the mod adds 10
class skills to the save (the 13 modifiers are classless rows since 0.3.1). With the other Sorceress page mods and Skill Modifiers the class
then had 250 class skills before 0.3.1 (13 fewer now); a save holds 255 unless the Skill Limits plugin is on.

Two things were decided in the chat the request came with:

- The Warlock Riftcaller is portals and moving space-time vortexes (user, 2026-11-19:
  "riftcaller is not space time based but portals and moving space time vortexes"). Gravity is
  not its ground; it belongs to this school.
- **Umbra Well is a real gravity well.** In Soulash it only slowed "because of mod limits" (user,
  same day). Here it drags enemies to its centre every second and weighs them down.
- **Gravity Pin is a modifier on Umbra Well** (user, same day, picked "Make it a modifier" over
  keeping it a skill). The gravity line is Stellar Ward -> Umbra Well -> Cosmic Blast.
- **Payloads are skill modifiers** (user, same day: "payloads can be skill modifiers"), as the
  Soulash amplifiers were sockets on an ability. Molten Descent and Voidfall are no longer skills,
  and Thunderstrike (lightning) is back as a third payload.
- Not here: the Gravity stacks of 8. Astral Step (a blink) is left out because the Sorceress has
  Teleport.
- Where a black hole was proposed, there is a shower of meteorite shards: **Meteorite Swarm**.

Sorceress and the Fire tab were my choice (the chat proposed the Sorceress; stock Meteor lives in
Fire). "Falling Star" is **Star Shard** here: Paladin Oaths already has a skill of that name.

## 0.3.0 (2026-11-29): own meshes

Eighteen meshes built from numbers in `dev\build_meshes.py` (no stock or generated geometry; a stock
one-mesh vfx model is only the file-format template), each with its own painted albedo, normal and
ORM maps in `hd\vfx\meshes\cm\`, read back with both Granny readers.

**Shown straight from the missile definition** (a `ModelDefinitionComponent` with a transform, as the
stock javelin, glaive and dagger show theirs: no particle effect involved; mod.js `modelEntity`):

| Mesh | Where | What it is |
|---|---|---|
| `cm_starshard` | Star Shard (the whole look) | a 2.6-long split star shard, gold-white with a burning core, four smaller shards breaking off its waist |
| `cm_starlance` | Starfire Lance, with the drawn starlight glow (holy bolt) behind it | a 4.75-long faceted lance of starlight with a four-point star behind its head |
| `cm_crater_rim_stone` / `_molten` / `_void` / `_storm` | every crater, in the payload's surface | slabs of crust thrust up and tilted outward round a shallow pit, about 1.6 across |

**Moving pieces in a stock effect's mesh layer** (the effect's particle script gives the motion: the
fall, the throw, the swirl):

| Mesh | Where | What it is |
|---|---|---|
| `cm_meteor_stone` / `_molten` / `_void` / `_storm` | the falling body of Meteorite Slam, Asteroid Drop, Meteorite Swarm (at 0.55) and Planet Cracker, per payload (`ceiling_chunk_fall_01` #2) | a pitted meteorite: grey-brown crust with star-metal glints / black basalt split by glowing cracks / deep blue crust with ice crystals / slate laced with violet-white lightning |
| `cm_chunk_stone` / `_molten` / `_void` / `_storm` | thrown up as a crater opens (`rock_large` layers 3, 5, 6, 7, own throw script) | small pieces of the matching meteorite, about 0.5 across |
| `cm_voidchip` | Umbra Well: spiralling into the well (`expansion_twister` #14, own inward spawn; the funnel, layers 5 and 7, hidden; its dust void-blue) | a dark void rock chip with ice studs, 0.25 across |
| `cm_voidshard_a` / `_b` / `_c` | Cosmic Blast: flung out (`ice_break_large`, six stock chunk meshes in 46 layers, with own maps; its glows in the void and star ramps) | clusters of void-ice crystals breaking from one base, 0.6-1.1 across |

**Own particle scripts for the fall** (`dev\build_effects.py`, `own_fall_scripts`): the stock
falling-debris layer does not make its rock fall; its update script puts it at the effect's origin
(`xform_l2w(0, 0, 0)`) and only spins it, and its spawn script draws it 2-3 times its size. The
meteorite looks rewrite both scripts in the PC copy (PopcornBaked / PopcornVm assembler): the stone
starts at (-4, 14, -4) in the effect's own space (times the definition's scale) and comes down as
`start * (1 - t*t)`, t = age / fall time, landing on the impact point as the fall ends (0.56 s for
the meteors' 14-frame fall, 0.32 s for Meteorite Swarm's shards, which strike at frame 8), still
tumbling; it is drawn 1.4-1.7 times its model size. The tumble code is the stock layer's.

**Own throw for the crater chunks** (`own_motion_scripts`): Duriel's rock burst rides a flying
missile, so its chunk layers (#3, #5, #6, #7) do not move their pieces either (the same
`xform_l2w(0, 0, 0)` and spin); on a crater they would be a spinning pile in the middle. Each
chunk now flies out along its own direction (its random spin start used as an angle), 1.8-3.6 out
as `1 - (1-t)^2` and up an arc peaking 1.7-3.2 high, t = its life ratio, and lands as its life ends,
where the stock death event puts down its dust. The 4-6 draw size stays: the chunk models were
built for it.

**Own pull for Umbra Well's chips**: the twister's ground debris (#14) is real physics (speed with
drag, a swirl, gravity, bouncing off the ground) but thrown OUT from the centre. The spawn script
now starts each chip on a ring (1.4-1.7 out instead of 0-0.25), throws it inward (-15 to -35
instead of 15 to 35; the drag stops it near the centre) with a lower hop (2-6 instead of 5-20). The
swirl and the bounce are stock.

**Cosmic Blast's shards keep the stock motion**: the ice break's chunk layers are real physics
(own sideways and upward speed per piece, drag, gravity, bounce): they already fly out.

**No edited particle script has run in the game yet**: the fall is the first thing to check.

New models are only drawn when they are in the game's model index: the mod writes 18 rows for the
**AssetMerge** D2RLoader plugin (`assetMergeWrite(assetMergeModels())`, block generated by
`AssetMerge.py models`). Without AssetMerge the meshes are invisible. Stills: `dev\meshes\preview\`.
Not seen in game.

## 0.2.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
1 missiles, 1 deal their damage again, 1 fly on through enemies: `starlance` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## The page

Own picture (`hd\global\ui\spells\skill_trees\cmskilltree`, from `dev\cm_skill_page.json`).

| Lvl | Left (meteors) | Middle (starfire) | Right (ward and void) |
|---|---|---|---|
| 1 | Star Shard | | Stellar Ward |
| 6 | Meteorite Slam | Starfire Lance | |
| 12 | | | |
| 18 | Asteroid Drop | Unleash Charge | Umbra Well |
| 24 | Meteorite Swarm | | Cosmic Blast |
| 30 | | Planet Cracker | |

The modifiers have no cells: right-click Meteorite Slam, Asteroid Drop, Meteorite Swarm, Planet
Cracker or Umbra Well on the tree to pick theirs (since 0.3.1; the `cmgrid` picture is no longer
used).

## The two mechanics

**Cosmic Charge.** Every Star Shard cast adds one, up to 8; they are gone 9 seconds after the
last cast. Every Cosmic Magic damage skill deals 2% more per charge (Starfire Lance and Cosmic
Blast 4%), plus 1% (2%) per level of Unleash Charge. Stellar Ward reduces 1% more damage per charge
held when it is cast. A charge orb circles you while you hold any. The count is the new stat
`cosmic_charge` in the state `cmcharge`.

**Payloads.** Meteorite Slam, Asteroid Drop, Meteorite Swarm and Planet Cracker fall as stone:
physical damage and knockback. Each has a choice of three payload modifiers, free and switchable
at will (right-click the skill on the tree, or Alt+click it to cycle): **Molten Descent** (fire, burning
craters), **Voidfall** (cold that chills, frozen craters), **Thunderstrike** (lightning, crackling
craters). A payload deals the same numbers as its element and gives up the knockback. Each skill
has its own choice, so the Slam can be molten while the Swarm is void.

## The skills and the engine pieces they are made of

| Skill | What it does | Pieces |
|---|---|---|
| Star Shard | A fast shard through every enemy in its path (fire + physical); +1 Cosmic Charge. | the self buff routine 18 **and** the row's own `srvmissile`: the engine runs the routine, then launches the missile. The buff's value is `min(stat('cosmic_charge')+1, 8)`: the same skill at the same level only refreshes the state, so the old value still counts |
| Stellar Ward | Damage reduced 6% (+1/level, +1/charge, at most 40%), magic resist 12% (+2), faster run/walk, light. 33 s (+3). Stacks with Frozen Armor and Energy Shield. | routine 18, own state in no group |
| Meteorite Slam | A meteorite lands after half a second: area damage, knockback, craters that hurt for 2 s. | routine 123 (a missile at the cursor that the server tells the client about) + the meteor hit 14 (area damage + scattered ground missiles) |
| Gravity Pin (modifier on Umbra Well) | Instead of the well: whatever stands within 2 yards of the spot is dragged to it, takes physical damage, is stunned for 1 s (+0.04/level) and gets a heavier Gravity mark: movement and attack rating -42% (-2/level, at most 75%) for 3.1 s (+0.12/level). Umbra Well's mana and delay. A trade: no lasting well, no cold. | SkillModifiers row, group 1, mode 1: the plugin runs the routine (28) of the hidden row `Umbra Well pin do`, whose `srvmissilea` is the pin seed and whose mark numbers are the pin's; the seed (mark at once) ends in a ring of one = one crush: missile function 39 in a small `Radius`, a single strike, `ResultFlags` 69, own physical damage and `EType stun` |
| Starfire Lance | Magic damage through a line; what it strikes and what stands beside it is Exposed: defense -22% (-2/level), magic resist -9% (-1/level). | a plain launched missile whose every strike runs the curse routine from the missile (hit 23 -> routine 30) |
| Payload modifiers | Molten Descent / Voidfall / Thunderstrike, per meteor skill. | SkillModifiers rows, group 1 (a choice), mode 1: while an option is on, the plugin runs the server routine of a hidden copy of the skill row (`<skill> <payload> do`) whose `srvmissilea` is that payload's chain. The payload missiles carry their own damage columns |
| Asteroid Drop | A marker for 1 s that raises dust (enemy attack rating -27%, -2/level), then the asteroid: heavy area damage, knockback, a wide crater field. | routine 123; marker with missile function 26 shedding dust seeds (hit 23 -> 30), ending in a ring of one (hit 29) = the falling body, then hit 14 |
| Unleash Charge | Passive: +1% damage per charge per level (+2% on the Lance and the Blast), mana recovery. | passive with its own state; the other rows' damage calcs read its level |
| Umbra Well | A gravity well at the cursor. Enemies near it get the Gravity mark at once: movement and attack rating -27% (-2/level, at most 60%) for 6.2 s (+0.2/level). For 4 s the well drags everything within 4.7 yards to its centre once a second and deals cold damage that chills twice a second; as it closes it marks what is near again. Bosses and monsters that cannot be knocked back are not dragged. | routine 28; a seed that sheds the mark (function 26; the mark is hit 23 -> routine 30) and ends in a ring of one (hit 29) = the well, which sheds a tug every 25 frames (function 26) and marks again at expiry. A tug is the Warlock Abyss's piece with own numbers: missile function 39 (area damage every `Param1` frames in the row's `Radius`; `ResultFlags` 0x40 drags what it strikes to the missile on its first strike only, hence a new tug every second) |
| Meteorite Swarm | About 100 shards (+4/level) fall around the cursor over 4 s and more. | routine 123; a still core sheds an unseen sower every 3 frames in a turning direction (function 15); each sower drops a falling shard every 4 frames (function 26); shards strike on landing (`Activate`) |
| Cosmic Blast | After 0.4 s everything within 4.7 yards is frozen (1.7 s, +0.08/level) and takes cold damage. | routine 28; marker ending in a ring of one (hit 29) = a burst with the freezing area hit 13 (`EType frze`) |
| Planet Cracker | A 2 s fall, a huge impact, and a dense field of shattered ground for 6 s (+0.2/level). | the asteroid's delivery, wider, hit 14 with step 1 |

Synergies (8% / 6% / 5% per level) are in the tooltips. Icons: see below.

## Icons (option `ownIcons`, on by default; needs the IconSheets plugin)

The 10 skills show **the Soulash mod's own icons** (its `assets\abilities.png` and
`amplifiers.png` tiles, picked by each Soulash entry's `image` number),
set into a skill icon frame by `dev\build_icons.py`; `dev\icons_sheet.png` shows them. The script
names each skill's Soulash entry and reads its `image` from the Soulash mod's JSON.

Star Shard has the tile of Soulash's Falling Star, Meteorite Swarm that of Meteor Swarm; Unleash
Charge, a Soulash amplifier, keeps its amplifier tile. The sheet still holds the four payload
icons (Molten Descent, Voidfall, Thunderstrike, Gravity Pin), unused since 0.3.1 (`ICON_KEYS` in mod.js = `ICONS` in the script).

They are drawn by the **IconSheets** D2RLoader plugin (`<game>\mods\IconSheets`): the mod copies
the Sorceress's icon **sheet 72** (`hd\global\ui\spells\sorceress\soskillicon_s72.sprite`, 28 frames: 14
icons, two frames each) and writes a row per skill to `d2rloader\iconsheets\icons.txt` (skill, sheet 72, frame 0-26).
The Sorceress's class icon atlas is **not touched**, so this works with the Custom Icon Pack (any
theme, DLC ones too) and Skill Page Icons (its sheets are numbered from 1). `IconCel` keeps a stock
Sorceress frame: without the plugin the skills show that stand-in, nothing breaks.

The frame matches the Custom Icon Pack's settings, as Skill Page Icons picks it: the pack's
**Original** or **Dark Gothic** frame while its custom icons are on (a DLC theme gets Original), the
game's own frame otherwise. All three looks are prebuilt in `icons\<look>\`. Rebuild:
`python dev\build_icons.py` (CPU only).

## Where it differs from the Soulash school

- Charges come only from Star Shard. The passives that gave a charge on every fire or physical
  hit (Plasma Wake, Kinetic Harvest, Star-Forged Body) need an on-hit hook the tables do not have.
- Charges are not spent. Unleash Charge makes each one worth more, as the amplifier did.
- Three payloads, not five: fire, cold and lightning. Holy (Astral Infusion) is left out; it is
  Starfire Lance's magic damage. Cryo-Comet and Voidfall are one payload.
- Umbra Well pulls, which the Soulash one could not.
- Gravity is one mark from Umbra Well, not a stack of 8, and the gravity amplifiers (Gravity
  Collapse, Event Tide, Gravitational Shear) are not here. Astral Step is left out (see the top).
- A meteor's tooltip shows the stone damage; molten and void deal the same numbers.

## What to check first in game

Everything below comes from the D2MOO reference source (1.10), not from the game.

1. **Star Shard**: does the shard fly at all (no stock skill has both a routine and `srvmissile`),
   and does the count climb (cast 8 times, watch Stellar Ward's or another skill's numbers)?
2. The **payload modifiers**: right-click Meteorite Slam, pick Molten Descent, cast.
   Fire damage and fire craters? Then Voidfall and Thunderstrike. If it stays stone, look at
   `skillmodifiers.log`: the plugin must be loaded and the row must show as mode 1.
3. Are the meteors **visible**? They reach the client only through `ClientSend`.
4. Do the craters appear and hurt (meteor hit 14 with own ground missiles)?
5. Asteroid Drop and Planet Cracker: does the body fall when the marker ends (ring of one)?
6. Starfire Lance and Umbra Well: the marks land (hit 23 -> routine 30 from a missile). Umbra
   Well: enemies are slowed as soon as it opens, only one well stands (not two on one spot), and
   it drags them in about once a second (function 39 on a missile shed by function 26; if it
   drags only once, the well's `Param1` 25 is not shedding a tug each second).
7. Meteorite Swarm: shards fall all around, not in one line (function 15 on a still missile).
8. Cosmic Blast freezes.
9. Gravity Pin on Umbra Well (right-click it): drags, stuns and marks in one cast (the stun is the missile's
   own `EType stun`), and the well does NOT appear. Umbra Well's client now draws only what the
   server sends (seed `ClientSend` 1, no `cltdofunc`); if Umbra Well shows nothing at all, that is
   the cause. If the mark is the light one (-27%, 7 radius), the plugin runs the variant routine
   with the base skill's id, not the variant row's.

## Open

- Row 3 of the page (level 12) is empty since the payloads left it.
- Own sounds.
- In game: the own fall script (does the meteorite come down from the sky, and land when the
  impact strikes?), the crater chunks' throw (out and up, landing in their dust), the well's chips
  (drawn in, not flung out), the height and facing of the direct models (y 5 for the shard and lance, as the javelin's
  6; the rims at 0), and whether the hidden twister funnel leaves nothing behind.

## Rebuilding

- Effects: `python dev\build_effects.py` (draws `effect_art`, writes `hd\vfx\...\cm` and the
  AUTHORED block in mod.js). 13 looks.
- Page pictures: `python SkillTreeArt.py draw --game <game> --class so --spec dev\cm_skill_page.json --out hd --name cmskilltree`,
  and the same with `dev\cm_grid.json` and `--name cmgrid`.
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`.
- Meshes: `python dev\build_meshes.py`, then `python AssetMerge.py models --mod <this folder>` and
  `python dev\build_effects.py`.
- Icons: `python dev\build_icons.py` (the Soulash tiles -> `icons\<look>\...\soskillicon_s72`).
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>` (clean alone, in test mode, and
  with SorceressSecondPages, SorceressElementalist, SorceressSpellwright, SkillModifiers and
  SkillTabLayout, 2026-11-19; together the Sorceress has 250 class skills; also clean with `skillModifiers=false`).
