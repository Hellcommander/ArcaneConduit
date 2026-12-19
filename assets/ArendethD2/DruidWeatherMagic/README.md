# Druid: Weather Magic (0.5.0)

Eighteen skills on SkillPage 18, another extra page of the Druid's Elemental tab, with its own tree
picture, HD effects, sealed sounds and icons. Not yet seen in game.

0.3.0 rebuilds the page after the author's own Soulash 2 school **Cinderstorm Magic**
(`Soulash 2\data\mods\arendeth_cinderstorm_magic`): short **local storms** called onto the
battlefield instead of skies that follow you, **stacks** on what they catch, skills that build and
**spend** them, a risky self-buff, and at full stacks the **weather breaks** on the target (as
Cinderstorm's Meteoric Cinders). Design notes: `DESIGN.md`.

0.4.0 fills the page's three empty cells with more of Cinderstorm: **Rain Shadow** (its Ward),
**Whiteout** (its late, big storm) and **Heart of the Tempest** (its Heart of the Storm).

0.5.0 gives every missile a look of its own (no two share one any more) and adds nine own 3D
meshes: the sleet ball, the black ice slicks, the ice needle, the lightning rod, the sun dog's
crystal and halo, and what the finishers and breaks leave on the ground (a rime flower, a ring of
ice spikes, fulgurite glass, hail). Rain Shadow shows rain running off a dome round you. The
finishers' and breaks' strikes fly in at their targets (Weather plugin 0.5.0) instead of standing
on them, so they collide and explode like any missile.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## The three weathers

| Weather | Mark (3 s, renewed while it lasts) | 10 stacks with Breaking Weather |
|---|---|---|
| rain / lightning | **Soaked**: lightning resist -12% at level 1 (+2%/level, up to -50%), 10% slower | a **Thunderclap**: lightning round the target (4 subtiles) |
| sun / fire | **Parched**: fire resist down as above, loses 2 life a second (+1/level), 10% slower | a **Sunstroke**: fire and a 1 s stun |
| fog / cold | **Rimed**: cold resist down as above, attacks 15% slower | a **Hard Freeze**: cold and a 2 s freeze |

Every drop of a storm (and every slick of Black Ice, every drop of Eye of the Tempest) adds one
stack to the enemies within 3 subtiles of it. A stack lasts 5 s since the last one. Stacks are
counted by the Weather plugin, not shown on the monster; the marks' tints show who is marked.

## The skills

| Skill | Cell | Lvl | What it does |
|---|---|---|---|
| **Rainfront** | 1,1 | 1 | A downpour over the target area for 4.2 s (+0.2 s/level), 8 subtiles across: 2 drops every 0.16 s (+1 per 10 levels). Soaks. 2 s cooldown. |
| **High Sun** | 1,2 | 1 | The same over the target area as blazing sun: each glare also burns what is within 3 subtiles of it when it fades (fire). Parches. 2 s cooldown. |
| **Freezing Fog** | 1,3 | 1 | The same as a freezing fog bank: each puff chills what is within 3 subtiles of it when it fades (cold). Rimes. 2 s cooldown. |
| **Storm Cell** | 2,1 | 6 | After Path of Exile's Ball Lightning: a slow storm cell rolls forward for 3 s through enemies and every 0.24 s throws lightning at the 2 nearest within 9 (+1 per 5 levels). Soaked enemies are struck twice. |
| **Sun Dog** | 2,2 | 6 | A false sun over the target for 4 s: every 0.32 s it shoots a mote of sunlight at the nearest enemy within 14 (+1 target per 6 levels). Parched enemies are shot twice. |
| **Black Ice** | 2,3 | 6 | A clot of sleet; where it lands it bursts into 8 slicks of black ice that slide out for 2 s, chill what crosses them and rime what is near them. |
| **Lightning Rod** | 3,1 | 12 | A rod at the target for 6 s: every 0.48 s a bolt leaps from it to the nearest enemy within 18. A Soaked enemy takes 3 bolts. |
| **Heatstroke** | 3,2 | 12 | For 8 s (+1 s per 4 levels): your lightning, fire and cold damage +23% (+3%/level), faster cast +22% (+2%/level, up to 60%), move 10% faster, but you lose 4 life a second (+1 per 2 levels). 15 s cooldown. |
| **Diamond Dust** | 3,3 | 12 | A fan of 3 (+1 per 4 levels, up to 7) slow glittering ice clouds; for 3 s each needles the nearest enemy within 10 every 0.32 s. Rimed enemies are needled twice. |
| **Sheet Lightning** | 4,1 | 18 | Every Soaked enemy in sight within 28 is struck from the sky once per 2 stacks (at least once, at most 5); the stacks are spent. Each strike lands 0.3 s later on the spot the enemy stood. |
| **Solar Flare** | 4,2 | 18 | The same for Parched enemies, with fire; every flare also dazzles (stuns 0.44 s, +0.04 s/level). |
| **Flash Freeze** | 4,3 | 18 | The same for Rimed enemies, with cold; every strike freezes for 1.1 s (+0.12 s/level, up to 4 s). |
| **Breaking Weather** | 5,2 | 24 | Passive: at 10 stacks the weather breaks on the target (Thunderclap, Sunstroke, Hard Freeze); breaks deal +12% per level. -3% (+1%/level, up to -20%) to enemy lightning, fire and cold resist. |
| **Weatherwise** | 6,1 | 30 | Passive: lightning, fire and cold damage +14% (+4%/level); every damaging skill of this page gains 6% per level (synergy). |
| **Eye of the Tempest** | 6,2 | 30 | For 16 s (+1 s/level) rain, sun and fog fall round you by turns within 9 (+1 per 4 levels): lightning damage and all three marks; you stand untouched in the calm. 30 s cooldown. |
| **Rain Shadow** | 5,1 | 24 | For 10 s (+0.5 s/level): fire, lightning and cold resist +23% (+3%/level, up to 80%) and you mend 3 life a second (+1 per 2 levels), which also answers Heatstroke's burn. 30 s cooldown. |
| **Whiteout** | 5,3 | 24 | A blizzard over the target area, half as wide again as the first storms (12), 3 flurries at a time (+1 per 8 levels): heavy cold damage within 4 of each flurry, a 0.3 s stun and a Rimed stack. 8 s cooldown. |
| **Heart of the Tempest** | 6,3 | 30 | Passive: +4 life (+2/level) and +2 mana (+1/level) after each kill. |

Prerequisites follow the columns (the picture's arrows): rain 1,1 -> 2,1 -> 3,1 -> 4,1; sun 1,2 ->
2,2 -> 3,2 -> 4,2; fog 1,3 -> 2,3 -> 3,3 -> 4,3 -> Whiteout; Sheet Lightning -> Rain Shadow; Breaking Weather -> Eye of the Tempest. Synergies:
Weatherwise on every damaging skill, plus each skill's neighbours (in the tooltips). The name
"Eye of the Storm" is taken by the Amazon Spiritborn page, hence Eye of the Tempest.

## Requirements and install

- D2RLoader plugins **SkillTab4** 0.5.0 or later (this page is 18) and **Weather 0.5.0** (the strikes fly in at their targets; with an older Weather they start on the target with nowhere to fly and may never strike)
  (`<game>\mods\Weather`; 0.1.0 never loaded beside the Alchemy plugin). Its DLL lies loose in
  D2RMM's `d2rloader\` folder (dropped 2026-11-19): in D2RMM, Plugins tab, **Refresh** (imports it
  over the old `weather` package), enable it.
- The package **sealedaudio-weathermagic** (the SealedAudio plugin with this mod's sealed sounds;
  the zip is in `sealed\` and in D2RMM's `d2rloader\` folder): Plugins tab, Refresh, enable. Without
  it the skills are silent.
- Icons: **Skill Page Icons 2.0.0** (Mods tab, below this mod) together with the **IconSheets**
  D2RLoader plugin (`<game>\mods\IconSheets`; its zip is in D2RMM's `d2rloader\` folder: Plugins
  tab, Refresh, enable). Without both the skills show stand-in stock Druid icons. (Skill Page Icons
  1.x broke Druid icons and skill selection in game: its atlas was wider than a texture can be.)
- The **AssetMerge** D2RLoader plugin for the own meshes (it adds them to the game's model index;
  without it they are invisible: turn the option **Own 3D meshes** off then, the particle looks
  stay).
- Mods tab: enable **Druid: Weather Magic** (option "Testing: all skills at level 1" for a quick
  test; off by default now). Install with the game closed. Use a throwaway Druid.
- The page's label **Weather Magic** sits at the bottom left of the skill panel (or in the
  SkillTabLayout column when that mod is installed).

## What to check

1. **The plugin loaded.** `d2rloader\logs\weather.log` must say `---- weather 0.5.0 loading`,
   probably `the missile creation code starts with a jump ... calling through the hook` (Alchemy),
   `skill routines 172 (mark), 173 (arc), 185 (scatter) and 186 (harvest) installed` and
   `17 rule(s) loaded` per rules folder (RotW 17). If not, the log says why.
2. **Storms land where you click.** Rainfront, High Sun and Freezing Fog put rain, sun glare or fog
   on the target area for about 4 s; monsters in it take the tint and slow down; the sun burns,
   the fog chills. `weather.log`: `scatter: ...` and `mark: ...` lines.
3. **Stacks and breaks.** With Breaking Weather learned, keep a monster in a storm (or two
   storms): after about 10 drops on it a Thunderclap / Sunstroke / Hard Freeze strikes it and the
   count starts again. `weather.log`: `break: 10 stacks of state ...`. Without Breaking Weather no
   break happens.
4. **Storm Cell, Sun Dog, Lightning Rod, Diamond Dust** throw their missiles at the nearest
   monsters (`arc: ...` lines), more at a marked one (Soaked / Parched / Rimed).
5. **Black Ice**: eight slicks slide out of the clot's landing point and rime monsters.
6. **Finishers**: Sheet Lightning / Solar Flare / Flash Freeze strike every marked monster in
   sight, more with more stacks, and only marked ones (`harvest: ... N marked, M strike(s)`).
   Solar Flare stuns, Flash Freeze freezes.
7. **Heatstroke**: masteries and cast rate on the character sheet, your life draining; ends after
   its time.
8. **Eye of the Tempest**: weather falls round you for 16 s; the monsters near you get all three
   tints by turns.
9. **Rain Shadow, Whiteout, Heart of the Tempest**: the resists on the character sheet and life
   mending for 10 s; a wide blizzard whose flurries stun and rime (Flash Freeze after it should
   strike often); life and mana back after a kill.
9a. **The page**: 18 framed cells on the page's own picture, arrows down each column and from
   Breaking Weather to Eye of the Tempest; tooltips (stack and synergy lines).
10. **Effects (HD)**: each missile has its own look (table in `DESIGN.md`, Assets). Check the
    meshes: the sleet ball flying point first, black ice plates lying flat, the ice needle pointing
    along its flight, the lightning rod standing upright with violet fire at its crown, the sun
    dog's ring lying flat above the ground. The remains (rime flower after Flash Freeze, ice
    spikes after a hard freeze, fulgurite after a thunderclap, hail after a Whiteout squall) are
    the strikes' client-side ExplosionMissile. The strikes and breaks now FLY IN: each starts
    about 4 subtiles up the screen from its target and strikes it in about a third of a second.
    Check that they hit the marked enemy (not one standing in the way too often) and land on time. Rain Shadow: rain
    running off a shell round the druid. A missile showing nothing means its definition did not
    load (`d2rloader.log`); a mesh missing alone means AssetMerge is off.
11. **Sounds**: one per cast skill, the storm cell's hum, the arc zap; `SealedAudio.log` says how many
    were mounted (34 after the 0.4.0 package).

If something fails: `d2rloader\logs\weather.log` and `d2rloader\logs\d2rloader.log` first.

## How it is built

See the header of `mod.js`. In short: a storm is Meteor's skill function 28 putting a still storm
missile (movement function 14) at the target, which runs the Weather plugin's routine 185
(Scatter) every 4 frames; the drops run routine 172 (Mark), which runs the stock curse routine
with a hidden mark skill (`wmsoakmark`, `wmparchmark`, `wmrimemark`) and counts stacks; at 10 the
plugin makes the break missile with a hidden break skill (`wmbreakthunder`, `wmbreaksun`,
`wmbreakfrost`) while the caster has Breaking Weather's passive state. Arcs are routine 173,
finishers routine 186 (Harvest) as the skill's own server function. A missile standing still never
collides, so the strikes, the breaks and the damaging drops explode where they stand when they end
(hit 13, Glacial Spike's area damage; the missile's element `frze` / `stun` gives the freeze /
stun). Black Ice is missile hit 2 (Plague Javelin's eight pools), Heatstroke Fade's do function 18, Eye of
the Tempest Armageddon's do 124 with a state whose active function 146 drops the skill's missile
round you. The mod writes the plugin's rules to `global\excel\d2rloader\weather\rules.txt` (and the
classic copy) with each folder's own row numbers.

### Assets

- **Meshes**: `python dev\build_meshes.py` builds the nine models from numbers (shapes and
  albedos painted in the script; a stock one-mesh vfx model is only the file-format template) into
  `hd\vfx\meshes\wm`, previews in `dev\meshes\preview`; then `python "<toolkit>\Tools\DiabloII\AssetMerge.py"
  models --mod <this folder>` rewrites the `<assetmerge:models>` block in `mod.js`.
- **Effects**: `python dev\build_effects.py --write-modjs` draws 43 pictures (`effect_art\`,
  `dev\preview_textures.png`) and builds 23 looks (one per missile, one overlay) on the toolkit's `EffectLooks` from stock ones
  (the ice storm's falling shard, the Tainted's sun flash, the catapult's charged ball, the
  Lightning Sentry's bolt, the tower's mist trail, the Ice Bolt, the Holy Bolt, Thunderstorm's bolt,
  the Freezing Arrow's burst) into `hd\vfx\particles\wm` and `hd\vfx\textures\wm`; `mod.js` writes a
  definition per missile from them at install.
- **Page picture**: `python "<toolkit>\Tools\DiabloII\SkillTreeArt.py" draw --class dr --spec
  dev\wm_skill_page.json --out hd --name wmskilltree`.
- **Sounds**: `python dev\build_audio.py` (the toolkit's asset production tooling: the audio agent
  picks references from the `D:\assets\audio` index by licence tier, never the restricted tier;
  `audio_rebuild` makes each sound on the CPU at most 0.22 similar to every reference; the listener
  picks; the copy check runs over every take). `dev\AUDIO_MANIFEST.json` records each sound's
  references and tiers. Sources stay outside the mod in
  `D:\assets\audio\_sealed_sources\DiabloII\DruidWeatherMagic`; sealed with
  `Tools\SealedAudio\hosts\d2rloader\Seal-LocalAudio.ps1 -Data <this folder> -Archive
  sealed\weathermagic.mtsa -Map dev\sealed_map.json -KeyName aamt -Package
  sealed\sealedaudio-weathermagic.zip -Dll <the sealedaudio.dll every package carries>` (MTSA2,
  signed with the shared `aamt` key, plugin not pinned). No loose audio is in the mod.
- **Icons**: briefs in `SkillPageIcons\dev\briefs.json` (Druid); that mod paints them and builds
  the Druid icon sheets, and the IconSheets plugin shows them.

The skill, description, state and sound rows the new ones are copied from are the plain game's
(`STOCK_ROWS` in `mod.js`, written by the toolkit's `StockRows.py`), so a total conversion installed
above this mod does not leak its edits of those stock rows in. Rerun
`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game> <this folder>`
after a game patch or when a skill gets another `base` or state `template` (`--check` only reports).
