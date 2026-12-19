# Thornblight Druid (mod folder QuillRatDruid)

Renamed in 1.40 (user's names): the tree is **Thornblight**, the form the **Thornbear**, the pack the
**Spikecoats**. Skill and monster ids inside the tables are unchanged, so saves and plugin rules keep working.

Gives the Druid the Thornblight skill tree built on ambush tactics: become a Spike Giant (a giant quill
rat), hide ambush nests that release a pack of small quill rats, pods and brambles, then herd your
prey into them with venomous, piercing quills. By default the tree is a second page of the Shape
Shifting tab with 20 skills; with the `ownTab` option off it replaces the Shape Shifting tab with
10 of them. Elemental and Summoning are untouched. Version 1.35.0.

## Requirements

- D2RMM.
- Diablo II: Resurrected 3.x with D2RLoader. Reign of the Warlock compatible.
- **SkillTab4** D2RLoader plugin (`<game>\mods\SkillTab4`), when **Second Shape Shifting page** is
  on (default). Page 4 shows from 0.2.0; use 0.4.0 or later so other mods' pages show too, and
  0.4.1 or later on the Steam copy, where the loader reports no build name and older builds
  refuse to load. Not needed in replace mode.
- **HybridScale** D2RLoader plugin 0.2.0 (`<game>\mods\HybridScale`), when **Energy scales weapon
  damage per skill** is on (default). Without it loaded, the weapon share of the spike attacks
  does not grow with Energy.
- **PetAI** D2RLoader plugin (`<game>\mods\PetAI`), **0.4.0 or later: required**. Quill Pack's
  nests release the rats through it (spring rules); without it no nest ever springs. It also makes
  the pack rats shoot their quills and makes the spine wall burst when a pod is planted next to it. With 0.9.0 or later the
  pack also hunts as a pack (option `packTactics`): it surrounds and corners its prey and keeps
  formation round you. With **0.10.0** or later the three pack commands (second page) give it
  standing orders.
- **sealedaudio-quillrat** D2RLoader package (`dev\sealed\sealedaudio-quillrat.zip`: the SealedAudio
  plugin and this mod's sealed sound archive), when **Own sounds** is on (default). The sounds are
  made from licensed library clips and ship only sealed; without the package they are silent. Turn
  the option off to keep the stock sounds instead.
- Optional: **RevampedSynergies Druid**, placed above this mod. Its Wild Mastery passive then also
  strengthens the pack (life, damage, attack rating, defense) and Driving Spine's spikes (life).

## Install

1. Drop `dev\sealed\sealedaudio-quillrat.zip` into D2RMM's `d2rloader` folder (D2RMM imports it on
   its next start) if **Own sounds** is on.
2. D2RMM, Plugins tab: Refresh, enable **SkillTab4**, **HybridScale**, **PetAI**, **Asset Merge** and
   **sealedaudio-quillrat** (SkillTab4, HybridScale and the sound package only if their options are
   on; Asset Merge puts the Quill Bear's body in the game's model index and its extra modes in the
   timing table).
3. Mods tab: enable **Thornblight Druid** and set the options. Keep it below RevampedSynergies Druid if
   you use that. Druid: Venom Calling and Natural Disasters can go on either side.
4. Install mods with the game closed, then start the game through D2RLoader.
5. In replace mode the Shape Shifting tab is relabelled **Thornblight**. With the second page, a
   **Thornblight** label sits at the bottom left of the skill tree, on the skill point
   counter's line; click it to open the page.

## Options

| Option | Default | What it does |
|---|---|---|
| Second Shape Shifting page (`ownTab`) | on | On: 15 extra Druid skills on SkillTab4 page 4, Shape Shifting left alone, "+X to Shape Shifting Skills" also raises them. Needs SkillTab4. Off: 10 of the skills replace the Shape Shifting tab, no plugin needed. Do not switch it for an existing character. |
| Form model (`formModel`) | Thornbear | Body of the form. See below. |
| Max organic traps (`maxTraps`) | 5 | How many Sporeburst Pods and Quillblooms can be out at once, shared. 1 to 10. |
| Quill rat pack hunting (`packTactics`) | on | PetAI 0.9.0+: the rats ring the enemy nearest you, each in its own place on the sides it could get away by (pinned at a wall), and fight from there; with no enemy within 12 they walk back to their places round you when you are more than 5 away; more than 18 away, they break off even mid-fight and run after you. Off: pet AI only (plus the quill rule). |
| Testing: all skills at level 1 (`testMode`) | off | Every skill needs only character level 1 and no prerequisite skills. Turn it off for normal play. |
| Energy scales weapon damage per skill (`hybridPlugin`) | on | On: the weapon share of Harrying Volley, Quill Storm, Bramble Snare, Bristling Charge, Bristle Burst and Goring Rush grows +1% per 2 Energy through HybridScale, and the form keeps its defense bonus. Off: no plugin; in form every weapon hit grows with Energy instead, and the form has no defense bonus of its own. |
| Weapons for the quill attacks (`formWeapon`) | one-handed swords and daggers | Which weapons the quill attacks can be used with: one-handed swords and daggers (throwing knives too; a shield fits in the other hand), any melee weapon, or any weapon. |
| Bristling Charge style (`chargeStyle`) | Charge | Charge: run to the enemy you click and hit it on arrival (the Paladin's Charge routines). Pierce: charge in a line to the point you click and hit everything you pass (Whirlwind's movement, no spin; experimental). |
| Item skills usable in forms (`itemSkillsInForm`) | on | Throw, the javelin skills, Double Throw, Whirlwind, Leap, Leap Attack and Teleport from items can be used while shapeshifted, with the Thornbear's own animations (and stand-in animations in Werewolf and Werebear form). The game sets this per skill, so it applies to every form. |
| All spells in Thornbear form (`spellsInForm`) | on | The form is a caster's body (after Median XL 2012's Trap Rat): every Druid spell, summon, buff and curse can be cast while shifted; the form's own attacks keep working. Only this form; Werewolf and Werebear keep the game's rule. Needs the Form Casting plugin (`<game>\mods\FormCasting`); without it nothing changes. |
| Own sounds (`ownSounds`) | on | The Quill Bear, its quills and its skills use their own sounds (14, sealed; needs the sealedaudio-quillrat package, else they are silent). Off: the stock sounds as before (Werebear-style casts, thrown-weapon whooshes, the Spike Fiend's voice), no package needed. |

Form models: **Thornbear** (default since 1.40): the form's own body, with no stock creature in it. It was
made from concept art: the picture became a 3D mesh, then got a rig and animations. Its quill mantle is
part of the model: the quills whip forward and fly in the quill throw, regrow from glowing slits, and swing
forward over the head as a ram in Bristling Charge (both charge styles). Every quill has a sharp, barbed
venom-green tip, and the glowing green eyes have white pupils. It has all 26 animations the Quill Bear had,
including casts, leaps, throws, spin, kick and teleport. In legacy graphics it has its own sprites (QR),
timed like the Quill Bear's. **Quill Bear (classic)**: the earlier body, described next.

The pack (Quill Pack's summons) has its own body since 1.40 as well: the Spikecoat, a small spined
beast on raptor legs with a crest of barbed, venom-tipped quills and flowering vines. Its quill shot
flings the crest forward, and the crest regrows. It has glowing green eyes and its own legacy sprites (QP).

**Quill Bear** (classic; this mod's own HD body, a Spike Fiend reshaped to the size of
the game's unused Quill Bear, with tusks and extra animations: cast, quill burst, slam, roar,
charge), **Giant Quill** (a Spike Fiend scaled up; only the claw and quill attack animations),
Spike Fiend, Quill Rat, Thorn Beast, Razor Spine, Jungle Urchin, Spike Giant and Quill Mother
(unused, large, Act 1 graphics only), and a Werewolf body as a safe fallback. If a form skill does
nothing with the Quill Bear, pick Giant Quill.

## Skills

Tree cell is row,column. The first ten take the cells of the Shape Shifting skills named (in
replace mode they take those skills' slots); the last ten exist only on the second page. Row 7
(the pack commands) is past the stock 3 x 6 grid: the page scrolls (SkillTab4 0.13.0 or later:
drag, arrow keys or mouse wheel).

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Thornbear | 1,1 Werewolf | 1 | Shapeshift into a Thornbear, hell-twisted wildlife whose taint the Druid turns to venom: more life, attack rating, speed and pierce; everything you hit is slowed. Lasts 80 s + 20 s per Barbed Hide level. | Barbed Hide +5% life |
| Harrying Volley | 1,2 Lycanthropy | 1 (Thornbear) | Form only. Hold to fire a stream of venomous quills that knock back and poison; each quill that hits shatters into 3 poisoned splinters. 100% weapon damage. | Quill Pack 8%, Barbed Hide 8%, Quill Storm 6%; Driving Spine 6% poison; defense, attack rating, Energy |
| Quill Pack | 2,3 Werebear | 6 | Hides an ambush nest where you point (2 + level/8, up to 4). When an enemy steps on it or breaks it, 3 Spikecoats burst out and join your pack (2 + level/3, up to 10), shooting quills; their hits can cause Open Wounds. Needs PetAI 0.4.0. | Damage: Harrying Volley 8%, Ambush Tactics 8%, Bramble Snare 6%, Quill Storm 6%, Alpha of the Pack 12%; life: Thornbear 10%, Alpha of the Pack 8% |
| Barbed Hide | 3,1 Feral Rage | 12 (Thornbear) | Passive: thorns, defense, Open Wounds, physical and cold resistance, mana steal and mana per kill; the form lasts longer. | - |
| Sporeburst Pod | 3,3 Maul | 12 (Quill Pack) | Hides a pod that waits until prey comes near, then bursts once in a ring of poison spores. | Ambush Tactics 12%, Harrying Volley 8%, Bramble Snare 8% (poison); Energy |
| Driving Spine | 4,1 Rabies | 18 (Barbed Hide) | Form only. Raises a wall of spikes where you point for 16 s. Enemies must break it; spikes return damage and shatter into poisoned shards. A pod planted next to the wall sets the nearby spikes off. | Barbed Hide +10% spike life |
| Bramble Snare | 4,2 Fire Claws | 18 (Sporeburst Pod, Barbed Hide) | Bursts a knot of barbed quills where you point; 6 clumps stick in the ground and cut and poison whatever stands in them. Any form. 50% weapon damage. | Ambush Tactics 10%, Quill Pack 8%; Sporeburst Pod 8% poison; Energy |
| Quillbloom | 5,2 Hunger | 24 (Bramble Snare) | Hides a flowering pod that bursts once in a heavy ring of quills when prey comes near. | Ambush Tactics 8%, Quill Pack 6%; Energy |
| Ambush Tactics | 5,3 Shock Wave | 24 (Festering Barbs; Sporeburst Pod in replace mode) | Passive: poison skill damage, critical strike (up to 60%), and your hits blind. | - |
| Quill Storm | 6,1 Fury | 30 (Driving Spine) | Form only. Hold for waves of 6 + level/2 (up to 24) fast quills that pass through everything and stun. 60% weapon damage. | Harrying Volley 6%, Barbed Hide 6%, Quillbloom 6%, Quill Pack 6%; Energy |
| Bristling Charge | 2,1 (page 4) | 1 (Thornbear) | Form only. Charge at the enemy you click and hit it on arrival (or, with `chargeStyle` Pierce, through everything to a point). 150% weapon damage at level 1, +10% a level. | Barbed Hide and Quill Storm +6% damage each (in the damage calc) |
| Bristle Burst | 2,2 (page 4) | 6 (Harrying Volley) | Form only. A ring of quills all around you that pierce and knock back. 100% weapon damage. | Barbed Hide 6%, Quill Storm 6%; defense, attack rating, Energy |
| Cowing Roar | 3,2 (page 4) | 12 (Barbed Hide) | Curses an area where you point: the cowed lose defense (up to 75%), move slower and attack slower. | - |
| Spring the Ambush | 5,1 (page 4) | 24 (Bramble Snare) | A few seconds of much more damage, attack speed and move speed, then a 15 s cooldown. | - |
| Alpha of the Pack | 6,2 (page 4) | 30 (Quill Pack) | Passive: +1 quill rat per 4 levels, +8% rat life and +12% rat damage per level. | - |
| Festering Barbs | 4,3 (page 4) | 18 (Sporeburst Pod) | Form only. Curses an area where you point: the cursed lose poison resistance (about 26% at level 1, up to 60%) and poison lasts longer on them (up to +80%). | - |
| Goring Rush | 6,3 (page 4) | 30 (Ambush Tactics, Bristle Burst) | Form only. Ram straight through enemies to where you point, quills lowered like a lance; 100% weapon damage plus poison, and every monster hit is flung 4 yards aside at an angle (not bosses). Needs Form Casting 0.5.0. | Harrying Volley and Ambush Tactics 8% poison; Energy |
| Lie in Wait | 7,1 (page 4) | 6 (Quill Pack) | Pack command, one point. The rats hide in a ring round the spot you point at and keep still (no quills, they stay when you walk off); prey within 6 springs it: they ring it and claw it. Cast again to call them back. | - |
| Flank the Prey | 7,2 (page 4) | 12 (Lie in Wait) | Pack command, one point. Half the pack to each flank of your target (else the enemy nearest you), 3 out, quills from there, holding the flank between quills. Cast again to end. | - |
| Hold Them Off | 7,3 (page 4) | 12 (Lie in Wait) | Pack command, one point. The rats back away from anything within 4 (never more than 14 from you), quill what is within 12 and hold still between quills, close to 10 on prey 13-24 away. Cast again to end. | - |

Notes:

- **Hybrid damage.** Harrying Volley, Quill Storm, Bramble Snare, Bristling Charge and Bristle
  Burst carry a share of your weapon damage plus damage of their own. The own part, and the
  damage of the pods, grows +1% per 2 Energy. Harrying Volley and Bristle Burst also gain +1% per
  10 defense and +1% per 20 attack rating. The pods and Driving Spine use no weapon damage.
- **Thornbear**: a copy of the Werewolf state that turns you into the chosen monster body. In
  form you claw up close and fire quills; you can summon and plant without shifting back. With the
  Quill Bear body the form walks and runs like Werewolf and Werebear (its own monstats2 row turns
  the run, cast and skill modes on); with the other bodies the first 50% of its speed bonus only
  makes up for the missing run animation.
- **Poison**: the conjured part of the quills (Harrying Volley and its splinters, Bramble Snare,
  Driving Spine's shards, Goring Rush) is poison over 3 s, a little longer with level.
- **Reach**: the quill missiles fly further (or their rings spread wider) with skill level, capped.
- **Harrying Volley**: from the Spike Fiend's quill; the splinters work like the siege catapult's
  charged ball bursting. You cannot move while channelling.
- **Quill Pack**: the visible skill plants a nest (a bone wall piece drawn as five short spikes,
  its own pet type, placed like the pods). PetAI 0.4.0 springs it when an enemy comes within 3 or
  destroys it, running a hidden copy of the old summon (`QR Pack Spring`) for you at the nest, so
  the rats get Quill Pack's level and bonuses. The rats' pet type has a standing limit of 10, so a
  level-up or item change never removes them; each spring trims the pack to Quill Pack's size.
  The rats are Spike Fiends scaled down, with flat stats (45 life), on the
  skeletons' AI (NecroPet). Their quill is fired through a PetAI rule: with an enemy within 14,
  about one turn in three, then not again for 0.8 s. They have their own pet count, so they do not
  replace Spirit Wolves. Pack hunting (1.33.0, PetAI 0.9.0 tactics), first that fits: you more than
  18 away -> run back to its place round you, even mid-fight; no enemy within 12 and you more than
  5 away -> walk back; an enemy within 14 -> take its own place round the enemy nearest you (2 from
  it, only on open sides, spread over them by rank), then fight from there. Since 1.33.1 (PetAI
  0.10.0) the pack first surrounds whatever is attacking you, then the enemy nearest you. Not seen in game.
- **Pack commands** (1.35.0, PetAI 0.10.0 stances, from the Broodmother Mutation orders Ambush,
  Pincer Formation and Kite): each skill sets one standing order on you (PetAI stance 310, 311,
  312; commandrules.txt slot 11); casting it again ends it, casting another switches. The order
  lasts until changed. The rats' tactic rows for an order come first and always end in one that
  acts, so neither the leash nor the free surround pulls a rat out of an order; the free surround
  rows only run with no order. Cast on the defense curse's row with the PetAI command routine
  (179); 3 mana, 1 s delay, in and out of the form. Lie in Wait's spot is where you point (the
  unit under the cursor if any: then the ring follows that unit). Icons are stand-ins (raven,
  feral rage, cyclone armor). Without PetAI, or with `packTactics` off, they do nothing.
- **Sporeburst Pod, Quillbloom**: the Plague Poppy's body on the Assassin sentries' AI. In HD they
  are drawn as the Sand Maggot's egg.
- **Driving Spine**: built on Bone Wall's wall-raising cast function. Each piece is a piece of the
  Spike Giant's spined back growing up out of the ground: a ridge of leathery hide and sinew with
  four thick banded quills (own body since 1.39.1; the bone wall's monster row underneath gives it
  its life and blocking). Spike life +25% per level after the first, thorns grow with level and
  Barbed Hide.
- **Bramble Snare**: from the siege catapult's spike ball, appearing where you point. Clumps last
  6 s + 0.4 s per level.
- **Quill Storm**: from the Spike Fiend's quill, fanned like Teeth.
- **Bristling Charge**: the Paladin's Charge routines (or Whirlwind's with `chargeStyle` Pierce);
  the Quill Bear plays its quills-forward charge clip, then a gore on arrival.
- **Festering Barbs**: from the monster defense curse; the poison shrine's green shimmer. A curse,
  so it replaces another curse on the same enemy.
- **Goring Rush** (was Quill Cyclone until 1.43): from Talic's spinning attack (the Reign of the
  Warlock colossal), made a ram: the Thornbear plays its charge clip (quills lowered), and Form
  Casting 0.5.0's rams (`d2rloaderormcastingams.txt`) fling each monster it hits to the side of
  the charge line, 30 degrees forward. The pierce style of Bristling Charge uses the same state, so
  it flings too.
- **Bristle Burst**: from the monster novas (trap lightning nova, Mephisto's frost nova).
- **Cowing Roar**: from the monster defense curse; the Quill Bear plays its roar.
- **Spring the Ambush**: from the monsters' self-buffing armors; shows the monster frenzy glow.
- With the Quill Bear form, summoning and planting play a cast animation, Quill Storm a quill
  burst, Driving Spine a slam. With other bodies they use the claw or quill attack.

## Compatibility

- Second page: SkillTab4 page 4 (widget `Tab4`), drawn over its own picture with a frame in each
  Thornbear cell and its prerequisite arrows. Replace mode uses no extra page.
- No whole binary files: the three new models (Quill Bear body, bear spike, back quill) and, with
  the Quill Bear form, the Spike Fiend timing entries for the bear's extra modes (SC, S1, S2, S3,
  S4, RN) are rows for the **AssetMerge** D2RLoader plugin (`<game>\mods\AssetMerge`) in
  `global\excel\d2rloader\assetmerge\models.txt` / `animdata.txt`, merged into the game's
  `hd\model_lod_desc.bin` and `global\animdata.d2` when it loads them. Without the plugin the bear
  body is not drawn and its extra modes have no timing.
- Replace mode: the original Shape Shifting skills are kept as classless skills at the end of
  `skills.txt`, and item tables that point at them by number are updated, so items, runewords and
  monsters that use them still work. The tab labels are changed in English only.
- Everything else is added to or edited in place: skills, skill descriptions, missiles, monsters,
  monster properties, states, pet types (both rule sets), HD missile and monster lists, the skill
  tree layout, strings, and the PetAI and HybridScale rules files.
- Classic graphics: the Quill Bear's extra animations are HD only (legacy shows the quill attack).
  The pods use the Plague Poppy's legacy body, which lies underground when idle, so they cannot
  be seen. The missiles' own effects are HD only.
- Keyboard and mouse skill tree only: the controller layout has no extra page.
- Mods that rework the stock tables (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein): since 1.27.1 the skills, descriptions, monsters, pet type and states are built
  from the plain game's template rows, embedded in `mod.js` (`<stock-rows>`, written by
  `dev\stock_rows.py`), not from the rows as another mod left them. Before, Reimagined's reworked
  Frost Nova gave three pod shots an Ice Bolt prerequisite and its Shape Shifting gave Alpha of the
  Pack a stray formula, and the quill skills would have run on Reimagined's Blade Fury and Shock
  Wave functions. On the plain game nothing changes. Side effect: with RevampedSynergies Druid
  above this mod, Quill Rat no longer picks up that mod's tuning of Wearwolf, Summon Spirit Wolf
  and Shape Shifting (to-hit and parameters it inherited by accident); the Wild Mastery bonus
  still applies. Install a conversion above this mod.
- With Druid: Venom Calling and Natural Disasters (pages 9 and 10) the Druid has 67 class skills.
- Sounds (option `ownSounds`): 14 sounds of its own, 28 new rows in `sounds.txt` (`qr_*`, legacy
  mono rows redirecting to HD stereo rows) and, with the Quill Bear form, its own `monsounds.txt`
  row `qrquillbear` for the body's voice. No sound file is in this mod: the files
  (`global\sfx\qr\*.flac`, `hd\global\sfx\qr\*_hd.flac`) are in the sealed archive
  `quillrat.mtsa`, which the SealedAudio plugin serves to the game as if they were loose. A loose
  file at the same path would win over the sealed one.

## Credits

- Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM (the sounds are rebuilt from clips of
  Noise Alchemy and Dark Fantasy Studio packs; `dev\audio\AUDIO_MANIFEST.json` lists each sound's
  clips; the Thornbear and Spikecoat voices are morphs of Dark Fantasy Studio Creature 5, made with
  Noise Alchemy's morph tools).

## Saves and removal

- A Druid saved with the second page has 50 class skills (47 before 1.35.0). The three pack
  commands are added after the other Thornblight skills, so a Druid saved with 1.34.0 or older
  keeps its Thornblight points, but Druid skills that **other mods** add after this one (Venom
  Calling and Natural Disasters, for one) move down three places: points saved in them land on
  other skills. Respec, or start a new character. Loaded with `ownTab` off, or without the
  mod, the save is cut back to 30 skills and loses its Quill Rat points. This happened to a test
  character.
- With the mod on but SkillTab4 missing, the skills exist but nothing shows them.
- In replace mode the Quill Rat skills sit in the Shape Shifting skills' slots, so the skill count
  does not change. Not recorded as tested: what a replace-mode character shows when loaded
  without the mod.

## Status

- 1.39.1 (2026-11-29): Driving Spine's wall piece has a body of its own. The user turned down
  earth-and-stone pictures ("those aren't organic spinewalls") and, when the image model drew
  quill fans and headless beast bodies for an organic ridge, chose "Shape in code". Now: a low
  ridge of grey-brown hide with folds and sinew cords (raw muscle between them), four thick
  cream-and-dark banded quills with dark venom-green tips breaking out of its back at slants, a
  collar of hide round each, a little soil and three broken quill shards at its foot. Mesh, rig
  (root, ridge, quill 1-4) and clips (rise when raised, idle, hit, death: the quills fall outward
  flat and the hide sags, dead) are written in `dev\spinewall_body.py`; only the flat hide and
  sinew textures are painted by the local SD 3.5 (`dev\make_spinewall_ai.py tex`, seed 2302).
  Imported without a donor (`dev\make_spinewall_preset.py`, toolkit `ScaledMonster.py`, built in
  `dev\spinewall\game`), finished by `dev\own_spinewall_files.py` (the nest's writers): definition,
  variant and state machine from scratch, Granny strings renamed, `root`-named skeleton, legacy
  sprites from its own model (token `WQ`, one direction, folder `legacy_spinewall`, timing in the
  `<spinewall-animdata>` block), an own `monstats2` row from empty columns with the bone wall's
  footprint (2 x 2, height 3, 96 px). The standing-spike effect stays for Bramble Snare; the
  `hdSpikes` builder is gone. Kept: the bone wall's behaviour row, QR Spine Shatter on death, the
  thorns, the PetAI near rules. Stills `dev\spinewall\qr_spine_wall_*.png`, sprites
  `dev\spinewall\wq_*.png`. **Not seen in game.**
- 1.36.3 (2026-11-28): the Quill Pack nest has a body of its own (the user: "not really a nest
  right now ... it just lools like teeth"). Before, it was the bone wall's monster drawn as five
  short spikes, and in legacy graphics the bone wall itself. Now: a rat nest of old twigs with
  fur bedding, half sunk in thrown-up earth, bristling with about a hundred banded quills. The
  woven mound is an AI mesh (local SD 3.5 picture, seed 4831, then TRELLIS.2: `dev\make_nest_ai.py`);
  the quills, the bedding, the earth, the rig of four bones and the five clips (rise when planted,
  idle, hit, death, dead) are written in code (`dev\nest_body.py`), because the image model gave
  either a plain wicker ring or a black bristle dome, never both. Imported without a donor
  (`dev\make_nest_preset.py`, toolkit `ScaledMonster.py`, built in `dev\nest\game`) and finished by
  `dev\own_nest_files.py`: definition, variant and state machine written from scratch, the
  template's strings renamed in the Granny files, model and skeleton named `root`, legacy sprites
  from its own model (token `NQ`, one direction, folder `legacy_nest`, timing in the
  `<nest-animdata>` block), an own `monstats2` row from empty columns. Kept: the bone wall's
  behaviour row (life, resistances, `AI: 'Idle'`), the spring rule (`dist: 10`), the pet type; the
  Sand Leaper's file layout as the container; the model index record AssetMerge copies. Needs the
  AssetMerge plugin (as the Quill Bear does). The Spine Wall of Driving Spine was still drawn as
  spikes on the bone wall (own body in 1.39.1). Harness: no problems, the same 14 warnings as 1.36.2. Stills:
  `dev\nest\qr_quill_nest_*.png`, sprites `dev\nest\nq_*.png`. **Not seen in game.**
- 1.35.0 (2026-11-19): pack commands Lie in Wait, Flank the Prey, Hold Them Off. Harness clean;
  PetAI's logic test runs these exact rows (14 checks: the ring at the spot with the owner 40 away,
  keeping still, springing within 6 only, two rats per flank, quills then holding the flank,
  backing off, quills at 8, ending the order). Not seen in game.
- 1.19.1: the passives Barbed Hide, Ambush Tactics and Alpha of the Pack each have a state of their own (qrbarbedhide, qrambushtactics, qralphaofthepack; copies of the stock Pierce state with no visuals). The game applies a passive's stats only while its state is on (seen with Blood Magic, 2026-11-14); before this they may have done nothing. Not yet seen in game.

From the comments in the code (and the SkillTab4 README for the page itself):

- The second page: SkillTab4 0.2.0 patched the tree in game, and a save with 40 skill slots kept
  its points in slots 31-40 after a reload (at that time the page had 10 skills).
- 2026-11-13: the pods worked but were invisible (the Plague Poppy body lies underground). Since
  then HD draws them as the Sand Maggot's egg; that change is not recorded as seen.
- 2026-11-14: Driving Spine 1.12 raised nothing; it is now built on the wall-raising cast function.
  Not recorded as seen since.
- 2026-11-14: the standing spikes (used by Bramble Snare and the spine wall) stood on their tips;
  the orientation was flipped.
- 2026-11-14: the pack rats on the GenericPet AI ran off in one direction and never attacked. In
  1.19.0 they use NecroPet plus a PetAI rule. Not recorded as seen since.
- 2026-11-14: Bristling Charge with the Quill Bear did not travel; the charge animation was given
  an action frame. The Whirlwind spin was seen and removed (no date).
- The comment on the Quill Bear body still calls it experimental and built without seeing it in
  game.
- HybridScale and PetAI: their READMEs record that HybridScale has not been loaded by the game yet
  and that PetAI loads on the Steam copy since 0.2.1.

## For developers

- `dev\build_effects.py`: draws the textures (`dev\art`), writes one recipe per effect
  (`dev\recipes`) and applies them with the toolkit's `EffectEdit.py`, giving
  `hd\vfx\particles\qr\*.particles` and `hd\vfx\textures\qr\*.texture`. The venom wake (beads of
  poison on a soft glow) trails the volley, storm, splinter and shard quills; the frost wake and
  dust tracer effects are built but no missile uses them now.
- `dev\build_audio.py`: the 14 sounds, with the toolkit's asset production tools on the indexed
  library `D:\assets\audio`. The audio agent finds clips for each sound's purpose; the index gives
  each clip its licence rule (tier, AI allowed), and only the own, reference and direct tiers are
  used (never the restricted tier). `audio_rebuild` remakes the sound from them by plain DSP (no
  model touches a licensed clip) until it is under 22% similarity to every clip it used; the CLAP
  listener picks the take; the toolkit's copy check runs over the results. The files are staged
  outside the mod (`%LOCALAPPDATA%\D2RModAssets\audio_stage\QuillRatDruid`), then sealed with
  `Seal-LocalAudio.ps1` into `dev\sealed\quillrat.mtsa` (MTSA2, signed with the toolkit's `aamt`
  key) and packed with the plugin into `dev\sealed\sealedaudio-quillrat.zip`. Each sound's clips,
  their tiers, its similarity and listener score are in `dev\audio\AUDIO_MANIFEST.json`, with the
  credits owed. `--seal-only` reseals what is staged; name sounds to remake only those. Every
  sealed-sound package (this one, Knife Arts', Weather Magic's) carries `sealedaudio.dll`, and D2RMM
  refuses to install two packages with different files at the same path: after the SealedAudio
  plugin is rebuilt, reseal every such mod so they all carry the same DLL.
- `dev\build_legacy_modes.py`: writes the AssetMerge timing rows for SC, S1, S2, S3, S4 and RN
  (mod.js block `<assetmerge:animdata>`) and legacy `.cof` / `.dcc` files for those modes, copied
  from the quill attack. Rerun after a game patch.
- Model rows (mod.js block `<assetmerge:models>`, from `model_index.json` and the model files):
  `python AssetMerge.py models --mod <this folder>` or `ModelLodDesc.py update` (toolkit); rerun
  when a model file changes. `ModelLodDesc.py check` says whether the rows are current.
- `dev\thornbear_quill.py` (1.42): the quill every Thornblight missile draws, built to the Thornbear's
  own quills: their taper and colours measured on its body, the concept's lean needle shape and a
  slightly barbed venom-green point. Writes `hd\vfx\meshes\qr\qr_bear_spike_lod0.model` and
  `dev\thornbear_quill_colours.json`; then run `dev\build_effects.py` (repaints the quill skin) and
  AssetMerge models. `dev\build_spike_mesh.py` (the old stretched stock quill) is retired.
- `dev\missile_meshes.py` (1.44): the other missile meshes, built in code like the quill: a snapped
  quill shard with splintered ends (Harrying Volley's splinters, Driving Spine's shards), a thorny
  bramble knot with its own bark skin (Bramble Snare's knot and clumps) and the Spikecoats' thinner,
  unbarbed dart (the pack's quills). Then `dev\build_effects.py` and AssetMerge models.
- The scripts need numpy (and Pillow for the effects) and the game folder (`D2R_PATH`, default the
  Steam folder); the toolkit is expected at `D:\games\Ai assisted toolkit\Tools\DiabloII`.
- HD bodies (`hd\character\enemy\qr_*.json`) come from the toolkit's `New-ScaledMonster.ps1`;
  `scaled_monsters.report.json` is its report. The Quill Bear also has its own model, skeleton,
  animations and state machine under `hd\character\enemy\qr_quill_bear`.
- Second-page picture: `hd\global\ui\spells\skill_trees\qrskilltree*.sprite`, made by the
  toolkit's `SkillTreeArt.py` from `dev\qr_skill_page.json` (cells and arrows).
- Model index: `model_index.json` lists the models this mod adds and the stock index it was built
  from. After a game patch run `Update-D2RModelIndex.ps1 -GamePath '<game>' -Mod <this folder>`
  (add `-Check` to only test: exit 0 = up to date, 1 = rebuild needed), then install again.
  `model_index.95032.json.bak` is the index record from build 3.4.95032.
- Internal skill names differ from the shown ones: Quill Rat = Spike Giant, Quill Volley =
  Harrying Volley, Impaling Spine = Driving Spine, Quill Lash = Bristling Charge.
- Offline check: `D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1 -GamePath
  'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod <this folder>`.
