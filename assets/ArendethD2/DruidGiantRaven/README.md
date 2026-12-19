# Druid: Giant Raven Form

Sixteen extra Druid skills on another page of the Shape Shifting tab: the Druid becomes a giant
raven, its own raven grown huge, and harries its prey on black wings. A flock of crows wheels around
it, gusts and molted feathers cut whatever follows, it plunges on its prey from above, rides the
updraft, sends ravens after its prey, feeds on carrion and croaks ill omens. Its strikes do more
than damage: razor feathers, talons and carrion crows leave bleeding wounds, the downdraft grounds
what it hits, the night's crows blind. Shape Shifting is untouched. Version 0.6.0 (own effects everywhere: no stock picture, mesh or mark left; 0.5.1: casts show again; 0.5.0: the form's own AI-made raven body; 0.4.0 added Wing Dodge, an active dodge). 0.2.2 was
bot-tested in game on 2026-11-19 (see "Seen in game"); nothing newer is seen in game yet.

## 0.6.0 (2026-11-29): own effects everywhere

Up to 0.5.1 the missiles had own art and meshes, but several things still showed the game's: Ill
Omen's curse mark (the Succubi's blood curse), Raven Messenger's mark (the Succubi's defense
curse), the curse flash on both (`curse_hit`), the blind (Dim Vision's cloud), the bleed (Open
Wounds' blood drip, a client routine), Ill Omen's cast flash (the Necromancer's `cursecast`) and
Carrion Feast's corpse burst (Corpse Explosion's gore pile, guts and bone chunks). The grounded state
showed nothing. And under the own art the effects still read stock working files: the guided
arrow's trail cylinder and head cone (every raven and feather missile), the spider-web mesh under
Molt's feathers and the night pool, and gradients, remap curves, soft masks, noise and distortion
maps. Now:

- Six own state overlays (`overlay.txt` rows + `hd\overlays\common\<name>.json`, drawn by
  `dev\build_overlays.py`): **Ill Omen** violet arches of spread wing feathers over the head (the
  carrier's arcs turned violet and tilted less), **Raven Messenger's mark** silver quills driven down
  onto the unit and a raven's-eye glint, **the curse flash** (both curses) a puff of feathers with a
  feather star, **the blind** a ring of black feathers round the head and a violet slit eye, **the
  bleed** thin trails of dark blood running down (the stock drip routine is gone), **grounded** a
  downdraft pressing on a disc of pinned feathers under the unit (new; it showed nothing).
- Two own drawn-only missiles: `omenflash` (Ill Omen's cast: a slit eye, a ring and a star of
  feathers, night smoke) and `carrionburst` (Carrion Feast's corpse burst: a heap of blood-tipped
  feathers, feathers flung out, a blood-and-feather splat; plain client routine, so the game's blood
  missiles are not thrown).
- New own meshes (`dev\build_meshes.py`): `rv_feather_small` (black and blood-tipped) and
  `rv_featherpile` for the burst, `rv_disc` (polar UVs) for grounded, `rv_trail_tube` and `rv_cone`
  for the guided arrow's trail and head glow, `rv_mound` for the ground decals. 11 models in the
  AssetMerge block.
- `dev\utility_art.py` draws the working pictures from formulas (the game's were measured only for
  their shape and strength), used by both effect builders; the HD definitions no longer list stock
  pictures or models. Every one of the 26 particle files reads only this mod's files (and the
  engine's plain white/black/flat-normal defaults).

Which stock effect carries each look (its layer structure and motion; colours, tilt and turn rates
changed where noted) is listed in `dev\build_overlays.py` and `dev\build_effects.py`. Harness-clean
with every body option; nothing of 0.6.0 is seen in game.

## 0.5.1 (2026-11-26): casts show again

Murder of Crows, Feather Gale and Molt were copied from Teeth and kept its client start routine (`cltstfunc 19`, the
Necromancer bone cast) while this mod clears `cltmissilec` (no stock bone flash). Routine 19
launches that missile, so the client asserts `nMissile >= 0` (`D2Client\src\Skills\SkillsNec.cpp:164`)
and skips the cast's client side: no visible missiles (seen in game on Void Magic's Corrosive
Pulse, 2026-11-26). mod.js now drops routine 19 from the rows it writes or changes that have no
`cltmissilec`, right before skills.txt is written; other mods' rows are left alone. Data only;
harness-clean, not seen in game.

## Requirements

- D2RMM.
- Diablo II: Resurrected 3.x with D2RLoader. Reign of the Warlock compatible.
- **SkillTab4** D2RLoader plugin **0.5.0** or later (`<game>\mods\SkillTab4`). The page is
  SkillPage 16; SkillTab4 0.4.x draws pages 4-15 only, so with it the skills exist but nothing
  shows them.
- The **SealedAudio** D2RLoader package `sealedaudio-giantraven.zip` (in `dev\sealed`): the plugin and the sealed
  archive of this mod's sounds. Without it the raven and its skills are silent (the rows are there, the files are not).
- For the strikes' bleed, grounding and blinding (setting `onHitEffects`, on by default): the **OnHit**
  D2RLoader plugin (`<game>\mods\OnHit`, package `dist\onhit.zip`). Without it the rules are ignored
  and the skills only hurt.

## Install

1. D2RMM, Plugins tab: Refresh (SkillTab4 must show 0.5.0) and enable **SkillTab4**. Import
   `dev\sealed\sealedaudio-giantraven.zip` in the D2RLoader plugin manager and enable it (the sounds).
2. Mods tab: enable **Druid: Giant Raven Form**. Enable the **Asset Merge** plugin too: the
   raven's own body and the missiles' meshes are added to the game's HD model index through it (see
   Compatibility). Install with the game closed.
3. New Druid, skill tree: a **Giant Raven** label sits under the Shape Shifting tab's column, just
   above the skill point counter (Natural Disasters and Venom Calling sit under the other two
   columns, Quill Rat's label at the bottom left). Click it to open the page.

## Options

| Option | Default | What it does |
|---|---|---|
| Giant Raven body (`formBody`) | Giant Raven | Giant Raven (0.5.0): the form's own raven, made from the ground up by the toolkit's local AI chain from the user's concept (mesh, 2048 px texture, a 24-bone skeleton with real wing chains, skin, ten AI clips); no stock raven in it; 11 ft across the wings. Reshaped Druid's Raven: the Druid's Raven reshaped (heavier chest, larger head, hooked beak, throat ruff, longer primaries, wedge tail, bigger talons) with its own 2048 px blue-black plumage (drawn barbs and sheen); ships the HD model index. Druid's Raven: the stock raven model, only scaled; no model index. |
| Giant Raven size (`formSize`) | Normal | Smaller / Normal / Huge: x0.8 / 1.0 / 1.25 for the own body, x3.0 / 4.0 / 5.0 for the reshaped body, x3.4 / 4.4 / 5.4 for the stock model. Normal covers about as much screen as the Werebear. The raven hovers, so a bigger one also flies higher. |
| Animation timing and classic look (`legacyBody`) | Werewolf | Werewolf: every action a shapeshifted player has, the raven plays its own HD clip for each; in classic graphics the form looks like a werewolf. Foul Crow: a crow in classic graphics too, but only attack, walk and get hit: no running, every skill plays the attack, stock Druid spells cast in form have no animation. |
| Giant Raven duration (`formDuration`) | Timed | Timed: 80 s + 20 s per Hoarder's Eye level. Until you shift back: until you cast Giant Raven again (technically a day of play). |
| Wing skills without the form (`wingSkillsAnyForm`) | off | On: Feather Gale, Molt, Talon Dive and Downdraft also work in human form (and as Werewolf or Werebear). |
| Hoarder's Eye finds treasure (`hoarderMagicFind`) | on | Off: Hoarder's Eye gives no magic find and no extra gold, only mana per kill and a longer form. |
| Damage grows with Energy (`energyScaling`) | off | On: every damaging skill of the page gets +1% damage per 2 Energy on top of its synergies (a line under the mana cost shows it). |
| Strikes do more than damage (`onHitEffects`) | on | The OnHit rules below (bleeding, grounded, blinded). Off: no rules are written; the skills only hurt. Needs the OnHit plugin to do anything. |
| Skill damage, percent (`damagePercent`) | 100 | Scales the base damage of every skill on the page (25-400). |
| Murder of Crows duration (`flockSeconds`) | 10 | Seconds the flock stays; also its cooldown (3-60). |
| Molt duration (`moltSeconds`) | 8 | Seconds you shed feathers; also its cooldown (3-60). |
| Item skills usable in forms (`itemSkillsInForm`) | on | Throw and the javelin throws, Double Throw, Whirlwind, Leap, Leap Attack, Korlic's Leap Attack, Teleport and Charge from items can be used shapeshifted, with a raven clip for each. Per skill, so Werewolf and Werebear can use them too. |
| Testing: all skills at level 1 (`testMode`) | off | Every skill needs only character level 1 and no prerequisite skills. Turn it off for normal play. |

## Skills

The page has its own picture: the Druid's tree with a frame in each of the sixteen cells and the
page's own arrows. Tree cell is row,column; the level comes from the row (1, 6, 12, 18, 24, 30).

| Skill | Cell | Needs | What it does | Synergies |
|---|---|---|---|---|
| Giant Raven | 1,1 | - | Shapeshift into a giant raven: run speed, attack speed, attack rating, faster hit recovery, life, light radius. Lasts 80 s + 20 s per Hoarder's Eye level. | Plumage of Night +4% life per level |
| Hoarder's Eye | 1,2 | Giant Raven | Passive: mana after each kill, magic find (up to 120%) and gold find (up to 250%); Giant Raven lasts 20 s longer per level. | - |
| Dread Caw | 2,1 | Giant Raven | A shriek bursts where you point and sends a ring of 16 shrieks out; monsters they reach flee in terror (3 s + 1 s per level; up to 2 levels above yours plus the skill level, Howl's rule). No damage. Any form. | - |
| Raven Messenger | 2,2 | Hoarder's Eye | A raven seeks out your target; where it strikes (or falls) it marks that enemy and those near it: they lose life every second and move slower. Any form. | - |
| Murder of Crows | 2,3 | - | A flock wheels around you, wherever you go, and pecks every enemy that comes close (physical, again every 0.4 s). While it lasts it screens you: defense vs. missiles +50 +25 per level, defense +10% +3% per level (up to 80%). Lasts 10 s, 10 s cooldown (settings). Any form. | Carrion Feast 10%, Plumage of Night 8%, Night Descends 6%, Corvid Mastery 6% |
| Feather Gale | 3,1 | Dread Caw | Form only. A fan of gusts (3 + 1 per 4 levels, up to 9) that throw enemies back; each leaves razor feathers hanging in the air for 1.2 s that cut what moves through them. Gusts and feathers leave them bleeding. Physical. | Molt 10%, Talon Dive 8%, Corvid Mastery 6% |
| Thieving Talons | 3,2 | Raven Messenger | Passive: life steal (up to 12%), mana steal (up to 10%), open wounds (up to 40%), crushing blow (up to 20%); the page's bleeds lose +2 life per second and last +0.2 s per level. | - |
| Carrion Feast | 3,3 | Murder of Crows | A corpse bursts into eight carrion crows that fly through your enemies; every crow that strikes heals you by the damage it dealt and leaves the wound bleeding. Physical. Any form. | Murder of Crows 10%, Ill Omen 8%, Corvid Mastery 6% |
| Molt | 4,1 | Feather Gale | Form only. For 8 s you shed razor feathers wherever you fly; each lies 3 s and cuts the first enemy to step on it, leaving it bleeding. Physical. 8 s cooldown (settings). | Feather Gale 10%, Plumage of Night 8%, Corvid Mastery 6% |
| Talon Dive | 4,2 | Feather Gale + Carrion Feast | Form only. Fly to your prey and plunge on it: 150% weapon damage plus the skill's, then a ring of eight razor feathers; talons and feathers leave everything they strike bleeding. Physical. | Feather Gale 8%, Molt 8%, Thieving Talons 8%, Corvid Mastery 6% |
| Downdraft | 5,1 | Molt | Form only. Glide to the point you choose (Leap's flight); landing, the downdraft strikes, throws back and grounds what is under you (20% +2% per level slower, up to 60%; attacks 10% +1% per level slower, up to 40%; 3 s) and flings eight razor feathers that leave it bleeding. Physical. | Feather Gale 8%, Molt 8%, Corvid Mastery 6% |
| Plumage of Night | 5,2 | Talon Dive | Passive: defense against missiles, cold resist (up to 50%), part of the damage you take returns as mana (up to 30%), Giant Raven life +4% per level. | - |
| Ill Omen | 5,3 | Carrion Feast | Curse on an area: the doomed lose physical resist (up to 50%), defense (up to 75%) and attack rating (up to 50%). Any form. | - |
| Night Descends | 6,1 | Downdraft | Night pools at the target for 3 s and flings shadow crows out of it in a turning spiral; a crow that strikes bursts into four shadow feathers. Crows and feathers blind what they strike (attack rating -15% -2% per level, up to -60%; 4 s). Magic. Any form. | Ill Omen 10%, Murder of Crows 8%, Carrion Feast 8%, Corvid Mastery 6% |
| Corvid Mastery | 6,2 | Plumage of Night | Passive: deadly strike (up to 40%), damage +10% +5% per level (up to 200%), and +6% per level to every damaging skill of the page (in their synergies). | - |
| Wing Dodge | 1,3 | Hoarder's Eye | Form only (wing skill). One wingbeat throws you clear: a quick hop of 4 to 9 (by level) to the point you choose (Leap's flight, much shorter). Leap's landing throws back enemies within 3, and a burst of eight razor feathers flies out: light physical damage, and with the OnHit plugin each enemy struck is blinded (attack rating -15% -2% per level, up to -60%), so its blows go wide. 1 s cooldown, 3 mana. On the own body the hop plays its AI dodge clip (a hard wingbeat, a duck and tilt away, wings opening again) cut in three. | Downdraft 8%, Plumage of Night 8%, Corvid Mastery 6% |

How each skill is built (the engine's pieces, combined in ways no stock skill uses):

- **Dread Caw**: a missile put down at the target (skill function 28) that bursts when it expires
  into a ring (missile hit 29) of shrieks carrying Howl's terror (missile hit 17). Howl frightens
  from the caster; this from a point, at a distance.
- **Raven Messenger**: a homing missile (Bone Spirit's skill function 10 and missile function 7)
  that runs its own skill's curse function where it strikes or falls (missile hit 23 with HitPar1
  30). Its mark (life loss and slow) is its own state.
- **Murder of Crows**: a timed state on the caster (skill function 124) whose active event strikes
  every enemy within 5 of the caster with the skill's physical damage every 10 frames (state server
  function 145), so the flock goes wherever you go; the client sweeps crows around you (state
  client function 90 with this page's crow missile). These are the engine's generic periodic-area
  pieces (Hurricane uses them for a cold storm). Until 0.2.2 the flock was a missile glued to the
  caster (missile function 21), which never struck anything: see "Seen in game".
- **Feather Gale**: a fan of missiles (Teeth's skill function 8) that knock back, each shedding a
  hanging feather every 3 frames (the vines' missile function 26); the feathers stay and strike
  what moves through them (missile function 3, which marks the feather's tile; since 0.2.3).
- **Carrion Feast**: a ring of missiles out of a corpse (Poison Explosion's skill function 63) whose
  hits heal the caster by the damage dealt (missile hit 31).
- **Molt**: a missile glued to the caster (function 21), invisible and harmless, shedding a feather
  whenever it moves (function 21's sub-missile); the feathers lie on marked tiles (missile function
  3, since 0.2.3) and break on the first enemy.
- **Talon Dive**: a missile put down on the target (skill function 28) at melee range, carrying
  weapon damage, that bursts into a ring at expiry (missile hit 29).
- **Downdraft**: Leap's flight (skill functions 40/77), which puts its landing missile down where it
  lands: here this page's downdraft, which strikes and knocks back once and bursts into a ring of
  feathers at expiry (missile hit 29). The raven plays its leap clips.
- **Ill Omen**: a curse (skill function 30) with three stats no stock curse has together; its state
  is a copy of Amplify Damage's (without "sunder") shown with its own mark (violet arches of wing
  feathers, 0.6.0).
- **Wing Dodge**: Leap's flight (skill functions 40/77) cut to a short hop; Leap puts its landing missile down where it lands, here one that bursts at once into a ring of eight feathers (missile hit 29) whose strikes blind (OnHit rule with the hidden skill RV Blinded). The engine's dodge, avoid and evade chances work only for the Amazon's own three skills, so the raven's dodge is active.
- **Night Descends**: a pool put down at the target that sheds missiles in a turning spiral (missile
  function 15); the crows burst into feathers when they strike (missile hit 5).
- The passives each have their own state (copies of the stock Pierce state, no visuals): a
  passive's stats only apply while its state is on.
- **More than damage** (OnHit plugin, setting `onHitEffects`): the plugin's hit rules
  (`global\excel\d2rloader\onhit\hits.txt`, and the same under `base\`) let a missile's strike
  deal its own damage and run a skill routine at the unit it struck. Here that routine is the curse
  routine (30) with one of three hidden skills (no class, no description) at the striking skill's
  level: **RV Bleed** (state `rvbleed`, a copy of Open Wounds with its own running-blood overlay: 3 + 3 per
  level + 2 per Thieving Talons level life lost per second, 4 s + 0.2 s per Thieving Talons level),
  **RV Grounded** (`rvgrounded`, a disc of pinned feathers: slower movement and attacks, 3 s),
  **RV Blinded** (`rvblinded`, a feather ring and slit eye: attack rating down, 4 s). The states are not curses: a monster carries
  one curse at a time, and a curse-flagged bleed would wipe Ill Omen or the Messenger's mark. Rules:
  gusts, hanging feathers, carrion crows, Molt's feathers, Talon Dive's strike and ring, Downdraft's
  ring bleed; the downdraft grounds; Night Descends' crows and feathers blind. Murder of Crows has
  no missile strikes (its pecks are a state's periodic area damage), so its extra is a screen on you.

## The form

- Giant Raven is a copy of the werewolf state that turns you into the monster `rvgiantraven`.
- In HD (0.5.0, default) it is its own raven (`hd\character\enemy\rv_raven_ai`): mesh and
  texture by SD 3.5 + TRELLIS.2 from a mix of the user's Microsoft Designer concept and an SD picture,
  skeleton by UniRig with the arm chains replaced by wing chains (`dev\raven_wing_rig.py`), and ten
  Wan2.2 video clips fitted onto it (idle, idle2, move, beak stab, talon rake, hit, cast, dodge, caw,
  death). `dev\raven_clips.py` cuts and re-times those into the same clip names as below, plus
  `spell` (Cast mode: wings swept forward as if hurling a spell) and `fidget_01`. It hovers with its
  talons at the floor, about 10 ft high and 11 ft across the wings. Its `dead` pose lies on the floor.
- The older body (setting) is the Druid's Raven (`druidhawk`) reshaped and scaled (x4.0 by default), with its own
  skeleton copy, state machine and 20 animation clips (`hd\character\enemy\rv_giant_raven`). The
  definition is written at install from the game's raven definition, so the body and size settings
  apply. It hovers: its body floats about 11.6 ft up (12.6 ft flying), above the Werebear's head;
  lower and the wingtips would go through the floor on the downstroke.
- Its game timing, and its look in legacy graphics, are the Werewolf's (token 40), the only kind of
  token with every mode a shapeshifted player uses (setting: the Foul Crow's). Spells play the
  raven's cast (sped up by faster cast rate), wing and talon strikes its attack (attack speed).
- Clips: `hover` (idle), `fly` (walk), `run`, `fall` (death), `gethit`, `block`, `peck` (plain
  attack), `throw`, `gust`, `dive`, `caw`, `molt`, `storm`, `channel`, `charge`, `spin`,
  `leap_windup`, `leap_air`, `leap_land`, `leap_strike`. The stock raven clips fly 39-54 ft high once
  scaled; they stay in the file, unbound. The stock `dead` pose lies far below the floor, as the
  stock raven's does, so the form leaves no visible body.
- The HD state machine is written at install (it needs the skills' row numbers): a state per mode,
  and per skill a state in its mode with its own clip (Feather Gale `gust`, Talon Dive `dive`, Molt
  `molt`, Night Descends `storm`, Raven Messenger `throw`, the others `caw`). Sequences (mode 14)
  get one state per step: Downdraft and the leaps (`leap_windup`, `leap_air` held, `leap_land` or
  `leap_strike`), Charge (`charge` held, then `peck`), Whirlwind (`spin`), Double Throw (`throw`).
  Item throws play `throw`, a kick from items `leap_strike` (mode S4).

## The missiles (HD)

Since 0.3.0 the crows and razor feathers are real 3D models flying through the air, not drawn
cards (in the 0.2.2 bot test the cards showed as glowing blobs, blade streaks or nothing, and Talon
Dive's ring was plainly the Teeth projectile). `dev\build_meshes.py` writes three static effect
models into `hd\vfx\meshes\rv\`, added to the game's model index by AssetMerge:

- `rv_raven_glide`: the form's AI raven body (`rv_raven_ai`) posed in a glide (head turned
  forward, feet dropped, body levelled, wings lowered and spread; no clip of the body has a glide
  pose, so the rest pose is posed by moving vertices), simplified to 2499 triangles, coloured from
  the AI body's own albedo (UVs planar from above), with albedos for four looks (blue-black,
  carrion red, night violet, silver) and the light baked in (the layer is unlit). As drawn: 7.2
  wide, 4.7 long; its pink inner-beak colour is muted to the plumage grey. `python dev\build_meshes.py raven --reshaped` rebuilds the 0.3.0 cut from the
  reshaped body instead (cleaner silhouette, black plumage, 3.3 long).
- `rv_feather`: a curved, notched razor feather on a quill, black with a steel-blue edge (and a
  violet one); `rv_feather_spin` the same at true proportions for the spinning layer.

They fly in the guided arrow's effect (`safe_arrow`), whose mesh layer turns its mesh to face the
way the missile flies (the arrow model's layout: head at +Z, up +Y; the layer draws it 3x across and
1.5x along, mirrored, so the meshes are laid out pre-stretched): Murder of Crows' circling ravens
(faint grey trail), Carrion Feast's crows (blood-mist trail), Night Descends' crows (violet smoke),
Raven Messenger (silver trail), Talon Dive's and Downdraft's feathers (grey streak), Night
Descends' shadow feathers (violet), Feather Gale's gusts (a feather in a broad pale wind trail).
Feather Gale's hanging feathers turn in place (the throwing star's spinning layer, slowed to half a
turn a second). The ground effects (talon gouges, downdraft ring, shriek, caw burst, omen mark,
molted feathers, night pool) were drawn bolder. Every missile's effect is also scaled up 1.2 to 1.6
times (`scale` in `mod.js`, the effect entity's transform, as the game scales its own arrows).

## Sounds

Made by `dev\build_audio.py` (see For developers) from the toolkit's sound library, never copied from it:

| Sound | Plays when |
|---|---|
| `rv_raven_attack`, `rv_raven_hit`, `rv_raven_neutral` | the raven attacks, is hit, idles (the form body's own `monsounds.txt` row; before this it borrowed the Werewolf's growls) |
| `rv_wingbeat` | the raven's wing beats as its footsteps (footstep layer, as the Druid's raven has them); Downdraft's take-off |
| `rv_shift` | turning into the raven (the form state's sound) |
| `rv_dreadcaw`, `rv_messenger`, `rv_murder`, `rv_gale`, `rv_molt`, `rv_omen`, `rv_night` | casting Dread Caw, Raven Messenger, Murder of Crows, Feather Gale, Molt, Ill Omen, Night Descends |
| `rv_carrion` | the corpse tearing open (Carrion Feast) |
| `rv_dive` | Talon Dive's impact |
| `rv_downdraft` | Downdraft's landing |
| `rv_feathercut` | any razor feather cutting an enemy |

Each sound has the stock pair of `sounds.txt` rows (legacy mono in `global\sfx\rv\`, HD stereo in
`hd\global\sfx\rv\`), with the channel and 3D settings of a stock raven, werebear, hawk wing, Druid spell or Blade
Fury hit. The files ship only sealed: the SealedAudio plugin serves them from `giantraven.mtsa` at those paths, and no
loose sound file is in the mod.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## Compatibility

- SkillTab4 page 16 (widget `Tab16`), parent tab Shape Shifting (ListRow 2): "+X to Shape Shifting
  Skills" also raises these skills.
- Adds rows to skills, skill descriptions, missiles (both rule sets; the classic table is padded
  to the main table's length first), monsters and states; adds HD missile and monster entries, the
  layout widgets, the page picture and strings.
- The own body (default), the reshaped body and the missiles' meshes are added to the game's HD model index by
  the **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`) (a model at a new path is only drawn if the index lists it): mod.js appends
  its rows to `global\excel\d2rloader\assetmerge\models.txt`. Enable **Asset Merge** in D2RMM's
  Plugins tab, or the raven body is invisible. The install order against Quill Rat Druid and
  Wild Boar no longer matters. When the model changes, rewrite the rows:
  `python AssetMerge.py models --mod <this
  folder>` (toolkit), then install again.
- The page has its own picture and cells, so mods that rework the Druid's trees do not move them.
- Total conversions (installed above this mod): since 0.2.1 the skill, description, state and
  monster rows the new ones are copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written
  by the toolkit's `StockRows.py`), so the conversion's edits to those stock rows no longer leak in.
  With Frankenstein, Murder of Crows and Molt used to get its Bone Spear client volley (`cltdofunc`
  17 and the spear count in `calc1`), Talon Dive and Night Descends its 30-frame cooldown, Downdraft
  its Leap numbers (`Param1`, `Param5`, `Param7`), six skills lost `KeepCursorStateOnKill`, and the
  form's body got a larger group and more damage. Checked offline: on the plain game the output is
  byte for byte 0.2.0's with every option value; with Frankenstein above it the new rows equal the
  plain game's apart from max level, InTown and the form state's `gfxclass` (the body's row number).
- With Quill Rat Druid and Venom Calling / Natural Disasters the Druid has 81 class skills.
- Keyboard and mouse skill tree only: the controller layout has no extra page.
- Effects are HD only; in legacy graphics the missiles draw with stock sprites or nothing.

## Saves and removal

A save holds as many class skills as the tables define. A Druid saved with this mod loaded without
it (or the other way round), or with 0.1.0 (ten skills), loses the points of the skills past the
cut. Use a new Druid.

## Seen in game (bot test, 2026-11-19, version 0.2.2)

The BotHarness plugin on a throwaway Druid with only this page's skills (all at 10, passives at 5),
casting at packs of idle Fallen (`cheat mspawn fallen1,5,1`) in Giant Raven form:

- The page (SkillTab4 0.11.0), its picture, the levels, the skill menu and the reshaped raven body
  all show; Giant Raven shifts.
- Hit and killed: Talon Dive (feather ring), Carrion Feast (crow burst), Downdraft, Night Descends.
- No damage by design, effect seen: Dread Caw (shriek ring), Ill Omen (curse marks on the pack).
- Struck nothing and drew nothing: Murder of Crows, Feather Gale, Molt. The reason for the first and
  the feathers: the engine only looks for targets on the tiles a missile crosses, or on tiles it
  marks (missile functions 3 and 5, Poison Cloud's and Fire Wall's); a missile that does not move
  with function 1 or 21 never hits. Every skill that worked hurts with moving missiles. 0.2.3
  rebuilt Murder of Crows on the periodic-area state and gave the lying feathers function 3. Why
  Feather Gale's gusts (moving) hit nothing is still open: the next test should look whether the
  fan is cast at all (no gust was drawn).
- Not judged: Raven Messenger (no damage; its mark was not looked at), Molt while flying (the test
  stood still, and Molt only sheds when you move).

## Not yet seen in game (what to look at first)

- The 0.6.0 effects: that the six overlays show on the struck or cursed units (`overlay.txt` rows
  `rvomenfx`, `rvmarkfx`, `rvblindfx`, `rvbleedfx`, `rvgroundfx`, `rvhexflash`; HD definitions in `hd\overlays\common\rv*.json`), that the bleed
  still reads without the stock drip, the size of Carrion Feast's feather burst (its flung feathers
  are 0.7 long where the stock chunks were 0.2 to 1.8), and that the arrow trail's own tube and
  working pictures look as before.

- The own AI body (0.5.0): that it is drawn (needs Asset Merge), its size against the Werebear, that
  it faces where it moves, and how each clip reads at game speed (they were re-timed to the Werewolf's
  mode lengths). Stills: `dev\anim_stills_ai\`.
- Wing Dodge (0.4.0): the hop length (Leap's dm12 of 4 and 9), that the landing burst flings its feathers, and that they blind with the OnHit plugin. Its icon is a stand-in (cel 42, Downdraft's) until SkillPageIcons gets a brief for it.
- 0.3.0's OnHit rules: `d2rloader\logs\onhit.log` must list the rows; the struck monsters should
  drip blood and lose life (bleeding), slow down (grounded) or miss more (blinded). The OnHit plugin
  itself has never run in a game yet.

- The 0.2.3 fixes above: Murder of Crows' flock strikes and its crows are drawn; Molt's and Feather
  Gale's feathers cut.
- Raven Messenger's curse from a missile (hit 23 running skill function 30), and Dread Caw's terror
  on monsters that can flee.
- Feather Gale's knockback (missiles.txt `KnockBack` 100).
- Whether the game stretches the HD clips to the Werewolf's mode times, and whether the morph's
  feather-burst effect grows with the scale.
- The sounds (sealed): that the SealedAudio plugin serves them and their levels sit right next to the stock sounds.
- The 3D missiles: that the ravens and feathers face the way they fly (copied from the stock
  arrow, which flies head first), read well unlit (their light is baked into the albedo), and that
  the circling ravens of Murder of Crows face along their circle. Feather Gale's hanging feather
  turns flat about the up axis, like a propeller.
- The other effects: layers that set no blend mode are probably additive and cannot draw black;
  the ground decals (Molt's feathers, the night pool) were switched to alpha blending, a new kind
  of edit. The details are in `dev\build_effects.py`.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value (the body options pick
  other template monsters) to find the rows it copies; rerun it after a game patch or when a skill
  gets another `base` or state `template` (`--check` only reports).
- `dev\build_meshes.py`: builds the effect models (nine since 0.6.0) (`hd\vfx\meshes\rv\`, stills of each as
  drawn from the game camera in `dev\meshes\preview\`) from this mod's raven body and its own
  drawn feather, and adds their rows to `model_index.json`; then `python AssetMerge.py models --mod
  <this folder>` (toolkit) rewrites the `<assetmerge:models>` block of `mod.js`. Rerun both when the
  raven body changes.
- `dev\build_overlays.py` (0.6.0): the state overlays, Ill Omen's cast and Carrion Feast's burst,
  with the toolkit's `EffectLooks.py` (`rvo_*` textures, particles and recipes); writes the
  OWN_LOOKS block of `mod.js`. Build the meshes first (`dev\build_meshes.py small pile disc`).
  `dev\utility_art.py`: the working pictures both effect builders use.
- `dev\build_effects.py`: draws the textures (`effect_art\`), writes one recipe per effect
  (`effect_recipes\`) and applies them with the toolkit's `EffectEdit.py`, giving
  `hd\vfx\particles\rv\*.particles` and `hd\vfx\textures\rv\*.texture`. `--write-modjs` puts the
  manifest into the AUTHORED block of `mod.js`. Before/after sheets in `dev\effect_sheets\`.
- The own AI body: `dev\make_raven_ai.py` (pictures, mesh, fix, rig/clips; GPU, one job at a time),
  `dev\raven_wing_rig.py` (wing chains, CPU), `dev\raven_clips.py` (writes the toolkit preset
  `Presets\giant_raven_ai.json`), then `python ScaledMonster.py --preset Presets/giant_raven_ai.json
  --game <game> --out <this folder>` and `python AssetMerge.py models --mod <this folder>`. Stills:
  `python dev\render_stills_ai.py [clips]`. Two rig fixes after the clips: `raven_wing_rig.py` gives the
  beak back to the head bones (the +X wing had taken it), and `dev\raven_head_turn.py` turns the head
  in the rest mesh from 47 degrees to the bird's left to straight ahead (the reference picture was a
  three-quarter view); after either, re-export with `anim_client.build` and rebuild.
  The death clip's sideways slide was zeroed by hand after
  the fit: never refit it.
- The older reshaped body: the toolkit's `ScaledMonster.py --preset Presets/giant_raven.json --game
  <game> --out <this folder>` (variant `rv_giant_raven`, donor `druidhawk`: reshape, recolour,
  clips, model index with Quill Rat's models). Stills of the authored clips in `dev\anim_stills\`
  (`python dev\render_stills.py [clips]`). `mod.js` rewrites the definition and the state machine
  at install.
- `dev\build_audio.py` makes and seals the sounds with the toolkit's asset production tools (`Tools\Shared`):
  - the audio agent (`audio_agent.py`) finds clips for each sound in the indexed library `D:\assets\audio`, only from
    the tiers that may become a new sound (own, reference = Noise Alchemy / Dark Fantasy Studio, direct = Function
    Loops / Tao & Sound; never the restricted Ovani packs), each clip's tier taken from the index; all of them came
    from the reference tier, hence the credit line;
  - `audio_rebuild.py` rebuilds each sound by plain DSP (no AI) until it is under the 22% similarity bar against every
    clip it uses, the listener (`audio_listener.py`, CLAP on the CPU) picks the take, and the toolkit's copy check
    (`audio_pipeline.py check`) compares it with the whole library;
  - the game files are written outside the mod, in `D:\assets\audio\_sealed_sources\DiabloII\DruidGiantRaven`, and
    sealed with `Tools\SealedAudio\hosts\d2rloader\Seal-LocalAudio.ps1` into `dev\sealed\giantraven.mtsa` (signed
    with the toolkit's `aamt` signing key, which never ships) and the D2RMM package `dev\sealed\sealedaudio-giantraven.zip`;
  - `dev\AUDIO_MANIFEST.json` records per sound its purpose, clips (index id, pack, licence tier), rebuild and listener
    figures; `dev\sealed_map.json` the game path of every source; `dev\credits.json` the credits owed;
  - `python dev\build_audio.py` makes missing sounds and seals, `<names>` or `--all` remakes, `--dry` shows the plan,
    `--seal-only` reseals, `--no-seal` builds only.
- Page picture: `python SkillTreeArt.py draw --game <game> --class dr --spec dev\rv_skill_page.json
  --out hd --name rvskilltree` (toolkit), preview in `dev\rvskilltree.png`.
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod <this folder> -MaxPage 23`.
- Internal skill name of Hoarder's Eye is `Hoarders Eye` (an apostrophe would break skill calcs).
