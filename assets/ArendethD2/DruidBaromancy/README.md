# Druid: Baromancy

Status on 2026-11-30: **0.5.1** (elemental bodies drawn on the normal layer; see below). 0.5.0: own
icons, sounds, effects and meshes. 0.4.0: weapon
blows add Momentum through the new StrikeEvents plugin while a wind buff is on. 0.3.0: Shear and
Momentum grow per stack through Weather 0.3.0's graded marks; Tempest's ring only shoves. 0.2.0
added wall and body slams through the new Baromancy plugin. Built from the Soulash 2 mod
`arendeth_baromancy` 1.5.3. The mod harness (`Test-D2RMod.ps1`) finds no problems with the own
assets on and off. **Not enabled in D2RMM and not seen or heard in game.**

## 0.5.1 (2026-11-30): elementals on the normal layer

The Air and Storm Elementals' HD bodies are drawn on the normal layer (`visibleLayers` 1), not on
the spirit layer (bit 30) alone. A normal lit body on the spirit layer alone is not drawn at all:
found 2026-11-30 with Druid: Hydromancy's Greater Water Elemental (summoned, logged as made,
invisible). Stock spirit looks keep the body on layer 1 and add only a VFX shell model on bit 30
(Spirit of Barbs, Mephisto's spirit), or have a torso material made for that layer (the Gloam). The
HD bodies are now solid; the legacy sprites stay half see-through (COF draw effect 1). Only the two
definition files under `bodies\hd\character\enemy` changed. The build cache in
`%LOCALAPPDATA%\D2RModAssets\bodies\DruidBaromancy` had been cleared; it was rebuilt the same day
(`dev\ELEMENTAL_BODIES.md` section 2, legacy sprites skipped) and reproduces every file under
`bodies\` and `dev\elemental_assetmerge.js` byte for byte. Harness-clean, not seen in game.

- Open: see-through HD elementals would need a separate shell model on bit 30 with a material made
  for it, not the body itself on that layer.

## 0.5.0 (2026-11-29): own assets

Nothing of the school borrows a stock look any more (options `ownIcons`, `ownSounds`, `ownEffects`,
all on; off = the old stock stand-ins):

- **Icons**: the Soulash mod's own ability, passive and amplifier tiles in a skill icon frame
  (`dev\build_icons.py`, Cindertusk's method), Druid sheet **75** of the IconSheets plugin
  (`drskillicon_s75`, 29 icons, 58 frames, three looks matching the Custom Icon Pack). The tiles
  follow the Soulash JSON's `image` numbers (Calm Cell = Eye of the Storm, Sky Collapse =
  Skybreaker, Uplift = Updraft, Living Gale = Become Living Gale; Unleash Momentum and Collapse
  Shear are Soulash amplifiers).
- **Sounds**: the Soulash mod's 13 sounds (`assets\sfx`), trimmed and sealed (`dev\build_audio.py`,
  signer aamt, the shared SealedAudio 1.4.1 DLL 632719ca); copy check passed for all 26 files.
  Which skill plays which clip follows the Soulash abilities (Gale Claw plays Air Slice's, Inhale
  Cyclone Grip's, Uplift Gust Push's, Heart of the Gale Eye of the Storm's, Wind Lance Needling
  Winds', Tempest Shear Nova's, Wind Veil Slipstream's; Jetstream, which has none in Soulash,
  Needling Winds'). Package `dev\sealed\sealedaudio-baromancy.zip`: drop it into D2RMM's
  `d2rloader\` folder (D2RMM closed) or these skills are silent.
- **Meshes** (`dev\build_meshes.py`, all shaped and painted in code, 12 models through
  AssetMerge): an own ribbed shear-cell funnel and a wider pressure column (front and back) with
  a spiral-ridged ground dish, written into the stock funnel's vertex layout so the twister's and
  tornado's shaders and motion still drive them; an own pressure-front sheet that curls like a
  breaking wave (for the hurricane swoosh's mesh layers); torn green and amber leaves whirled in
  the debris layers instead of bone chips; and four models flown straight from the missile
  definition: the Wind Lance (a needle of air with three helical streams), Jetstream, the
  Needling Winds needle and the storm-dark Sky Collapse bolt with violet veins.
- **Effects** (`dev\build_effects.py`, 15 looks, 14 drawn textures, EffectLooks): a single bold
  pressure crescent with broken shear lines (Air Slice and the gusts), a three-blade rake (Gale
  Claw), a burst ring (slams; amber for the Momentum burst), the fronts, cells and columns in an
  air ramp (slate, steel blue, white), the Storm Elemental's lightning in violet, and own state
  looks: Wind Veil's fine streaks, Calm Cell's broad bands, Living Gale's dense streaks with a
  ring of swept gusts at your feet, Slipstream's ring, and a **mark over every sheared
  (silver cuts) and momentum-loaded (amber arrows) enemy**. In HD the stock overlays Calm Cell and
  Living Gale used drew nothing (only `cyclonearmor_1back` has an effect), so those states were
  invisible before.
- **Bodies** (option `ownBodies`; `dev\ELEMENTAL_BODIES.md` has the design, scripts and what stays
  from stock): the Air Elemental is a vortex of pale wind bands round a bright core
  with leaves and grit orbiting it, the Storm Elemental a dark thunderhead with violet lightning
  veins over a funnel with a ring of stones. Shape, texture, rig (bones named `root`) and clips
  (idle, walk, attack, hit, death, dead) are all coded (`dev\elemental_body.py`), finished
  donor-free (`dev\own_elemental_files.py`: own definition, variant, state machine, legacy
  sprites with tokens **EV** and **ET**, monstats2 / monsounds rows from empty columns, death
  sounds from the mod's own sounds), installed under `bodies\`, AssetMerge rows at the end of
  mod.js. Kept from stock: the clay golem's behaviour row (AI NecroPet), the Granny container
  layout, the AssetMerge donor record (sandleaper1). Unseen: the walk
  lean's direction, the death sounds; `mGH` is on, so the pets flinch when struck.
- The toolkit's `EffectLooks.mesh()` takes an optional mesh-name filter now (a layer can draw
  several meshes, as the funnel's front, back and base).

Baromancy is pressure, not an element: physical cuts, knockbacks, pulls and steps through the
air, two stacks on enemies (Shear and Momentum), shear cells, a bound elemental, and Living Gale,
a wind body with powers of its own. It is page 75, behind the Druid's Elemental tab.

## 0.4.1 (2026-11-20): OnHit rules

The game image shows that missile server hit functions 11 and 23 always answer "stop, no damage"
and 17 answers "no damage" for monsters, so this mod's missiles on them dealt no damage where they
struck, and the ones meant to pass through enemies stopped at the first. The mod now writes rules
for the **OnHit** D2RLoader plugin (`<game>\mods\OnHit`, 0.2.0+; `d2rloader\onhit\hits.txt`):
12 missiles, 12 deal their damage again, 10 fly on through enemies: `brmairslice` (damage + pass), `brmzephyrgust` (damage + pass), `brmgustfront` (damage + pass), `brmveilgust` (damage), `brmwindlance` (damage + pass), `brmtempestfront` (damage + pass), `brmskybolt` (damage), `brmgaleclaw` (damage + pass), `brmjet` (damage + pass), `brmnovafront` (damage + pass), `brmneedle` (damage + pass), `brmelemgust` (damage + pass).
The row's own hit function still runs first (marks, curses, sub-missiles as before). A rule is only
written where the row has hit 11/17/23 in that install and no other mod covers it. Without the plugin
nothing changes; option `onHit` (default on) leaves the rules out. Not seen in game.

## Needs

| Piece | Why |
|---|---|
| SkillTab4 plugin 0.11.0+ (0.13.0 to scroll by drag, keys, wheel) | page 75; columns 4-9 scroll into view |
| Weather plugin 0.3.0 (zip dropped in D2RMM by the Acid Magic session 2026-11-20, import pending) | routine 172 (Mark) counts Shear and Momentum as graded marks and makes the bursts; routine 186 (Harvest) is Wind Lance's and Sky Collapse's finisher. With 0.2.0 the stacks count and burst but the marks never land (0.2.0 has no carrier); without Weather the skills only strike. 26 rules; 205 of the plugin's 256 with every Weather mod on. |
| Baromancy plugin 0.1.0 (`<game>\mods\Baromancy`; zip dropped in D2RMM's `d2rloader\` 2026-11-20, import + enable pending) | wall and body slams: an enemy that a gust knocks into a wall, an object or another enemy takes a slam (damage and a 0.6 s stun; +12% per level of Pressure Mastery), at most once a second. Without it the gusts only knock back. |
| StrikeEvents plugin 0.1.0 (`<game>\mods\StrikeEvents`; zip dropped in D2RMM's `d2rloader\` 2026-11-20, import + enable pending) | weapon blows add Momentum: Wind Veil, Slipstream and Living Gale listen to `domeleedamage` with the plugin's event function 41, which leaves the one-frame relay `brmflowrelay` on what the blow struck; its Weather rule (skill `brmflowskill`) adds 1 Momentum there, only while Aerodynamic Flow is learned (the rule's gate). Without the plugin the buffs' event is not registered and nothing happens. |
| PetAI plugin (optional) | the elementals' gust and lightning |
| IconSheets plugin (optional) | the own icons (sheet 75); without it the skills show stock Druid icons |
| AssetMerge plugin (optional) | the own meshes; without it they are not in the game's model index and do not draw |
| `dev\sealed\sealedaudio-baromancy.zip` imported, SealedAudio enabled | the own sounds; without it those skills are silent (turn `ownSounds` off) |
| Skill Limits plugin 0.2.0+ | only when the Druid ends up with more than 255 class skills (with every Druid page mod on he has 265) or a skill row past 511 |

Use a new Druid.

## The stacks

| Stack | Soulash | Here |
|---|---|---|
| Shear | 5 stacks, 4 turns, slower per stack | up to 5, 4 s since the last; **per stack** 6% slower movement and 3% slower attacks (30% / 15% at 5). At 5 with **Collapse Shear** learned: a burst that leaves everything around it Bleeding. Spent by **Sky Collapse**. |
| Momentum | 6 stacks, 8 turns, -1 willpower per stack | up to 6, 8 s since the last; **per stack** -3% physical and magic resistance (-18% at 6). At 6 with **Unleash Momentum** learned: a burst that strikes and hurls back. Spent by **Wind Lance**. |

How the per-stack strength works (Weather 0.3.0 "graded" marks): every hit adds its stacks, then
the plugin makes a one-frame carrier missile (`brmcarrier`) on the enemy that runs the mark skill
at level = its stacks. Without the burst passive a full stack stays at its cap. After a burst the
stacks restart at 0, but the strong mark keeps running until it times out (the game refuses the
same mark at a lower level), then the count builds it up again.

Bleeding is life drained per second (negative life regeneration), Vulnerable is physical resistance
and defense down, fear is the game's own Terror state.

## Skills

Columns 1-3 (own picture `brmskilltree`): the school. Human shape only unless noted.

| Skill | Cell, level | What it does | Engine pieces |
|---|---|---|---|
| Air Slice | 1,2 / 1 | short blade through a line; Bleeding, 1 Shear, 1 Momentum | passing missile, hit 23 -> Mark |
| Zephyr Step | 2,1 / 6 | step to the cursor; a ring of 8 gusts bursts where you arrive: knockback, 1 Momentum. Either shape. 2 s delay | teleport routine 27 plus the row's own missile (launched after the routine), expiry ring (hit 29) |
| Gust Push | 2,2 / 6 | slow wide front that strikes again every 4 frames, so it carries enemies along; 1 Shear | passing missile with NextHit / NextDelay and knockback |
| Cyclone Grip | 3,2 / 12 | a hook at the cursor drags everything near it to its centre; 1 Shear | placed (28) still missile on movement 39 with the pull result flag (0x40), hit 23 at expiry |
| Wind Veil | 3,3 / 12 | physical resistance, defense against missiles, run speed; a missile that strikes you is answered by a gust that hurls its sender back and shears it. Either shape | self buff 18 with the hit-by-missile event |
| Wind Lance | 4,1 / 18 | lance through a line, Bleeding. **Momentum finisher**: every enemy near you with Momentum takes one spike per 2 stacks (up to 3) | routine 186 plus the row's own missile |
| Mini Tornado | 4,2 / 18 | eight shear cells drift out from the cursor for 6 s and more; they cut what they touch and shear everything near them every half second | expiry ring of slow missiles on movement 14 (runs Mark as they go) |
| Summon Air Elemental | 4,3 / 18 | one elemental; lightning touch, gusts that knock back and shear | Druid summon 119, own monster and pet type |
| Tempest | 5,2 / 24 | pressure collapse at the cursor: drags enemies in and strikes them, then a ring of 16 fronts hurls them out (only a light shove each, since a pulled enemy stands where all 16 start); 2 Shear, Terror | movement 39 pull with the damage, expiry ring (hit 29) of fronts with `brmshoveskill`'s damage |
| Calm Cell | 5,3 / 24 | 4 s and more of heavy resistances (physical, magic, fire, cold, lightning, missiles) and a ring that shoves everything away. Either shape. 20 s delay | self buff 18 plus the row's own missile |
| Sky Collapse | 6,1 / 30 | a bolt that leaves its target Vulnerable. **Shear finisher**: every sheared enemy near you takes one implosion per stack (up to 5), each also leaving it Vulnerable | routine 186 plus the row's own missile; implosions on movement 14 |
| Living Gale | 6,2 / 30 | 25 s and more as a wind body: run speed, cast rate, physical and lightning resistance. Closes human-shape skills, opens the kit. 30 s delay | self buff 18 whose state has `restrict` (as the wolf's and bear's), kit skills with `restrict` 2 + `State1` |
| Summon Storm Elemental | 6,3 / 30 | replaces the Air Elemental with a storm that throws lightning | same pet type, own monster |

Columns 4-6: the Living Gale's kit (level 30, needs Living Gale, usable only in the form).

| Skill | Cell | What it does |
|---|---|---|
| Gale Claw | 1,4 | wide short claw: knockback, Bleeding, 1 Shear (a left-button skill) |
| Jetstream | 1,5 | long jet through a line: 2 Momentum |
| Inhale | 1,6 | drags every enemy around you into you; 1 Shear |
| Shear Nova | 2,4 | ring of 16 fronts: knockback, Bleeding, 2 Shear |
| Needling Winds | 2,5 | ten needles sprayed in a sweeping arc (movement 15), each passing through; 1 Shear |
| Uplift | 2,6 | column at the cursor that hurls away everyone in it; 1 Shear |
| Slipstream | 3,4 | attack speed, run speed, defense against missiles |
| Heart of the Gale | 3,5 | a storm cell where you stand: 2 s of holding fast and shearing, then it breaks |

Columns 7-9: passives.

| Skill | Cell, level | What it gives |
|---|---|---|
| Aerodynamic Flow | 1,7 / 1 | run speed, slower stamina drain; with the StrikeEvents plugin, weapon blows add 1 Momentum while Wind Veil, Slipstream or Living Gale is on (a passive cannot listen to events in D2R: no `passiveevent` column, so the buffs listen and this passive is the gate) |
| Gale Instinct | 1,8 / 6 | cast rate |
| Stormborn Reflexes | 1,9 / 6 | defense, hit recovery, block |
| Unleash Momentum | 2,7 / 12 | the burst at 6 Momentum (+10% burst damage per level); stamina recovery |
| Pressure Mastery | 2,8 / 18 | weapon blows knock back; both bursts +8% damage per level |
| Shear Barrier | 2,9 / 18 | physical resistance |
| Collapse Shear | 3,7 / 24 | the burst at 5 Shear (+10% per level); maximum mana |
| Baromancy Mastery | 3,8 / 30 | all attributes |

## From Soulash

| Soulash | Here |
|---|---|
| 13 school abilities | the 13 skills of columns 1-3, same order of unlocking |
| 9 Living Gale abilities | 8 kit skills; Draft Step is left out (Zephyr Step works in both shapes) |
| Eye of the Storm, Skybreaker, Updraft | renamed Calm Cell, Sky Collapse, Uplift: other installed pages own those names |
| 14 passives | 8 passives; dodge, extra attack and the per-stack bonuses have no stat here and are folded into what the tables can do |
| Unleash Momentum, Collapse Shear (amplifiers) | passives that unlock the bursts at full stacks |
| the other 14 amplifiers (reach, pierce, duration, collision damage) | not built; they belong on Skill Modifiers nodes |
| knockback collision damage (walls, bodies), scaling with Magic Power | the Baromancy plugin: the gusts of Zephyr Step, Gust Push, Wind Veil, Tempest, Calm Cell, Gale Claw, Shear Nova and the Air Elemental slam what they knock into a wall or a body. It scales with the skill's level and Pressure Mastery, not with a share of the hit |
| Shear Cells as summons with Inhale, Cyclone Grip and Gale Claw | drifting missiles that cut and shear |
| Magic Power scaling | skill levels and synergies |
| Gale Collegium, Book of Baromancy, Shear Savant, Howling Barrens | not carried over |

## Waits for a plugin

- Collision damage for the still blasts that knock back (Uplift, the Momentum burst): the
  Baromancy plugin only watches moving gusts.
- Weapon blows add Momentum only while a wind buff is on, not always as in Soulash: passives cannot
  carry events in D2R. Always-on would need a plugin that registers the event on every player who
  has the passive.
- A real air body for the Living Gale (the player's form). `dev\ELEMENTAL_BODIES.md` section 5:
  a `disguise` state with `gfxtype 1` / `gfxclass` (routine 116, as Werewolf) looks possible with
  tables alone; untested.

## Options

`formLocksSkills` (on): the form closes human-shape skills. `weatherRules` (on), `wallSlams` (on), `weaponMomentum` (on), `petTactics`
(on), `ownIcons` (on), `ownEffects` (on), `ownBodies` (on), `ownSounds` (on), `plusSkillScaling` (on), `onHit` (on),
`testMode` (off: every skill at level 1, no prerequisites).

## To check in game

1. The Baromancy tab shows for a Druid; columns 4-9 scroll into view.
2. Air Slice: enemies slow down (Shear) and lose life for 4 s (Bleeding); `d2rloader\logs\weather.log` shows `mark:` lines.
3. Zephyr Step: the gusts burst where you arrive, not where you left.
4. Gust Push carries an enemy along; Cyclone Grip, Tempest and Inhale drag enemies (bosses and anything without a knockback animation stay put).
5. With Unleash Momentum learned, a sixth Momentum bursts; with Collapse Shear, a fifth Shear. Without them the stacks only fill.
6. Wind Lance and Sky Collapse strike enemies that carry stacks and do nothing more than their own missile when none do.
7. Living Gale: the school's spells grey out, the kit lights up, and both swap back when it ends.
8. With StrikeEvents, Aerodynamic Flow learned and Wind Veil up: strike an enemy with a weapon; it gains Momentum (lower resistances), and `d2rloader\logs\strikeevents.log` shows `run: event 5 of skill ...` lines.
9. With the Baromancy plugin: Gust Push an enemy into a wall, or one enemy into another; it takes the slam and is stunned for a moment, and `d2rloader\logs\baromancy.log` shows `slam:` lines (`open:` for a knockback with nothing behind it).
10. The elementals follow, fight, and (with PetAI) use their attacks; the Storm Elemental replaces the Air Elemental.
11. Own looks: the funnels and fronts show their own shape (ribbed cell, wave-curl front) and the air colours,
    leaves whirl round the cells, the lances fly as models at chest height and point along their flight,
    Calm Cell and Living Gale are visible on you, and sheared / momentum-loaded enemies carry their mark.
    A missing mesh (AssetMerge not loaded) shows as nothing where a funnel or lance should be.
12. Own icons on the page, the skill bar and the skill menu (IconSheets); own sounds on cast (SealedAudio).

Least certain: whether a `restrict` state without a body change closes and opens skills the way
the wolf's does; the pull (movement 39 outside the Abyss's own row); the start direction of the
Needling Winds arc; whether stacks at the cap wait or are spent when the burst passive is missing;
the own elemental bodies under the clay golem's pet AI (NecroPet leaves Skill1 empty).

## Files

`mod.js` (the table engine is Earth Magic's; the stock rows block is written by the toolkit's
`StockRows.py`, rerun it when a template changes), `dev\brm_skill_page.json` (the page picture's
cells and arrows, drawn with `SkillTreeArt.py draw --class dr --name brmskilltree`).
Assets, in this order: `dev\build_icons.py` (-> `icons\<look>\...`, `dev\icons_sheet.png`),
`dev\build_audio.py` (-> `dev\sealed\`, the `<sounds-manifest>` block; `--seal-only` repacks),
`dev\build_meshes.py` (-> `hd\vfx\meshes\brm\`, `model_index.json`, `dev\meshes\preview\`; then
`python AssetMerge.py models --mod <this folder>` for the `<assetmerge:models>` block),
`dev\build_effects.py` (-> `effect_art\`, `effect_recipes\`, `hd\vfx\particles\brm\`,
`hd\vfx\textures\brm\`, the `<authored-manifest>` block), then `StockRows.py` and the harness.
