# Druid: Weather Magic (design, 0.4.0)

Another extra page of the Druid's **Elemental** tab, SkillPage **18** (`Tab18`, ListRow of the
Elemental tab), 18 skills on its own SkillTreeArt picture. Part of the elemental magic expansion.
First design 2026-11-14 (skies that follow the Druid); **rebuilt 2026-11-19** after the user found
the test build "extremely incomplete" and pointed at their own Soulash 2 weather school,
**Cinderstorm Magic** (`Soulash 2\data\mods\arendeth_cinderstorm_magic`), to improve on it.

## What Cinderstorm Magic gives this page

| Cinderstorm | What it is there | Weather Magic |
|---|---|---|
| Cinderstorm, Heatwave, Fire Rain, Virulent Haze (`Call_*`) | brief **local** weather called onto a target area (its notes: "constrain the weather to the aoe effect radius") | **Rainfront, High Sun, Freezing Fog**: storms put down where you click for ~4 s, not skies round you |
| Cinder stacks (`ability_stackers.json`) | hits add stacks of a status | **Soaked / Parched / Rimed** stacks: each drop adds one |
| Meteor Storm trigger | at full stacks the stacks erupt as a meteor | **Breaking Weather**: at 10 stacks a Thunderclap / Sunstroke / Hard Freeze strikes the target |
| Sear the Wound, Venom to Embers | consume a status for burst damage | **Sheet Lightning, Solar Flare, Flash Freeze**: spend the stacks, one strike per 2 |
| Heatstroke | power at a cost (you burn, lose control) | **Heatstroke**: +damage, +cast rate, you burn |
| Eye of the Storm | an aura storm that moves with you and spares you | **Eye of the Tempest** (the name "Eye of the Storm" is taken by the Amazon Spiritborn page) |
| Cinderstorm Ward | shake off Burn, resist fire for a while, long cooldown | **Rain Shadow** (0.4.0): the three resists and life mending (answers Heatstroke's burn), 30 s cooldown |
| Meteorite Fragment Storm | the late, big storm | **Whiteout** (0.4.0): a blizzard half as wide again, heavy cold, a short stun, Rimed |
| Heart of the Storm | heal by 20% of fire damage dealt | **Heart of the Tempest** (0.4.0): life and mana after each kill (the engine has no spell leech; a table-only stand-in) |
| Ring of Pitch, Raining Men, Ember Breath, Cinderstorm Blast | a trap ring, summons, cone starters (the Blast backfires on you) | not carried over (the Druid has summons elsewhere; a backfiring cone needs self-stacks in the plugin) |

What is the page's own: three weathers instead of one fire school, each with its own mark and
its own break; the Path of Exile Ball Lightning cell (Storm Cell, user's request 2026-11-14); and
skills that build on a weather's mark (Storm Cell, Sun Dog, Lightning Rod and Diamond Dust hit a
marked enemy more often).

## Tree

Own picture (`dev\wm_skill_page.json`, SkillTreeArt.py), cell = row,column, level from the row
(1, 6, 12, 18, 24, 30). Arrows: down each column (Sheet Lightning -> Rain Shadow, Flash Freeze ->
Whiteout), and Breaking Weather -> Eye of the Tempest.

```
 row 1   Rainfront        High Sun          Freezing Fog       storms (build stacks)
           |                |                 |
 row 2   Storm Cell       Sun Dog           Black Ice          use the mark / build stacks
           |                |                 |
 row 3   Lightning Rod    Heatstroke        Diamond Dust       use the mark / the risk buff
           |                |                 |
 row 4   Sheet Lightning  Solar Flare       Flash Freeze       finishers (spend stacks)
 row 5   Rain Shadow      Breaking Weather  Whiteout           ward / passive: stacks break / big storm
                            |
 row 6   Weatherwise      Eye of the Tempest  Heart of the Tempest   passives / capstone
```

The README has every skill's numbers. Synergies: Weatherwise +6%/level on every damaging skill of
the page, plus each skill's neighbours (8% or 6%); Breaking Weather +12%/level on the breaks.

## How each is built

Concept first, then engine pieces combined in ways no stock skill combines them (memory rule).

- **Storms**: Meteor's skill function 28 (one `srvmissilea` at the clicked point) puts down a
  still storm missile (no look) on movement function 14 (Grim Ward's: every `Param1` frames run
  skill routine `Param2` from the missile; otherwise it moves and collides like a plain missile,
  D2MOO `MISSMODE_SrvDo14_GrimWard`). It runs the Weather plugin's **185 Scatter** every 4 frames:
  2 drops (+1 per 10 levels) at random points within 8 subtiles. Each drop lives 12 frames and
  runs **172 Mark** every 6: the stock curse routine with the storm's hidden mark skill
  (`wmsoakmark`, `wmparchmark`, `wmrimemark`: no class, no tree; their auratargetstate and
  aurastats are the mark) and one stack on every enemy within 3 subtiles. High Sun's and Freezing
  Fog's drops also burn / chill where they land (see Strikes).
- **Stacks and breaks**: kept by the plugin per target and kind (the mark's state), 5 s since the
  last; at 10, while the caster is in Breaking Weather's passive state (`wmbreaking`), the plugin
  makes the break missile on the target with a hidden break skill's damage (`wmbreakthunder`,
  `wmbreaksun`, `wmbreakfrost`) and spends them.
- **Strikes**: a missile standing still never collides (D2MOO `MISSMODE_HandleMissileCollision`
  only tests the path's steps), so everything that must hurt where it stands explodes when it
  ends: `AlwaysExplode` + hit 13 (Glacial Spike's / Hell Meteor's area damage of the missile's
  skill in `sHitPar1` subtiles). The missile's element makes hit 13 turn the skill's
  `auralencalc` into a length: `frze` freezes (Flash Freeze, Hard Freeze), `stun` stuns (Solar
  Flare's dazzle, Sunstroke). Solar Flare first healed by its damage (hit 31), but hit 31 needs a
  collided target; a still flare has none, so it dazzles instead.
- **Storm Cell**: a plain launch (Molten Boulder's) of a slow cell with no damage of its own,
  movement function 14 running **173 Arc** every 6 frames: an arc (the Lightning Sentry bolt's
  client drawing) at each of the nearest enemies, a second at a Soaked one.
- **Sun Dog / Lightning Rod**: still missiles put down at the target (function 28) running 173:
  sun motes (a flying bolt) / a bolt from the rod, more at a Parched / Soaked target.
- **Black Ice**: a thrown clot whose hit is the eight sliding pools (hit 2, Plague Javelin's; the
  pools' speed is their own `Param1`), and the pools run 172 Mark (Rimed) as they slide and chill
  what they cross (they move, so they do collide).
- **Diamond Dust**: Teeth's fan (skill function 8) of slow drifting clouds running 173: ice
  needles at the nearest enemy, two at a Rimed one.
- **Heatstroke**: Fade's self buff (do function 18) with the three masteries, cast rate, speed and
  a life drain; 15 s cooldown.
- **Rain Shadow**: Fade's self buff again (do 18): the three resists and positive `hpregen`.
- **Whiteout**: a fourth storm with its own rule radius (12), 3 drops a call; its drops explode with
  the `stun` element (the skill's `auralencalc` = 8 frames) and mark Rimed.
- **Heart of the Tempest**: a passive with `item_healafterkill` / `item_manaafterkill`.
- **Finishers**: **186 Harvest** as the skill's own server function: every enemy in sight within 28
  with stacks (or the mark) gets the strike made on it once per 2 stacks, 1 to 5 times.
- **Breaking Weather / Weatherwise**: passives with their own passive states (copies of `pierce`);
  Breaking Weather's state is the plugin's `unlock`.
- **Eye of the Tempest**: Armageddon's timed area round the caster (do 124; its state, a copy of
  `armageddon`, has active function 146, which drops the skill's `srvmissilea` at a random spot
  within `aurarangecalc` every `Param4` frames). The drops run 172 with three mark rules in turn
  (`rotate`), so the enemies round you collect all three marks; they also deal lightning damage.
  Hostility is checked against the drops' owner, so you are spared.

Without the Weather plugin the four routines are empty: storms put down nothing, cells and rods do
not strike, the finishers do nothing.

## Weather plugin

D2RLoader plugin `<game>\mods\Weather` (its README has the routines, the rules table and the RVAs).
0.2.0 (2026-11-19): 172 Mark (+ stacks and breaks), 173 Arc, 185 Scatter, 186 Harvest; accepts
another plugin's hook at CreateMissile (0.1.0 never loaded: Alchemy hooks it first).

Ideas not built (from the first design): reactions between marks and elements (Soaked + cold =
Glaze, Rimed + fire = Steam ...) need the routine that applies damage to a target, not found in
the game image yet; a converging ring (Perfect Storm).

## Mod

- `DruidWeatherMagic`, author Arendeth; page 18, parent Elemental; label under Quill Rat's (or in
  the SkillTabLayout column). Settings: `testMode`, `plusSkillScaling`.
- Own passive state per passive, own copy of every missile, names checked unique across the page
  mods (2026-11-19: "Eye of the Storm" was taken), Test-D2RMod alone and with every page mod.

## Assets

- **Effects and meshes (0.5.0)**: one look per missile, nine own meshes (`dev\build_meshes.py`,
  drawn through AssetMerge):

| Missile | Skill | Look (particles) | Own mesh |
|---|---|---|---|
| wmraindrop | Rainfront | `rain`: rain streak, splash crown, droplets | - |
| wmsunglare | High Sun | `sun`: sunburst, heat haze, a shaft of light | - |
| wmfogpuff | Freezing Fog | `fog`: a freezing fog bank with ice motes | - |
| wmstormcell / wmstormarc | Storm Cell | `stormcell`: a lit cloud forking lightning; `arc`: a blue-white strand | - |
| wmsundog / wmsunmote | Sun Dog | `sundog`: a prismatic halo with two mock suns; `mote`: a bead of sunlight | `wm_sundog`: a flat hexagonal ice plate in a flat prismatic halo ring with two parhelia (floats at 7) |
| wmsleet | Black Ice (thrown) | `sleet`: the ice bolt's smoke and snow in rain grey, its stock mesh hidden | `wm_sleetball`: a clump of frozen rain with crystals breaking out |
| wmblackice | Black Ice (slicks) | `blackice`: crackle and a cold sheen | `wm_iceslab`: a thin ragged plate of black glassy ice, cracked |
| wmrod / wmrodbolt | Lightning Rod | `rodcharge`: St Elmo's fire at the crown; `rodbolt`: a thick violet-white bolt with side sparks | `wm_lightningrod`: an iron rod on three stakes, copper coil, glass insulator, a crown of four points (12 tall) |
| wmdust / wmneedle | Diamond Dust | `dust`: glittering ice crystals; `needle`: frost wisp and snow, the ice bolt's mesh hidden | `wm_icicle`: a six-sided ice needle with hoarfrost barbs |
| wmsheetstrike | Sheet Lightning | `strike`: a blue-white bolt from a lit cloud | - |
| wmflare | Solar Flare | `flare`: a white-hot disc throwing red prominences | - |
| wmfrostburst (+ wmrimebloom) | Flash Freeze | `frostburst`: rime ring, crystals, freezing smoke | `wm_rimebloom`: a rime flower left for 1.6 s |
| wmthunderclap (+ wmfulgurite) | Breaking Weather: thunder | `thunderclap`: a heavy forked warm-white bolt + `clapring`: a ring of thrown dust | `wm_fulgurite`: fused-sand glass left for 3 s |
| wmsunstroke | Breaking Weather: sun | `sunstroke`: a pillar of scorching sun from the sky | - |
| wmhardfreeze (+ wmfrostspikes) | Breaking Weather: frost | `hardfreeze`: deep glacier blue, a ring of cracking ice | `wm_frostspikes`: a ring of ice spikes left for 2 s |
| wmeyedrop | Eye of the Tempest | `eyedrop`: storm-green rain curling in the eye wall | - |
| wmwhiteflurry (+ wmhailbed) | Whiteout | `whiteout`: driven snow and squall haze | `wm_hailbed`: hail lying where each squall bursts, 2 s |
| overlay wmrainward | Rain Shadow (state) | `rainward`: rain running off an unseen dome (the armour shrine's shell) | - |

The storms themselves (`wmrainstorm`, `wmsunstorm`, `wmfogstorm`, `wmwhitestorm`) draw nothing: their drops are the weather. Heart of the Tempest is a passive and shows nothing (an always-on overlay would only be noise).

  Before 0.5.0 (`dev\build_effects.py` on the toolkit's `EffectLooks`), 11 looks from stock effects by rules: `rain` (the ice storm's falling shard),
  `sun` (the Tainted's sun flash), `stormcell` (the catapult's charged ball), `arc` (the Lightning
  Sentry's bolt), `fog`, `dust` and `blackice` (the tower's mist trail), `needle` (the Ice Bolt),
  `mote` (the Holy Bolt), `strike` (Thunderstorm's bolt), `frostburst` (the Freezing Arrow's
  burst). `dev\preview_textures.png` shows the pictures.
- **Sounds**: `dev\build_audio.py` on the toolkit's asset production tooling (user, 2026-11-16:
  use it with D:\assets\audio, the index's rules per asset, and seal): 17 sounds, references per
  layer from the index (own / reference / direct tiers, recorded in `dev\AUDIO_MANIFEST.json`),
  `audio_rebuild` on the CPU at most 0.22 similar to every reference, the listener picks; sources
  outside the mod in `D:\assets\audio\_sealed_sources\DiabloII\DruidWeatherMagic`, sealed (MTSA2,
  shared `aamt` key) into `sealed\weathermagic.mtsa`, packed with the SealedAudio plugin as
  `sealed\sealedaudio-weathermagic.zip` (the shared SealedAudio 1.4.1 DLL, sha 632719ca: every
  sealed package must carry the same one or D2RMM refuses the install). The library has no rain
  recording: the rain is water spells over a low boom.
- **Icons**: briefs for all eighteen in `SkillPageIcons\dev\briefs.json` (class `dru`); that mod
  (2.0.0) paints them into Druid icon sheets (`drskillicon_s<n>`) and writes the IconSheets
  plugin's table; `IconCel` here stays the stand-in.
