# Barbarian: Chain Magic

**0.2.1 (2026-11-29): amplifiers by right-click.** The 18 amplifiers are no longer node cells in
columns 4-6: **right-click Chain Lash** on the tree to pick them (needs **SkillModifiers 0.8.0+** and
**SkillTab4 0.16.0+**; Alt+click Chain Lash still cycles a group). Their rows keep their names but
are classless hidden rows (no cell, strings or icons); the page is 3 columns again and the Barbarian
has 18 fewer class skills. Harness-clean, not seen in game.

Arendeth's Soulash 2 skill **Chain Magic** (`<Steam>\Soulash 2\data\mods\arendeth_chain_magic`,
1.0.0) as a Diablo II: Resurrected skill page for the Barbarian: a weapon-and-magic hybrid for a
Barbarian who puts points into Energy.

Status 2026-11-20: **0.1.0** with own icons and sounds. Harness-clean alone, with every option
changed, and together with the other Barbarian page mods, Sanguimancy, Skill Modifiers, Skill Page
Icons, the Custom Icon Pack (Dark Gothic) and Skill Tab Layout. The plugin is built and passes its
offline test. Both zips were dropped into D2RMM's `d2rloader\` folder on 2026-11-20 (imported on
D2RMM's next start). **The mod is not enabled and nothing has run in the game.**

## 0.2.0 (2026-11-29): own meshes

Every chain is now one of this mod's own 3D models (`dev\build_meshes.py`, all geometry and
albedos made there from numbers; spectral iron: dark blue steel worn bright, veined violet; the
echoes in pale ghost iron), drawn straight from the missile's HD definition as the stock javelin
draws its javelin. No stock projectile is shown under them. Option `ownMeshes` (default on); the
models need the **AssetMerge** D2RLoader plugin (13 rows in `d2rloader\assetmerge\models.txt`).
Off, the 0.1 particle looks come back.

| Model | Missiles | Shows |
|---|---|---|
| `chm_lash` | chmlash, chmlashleap, chmreel | a spiked weight on eight links (6.4 long) |
| `chm_ghostlash` | chmecho(leap), chmendecho, chmendleap | the same lash in ghost iron |
| `chm_hook` | chmgrapple | a three-pronged barbed grapnel on its chain |
| `chm_cuffs` | chmswap | two manacles joined by eight links |
| `chm_sickle` | chmsever, chmseverleap | a chain-sickle, the crescent blade flat across the haft |
| `chm_whirlarc` / `chm_ghostarc` | chmwhirl / chmendwhirl | an arc of links with a spiked weight at each end, flying outward |
| `chm_shards` | chmshatter | a burst link: broken halves and splinters |
| `chm_shackle` | chmshackledrop (now 50 frames = the hold) | a manacle closed on the ground, chained to a stake |
| `chm_coil` | chmcoil (8) + chmcoilhold (67) | a chain wound three times round the enemy, staked down |
| `chm_cage` | chmcagebar (now 75 frames = the hold) | a cage of seven spiked bars round each caught enemy |
| `chm_anchor` | chmanchorset (50) | the anchor driven into the ground where it lands, its chain |
| `chm_pin` | chmanchorpin (now 25 frames = the haul hold) | a stake through each hauled enemy's chain |

The shown pieces now last as long as the hold they show (they have no collision and no damage).
The anchor and the coil's hold are new client-only missiles drawn where their carrier explodes
(`ExplosionMissile`, as DruidWeatherMagic's remains). **Unverified**: whether the client explodes
these server-made carriers (if not, the anchor / the coil after its strike do not show); the model
sizes and heights against the game camera; the lighting of the albedo. Harness-clean, not seen in game.
The Links / Shackled / Bound states still have no own look of their own (Bound keeps the Warlock
overlay where the rule set has it).

## 0.1.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
12 missiles, 12 deal their damage again, 2 fly on through enemies: `chmlash` (damage), `chmlashleap` (damage), `chmreel` (damage), `chmecho` (damage), `chmecholeap` (damage), `chmgrapple` (damage), `chmswap` (damage), `chmsever` (damage + pass), `chmseverleap` (damage), `chmendecho` (damage), `chmendleap` (damage), `chmshatter` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Pieces

| Piece | Where | What |
|---|---|---|
| D2RMM mod `BarbarianChainMagic` | this folder | SkillPage **73** "Chain Magic" behind Combat Skills; prefix `chm`, strings `CHM*`; own tree picture |
| D2RLoader plugin `chainmagic` 0.1.0 | `<game>\mods\ChainMagic` (`dist\chainmagic.zip`) | skill routine **190 Chain**; tables `d2rloader\chainmagic\settings.txt`, `rules.txt`, `amps.txt`; contract in its README |
| SkillTab4 0.7.0+ | | draws page 73; 0.16.0+ for the amplifier picker |
| Skill Modifiers 0.8.0+ | | the 18 amplifiers: right-click Chain Lash to pick them, free and exclusive per group |
| Skill Limits (as for every big class) | | the Barbarian passes 255 class skills with all page mods on |
| IconSheets (option `ownIcons`) | | draws the 35 own icons from the Barbarian's sheet 73 |
| SealedAudio package (option `ownSounds`) | `dev\sealed\sealedaudio-chainmagic.zip` | the nine Soulash sounds, sealed (signer aamt, the shared sealedaudio.dll 632719ca) |

To try it: drop `<game>\mods\ChainMagic\dist\chainmagic.zip` and `dev\sealed\sealedaudio-chainmagic.zip`
into D2RMM's `d2rloader\` folder (D2RMM closed; it imports them on start), enable the ChainMagic,
SealedAudio and IconSheets plugins and this mod, Install Mods (game closed), new Barbarian. Option
**Testing: all skills at level 1** opens the whole page at once.

## Icons and sounds

- **Icons** (option `ownIcons`, on): the Soulash mod's own tiles (`assets\abilities.png`,
  `passive_skills.png`, `amplifiers.png`) set into a Barbarian skill icon frame by
  `dev\build_icons.py`, 35 icons = 70 frames on the Barbarian's sheet **73** (`baskillicon_s73`, its
  page number), prebuilt in three looks (`icons\stock|original|dark-gothic`); mod.js copies the one
  that matches the Custom Icon Pack's settings, as Skill Page Icons does, and adds a row per skill
  to `d2rloader\iconsheets\icons.txt`. The class atlas and IconCel are not touched (IconCel stays a
  stock stand-in for games without the plugin). Breaking Point uses its passive tile, not the
  Shatter the Chains ability tile.
- **Sounds** (option `ownSounds`, on): the Soulash mod's nine clips (`assets\sfx\*.ogg`), trimmed
  and normalised by `dev\build_audio.py` into a mono legacy and a stereo HD file each, copy-checked
  against the library and shipped only sealed. Cast sounds of Chain Lash, Grapple Chain, Swap Links
  (Grapple's), Shackle Volley, Bind, Chain Whirl, Anchor Chain, Severing Chain and Iron Gaol; the
  shatter sound rides on the shrapnel ring with `Defer Inst` 1 so the twelve pieces play it once.
  Grapple Chain's own clip failed the copy check (0.238 against a Noise Alchemy clip, bar 0.22, and
  pitch changes did not clear it), so its sound is Chain Lash's throw, 15% lower, running into the
  second half of the Grapple clip (0.177 / 0.147). Files are staged in
  `%LOCALAPPDATA%\D2RModAssets\audio_stage\BarbarianChainMagic`, never in this folder.

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM.

## How Soulash became Diablo II

- **Weapon damage + magic power** -> every chain carries a share of your weapon's damage (the
  skill's `SrcDam`), an **iron** part (physical) and a **spectral** part (magic). The spectral part
  gains 1% per 2 Energy (`stat('energy'.accr)` in `EDmgSymPerCalc`).
- **Stamina** -> mana. **Turns** -> about a second. **Cooldowns** -> casting delays.
- **Link** (stacks on you, 10, +2% damage and magic power each, 6 turns) -> Links kept by the
  plugin (10, 6 seconds after the last one); the hidden skill `chm links` is run on you at level =
  Links: +3% weapon damage and +3% magic skill damage per Link.
- **Shackled** (stacks on the enemy, 10, slower movement and attacks, 4 turns) -> stacks kept by
  the plugin (10, 4 seconds); the mark `chm shackled` at level = stacks: -6% movement and -4%
  attack speed per stack.
- **Immobilize** -> the mark `chm bound`: movement -100% for the time given (the enemy can still
  strike). **Stun** stays a stun.
- **Chain N** -> the chain leaps on to the N nearest enemies it has not struck, one after another.
- **Pull / trade places / lunge** -> the plugin moves the units with the game's teleport routine.
  Monsters the game cannot knock back (bosses) are not moved.
- **Amplifiers** (slotted into abilities in Soulash) -> free Skill Modifiers options of Chain
  Lash (right-click it), one of each group at a time, acting on every chain.

### Abilities

| Cell (level) | Skill | Soulash | Here |
|---|---|---|---|
| 1,2 (1) | **Chain Lash** | range 3, weapon 0.6 + magic 0.5, chain 2, a Link | a chain thrown with a weapon swing; leaps to 2 more; a Link per cast that strikes |
| 2,1 (6) | **Grapple Chain** | pull 4, immobilize 1, a Link | hooks one enemy: dragged next to you, held 1 second; a Link; 2 s delay |
| 2,3 (6) | **Shackle Volley** | area 2, immobilize 2, 2 Shackled | area at the cursor: struck, held 2 seconds, 2 Shackled; 2 s delay |
| 3,1 (12) | **Swap Links** | trade places, a Link | you and the enemy struck trade places; a Link; 3 s delay |
| 3,2 (12) | **Chain Whirl** | circle around you, weapon 0.8, two Links | a ring of twelve chain arcs through everything around you; two Links |
| 3,3 (12) | **Bind** | one enemy, immobilize 3, 2 Shackled | one enemy: held 3 seconds, 2 Shackled, a coil that strikes; 3 s delay |
| 4,1 (18) | **Anchor Chain** | lunge to a tile, area 2 immobilize 1, a Link | hauls you to the cursor: the landing strikes and holds 1 second; a Link; 4 s delay |
| 5,2 (24) | **Severing Chain** | line, pierce, chain 3, a Link | a chain-blade through a line; leaps to 3 more from the first enemy it cuts; a Link; 4 s delay |
| 6,3 (30) | **Iron Gaol** | area 2, immobilize 3, 4 Shackled | area at the cursor: heavy strike, held 3 seconds, 4 Shackled; 10 s delay |

Shatter the Chains and Echo Link, the two abilities Soulash only triggers, are the damage rows of
the passives Breaking Point and Echoing Chains.

### Passives

| Cell (level) | Passive | Soulash | Here |
|---|---|---|---|
| 1,1 (1) | **Weaponbound** | attacks build Links, +5% attack | weapon attacks (Attack and Bash-style skills) forge a Link; attack rating |
| 2,2 (6) | **Echoing Chains** | 25%: Chain Lash casts Echo Link | chance (12% to 50% at level 20) of an echo after Chain Lash, with this skill's damage, leaping twice |
| 4,2 (18) | **Breaking Point** | full Links cast Shatter the Chains (area 3, stun 1) | at 10 Links they are spent: a ring of shrapnel with this skill's damage; every piece stuns 1 second |
| 4,3 (18) | **Crushing Weight** | +20% knockback damage | +6% iron (physical) chain damage per level |
| 5,1 (24) | **Reeling In** | 30%: Grapple Chain casts Chain Lash | chance of a free Chain Lash (at your level in it) at the hooked enemy |
| 5,3 (24) | **Chain Magic Mastery** | +10% all attributes | +1% of your base Strength, Dexterity, Vitality and Energy per level (25 at most) |
| 6,1 (30) | **Unbroken Chain** | stamina on kill and when Links are consumed | mana after each kill; after a shatter, mana recovery surges for 4 seconds |
| 6,2 (30) | **Endless Chain** | Severing Chain 50% Echo Link; Iron Gaol 35% Chain Whirl | chance of an echo after Severing Chain and of a whirl around you after Iron Gaol, with this skill's damage |

Prerequisites follow the picture: Chain Lash -> Grapple Chain -> Swap Links -> Anchor Chain ->
Reeling In; Chain Lash -> Echoing Chains -> Chain Whirl -> Breaking Point -> Severing Chain ->
Endless Chain and Unbroken Chain; Chain Lash -> Shackle Volley -> Bind -> Crushing Weight -> Chain
Magic Mastery -> Iron Gaol.

### Amplifiers (option, on): choices of Chain Lash (right-click it on the tree)

| Group | Amplifier | Soulash | Here |
|---|---|---|---|
| The metal | Spectral Links | weapon damage becomes magic, holy | +100% spectral damage, no iron damage |
| | Forged Links | magic becomes weapon damage, physical | +100% iron damage, no spectral damage |
| Reach | Extra Links | chain +1 | one more leap |
| | Long Chains | range +2 | leaps reach 5 further |
| | Weighted Chains | knockback 2 | the struck enemy is hurled 3 back |
| | Hook and Shackle | pull 2, 1 Shackled | the struck enemy is dragged 4 toward you, 1 Shackled |
| Links | Light Links | stamina cost -2 | a cast that forges a Link returns 2 mana |
| | Quick Links | cooldown -1 | +15% attack speed and cast rate |
| | Tightening Links | +1 Link | a cast that forges Links forges one more |
| | Linked Momentum | +1 Link, a random cooldown -1 | Links last 3 seconds longer, 1 mana back |
| | Soulbound Links | never misses, +1 Link | +60% attack rating; weapon attacks forge 2 Links |
| | Unleashed Links | +2 damage per Link | 5% damage per Link instead of 3% |
| Shackled | Biting Shackles | 1 Shackled on a hit | 1 Shackled on the struck enemy |
| | Heavy Shackles | Shackled skills apply 1 more | the same |
| | Shackle Forge | half the hit becomes Shackled | 3 Shackled on the struck enemy, 40% less damage |
| | Gaoler's Lock | stun 1, 2 Shackled, -20% damage | the same (row name `Gaolers Lock`: no apostrophes in calcs) |
| | Binding Links | immobilize 1 | the struck enemy is held 0.8 seconds |
| Defence | Draining Links | 4% of the damage as life | 1% of your life per enemy struck (5 at most per cast) |

Without the Skill Modifiers plugin (0.8.0+) the amplifiers cannot be picked.

## Departures from Soulash

- Spectral damage is magic, not holy (Diablo II has no holy damage for skills).
- The weapon share cannot be switched off: Spectral Links removes the iron part only.
- Grapple Chain's pull and Swap Links move the enemy in one step, not along the chain.
- Anchor Chain has no minimum distance.
- Cooldown amplifiers (Quick Links, Linked Momentum) became speed and Link time: a casting delay is
  a fixed number in the tables.
- Level-11+ statistic points, the Chainwarden trainer, the tome and the starting gear have no
  equivalent and are left out.

## Engine pieces per skill

- Chains (Chain Lash, Grapple Chain, Swap Links, Severing Chain): Bone Spear's launch with the
  attack animation; a missile that runs skill routine 190 where it strikes (missile hit 23).
- Area skills (Shackle Volley, Anchor Chain, Iron Gaol): routine 28 puts a carrier at the cursor;
  it sheds one area strike (missile function 26 -> hit 1) and its expiry runs 190.
- Bind: routine 28 on the enemy; the plugin makes the coil, whose expiry strikes (hit 1).
- Chain Whirl: the skill's own routine is 190 (a ring made by the plugin).
- The stun: a missile with its own damage and hit 13 (`EType` stun, `sHitPar2` frames).
- The marks: hidden classless skills run through the curse routine (30) by a mark missile.

## Open

- **In game, first checks**: the page and its picture show; Chain Lash strikes, leaps and the Link
  state appears (`d2rloader\logs\chainmagic.log` has first-use lines for every part); Grapple /
  Swap / Anchor move units cleanly; the shatter at 10 Links; Shackled slows; Bound holds; the
  right-click amplifier picker on Chain Lash.
- Least certain: the teleport from a missile's hit routine; whether weapon attacks reach the
  plugin once per swing; `stat('strength'.base)` in the Mastery's passive calcs; the Bound
  overlay (`warlockdemonground`, the Warlock's Bind Demon chains, used where the rule set has it).
- In game for the assets: the icons on the tree, the skill menu and the skill bar (IconSheets is
  seen working with other mods' sheets); each cast sound, and the shatter playing once.
- Leap, echo and proc chains keep stock travel sounds (the Soulash mod has no sound for them).
- Balance is a first pass.

## Rebuilding

- Effects: `python dev\build_effects.py` (draws `effect_art`, writes `hd\vfx\...\chm` and the
  AUTHORED block in mod.js). Five looks: chain, ghostchain, shard, shackle, blade.
- Meshes: `python dev\build_meshes.py [name ...]` (writes `hd\vfx\meshes\chm`, previews in
  `dev\meshes\preview`, model_index.json), then `python AssetMerge.py models --mod <this folder>`.
- Page pictures: `python SkillTreeArt.py draw --game <game> --class ba --spec dev\chm_skill_page.json
  --out hd --name chmskilltree --ref-page 2 --top 1,1 --bottom 2,2 --arrow 3,1`, and the same with
  `dev\chm_grid.json` / `chmgrid` for the amplifier window.
- Icons: `python dev\build_icons.py` (needs the Custom Icon Pack beside this mod for the two pack looks).
- Sounds: `python dev\build_audio.py` (convert, copy check, seal, OWN_SOUNDS block in mod.js);
  `--seal-only` repacks after a SealedAudio plugin rebuild, so every package carries the same DLL.
- Stock rows after changing a template: `python StockRows.py --game <game> <this folder>`.
- Check: `Test-D2RMod.ps1 -GamePath <game> -Mod <this folder>`.
