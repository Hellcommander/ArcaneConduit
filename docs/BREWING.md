# Arcane Brewing — dynamic potions and poisons

Status 2026-12-07: step 1 built and staged (DLL, ArcaneConduit_Brewing.esm, Brewing.json,
bridge/controller .pex, Brewing mode in the F7 view). Nothing is verified in game yet.

Skyrim-style alchemy for Arcane Conduit: 2–4 reagents in, the traits they
share come out as one potion or poison whose strength scales with skill and
reagent quality. Works with Lost Art of Alchemy (`poisons.esm`) when it is
loaded and degrades to Arcane-only traits when it is not.

## Influences and what changed from them

| Source | Taken | Changed / improved |
|---|---|---|
| Skyrim alchemy (UESP) | 4 traits per reagent, shared traits brew, strongest effect decides potion vs poison, failed pairs greyed, discovery | Up to 4 reagents (Skyrim: 3). Preview hides undiscovered effects (Skyrim's Purity preview misleads). Purity is an optional toggle with a 15% strength cost instead of an all-or-nothing perk. Harvest skill reveals traits instead of the low-value Experimenter perk. No potion spam (toxicity). |
| CACO (Nexus 19924) | No instant restores, restores don't stack, trait order = potency, rarer reagents stronger, Potion/Draught/Elixir naming and 0.3/0.4/0.5 weight | Over-time effects keep a fixed duration so stronger brews restore faster. |
| Chasing the Dragon (Nexus 23019) | Toxicity soft cap, overdose stops regen, poison resistance cuts toxicity, half-life decay, addiction with withdrawal stages and relief by dosing | Addiction comes from what the brew is made of (substance classes per reagent, nothing at zero) instead of potion value; tolerance weakens repeat doses; vanilla Addichrone cures. |

## Rules this follows

- `poisons.esm` is never edited and never a master. Its forms are found by
  EditorID at runtime (same as `AlchemyBind.json` / `arc_alchemybridge`).
- Brewing data lives in the Arcane Conduit plugin, the DLL and INI/JSON.
  Builds stage only; nothing is installed by the build.
- The UI is a **Brewing** mode inside the existing F7 Spell Grid view
  (`OSFUI/views/arendeth.arcane-conduit/grid`), not a new view.

## Reagents and traits

A reagent is any inventory form listed in `Brewing.json` (`reagents`). Each has
1–4 traits, in order; a trait's slot (1st..4th) only matters for discovery.

- Lost Art of Alchemy reagents: its 30 `ResOrg*_Natural` resources.
- Arcane Conduit reagents: exotic materials (mist, plasma, ember, oil,
  prismatic solvent, …) by EditorID.
- Vanilla organic resources can be listed too (by EditorID).

Lost Art of Alchemy reagents in the catalog are its resource *families*
(`ResOrg*_Natural`). The builder expands each family into its carryable
parts (`OrgRareHallucinogen_Leaf`, `_Gland`, ...: 265 items), all with the
family's traits but rotated per part.

Discovery: a trait shows as `???` until the player brews with it (Starfield
cannot eat these items, so there is no eat-to-learn). Known traits are saved
per save.

## Adding reagents from another mod

Built 2026-12-10, staged, not run in game yet. No master and no patch is
needed either way; forms are found by EditorID.

**1. Drop-in file.** Put a `.json` file in
`Data/SFSE/Plugins/ArcaneConduit/Brewing/`. Files are read in file-name order
after `Brewing.json`; comments are allowed.

```json
{
  "requires": "MyPlants.esm",
  "substances": { "spore": { "name": "Spore Haze", "withdrawal": "delay", "severity": 1.0 } },
  "traits": {
    "MyPlants_NightSight": { "name": "Night Sight", "kind": "potion",
                             "mgef": "MyPlants_MGEF_NightSight", "mag": 20, "dur": 120 }
  },
  "rarity": { "Mythic": 1.8 },
  "reagents": [
    { "edid": "MyPlants_Gloomcap", "rarity": "Rare",
      "traits": ["MyPlants_NightSight", "RestoreEssence"],
      "addiction": { "spore": 0.2 } }
  ]
}
```

- `requires` (optional): plugin file name; the whole file is skipped when it
  is not loaded. Entries can also carry their own `requires`.
- Entries use the same fields as `Brewing.json`. An entry with an id (or
  reagent `edid`) that already exists replaces the earlier one, so a file can
  also re-balance a base trait or give a base reagent other traits.
- A reagent must be a MISC item. A new trait needs an engine effect (`mgef`);
  the arcane traits are fixed in the DLL, but any reagent may list them.
- `slots`, `settings` and `perks` are read from `Brewing.json` only.
- The log (`[Brewing] <file>: N entries added, M replaced`) shows what was
  taken; unknown trait ids on a reagent are warned about.

**2. From a script** (`arc_conduitbridge`, global natives):

```papyrus
arc_conduitbridge.RegisterBrewSubstance("spore", "Spore Haze", "delay", 1.0)
arc_conduitbridge.RegisterBrewTrait("MyPlants_NightSight", "Night Sight", false, "MyPlants_MGEF_NightSight", 20.0, 120.0, false)
arc_conduitbridge.RegisterBrewReagent("MyPlants_Gloomcap", "Rare", "MyPlants_NightSight,RestoreEssence", "spore:0.2")
```

Register substances and traits before the reagents that use them. Each call
applies at once and is kept in
`%LOCALAPPDATA%\ArcaneConduit\Brewing\registered.json`, which is read back
after the drop-in files on the next start. That is why one call is enough: a
saved brew that uses a registered trait must resolve at load, before any
script runs. Calling again replaces the entry. A script cannot replace a
built-in arcane trait. Deleting `registered.json` forgets all script entries.

Use trait ids with your mod's prefix so two mods do not replace each other.

## Traits → effects

`Brewing.json` (`traits`) maps each trait id to:

| field | meaning |
|---|---|
| `kind` | `potion` (good) or `poison` (bad) |
| `arcane` | handled by the DLL on use (Essence restore, regen, max, overcast, heat vent, school boost) — no MGEF needed |
| `mgef` | engine effect EditorID for potions (e.g. LAoA `MED_FortifyHealth`) |
| `contact` / `ranged` | poison effect EditorIDs for coatings / ranged (LAoA `PSN_*_Contact`, `PSN_*_Ranged`) |
| `mag`, `dur` | base magnitude and duration |
| `over_time` | `mag` is a total spread evenly over `dur` (Restore Essence/Health/Oxygen, Vent Heat, Heat Surge, Burn Oxygen). Arcane ones tick in the DLL each frame; engine ones get `mag/dur` per second on the potion. Duration stays fixed, so a stronger brew restores faster. |
| `requires` | plugin that must be loaded (`poisons.esm`); trait is hidden otherwise |

Arcane traits (built in): `RestoreEssence`, `RegenEssence`, `FortifyEssence`,
`QuickenEssence` (shorter refill pause), `Overcast` (cheaper O2 overcast),
`VentHeat`, `School:<Name>`. Drawbacks: `BurnOxygen`, `HeatSurge`, `StallEssence`.

**Corruption Stabiliser** (`StabilizeCorruption`): mix a Cryo Core Stabilizer,
Focus Crystal or Resonance Tuner with either of the other two. The new trait
has a base total of 100 corruption units over 20 seconds, adjusted by the
normal brew potency, rank, skill and tolerance rules. While active it blocks
new Repair corruption (including contagion) and accelerates decay of the
building pool. Its ticks purge the pool first, then undelivered DOT; they
do not heal HP or undo damage already taken. Repeat doses use the existing
non-stacking buff rule; remaining duration is restored by Brewing after load.
These are three previously unused MISC reagents, so existing discovery slots
and ingredient recipes do not change. No Lost Art of Alchemy dependency.
The display effect is allocated at object ID `0x80A` in
`ArcaneConduit_Brewing.esm`; IDs `0x801–0x809` are unchanged. Future arcane
traits must receive an explicit unused ID in the builder's append-only registry.

## Mixing

1. Pick 2–4 different reagents (two required).
2. A trait goes in the brew if at least two picked reagents carry it.
3. No shared trait → no brew (reagents are not used up); the pair is
   remembered and dimmed in the list.
4. Strongest trait decides the type: `poison` → weapon coating, else a potion
   you drink. Effects of the other kind ride along as side effects unless
   **Purify** is on (unlocked at skill rank `purify_min_rank`; strips them for
   `purify_cost` strength).
5. At most 3 effects (4 with the mixer perk), strongest first.
6. Names: 1 effect Potion/Poison, 2 Draught/Venom, 3+ Elixir/Toxin, plus a
   grade I–V; weight 0.3/0.4/0.5 by effect count.
7. The preview names only effects discovered on a picked reagent; the rest
   read "Unknown effect" until brewed.

## Strength

```
potency = mean over carrying reagents of (rarity x position[1, .85, .75, .65])
mag = base_mag * potency * skill * perks * rank
dur = base_dur * potency * skill   (over-time traits keep base_dur)
```

- quality: mean of the picked reagents' rarity (Common 1.0 … Unique 1.6).
- skill and perks: see **Perk synergy** below.
- rank: Conduit rank, arcane traits only.

## Perk synergy

Perk ranks are read from the player's perk list by EditorID (same method as
ShipWeaponPowers `GetStarbornRank`). Lost Art of Alchemy perks are used when
`poisons.esm` is loaded; otherwise the vanilla skills stand in.

| role | with Lost Art of Alchemy | vanilla fallback |
|---|---|---|
| skill (all brews) | better of `Skill_Alchemy` and `Skill_Medicine` | `Skill_Medicine` |
| potion strength | `MAG_PotionBonus`, `MAG_PotentPoultices` | `Skill_Medicine` |
| poison / dose strength | `MAG_PoisonBonus`, `Background_Toxicologist` | `Skill_Chemistry` |
| extra effect slot / mixing | `MAG_ElixerMixer` (4th effect) | `Skill_Chemistry` rank 3+ |
| mind effects (calm, fear, rage, control) | `MAG_MindEffectBonuses` | — |
| trait reveal (1 per rank) | `Background_Herbalist` | `Skill_Botany` |
| toxicity resistance (25% per rank) | `TRAIT_SnakeBlood` | — |

Skill is the better single skill, not a sum. Every other row is a multiplier
`1 + perk_scale * rank` (Brewing.json `settings`).

## Toxicity (drinking)

- Each drink adds `tox_per_value x sum(trait value x strength)`, cut by the
  resistance row. Toxicity halves every `tox_half_life` s (120).
- At `tox_max` (100) you are overdosed: no Essence refill until it drops
  below, and a drink taken while overdosed loses its arcane part (engine
  effects still apply; the engine runs them first).
- Weapon coatings (poisons) add no toxicity.

## Addiction (from what it is made of)

- `substances` in Brewing.json: comfort habit, stimulant, sedative,
  analgesic, hallucinogen, essence craving; each with a withdrawal kind
  (`regen`, `delay`, `max`, `overcast`) and a severity.
- Each reagent lists its substances with a potency (e.g. Rare Analgesic 0.65,
  Mana Crystal essence 0.35, nutrients comfort 0.06). A reagent with none gets
  comfort at `default_habit` (0.03): nothing is entirely non-addictive.
- A brew's habits = mean potency of its reagents x brew strength.
- Per drink, per substance: chance `potency x addiction_scale x (1 +
  dependence)` to deepen dependence; the dose holds off withdrawal
  `satisfy_seconds x (0.5 + potency)` and adds tolerance, which weakens that
  substance's arcane effects (up to `tolerance_max`).
- Withdrawal: 3 stages of `stage_seconds`; penalty per stage x severity —
  regen -10% refill, delay +25% refill pause, max -8 Essence, overcast +25%
  oxygen. Staying clean `recover_seconds` at stage 3 sheds half the
  dependence. Any dose of that substance resets withdrawal. Vanilla
  `Aid_Addichrone` cures all dependence (tolerance stays).
- The preview shows each substance's chance for this drink; the Body card
  shows dependence, withdrawal stage and tolerance.
LAoA's `BaseMed_Mag` / `BasePSN_Mag` / `BasePSN_Dur` globals are only logged
at load for now; they multiply nothing until their scale is checked in game.

## Spell doses (Conduit coatings)

A third brew type beside potions and poisons: a **dose** is applied to the
Conduit like a weapon poison and changes the next N spells cast, as if the
spell itself were dosed.

- A brew becomes a dose when its strongest trait is a `dose` trait.
- Applied from the Brewing screen or by using the item with the Conduit
  equipped. One dose at a time; a new one replaces the old.
- Charges: `uDoseCharges` base × poison/dose perk multiplier.
- What a dose does (DLL, per cast, through the same compiled-spell path the
  rune grid uses, so no new spell records):

| dose trait | effect on the cast |
|---|---|
| `Dose:Element:<Name>` | adds an element (Fire, Frost, Shock, …) as if socketed |
| `Dose:Amplify` | damage / magnitude × (1 + mag) |
| `Dose:Linger` | longer form life / DoT |
| `Dose:Volatile` | bigger radius, more heat |
| `Dose:Thrift` | lower Essence cost |
| `Dose:Venom` | the spell's hits also apply a poison effect (LAoA `PSN_*_Contact`, or our own) |
| `Dose:Siphon` | part of the damage dealt returns as Essence |
| drawbacks | `Dose:Unstable` (misfire chance), `Dose:Hungry` (more Essence) |

- `Dose:Venom` is where poisons and spells meet: the venom's strength uses
  the poison/dose row of the perk table.
- Read-out: the Spell Grid summary shows the active dose and charges left.

## Items: blank brew slots

`ArcaneConduit_Brewing.esm` (small master, Starfield.esm only; built by
`tools/build_brewing_plugin.py --stage`) ships 48 `Arc_Brew_Potion_NN`
(medicine) and 16 `Arc_Brew_Poison_NN` blanks cloned from `Aid_Craft_SnakeOil`
(model, keywords, sounds), each with 4 EffectItems on the hidden
`Arc_MGEF_Brew_Null`, plus one visible display MGEF per arcane trait
(`Arc_MGEF_Brew_<Trait>`, script archetype; the DLL applies the effect).

On brew the DLL picks a slot (same recipe already in a slot → reuse it,
so stacks merge; else a slot with zero copies in the player's inventory and
in their ship cargo), then rewrites at runtime:

- name (`TESFullName`) — e.g. "Draught of Restore Essence (Strong)"
- each `EffectItem`: `effectSetting`, `data.magnitude`, `data.duration`
  (CommonLibSF `RE::EffectItem`, `MagicItem::listOfEffects` +0x120)

Recipes per slot are saved to the per-save sidecar
(`%LOCALAPPDATA%\ArcaneConduit\Saves\{player}\brewing_live.json`, copied to
`{save}.brewing.json` on each save, same scheme as the Templates session
files) and re-applied on every load.

Limit: 64 distinct brews existing at once. Unproven: whether the engine
caches potion effects anywhere we do not rewrite (to check in game).

## Using brews

- Potions: drinking is normal engine use. Engine effects come from the rewritten
  slot. Arcane traits are applied by the DLL on TESEquipEvent for the slot's
  ALCH (unverified that drinking fires it in Starfield).
- Cooldown ("conduit saturation"): `cooldown_base + cooldown_per_value *
  sum(arcane trait value * strength)` (Brewing.json `settings`). Drinking a
  brew during saturation: its arcane part fizzles with a HUD message; engine
  effects (health, poisons) still apply because the engine already ran them.
- Poisons: coat the Conduit / a gun for N shots (step 3, reuses LAoA's contact
  and ranged effects), or throw (LAoA grenade path).
- Later (step 4): load-vial gun animation for Essence brews.

## UI: Brewing mode in the F7 Spell Grid screen

- A mode switch in the header: **Spell Grid | Brewing**.
- Brewing mode replaces the board with three reagent sockets and the
  palette with the reagent list (owned counts, known traits, `???`).
- Live preview of the result (type, effects, strength, cooldown).
- **Brew** button; count field for brewing several at once.
- Data in: `brewAvailable`, `brewReagents` (carried reagents only, max 120),
  `brewPicks`, `brewPreview`, `brewStatus`, `brewResult`. Actions out:
  `brewRefresh`, `brewPick`, `brewClear`, `brew` — handled by
  `arc_conduitcontroller`, which calls `arc_conduitbridge` natives (VmBridge).

## Build order

1. Brewing core (DLL), `Brewing.json`, slot records, natives + controller
   actions, Brewing mode UI. **Built 2026-12-07, untested in game.**
2. LAoA effects/globals/perks hooked in (trait table entries with `requires`).
3. Spell doses on the Conduit, then poison coatings for guns.
4. Load-vial gun animation.

## Files

- `ArcaneConduit/assets/Brewing.json` — catalog source (traits, reagents, perks, settings)
- `ArcaneConduit/tools/build_brewing_plugin.py` — ESM + staged catalog
- `SFCoreFixes/plugins/ArcaneConduit/src/Brewing.{h,cpp}` — mixing, slots, sidecar, buffs
- `Essence.cpp` — RegenMult / RegenDelayMult / MaxBonus / OvercastMult hooks
- `arc_conduitbridge.psc` (natives), `arc_conduitcontroller.psc` (`PublishBrewing`, `brew*` actions)
- `UI/.../grid/index.html`, `brew.js`, `style.css` — Brewing mode
- Sidecar: `%LOCALAPPDATA%\ArcaneConduit\Saves\{player}\brewing_live.json` and `{save}.brewing.json`

## Later (from the reference mods)

- Distil weaker brews into stronger ones (CACO).
- Grenades from poisons (LAoA already has the grenade path), long-lasting coatings.
- Visual toxicity cue above 50% (Chasing the Dragon's green blur).
- A drink animation: no vanilla Starfield IDLE for drinking or consuming was
  found (searched Starfield.esm IDLE EditorIDs), so it needs an authored clip,
  like the load-vial Conduit clip in step 4.
- Different bottle models for potions vs poisons (all slots clone Aid_Craft_SnakeOil now).

## Open / unverified

- Drop-in folder and `RegisterBrew*` calls: compiled and staged 2026-12-10,
  never loaded in game. The register calls change the catalog from the Papyrus
  thread like the other brew natives; not checked against a brew in progress.
- Runtime edit of ALCH effects, name and weight on 1.16.244 (layout from CommonLibSF).
- Perk-rank reading for `Skill_*` perks (`currentRank` semantics unverified).
- Whether the inventory menu shows the rewritten name without a reload.
- Whether drinking a potion fires TESEquipEvent.
- What a poison-flagged ALCH does when used in Starfield (poison slots brew,
  but applying them is step 3).
- Slot reuse when all 64 are used only checks the player's inventory; copies
  in containers or ship cargo would change to the new brew.

## Bomb stacks in custom spells

In the spell designer, select **Alchemy / bomb stack**, choose a carried
item and pick a throw. Use this as a standalone form. The recipe stores a
weapon editor ID and throw style. Brewing checks the actual inventory again
at cast time. Crafting, buying and looting the same item give identical costs.
Reopen the grid after inventory changes. A missing stack stays selected.

| Bomb tier | Direct | High arc | Salvo of three | Single rank | Salvo rank |
|---|---:|---:|---:|---:|---:|
| 1 | 8 | 12 | 44 | I | III |
| 2 | 20 | 24 | 80 | II | IV |
| 3 | 40 | 44 | 140 | III | V |
| 4 | 68 | 72 | 224 | IV | V |
| 5 | 104 | 108 | 332 | V | V |

Prices are base essence before character discounts. Direct and high arc use
one bomb. Salvos require all three up front and launch 0.18 seconds apart.
The DLL computes price and minimum Conduit rank from the catalog. The
designer cannot supply a cheaper cost or add extra effect layers.

The current implementation checks a 2-45 m path toward a hostile in the
same cell, draws a simulated trajectory and requests the indexed EXPL at
the target. Mines use their explosion on impact. Physical bounce, arming,
fuses, projectile scripts and item instance modifiers are outside this path.
Lost targets and rejected dispatches return the undelivered items when the
caster is available. Pending throws do not persist across a reload.

### Adding another pack

Use tools/index_bombs.py with masters first, followed by the mod plugins
in load order and -o pointing to a new JSON file. Review the results for
scripted devices sharing the grenade slot. The index follows weapon,
projectile and explosion records and can follow an ammo link. Damage,
radius and known alchemy tiers estimate strength. Review script-heavy
payloads manually. For example a later Brewing/ZMyBombs.json can specify

~~~json
{"requires":"MyBombs.esm","bombs":{"MyBomb":["MyBombExplosion",4]}}
~~~

Install under Data/SFSE/Plugins/ArcaneConduit/Brewing beside BombIndex.json.
The base index was generated from Starfield, Shattered Space, poisons,
cryomancer_z, robotengineer and the three MadScience bomb plugins.
Only carried weapons with resolvable explosion records appear.
