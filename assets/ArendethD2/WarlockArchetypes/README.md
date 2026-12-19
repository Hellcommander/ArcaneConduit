# Warlock Archetypes (D2RMM mod)

Five new Warlock skill pages after Diablo IV's archetypes, ten skills each (Vanguard eleven). The
rows of each page follow D4's: Basic, Core, Defensive, Archfiend, Sigil, Ultimate. Every skill is
built from monster or generic engine pieces (no re-themed player skill), every passive has its own
state. Status 2026-11-16 (0.5.0): the test harness passes (no problems, 6 known warnings) for every
option set; **nothing has been seen in game yet**. Drawn effects for the sigils, ritual circles,
novas, Glyph Bolt and Gloom Snare (see HD looks); the Legion's pets have bodies of their own (see
Legion bodies); the skills have their own sealed sounds (see Sounds). 0.8.0: own meshes and state
looks for every skill (see 0.8.0). Archfiend Form and the Possess bodies still use stock looks.

## 0.8.4 (2026-12-03): leaving a body as a ball of energy

Needs WarlockPact 0.11.0. When a body ends, whether its time runs out or you press "Leave the demon"
(X by default, under Controls > Possess hotbar):
1. Your own demon comes back where you stood.
2. You vanish.
3. You fly out of the demon's back as a ball of energy (the Forge Soul spirit's own look) and stand
   where it lands, about 4 yards away.

Pieces:
- the hidden self buff `WAK Possess Exit` (state `wakposexit`: corpse_nodraw's `hide` without its
  death flags);
- its ball missile, on MoveSlots routine 55 through moveslots rows.txt;
- possessexit.txt (`skill`, `missile`, `state`, `dist` 6).

## 0.8.3 (2026-12-03): every body fills the hotbar

Each body's eight places are filled after its own skills and its Cunning picks:
- **Infernal Instincts by role** (BODY_ROLE / INSTINCT_ORDER):
  - Hell Leap (MonLeapAttack, the player's leap attack routines);
  - Blood Frenzy (MonFrenzy);
  - Infernal Brand (the hireling fire enchant, Enchant routine 25);
  - Gorge: RegurgitatorEat is monster-only, so the player version is a self buff with regeneration
    and damage resistance (`wakposgorge`);
  - Bloodthirst: Suck Blood is monster-only, so the player version is a self buff with life steal
    and attack speed (`wakposthirst`).
- **Then the Cunning the body did not pick.**

They only exist while you are in a body (cast through the granted Demon Power skills).

## 0.8.2 (2026-12-03): Possess test

With `testMode` on, Bind Demon holds up to 30 demons at once (its `petmax` and the `binddemon`
pet type's `basemax`). This is for the in-game Possess test
`D:\games\Ai assisted toolkit\Tools\DiabloII\BotScripts\possess-control-test.txt`:
1. It casts the three Warlock summons and spawns and binds one monster of every other Possess family
   (25), with Bind Demon's chance forced to 100. The character's level is not changed.
2. It rides all 28 one after another, casting Demon Power I in each body.
3. It checks that the skill is gone when the last body ends.

Needs WarlockPact 0.9.1, which brings your demon back when you switch bodies.

## 0.8.1 (2026-11-30): a possessed demon's skills on your skill bar

In game, Possess "just randomly changes your form": in the body, the demon's skills only came
through the Vanguard skills you had points in. With **WarlockPact 0.9.0** (and `possessRide` and
`variants` on), riding a demon puts its skills on your own skill bar for the body's time:
- There are eight classless rows, `WAK Demon Power 1-8` ("Demon Power I-VIII"). Each is a copy of
  that place's Vanguard skill (animation, damage, synergies) whose only rule is `inherit` N with
  `base` 0.
- The plugin learns the rows the demon has skills for, at your Possess level, and unlearns them
  when the body ends.
- They have no tree cell, cost no points and use Possess's icon.

The Vanguard skills still cast the demon's skills as before. Not seen in game. Unverified: the icon
of a classless skill on the skill bar.

## 0.8.0 (2026-11-29): own meshes and state looks

Design: `dev\DESIGN.md` (approved "Yes, build it all"). No stock projectile or stock state picture
is left on the skills; behaviour and numbers did not change. Needs the AssetMerge plugin (the
models reach the game's model index through it). Harness-clean; **not seen in game**.

- `dev\build_meshes.py`: 24 coded meshes (`hd\vfx\meshes\wak`, sheet `dev\meshes\preview_all.png`):
  sulphur shard, rune splinter, claw rakes, obsidian shards (shown straight from the missile
  definition), and in stock mesh layers: brimstone chips, the hell-gate, brimstone boulder,
  sulphur meteor, forge soul, shade head, rune armillary, eclipse crescent, gobbets, brimstone
  chunks, offal, pact seals (one per page), horn crown, ward chips, glyph plates, obsidian scales.
- `dev\build_effects.py` now runs on the toolkit's EffectLooks builder: 49 looks, 56 particle
  files, 58 drawn textures. New missile looks: brimfire, sulphurslick, hellgate / hellgateclose,
  brandmark, boulder, hellmeteor, hellrock, sulphurground, sulphurburst, forgesoul, eruption,
  glyph (armillary), sulphurflame, shade, eclipse, umbraburst, gobbets, brimchunks, offal,
  swarmpyre. LOOKS in mod.js may stack pieces: look names, `{ look, scale }`, `{ model, scale }`.
- 18 own overlays (`OVERLAYS` in mod.js: overlay.txt rows + `hd\overlays\<folder>\<name>.json`):
  the four pact seals, Avatar's horn crown, Infernal Ward's chips, Warding Glyph's plates,
  Demonic Bulwark's scales, Searing Brand, Hellbound Pounce's claw mark, Brimstone Roar, Soul
  Rend, Shadow Step's daze, Mark of the Unseen, Shadow Exchange, Veilwalk, Warband Frenzy,
  Ritual of Ascension. The legacy (non-HD) pictures stay the templates'.
- Unverified in game: direct models are built +z forward with no turn (as Cosmic Magic's; the
  javelin's own definition may turn its model), the orientation of the armillary / seal / crown in
  their carriers, and the sizes against the stock meshes they replace.
- Voices: the five creatures speak with own sealed sounds (18: hound shared by both Swarmers, imp,
  bloat, herald incl. breath and footstep; VOICES in mod.js = own monsounds rows from empty columns;
  sounds.txt rows copy stock monster/footstep row settings only). Sealed package (56 sounds) staged
  in D2RMM's d2rloader folder 2026-11-29; import + Install Mods pending; not heard in game.
- Part C: Rune Stone, Detonation Brand and Brood Sac have own bodies (`dev\bodies`: coded mesh, rig
  and clips, own state machine, legacy tokens KR / KB / KS, monstats2 rows from empty columns; no
  stock monster left in them). AssetMerge blocks: `python dev\write_assetmerge.py`. 
- Part D: the five Legion pets are new creatures (option legionBodies, default on): SD 3.5 picture
  -> TRELLIS 1024 -> UniRig rig -> fitted clips, grounded frame by frame, own definition / variant /
  state machine, legacy sprites (KH Hellspawn Swarmer, KZ Blazing Swarmer, KI Brood Imp, KT Bloated
  Thrall, KP Herald), monstats2 rows from empty columns (CREATURE_LOOKS in mod.js). They replace the
  0.5.0 ScaledMonster reshapes (whose preset was removed). No voices (MonSound empty: a stock voice
  would be a stock part). Not matching the design exactly: the hound has horns and four legs, the
  imp no stinger; the Herald's InfernoAnim/Rollback (8/11) are estimates.

## 0.7.0 (2026-11-26): Possess rides the demon you aim at

In game 2026-11-22 Possess "turns me into a bloated thing instead of making me take control of the
demon near": it took the nearest of your OWN demons, the Bloated Thrall beside you. With the new
option `possessRide` (on by default; needs **WarlockPact 0.8.0** and **MoveSlots 0.1.0**) Possess
takes the demon at the cursor, an enemy's or yours, and you become it where it stands: an enemy
demon dies by your hand (experience and drops are yours), your own vanishes into you and is
summoned back beside you when the body ends. Harness: no problems, the 6 known warnings. Not seen in
game. Pieces: possess.txt `ride` / `retskill` / `retfunc`; 181 hidden summons `WAK Ride Return
<monster>` (routine 119, pet type `wakpride`, basemax 99); Possess's `srvmissile` is a server-only,
invisible copy of blizzardcenter (`wakpoblizzardcenter`, Range 30000, no look or sound) that runs on
MoveSlots routine 54 (`data\global\excel\d2rloader\moveslots
ows.txt`) and notices the end of the
body. Off: the 0.6.0 behaviour (nearest own demon, kept or spent as `possessKeep` says).

## 0.5.0

- **Legion bodies** (option `legionBodies`, needs the AssetMerge plugin): the Legion's pets wear
  bodies of their own, built with the toolkit's ScaledMonster pipeline from their stock donors
  (reshaped, recoloured albedo, brimstone props). See Legion bodies under Building.
- **Own sounds** (option `ownSounds`, needs the sealed audio package): 38 sounds, one per kind of
  skill, made with the toolkit's audio stage from the D:\assets\audio library under each asset's
  licence tier, and sealed. See Sounds under Building.

## 0.4.5

- Works below the converted total conversions. A Dominion order whose demon lost its listed skill
  (Reimagined: wargoatman has no Goatman Stun) orders what the demon has now (the Bind Demon pick);
  a demon that is gone is skipped. A Cunning Volley whose body fires no missile (Rebirth: MonBow)
  is left out of that body. Each case writes a log line; stock tables give the same files as 0.4.4.

## 0.4.4

- Brood Imps bolt whatever is attacking you first (PetAI 0.10.0 pick "attacking the owner",
  from Broodmother's Distract), then the nearest. tactics.txt rows now have PetAI 0.10.0's 17 columns.

## 0.4.3

- **Brood Imps kite** (PetAI 0.8.0 tactics, option `kiting`, on by default). In order, the first
  that fits: anything within 4 -> kite 7; three or more within 8 -> kite 8; hurt to 40 % and one
  within 7 -> kite 8; an enemy within 12 -> Imp Bolt at it; the nearest 13-24 away -> close in to 10
  from it. Kiting runs to the safest free spot: away from every enemy near, no wall in the way and
  not past an enemy, at most 20 from you, leaning towards you; cornered, the imp fights. Without
  PetAI 0.8.0 the imps fight on their pet AI as before. Not seen in game.

## 0.4.2

- Dominion needs **PetAI 0.6.0**. PetAI 0.5.0 kept one order per command rule in 64 places, and
  Dominion has about 205 rules (one per demon kind), so one cast pushed out the orders of the
  first ~140 rules, the Warlock's own demons included, before any demon saw them. 0.6.0 keeps one
  order per caster and skill. Demons told to strike now stay on the target until it dies or the
  order's 5 seconds run out (before: one swing, then their own AI chose again).

## 0.4.0

- **Dominion** (Legion, level 6, between Hellspawn Swarm and Bloated Thrall, which now needs it):
  Diablo IV's demon commands as one order. Cast at an enemy, every demon you command within 40
  obeys on its next turn (PetAI 0.5.0's command rules, skill routine 179; `DOMINION_ORDERS`):

  | Demon | Does |
  |---|---|
  | Hellspawn and Blazing Swarmers, Bloated Thralls, the reworked summoners' kin | walk up and strike the target |
  | Brood Imps / the Herald | Imp Bolt / Herald Inferno at the target |
  | Detonation Brands, Rune Stones | pulse where they stand |
  | your Goatman / Tainted / Defiler | Goatman Stun / Tainted Fire Ball / Health Link on the target |

  **Bound demons** (Bind Demon holds any demon): every monstats row with `demon` 1 gets an order of
  its own (`boundDemonOrder`, 189 rows): its first skill that does damage (Balrogs and the Venom
  Lord breathe their inferno, Imps throw ImpBolt, Succubi their bolt, Fetish Shamans their inferno,
  Lancers Power Strike...), else its first curse, never a summon, aura, heal or monster-only skill;
  without one, ranged demons (Tainted, archers, blowguns) shoot from where they stand and the rest
  walk up and strike. The Legion page has its own picture now
  (`waklgskilltree`, spec `dev\lg_skill_page.json`). Option `commands` (default on).

## 0.3.0

- Possess no longer strips the demons' summon skills: Resurrect, Resurrect2, Nest, Impregnate, Cry
  Help and Overseer Whip call the demon's kin as your pets (see Possess, Summons).

## 0.2.0

- Every transforming skill's tooltip says what its pact variant does ("Pact: three shards in a fan")
  instead of the general line.
- Searing Brand and Soul Rend drain the life their tooltip says: `hpregen` is in 1/256 life per
  frame, so the drain is now `life per second * 256 / 25` (it was 1/10 of a life per second), and
  their states carry `life` so the victim's own regeneration does not cancel it.
- Avatar of Ruin has no pact variant any more: it can only be cast in Archfiend Form, which is the
  Vanguard pact, so its plain numbers never applied. Its damage bonus starts at +100% instead.
- "Enemies take more damage" lines now say what the stat is: enemy physical resistance.
- Ritualist and Mastermind tab labels no longer overlap the skill point counter.
- Drawn HD looks (`dev\build_effects.py`).

| Page | Name | Behind | Skills |
|---|---|---|---|
| 22 | Hellfire | Chaos | Brimstone Shard, Hellgate, Brimstone Pillar, Infernal Ward, Searing Brand, Infernal Pact, Sigil of Brimstone, Hellfire Mastery, Hellfall, Hellforge Souls |
| 23 | Ritualist | Chaos | Glyph Bolt, Ritual Circle, Sigil of Unmaking, Warding Glyph, Rune Stone, Pact of the Circle, Sigil of Sacrifice, Ritual Mastery, Grand Conjunction, Ritual of Ascension |
| 24 | Vanguard | Eldritch | Archfiend Form, Possess, Hellclaw, Hellstomp, Demonic Bulwark, Hellbound Pounce, Vanguard Ferocity, Brimstone Roar, Sigil of Carnage, Soul Rend, Avatar of Ruin |
| 25 | Mastermind | Eldritch | Umbral Grace, Shade Bolt, Shadow Step, Veilwalk, Gloom Snare, Shadow Exchange, Umbral Pact, Sigil of the Veil, Mark of the Unseen, Umbral Eclipse |
| 26 | Legion | Demonology | Legion Mastery, Hellspawn Swarm, Dominion, Warband Frenzy, Detonation Brand, Bloated Thrall, Legion Pact, Brood Sac, Sigil of the Swarm, Cataclysm, Herald of the Pit |

Needs: SkillTab4 0.6.0+ (pages 22-26), WarlockPact 0.6.1+ (variants, chained casts, Possess),
PetAI 0.6.0+ (fodder detonation, Brood Sacs, the Herald, Dominion's demon commands; 0.4.0+ without Dominion).

## Options

| Option | What |
|---|---|
| `formBody` | The body Archfiend Form takes (Balrog default, Pit Lord, Venom Lord, Tainted, Goatman). |
| `variants` | Transformed variants while a pact or Consume is on (WarlockPact). Off: plain skills only. |
| `detonation` | Legion fodder bursts on death and near a Detonation Brand (PetAI). |
| `kiting` | Brood Imps keep their distance and shoot (PetAI 0.8.0+). |
| `commands` | Dominion, the demon command (PetAI 0.6.0+). Off: no Dominion, the Legion page as before. |
| `legionBodies` | The Legion pets' own bodies (AssetMerge plugin; without it they would be invisible). Off: stock looks. |
| `ownSounds` | The skills' own sounds (sealed audio package `dist\sealedaudio-warlockarchetypes.zip`). Off: stock sounds. |
| `possessRide` | Possess takes the demon at the cursor, enemy or own, and you take its place; an enemy dies, an own one comes back when the body ends (WarlockPact 0.8.0 + MoveSlots; see 0.7.0). Off: the nearest own demon. |
| `possessKeep` | Only with `possessRide` off: Possess keeps the demon, drained, instead of spending it (WarlockPact 0.7.0+; see Possess). Off: it dies. |
| `possessDrain` | Seconds a kept demon stays drained after the body's time (default 30, 0-300). |
| `testMode` | All skills at level 1 for testing. |

## Possess

Possess (Vanguard, row 1 beside Archfiend Form, level 6) puts you into a demon: since 0.7.0 the one
you aim at, enemy or own (`possessRide`, see 0.7.0); with that off, your nearest own demon: the
Warlock's Goatman, Tainted or Defiler, a Legion imp, spawn, blazer, Bloated Thrall or the Herald,
or any demon you hold with Bind Demon. That is every demon family in monstats (28 bodies, 174
monster rows): Fallen and their shamans, the corrupted rogues, Carver birds, Moon Clan, Tainted,
fetishes (blowgun and shaman too), Vile Mothers and Children, Corpse Spitters, Council Members,
Blunderbores, balrogs, succubi, Dominus, imps, Overseers, minions, Defilers, Pain Worms, Baal's
minions and the Venom Lord. Left out: the act bosses, superuniques, Baal's throne, his tentacles
and clone. You take its body (a shapeshift of you: your gear and stats stay).

- **Kept demons** (option `possessKeep`, on by default; WarlockPact 0.7.0+): the demon is not spent.
  It lives on beside you as a drained shell while you wear its body and stays drained for
  `possessDrain` seconds (default 30, 0-300) after the body's time (40 s +10 s per Possess level)
  runs out. If it is killed meanwhile, it is lost. The drain (`WAK Possess Drain`, a self buff,
  routine 18, which the plugin casts on that demon) has Decrepify's look and stats: 35% less damage,
  25% slower moves and attacks, 20% more damage taken (`POSSESS_DRAIN` in mod.js). A drained demon
  cannot be possessed again until the drain wears off (possess.txt `dstate`). The drain starts when
  you take the body, so leaving the body early leaves the demon drained a little longer. Option off:
  the demon goes into you and dies (the old way). With WarlockPact 0.6.x the demon is kept but not
  drained (the plugin does not know the new columns).

- **Inherited skills**: the demon's monstats Skill1-8 sit, in order, on the Vanguard skills that
  transform (Hellclaw first). Each is a copy of the monster's skill (routine, missiles, element)
  that deals the damage of the Vanguard skill it sits on, so your skill levels, synergies, +skills
  and gear boost the demon. Monster-only skills (`NEVER_INHERIT`: eating corpses, the fetish
  dance, Zakarum heal, a fetish getting back up) work on the demon's own AI or corpses and are left
  out, so their places go to the rest.
- **Summons, reworked** (`POSSESS_SUMMONS`, 0.3.0): a demon's own summon works on its monster party,
  so from a player it does nothing. Each is an always-swapped pick (`unsafe`) running the summon
  routine (119) with a pet copy of the demon's kin, at the level of the Vanguard skill whose place
  it takes (damage +8%/level, life +10%/level, both +5% per Vanguard Ferocity level). The kin can
  be possessed in turn. WarlockPact needs no change: routine 119 reads only the row and the level,
  never a skill the caster owns.

  | Demon | Its skill | Now calls (your pets) | At once |
  |---|---|---|---|
  | Fallen Shaman | Resurrect | Fallen Thralls | 2 +1 per 5 levels, max 6 |
  | Fetish Shaman | Resurrect2 | Fetish Thralls | 2 +1 per 5 levels, max 6 |
  | Vile Mother | Nest | Vile Brood | 2 +1 per 6 levels, max 6 |
  | Defiler | Impregnate | Pain Worm Thralls | 2 +1 per 6 levels, max 5 |
  | Overseer | Cry Help | Minion Thralls | 1 +1 per 8 levels, max 3 |
  | Overseer | Overseer Whip | Slayer Thralls | 1 +1 per 6 levels, max 4 |
- **Cunning** (`POSSESS_CUNNING`, each body's `cunning`): what you do with the body that the demon
  never would. They follow the demon's own skills on the Vanguard places and deal that place's
  damage, like inherited skills. Built from monster skills:

  | Cunning | What | Built from | Bodies |
  |---|---|---|---|
  | Exploit Weakness | You see the gap in their guard: defense -20% -3%/level (max -60%) around the target, 3 s +1 s/level; 2 s cooldown | the monster Defense Curse | melee bodies, Imp, Defiler, Balrog, Venom Lord, Overseer, Vile Mother... |
  | Flank | Blink to where you aim, behind them; 4 s cooldown | the imp's flash, teleport routine | fast and melee bodies, Dark Archer, Fetish Blowgun, Venom Lord |
  | Volley | The demon fires one; you fan 3-7 of its missile; 1 s cooldown | the body's own missile skill, fan routine | Tainted, Imp, Succubus, Dominus, Fallen Shaman, Dark Archer, Fetish Blowgun, Council Member |
  | Ward | Brace before the blow: absorbs (20+10/level)x damage; 5 s cooldown | monster Bone Armor | casters and heavy bodies |
  | Fire Line | Lay the demon's fire across their path; 3 s cooldown | the Countess's fire wall | Balrog, Herald, Venom Lord, Fallen Shaman, Fetish Shaman |
- **Hand-picked swaps** (`POSSESS_PICKS` in mod.js, written to WarlockPact's `possesspick.txt`):
  monster skills that misbehave when a player casts them are always swapped. These are Imp Teleport
  (becomes a teleport to the cursor), Health Link (a life-steal buff) and the Tainted fire ward
  (a fire resistance buff). With `possess_skills = "picked"` in the WarlockPact plugin's settings,
  the rebalanced picks are used too: the channelled imp, balrog and fetish infernos become flame
  rings. Smite (Council's and Baal minions') needs a shield; it is always swapped for one without.
- **Extras**: `POSSESS_EXTRA` (empty) gives a demon more skills through `possessextra.txt`.
- **Balance per demon** (WarlockPact 0.6.0+, `POSSESS_BALANCE`, plugin option `possess_balance`,
  on by default): your gear and stats stay, so these say how the demon differs from a player, while
  possessed (they end with the form):

  | Demon | Life | Damage | Other |
  |---|---|---|---|
  | Goatman | +10% | | damage resist 10%, armor +20% |
  | Moon Clan | | +10% | attack speed +15% |
  | Tainted | | | fire resist +30, cast speed +15% |
  | Defiler | +20% | -15% | poison resist +30, damage resist 10% |
  | Imp | -25% | | run/walk +20%, cast speed +20%, hit recovery +20% |
  | Succubus | -10% | +5% | run/walk +15%, cast speed +15% |
  | Dominus | -10% | | cast speed +25%, mana regeneration +25% |
  | Balrog, Herald | +25% | +10% | fire resist +35, run/walk -10% |
  | Venom Lord | +30% | +15% | fire and cold resist +30, run/walk -10% |
  | Fallen | -30% | -10% | attack speed +25%, run/walk +15% |
  | Fallen Shaman | -25% | | fire resist +25, cast speed +20% |
  | Dark Stalker / Archer / Lancer | 0 / -10% | +5 / +5 / +10% | attack speed +15/15/10% (archer attack rating +20%) |
  | Carver Bird | -15% | | run/walk +25%, hit recovery +20% |
  | Fetish / Blowgun | -25% | -5% / 0 | run/walk +20/15%, attack speed +20% |
  | Fetish Shaman | -25% | | fire resist +30, cast speed +20% |
  | Vile Mother | +30% | -10% | poison resist +30, run/walk -15% |
  | Vile Child, Legion spawn, blazer | -30% | | run/walk +25%, attack speed +15% |
  | Corpse Spitter, Bloated Thrall | +25% | | damage resist 10%, run/walk -10% |
  | Council Member | +10% | | lightning resist +30, fire resist +20, cast speed +15% |
  | Blunderbore | +30% | +15% | run/walk -20%, armor +30% |
  | Minion of Destruction | +20% | +10% | damage resist 10% |
  | Slayer Minion | -35% | +15% | run/walk +30% |
  | Overseer | +35% | +10% | run/walk -15%, damage resist 10% |
  | Pain Worm | -20% | | run/walk +20%, poison resist +30 |
  | Baal Minion | +35% | +20% | damage resist 15%, fire, cold and lightning resist +25 |

- **Level** (`POSSESS_LEVEL`, plugin option `possess_level`): the plugin compares the demon's level
  with yours and picks the form of that band. Life and damage change by 1.5% per level of the gap
  (bands of 10, 20 and 30 levels: ±15%, ±30%, ±45%). `"up"` (default) rescales a demon below your
  level up to it and lets one above keep its edge; `"demon"` counts the gap both ways; `"rescale"`
  always uses your level.

  Each body has 13 form rows besides its plain one (every band, balanced or not), all with the
  body's state; `possessbalance.txt` lists them per demon (2275 rows; WarlockPact 0.6.1 takes up
  to 4096, 0.6.0 only 2048).

## Building

`mod.js` embeds stock rows and tree placement. After changing skills, rerun from
`D:\games\Ai assisted toolkit\Tools\DiabloII`:

```powershell
$g = "D:\games\Steam\steamapps\common\Diablo II Resurrected"; $m = "$g\D2RMM Custom 2.0.2\mods\WarlockArchetypes"
python TreePlacement.py --game $g $m
python StockRows.py --game $g $m
.\Test-D2RMod.ps1 -GamePath $g -Mod $m -MaxPage 27 -KeepGoing
```

Known warnings (6): the Legion bursts take their damage from their owner skill (on purpose).

### HD looks

`dev\build_effects.py` draws the textures (`effect_art\`, overview `dev\preview_textures.png`) and
edits stock effects with the toolkit's EffectEdit (`effect_recipes\`, output in `hd\vfx\...\wak`),
then writes the AUTHORED block in mod.js. `LOOKS` in mod.js says which copied missile wears which
look; mod.js builds one HD definition per missile (`hd\missiles\wak_fx_<missile>.json`).

| Look | Skills | Made from |
|---|---|---|
| sigil_brimstone / unmaking / sacrifice / carnage / veil / swarm | the six sigils | the Warlock's seal effect: own mark, rune ring, ground decal, colour ramp |
| ritual | Ritual Circle, Grand Conjunction | meteor target circle: violet rune ring |
| hellnova / umbranova | Hellstomp, Avatar Nova / Shadow Step's burst | eldritch shock ring in fire / indigo |
| glyph | Glyph Bolt | overseer vortex shedding rune cards, violet and gold |
| gloom | Gloom Snare | corpse gas sparks in indigo |

```powershell
python "$m\dev\build_effects.py"
```

### Legion bodies

`dev\make_bodies_preset.py` writes `dev\legion_bodies.json`, a preset for the toolkit's
ScaledMonster pipeline; the pipeline writes `hd\character\enemy\wak_*` (definitions, edited model
copies, recoloured textures), `model_index.json` and `scaled_monsters.report.json`;
`AssetMerge.py models` writes the model index rows into mod.js (block `<assetmerge:models>`).

| Pet | Donor | Body |
|---|---|---|
| Hellspawn Swarmer | Vile Child | x0.85, deeper ribcage, charred red-black skin |
| Blazing Swarmer | Vile Child | x0.95, bigger head, ember-orange skin, burning brimstone over the back |
| Bloated Thrall | Corpse Spitter | x1.05, swollen belly, sickly green skin |
| Herald of the Pit | Pit Lord | x1.2, broader chest, crimson hide, brimstone on the wing roots |
| Brood Imp | Imp | x0.85, bigger head, sickly green-ember skin |

The brimstone is the meteor's lava rock on act 4 lava stone, in bursts per bone (a single small
rock sits inside the body). A retextured path is as long as the stock one (the model's texture
name is swapped in place); the preset script computes them. Run ScaledMonster from a shell that can
read `%LOCALAPPDATA%\D2RModAssets\thirdparty\bitknit.py` (the PowerShell sandbox cannot):

```powershell
python "$m\dev\make_bodies_preset.py"
python ScaledMonster.py --preset "$m\dev\legion_bodies.json" --game $g --out $m
python AssetMerge.py models --mod $m
```

### Sounds

`dev\build_audio.py` (the toolkit's audio stage; rules per library asset from the index of
D:\assets\audio, see the script's docstring) makes the 38 sounds, keeps a take only when its
metadata says shippable and the toolkit's copy check passes, and seals them: the staging and the
package live in `<game>\mods\WarlockArchetypes` (`audio_takes\`, `audio\`, `dist\`), never in this
mod folder. Import `dist\sealedaudio-warlockarchetypes.zip` in D2RMM's D2RLoader plugin manager.
mod.js `SKILL_SOUND` names each skill's sound; every sigil shares `wak_sigil`, every pact `wak_pact`.

Sealed with the toolkit's shared key `aamt`: the shared sealedaudio.dll is pinned to it, and every
sealed package must carry the same DLL or D2RMM's install fails (re-run `--seal-only` after the
plugin is rebuilt).

**Credits.** Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (their clips conditioned the generator as reference DNA only; no clip
of theirs ships).

### Vanguard tree picture

Vanguard has one cell more than the Eldritch tab: Possess, in Eldritch's free cell beside
Archfiend Form (under it, the stock arrow from Archfiend Form to Demonic Bulwark would run through
it). So the page shows its own picture, `hd\global\ui\spells\skill_trees\wakvgskilltree.sprite`
(+ `.lowend`; `TREES.vg.art`, copied by `D2RMM.copyFile('hd', 'hd', true)`): the Eldritch picture
with a frame for Possess and its arrow; the two stock arrows leaving Archfiend Form are redrawn so
they stay apart. `dev\vg_skill_page.json` lists the cells and arrows, `dev\wakvgskilltree.png`
shows the result. After moving a Vanguard cell, update the spec and redraw:

```powershell
python SkillTreeArt.py draw --game $g --class wa --spec "$m\dev\vg_skill_page.json" --out "$m\hd" --name wakvgskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
```

Not seen in game yet.

The Legion page's picture is drawn the same way (Dominion's cell; the stock arrow from Hellspawn
Swarm to Bloated Thrall is erased and goes through Dominion instead):

```powershell
python SkillTreeArt.py draw --game $g --class wa --spec "$m\dev\lg_skill_page.json" --out "$m\hd" --name waklgskilltree --ref-page 1 --top 1,3 --bottom 6,3 --arrow 1,3
```

## Open

- In-game test: pact variants, Possess (inheritance, damage scaling, the swaps, the kept demon's
  drain: it lives on with Decrepify's look, cannot be taken again until the drain ends, and
  `warlockpact.log` says `kept, drain ... took`), PetAI detonation.
- Graphics: Archfiend Form (stock demon bodies by design; an own body would be a new creature); the
  0.8.0 meshes and overlays, the Legion bodies and the sealed sounds in game.
- In game: the Vanguard tree picture (frame and arrow for Possess).
