# Barbarian: Ancestral Spirits and Shamanism

Adds two second pages of 10 skills each to the Barbarian: Ancestral Spirits behind the Warcries tab (spirit magic: bolts, a haunting, a ward, a rift, a stampede of beast spirits) and Shamanism behind the Combat Masteries tab (fire, lightning, a hex, a snare and two totems). Both pages are spell casting that grows with Energy, which no stock Barbarian skill rewards: unique magic for the Barbarian, not a summoner's kit. The only things placed in the world are the two totems, which have bodies made for this mod. The 30 stock Barbarian skills are not changed. Version 0.4.0.

## Requirements

- D2RMM (this folder sits in `D2RMM Custom 2.0.2\mods`).
- Diablo II: Resurrected 3.x. Works with Reign of the Warlock rules; the expansion is not needed. The mod patches both the Reign of the Warlock tables (`global\excel`) and the classic tables (`global\excel\base`). Spirit Rift and Spirit Barrage are built from Reign of the Warlock monster skills; in the classic tables, where those rows are empty, the mod takes them from the main tables.
- D2RLoader with the **SkillTab4** plugin 0.4.0 or later, which draws the new pages. On the Steam copy of the game use 0.4.1 or later: the loader reports no build name there, and 0.4.0 refuses to load (see `mods\SkillTab4\README.md`).
- For the mod's own sounds (option `ownSounds`, on by default): the **SealedAudio** D2RLoader plugin. Import `dev\package\sealedaudio-ban.zip` in D2RMM's plugin manager (a copy sits in D2RMM's `d2rloader\` folder and is imported on D2RMM's next start). Without it those sounds are silent; turn the option off to keep the monster sounds instead.
- **AssetMerge** plugin: lists the totems' own models in the game's model index and their sprite timing in animdata. Without it the totems are invisible in HD graphics.
- For the spells' secondary effects (0.4.0), these D2RLoader plugins; without one, its effect is simply missing and the rest of the spell works:
  - **OnHit**: Haunt's haunting and the Stampede's stagger (and those missiles' damage on the same strike).
  - **OnKill**: Haunt's leap from a haunted enemy that dies.
  - **StrikeEvents**: Spirit Ward's answer to a blow.
  - **PetAI** 0.13.0 or later: Totem Wrath's order to the totems (skill routine 179, command slot 23: the third skill, then the totem ends itself). Without it, or with an older PetAI, Totem Wrath does nothing.

## Install

1. In D2RMM: Plugins > Refresh, then enable **SkillTab4**.
2. Enable **Barbarian: Ancestral Spirits and Shamanism** in the mod list and set its options.
3. Click Install Mods, then start the game through D2RLoader. Do not click Install Mods while D2RLoader or the game is running: D2RMM deletes the old output first and then fails on the loaded plugin DLLs, which leaves no mods installed.

Load order: the mod adds rows at the end of the tables and does not replace files, so its position among the other skill-page mods does not matter.

## Options

| Option | Default | What it does |
|---|---|---|
| Own sounds (`ownSounds`) | On | The skills play this mod's own cast and hit sounds (needs the SealedAudio plugin, see Requirements). Off: they keep the stock monster sounds. |
| Testing: all skills at level 1 (`testMode`) | Off | Every skill on the new pages needs only character level 1 and no prerequisite skills, so the trees can be tried on a new character. Turn it off for normal play. |

## Skills

### How they grow

- Every damaging spell gains +1% damage per point of Energy (the character's total, items included), on top of its synergies. The tooltip shows this as "Damage from your Energy".
- Totems get an elemental mastery from Energy through the skill that plants them, which reads your Energy when it is cast. Replant after your Energy changes.
- Each page has a passive that counts as a synergy for every spell and totem on its page: Ancestral Might (+8% per level) and Shamanic Lore (+8% per level).
- Items with "+X to Warcries" also raise Ancestral Spirits, and "+X to Combat Masteries" raises Shamanism (SkillTab4 gives a page the bonuses of its parent tab).
- Skills marked "right button only" cannot be put on the left mouse button.

Each skill sits in the tree cell of a stock skill of the parent tab and takes its required level, its prerequisites (mapped to the new skill in that cell) and its icon. 1 second = 25 frames. Synergies are listed as the code sets them, in percent per level of the other skill; the Energy bonus is added to every skill that has synergies.

### Ancestral Spirits (page 14, behind Warcries)

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Spirit Bolt | Howl | 1 | A bolt of magic that flies fast and passes through every enemy in its path. Mana 3. | Seeking Spirits 8%, Ancestral Might 8% |
| Ancestral Wisdom (passive) | Find Potion | 1 | Mana +4% per level (at most 60%); mana regeneration +5% per level plus 1% per 4 Energy. | none |
| Haunt | Taunt | 6, needs Spirit Bolt | A bolt that sets a restless spirit on the enemy it strikes: magic damage, movement -(20 + 1 per level)% (at most 50%), magic resistance -(10 + 2 per level)% (at most 40%) for 4 s plus 0.2 s per level. If the enemy dies haunted, the spirit leaps from the corpse as a seeking bolt that deals the damage again and haunts what it strikes (kills by your totems count). Not a curse, so it stacks with Hex of Frailty. Mana 6. | Seeking Spirits 6%, Ancestral Might 8% |
| Spirit Ward | Shout | 6, needs Spirit Bolt | A buff for 20 s plus 2 s per level: the shades of your ancestors circle you. Whoever hurts you in melee or with a missile is struck by a burst of magic damage where it stands (at most once a second per attacker), and (10 + 2 per level)% of the damage you take returns as mana (at most 60%). Mana 14, right button only. | Spirit Bolt 8%, Ancestral Fury 8%, Ancestral Might 8% |
| Seeking Spirits | Find Item | 12, needs Ancestral Wisdom | A fan of 1 spirit plus 1 per 5 levels (at most 5); each one hunts down an enemy. Magic damage. Mana 9. | Spirit Bolt 8%, Spirit Barrage 8%, Ancestral Might 8% |
| Ancestral Fury | Battle Cry | 18, needs Haunt | A ring of spirit axes bursts from you: short reach, each axe goes through what it hits and knocks it back. Magic damage. Mana 14, 0.6 s delay. | Haunt 6%, Spirit Ward 6%, Ancestral Might 8% |
| Spirit Rift | Battle Orders | 24, needs Spirit Ward | Tears the ground open at the chosen spot; the rift creeps out and burns everything on it with magic for (30 + 2 per level) frames. Mana 16, 1.2 s delay, right button only. | Ancestral Fury 6%, Spirit Barrage 6%, Ancestral Might 8% |
| Spirit Barrage | Grim Ward | 24, needs Seeking Spirits | 6 sparks plus 1 per level (at most 24) scatter from you and dart at enemies. Magic damage. Mana 18. | Seeking Spirits 6%, Spirit Rift 6%, Ancestral Might 8% |
| Spirit Stampede | War Cry | 30, needs Ancestral Fury and Spirit Rift | A herd of 5 beast spirits plus 1 per 4 levels (at most 11) charges out in a fan before you. Each passes through what it tramples, deals magic damage, throws it back and leaves it staggered for 3 s (movement -50%, attack speed -30%). Mana 35, 6 s delay, right button only. | Haunt 6%, Spirit Ward 6%, Ancestral Might 8% |
| Ancestral Might (passive) | Battle Command | 30, needs Spirit Rift | Energy +5 per level, magic damage +3% per level, and +8% per level to every ancestral spell. | none |

### Shamanism (page 15, behind Combat Masteries)

| Skill | Tree cell | Req. level | What it does | Synergies |
|---|---|---|---|---|
| Shaman Fire | Blade Mastery | 1 | A fast bolt of fire. Mana 3. | Fetish Flames 8%, Totem Wrath 8%, Shamanic Lore 8% |
| Hex of Frailty | Axe Mastery | 1 | Curses the enemies in an area of 4 yards plus 1 per 4 levels (at most 9): defense -20% at level 1 and -2% per further level, magic and fire resistance -10% at level 1 and -2% per further level (at most -40%). Lasts 6 s plus 1 s per further level. Mana 6, right button only. | none |
| Fetish Flames | Mace Mastery | 1 | A fan of 3 short flames plus 1 per 5 levels (at most 7), each going through everything close. Fire damage. Mana 5. | Shaman Fire 8%, Ash Fall 8%, Shamanic Lore 8% |
| Flame Totem | Pole Arm Mastery | 6 | Plants a totem that hurls fireballs at enemies that come near, (6 + 1 per 2 levels) times, then crumbles. Fire mastery 1% per 2 Energy. Mana 10, right button only. | Storm Totem 8%, Shaman Fire 8%, Shamanic Lore 8% |
| Storm Totem | Throwing Mastery | 6 | Plants a totem that bursts with rings of lightning when enemies come near, (4 + 1 per 3 levels) times, then crumbles. Lightning mastery 1% per 2 Energy. Mana 12, right button only. | Flame Totem 8%, Shamanic Lore 8% |
| Spirit Walker (passive) | Spear Mastery | 6 | Magic resistance +(5 + 2 per level)%, faster cast rate +3% per level; both stop at 50%. | none |
| Spirit Snare | Increased Stamina | 12 | A whirl of storm spirits on the chosen spot drags the enemies within about 5 yards into it and shocks them with lightning. Made to herd enemies onto totems, Ash Fall and a Hex. Mana 9, 2 s delay, right button only. | Storm Totem 8%, Shamanic Lore 8% |
| Ash Fall | Iron Skin | 18 | Burning ash falls on the chosen spot and leaves the ground burning for (40 + 3 per level) frames. Fire damage. Mana 15, 1.2 s delay, right button only. | Fetish Flames 6%, Flame Totem 6%, Shamanic Lore 8% |
| Totem Wrath | Increased Speed | 24, needs Spirit Snare | Every standing totem bursts at once: the Flame Totem in a ring of fireballs, the Storm Totem in a ring of lightning that reaches nearly twice as far as its own. The bursts grow with this skill's level. The totems are spent: each crumbles right after its burst, so it is a burst now or their fire later. Mana 20, 3 s delay, right button only. | Flame Totem 6%, Storm Totem 6%, Shamanic Lore 8% |
| Shamanic Lore (passive) | Natural Resistance | 30, needs Ash Fall | Energy +3 per level, fire and lightning damage +4% per level each, and +8% per level to every shaman spell and totem. | none |

Totems: 1 plus 1 per 8 levels (at most 3) can stand at once, counted together for Flame Totem and Storm Totem.

### What each skill is built from

No skill is a copy of a player skill, and none is a monster's skill as the monster uses it. Every missile a skill uses, and every missile those spawn, is a copy under a new name that takes its damage from the new skill. The totems are new monster rows with their own pet type and their own bodies.

- Spirit Bolt: the Skeleton Mages' bolt, magic instead of poison, faster, shorter reach, passing through enemies.
- Haunt: the Skeleton Mages' bolt as the carrier and the undead mages' bone spirit as the leap; the haunting is a state of its own put on by the OnHit plugin, the leap an OnKill rule.
- Spirit Ward: a self buff (the armour spells' routine) with a struck event the StrikeEvents plugin answers; the burst is the bone spirit's explosion given a blast.
- Seeking Spirits: the undead mages' bone spirit (MonBoneSpirit), thrown as a fan (Mephisto's PrimePoisonball), slower and shorter lived.
- Ancestral Fury: Baal's ring (Baal Nova) thrown with Madawc's axes.
- Spirit Rift: the Ancient Korlic's cold fissure (Reign of the Warlock), magic instead of cold, cast at a spot.
- Spirit Barrage: the Ancient Madawc's charged bolt disk (Reign of the Warlock), magic instead of lightning, a growing number of sparks.
- Spirit Stampede: Mephisto's fan thrown with the Skeleton Mages' bolt as its body, passing through, knocking back, with a stagger put on by the OnHit plugin.
- Shaman Fire: the Fallen Shamans' fire bolt, twice as fast.
- Hex of Frailty: the Succubi's Defense Curse, cast on a growing area and also lowering magic and fire resistance.
- Fetish Flames: the Fetish Shamans' stream of flame (FetishInferno), as one spray in a fan.
- Flame Totem: the shot of the Tal Rasha tomb fire towers (DesertTurret) with the Assassin sentries' behaviour, in a body of its own.
- Storm Totem: the nova of the Arcane Sanctuary lightning spires (ArcaneTower) with the sentries' behaviour, in a body of its own.
- Spirit Snare: the spires' nova spark standing still, with the engine's own pull (missile movement 39, the Abyss).
- Totem Wrath: an order through the PetAI plugin; the bursts are Baal's ring thrown with the turrets' fireball, and the spire's nova with a longer reach.
- Ash Fall: the catapults' fire ball (CatapultMeteor), called down on a spot, with a shorter-lived burning ground.

## Compatibility

- Skill pages 14 (`Tab14`, label "Ancestral Spirits" under Warcries) and 15 (`Tab15`, label "Shamanism" under Combat Masteries). Page numbers are shared by all SkillTab4 mods; each is used once (table in `mods\SkillTab4\README.md`).
- No file is replaced whole. The mod adds rows to `skills.txt` (20 class skills, 4 hidden skills for the totems' shots and bursts, 2 hidden skills for the haunting and the stagger), `skilldesc.txt`, `missiles.txt`, `states.txt`, `monstats.txt`, `monstats2.txt` and `pettype.txt` (both rule sets), rows to the plugin tables under `d2rloader\` (`onhit\hits.txt`, `onkill\rules.txt`, `strikeevents\rules.txt`, `petai\commandrules.txt`, `assetmerge\models.txt` and `animdata.txt`), entries to `hd\missiles\missiles.json`, `hd\character\monsters.json`, `local\lng\strings\skills.json` and `monsters.json`, and the page widgets to `global\ui\layouts\skillstreepanelhd.json`.
- Skill names another mod already uses (Rebirth has its own "Spirit Bolt") get the skills.txt key "<name> BAN" since 0.2.1; the name shown in game stays the same and the D2RMM log names each such skill. A table set it has already patched (found by its own skilldesc key `ban spirit bolt`, not by a skill name) is skipped.
- Mods that rework the class trees (total conversions such as Reimagined, VanillaDeluxe or
  Frankenstein, converted with the toolkit's `Convert-D2RDataMod.ps1`) work since 0.1.2: each new
  skill takes its slot skill's tree cell, level, prerequisites and icon; if another mod moved or
  removed that skill, it takes the skill now in the stock cell, else another skill of the parent
  tab, else an empty cell (`placeOnTree`, written into `mod.js` by the toolkit's `TreePlacement.py`;
  the D2RMM log names each such case). Prerequisites that no longer lead to a skill of the page are
  left out. Install the conversion above this mod. On the plain game nothing changes.
- Since 0.1.3 the rows the new skills, descriptions, missiles, states, monsters and pet types are
  copied from are the plain game's (`STOCK_ROWS` in `mod.js`, written by the toolkit's
  `StockRows.py`), so a conversion's edits to those stock rows no longer leak into them. With
  Frankenstein, Hex of Frailty's curse stat used to become 0 (`aurastatcalc1`) and the spirits,
  totems and Fallen got its bigger groups and lower experience. The tree placement above still
  follows the conversion.
- Known conflicts: none recorded.
- Graphics: every damaging missile has an HD effect of its own (0.2.0, built by `dev\build_effects.py` with the toolkit's EffectLooks): the stock monster effect with its pictures replaced by drawn ones and its colours changed. Ancestral Spirits are spectral azure with gold runes (rune motes on Spirit Bolt, a horned ancestor's skull on Seeking Spirits, a pale ghost-steel axe for Ancestral Fury and Madawc, a rune-carved crack for Spirit Rift, rune sparks for Spirit Barrage); Shamanism is voodoo fire with a green-gold tip (a fetish skull in Shaman Fire and the Chieftain's bolts, thorned flame tongues for Fetish Flames), burning ash and embers for Ash Fall, a deep red spiral fireball for the Flame Totem and violet storm glyphs for the Storm Totem. Classic graphics still show the monster sprites for the missiles; Hex of Frailty keeps the stock curse mark. The five spells added in 0.4.0 reuse these looks for now (Haunt and the Stampede the spirit bolt, the leap the seeking spirit, the Ward's burst the spirit burst, the Snare and the Storm Totem's burst the storm glyphs, the Flame Totem's burst its fireball); a haunted enemy shows the Dim Vision cloud and the Ward the bone armour's circling look. Own meshes and marks for them are not made yet.
- Totem bodies (0.4.0): the Flame Totem and the Storm Totem have bodies of their own, with no stock creature in them. Each was painted by the toolkit's local SD 3.5, turned into a mesh by TRELLIS.2 (`dev\make_bodies_ai.py`), given a rig of six bones and five clips written in code (`dev\totem_body.py`: idle, attack, hit, death, dead), imported without a donor (`dev\make_totem_preset.py`, toolkit `ScaledMonster.py`) and finished by `dev\own_totem_files.py`: definition, variant table and state machine written from scratch, the template's strings renamed inside the Granny files, model and skeleton named `root`, and legacy sprites drawn from the totem's own model and clips (tokens `ZF` and `ZT`, one direction, timing through AssetMerge). Their `monstats2` rows are written from empty columns and they have no voice. The Flame Totem is a carved pine post of three ancestor faces under a ram skull and a bowl of coals; the Storm Totem an ash pole with antlers, a skull in a hoop and long feathers that fly out when the hoop twirls. Kept from the game: the sentries' behaviour row (AI, life, cannot be struck), the Sand Leaper's file layout as the container the toolkit writes into (none of its mesh, bones, skin or clips), and the model index record AssetMerge copies flags and LOD distances from. The shots still use the mod's recoloured tower effects.
- Sounds (0.3.0): 15 sounds of their own, made by `dev\build_audio.py` with the AAMT asset tooling: Stable Audio 3 conditioned on the indexed sound library `D:\assets\audio`, where each clip's licence tier decides its use (only the AI-allowed reference and own tiers reach the model; the Function Loops, Tao & Sound and Ovani packs never do), unique mode, and every take checked to stay unlike the library (`audio_pipeline.py check`, both game files). Cast sounds for all 16 active skills and the Chieftain's and Storm Totem's shots, hit sounds on Spirit Bolt, Shaman Fire, the Chieftain's bolt, Ash Fall and the Flame Totem. The files never ship loose: they are sealed (encrypted, signed with the toolkit's `aamt` key) in `d2rloader\SealedAudio\ban.mtsa` and played by the SealedAudio plugin; the sources stay in `D:\assets\audio\_sealed_sources\DiabloII\BarbarianSpiritsShaman`. `python dev\build_audio.py --seal-only` reseals and repackages.

## Credits

Sound effects created with NOISE ALCHEMY – NOISEALCHEMY.COM

## Saves and removal

A character saved with this mod loses its points in the 20 new skills if it is loaded without the mod. The mod adds no items. Try it on a throwaway character first, with the testing option on if you want every skill at once.

## Status

- 0.5.0 (2026-11-29): the five spells and the totem shots have looks and sounds of their own (design: `dev\DESIGN.md` section 7, approved by the user). Haunt flies as a carved ancestor death-mask trailing mist, and the spirit that leaps from a haunted corpse is the same mask, smaller; Haunted enemies wear a veil with the mask's two eye-glows (before: Dim Vision's cloud). Spirit Ward: hooded ancestor shades circle the Barbarian (before: Bone Armor's bones), and a shade's axe-slash arc and rune ring land on whoever hits him. Spirit Stampede: a herd of spectral mammoths, tusks first; trampled enemies get gold runes circling the head. Spirit Snare: a violet vortex of storm spirits with howling faces and thunderstone shards in its debris. Totem Wrath: a war-drum ring of gold-red runes when cast; the Flame Totem's burst throws large coals, the Storm Totem's is a storm ring with thunderstone shards. Flame Totem shot: a tumbling cracked coal with a carved rune, the fireball's smoke and sparks behind it; Storm Totem nova: thunderstone shards in copper-violet light. Eight new sounds (cast and hit) for Haunt, its leap, the Ward and its strike, the Stampede and its trample, the Snare and Totem Wrath. How: the mask, mammoth, coal, shade and thunderstone are meshes shaped and painted in code (`dev\build_meshes.py`, models in `hd\vfx\meshes\ban`, AssetMerge rows); projectiles ride the guided arrow's mesh layer without its arrow; the states have their own overlays (overlay.txt copies + HD definitions, as Warlock Void Magic). Only the stock particle graphs are reused, every texture is drawn here. Not done, said plainly: the Stampede is mammoths only (elk and wolves would need more missile types in one fan); the Ward has no ground rune ring; the Storm Totem's nova keeps its stock timing; legacy (non-HD) graphics keep the 0.2.0 recoloured sprites and the overlays' legacy pictures are the templates'. Checked offline with ModHarness (no problems, no warnings) and mesh stills (`dev\meshes\preview`); **not seen or heard in game**. The new sound package (`dev\package\sealedaudio-ban.zip`) and PetAI 0.13.0 are staged in D2RMM's `d2rloader` folder and import at its next start.
- 0.4.0 (2026-11-28): the user's direction: this is unique magic for the Barbarian, not a summoner's kit. The five minion skills (Ghost Warband, Spirit of Madawc, Spirit of Talic, Fallen Thralls, Fallen Chieftain) became spells (Haunt, Spirit Ward, Spirit Stampede, Spirit Snare, Totem Wrath) with secondary effects through OnHit, OnKill, StrikeEvents and PetAI 0.13.0; their monsters, pet types and pet shots are gone. The two totems got bodies of their own and own legacy sprites (see Compatibility). A character with points in the removed skills keeps them in the new skill of the same cell. Checked offline with ModHarness (clean) and by posing the written model files with their own clips (`dev\bodies\*.png`, `dev\legacy\*.png`); **not seen in game**. Open: own meshes, marks and sounds for the new spells; own missile meshes for the totem shots; party-bar portraits are not needed any more (no pets).
- 0.3.1 (2026-11-28): the totems' shot skills carry `calc4`, the shot count the sentry AI reads from the monster's own skill (the totems died on their first turn).
- 0.3.0 (2026-11-19): own sounds, sealed (see Compatibility and Options). Checked offline with ModHarness with the option on and off (30 sound rows, 18 cast and 5 hit sounds in both rule sets); not heard in game.
- 0.2.1 (2026-11-19): works below Rebirth. Before, Rebirth's own "Spirit Bolt" made the mod take the Reign of the Warlock tables for already patched: no new pages in the main game, and the 22 new missiles only in the classic-rules table (which shifted HD missile looks there). Now the marker is the mod's own skilldesc key and taken names get a "<name> BAN" key. Checked offline with ModHarness; not seen in game.
- 0.1.3 (2026-11-14): template rows from the plain game (see Compatibility). Checked offline: on the plain game the output is byte for byte 0.1.2's (test mode on and off); with Frankenstein above it the new rows equal the plain game's apart from tree placement, max level and InTown. Not seen in game.

The header of `mod.js` says: checked without the game with the toolkit's `Test-D2RMod.ps1`; nothing has run in the game. Listed there as most likely to need work:

- Passives: since 0.1.1 Ancestral Wisdom, Ancestral Might, Spirit Walker and Shamanic Lore each have a state of their own (`banawpassive`, `banampassive`, `banswpassive`, `banslpassive`, copies of the stock Pierce state with no visuals). The game applies a passive's stats only while its state is on (seen with Blood Magic, 2026-11-14). Not yet seen in game.
- Energy in calcs: `stat('energy'.accr)` in damage, passive and summon calcs. A pet's or totem's own shot reads its own Energy (none), so the pets get Energy through masteries on the summoning skill instead.
- Spirit Rift: Korlic's cold fissure (Reign of the Warlock) cast by a player, in magic.
- Spirit Barrage: Madawc's charged bolt disk (Reign of the Warlock) cast by a player.
- Hex of Frailty: the Succubi's curse function used by a player.
- Totems: the Assassin sentry's behaviour in the totems' own bodies (0.4.0): whether the game draws them, plays NU / A1 / DT / DD and keeps them facing the camera is unseen. Totem Wrath needs PetAI 0.13.0 (staged in D2RMM's d2rloader folder on 2026-11-29; imports at D2RMM's next start).
- The new spells' plugin effects: Haunt's state and leap, the Ward's answer, the Stampede's stagger, the Snare's pull.
- Looks (0.2.0): the drawn effects have not been seen in game yet.
- Sounds (0.3.0): not heard in game yet. SealedAudio 1.4.0 muted every game sound; the package carries 1.4.1, which fixes that.

## For developers

- The `<stock-rows-code>` and `<stock-rows>` blocks of `mod.js` are written by the toolkit's
  `StockRows.py` (`python "D:\games\Ai assisted toolkit\Tools\DiabloII\StockRows.py" --game <game>
  <this folder>`). It runs the mod on the plain game with every option value to find the rows it
  copies; rerun it after a game patch or when a skill starts from another monster skill or missile (`--check` only reports).
- The skills are in the `SKILLS` table of `mod.js`, the totems' own skills in `MONSTER_SKILLS`, the totems in `MONSTERS`, the spells' states and hidden effect skills in `STATES` and `HIDDEN`. `dev\DESIGN.md` has the design the user approved and changed on 2026-11-28.
- Totem bodies, in order (the first step needs the GPU: one job at a time): `python dev\make_bodies_ai.py ref|mesh|fix --body flametotem,stormtotem`, `python dev\totem_body.py`, `python dev\make_totem_preset.py`, then from the toolkit's `Tools\DiabloII` `python ScaledMonster.py --preset <mod>\dev\totem_bodies.json --game <game> --out <mod>`, then `python dev\own_totem_files.py` (it also rewrites the `<assetmerge:animdata>` block of `mod.js`) and `python dev\verify_totem.py ban_flametotem` for stills. Chosen pictures: flame seed 1407, storm seed 2519, painted with CLIP only (the T5 text encoder no longer fits beside the image server's VRAM cap on the 11 GB card).
- Offline check (runs the mod script without the game and checks what it produces):

  ```
  & 'D:\games\Ai assisted toolkit\Tools\DiabloII\Test-D2RMod.ps1' -GamePath 'D:\games\Steam\steamapps\common\Diablo II Resurrected' -Mod 'D:\games\Steam\steamapps\common\Diablo II Resurrected\D2RMM Custom 2.0.2\mods\BarbarianSpiritsShaman'
  ```

  Add `-Config 'testMode=true'` to check the testing option. Pass all skill-page mods to `-Mod` together to catch page clashes.
