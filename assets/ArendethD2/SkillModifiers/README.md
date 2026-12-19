# Skill Modifiers (D2RMM mod) 0.6.1

## 0.6.1 (2026-11-29): right-click picker, no nodes

- Modifiers are picked by **right-clicking the skill on the tree** (needs SkillModifiers 0.8.0+
  and SkillTab4 0.16.0+). Alt+click / Alt+Shift+click still cycle the choices.
- No modifier nodes on the pages any more: no node skilldesc rows, no node strings, and page 70
  "Nova Modifiers" is gone (it only showed the Frost Nova nodes). Every modifier stays, with the
  same name, desc and behaviour in modifiers.txt.
- Modifier rows are now **classless** hidden rows (no charclass, no skilldesc); row names are
  unchanged, so picks kept in `<character>.skillmods` still match. Each class is back to its 30
  stock class skills (before: up to 94). The plugin's "inside" save mode cannot keep classless
  modifiers; keep `modifiers_in_saves = "beside"` (its default). The option "Skills per class a
  save can hold" no longer does anything.
- ModHarness: no problems, warnings 676 -> 58 (the hidden-class-rows-past-511 warnings are gone);
  all options off gives the same output as 0.6.0. `testerify.js` now checks the rows are
  classless. Not seen in game.

The table half of the **SkillModifiers** D2RLoader plugin (source, every detail and the in-game
test plan: `<game>\mods\SkillModifiers\README.md`).

- Makes `global\excel[\base]\d2rloader\skillmodifiers\modifiers.txt` (header only), so other mods
  can append their modifier rows (see the plugin README for the columns and a snippet).
- Option **Example: Frost Nova modifiers** (on): three Frost Nova modifier rows (Enhanced Frost Nova automatic at 5 points; a choice between Ice Shards, where
  the nova itself deals 25% less, and Frostbite, where its chill lasts half as long) plus the hidden
  routine row `FN Ice Shards Spray`.
- **Stock skill modifiers**, one option per class (all on), the expansion's Warlock included:
  **113 skills, 291 choices**. Each skill gets **Enhanced** (automatic at 5 hard points) and a
  **choice of two to four** (right-click the skill on the tree to pick them, or Alt+click it to go
  through them).

## A choice is a trade (0.4.0)

No choice is a plain buff. Each one changes the skill and takes something from the same skill:
more missiles that hit softer, a wider curse that ends sooner, one element at the cost of the
others, an extra action paid for with the skill's damage. The numbers are in each modifier's desc (shown in the
right-click picker) and in the table below.

What a choice can change (`STOCK_SETS` in mod.js):
- `dmg`: percent of the skill's whole damage, synergies included (`EDmgSymPerCalc`, `DmgSymPerCalc`);
- `calc`: one of the skill's calc columns. Only columns the game's own table describes are used
  (`*calc<n> desc`, `*Param<n> Description`): missile count, radius, duration, stun length, ...;
- `statScale`: the stats the skill's state (or its summon) already gives, stronger or weaker;
- `stats`: a new stat on the skill's state;
- `v`: an extra action after the skill (mode 2: a curse where it lands, a spray, ring or fan of
  missiles that deal the skill's damage, a short effect on you).

Everything this mod changes in one column is folded into **one** expression around the calc the
mods above left there, and with every modifier off that expression gives exactly the old value:
`(their calc) + M*n`, `(their calc) * (100 + M*n) / 100`, and for a damage percent
`((their calc) + 100) * (100 + M*n) / 100 - 100` (M is 1 while the modifier is on).

0.2.0 and 0.3.0 wrote one calc wrongly: Multiple Shot's arrow count is quoted in the game's table
(`"min(ln12,24)"`), and the quote ended up inside the longer formula
(`("min(ln12,24)")+skill('smx ms e'.blvl)*2`). Whether the game rejects that was never seen; quotes
are now taken off before a calc is wrapped.

## The skills and their choices

| Class | Skill | Enhanced (at 5 points) | Choices: what each gives and what it takes |
|---|---|---|---|
| Amazon | Multiple Shot | +2 arrows. | **Pinning Volley**: Enemies near the target are slowed by 20% (+1% per level, at most 50%) for 3 s. Fires 30% fewer arrows. <br> **Focused Volley**: Fires half as many arrows. Each deals +60% damage. <br> **Piercing Volley**: Each volley gives your arrows a 25% chance to pierce (+2% per level, at most 75%) for 3 s. Fires 25% fewer arrows. |
|  | Charged Strike | +2 charged bolts. | **Overcharge**: Enemies near the target lose 10% lightning resistance (+1% per level, at most 40%) for 4 s. The strike deals 20% less lightning damage. <br> **Focused Charge**: Releases half as many charged bolts. +40% lightning damage. <br> **Thunder Ring**: Each strike also releases a ring of charged bolts around you. Strike and bolts deal 25% less lightning damage. |
|  | Inner Sight | Radius +2 yards. | **Hunters Mark**: Lit enemies also take 10% more damage (+1% per 2 levels, at most 25%). The light reaches 40% less far. <br> **Blinding Light**: Lit enemies also move and attack 20% slower. The light lasts half as long. <br> **Lingering Light**: The light lasts twice as long. It lowers defense 30% less. |
|  | Strafe | Damage +20%. | **Wide Strafe**: Finds targets 40% farther away. Damage -20%. <br> **Close Volley**: Finds targets only half as far away. Damage +35%. <br> **Pinning Strafe**: Enemies near the target are slowed by 20% (+1% per level, at most 50%) for 3 s. Damage -25%. |
|  | Lightning Fury | +30% damage. | **Storm Fury**: Releases 50% more bolts. 30% less damage. <br> **Focused Fury**: Releases half as many bolts. +45% damage. <br> **Far Fury**: The bolts seek targets 60% farther away. 20% less damage. |
|  | Lightning Strike | +30% damage. | **Long Chain**: Jumps to 50% more targets. 25% less damage. <br> **Heavy Strike**: Jumps to half as many targets. +40% damage. <br> **Leaping Arcs**: The lightning jumps 60% farther between targets. 20% less damage. |
|  | Slow Missiles | Radius +2 yards. | **Wide Net**: The radius is 50% larger. Lasts half as long. <br> **Lasting Net**: Lasts twice as long. The radius is 30% smaller. <br> **Hobble**: Affected enemies also move 20% slower. The radius is 40% smaller. |
|  | Valkyrie | Life +30%. | **Shieldmaiden**: Life +60%. Her strength bonus is halved. <br> **Spear Sister**: Her strength and dexterity bonuses are 50% higher. Her resistances are halved. <br> **Sisters in Arms**: You can have a second Valkyrie. Their strength and dexterity bonuses are halved. |
|  | Freezing Arrow | +30% damage. | **Glacial Burst**: The burst radius is 50% larger. 25% less damage. <br> **Deep Freeze**: Freezes twice as long. 25% less damage. <br> **Shatter**: +35% damage. The burst radius is 30% smaller. |
|  | Immolation Arrow | +30% damage. | **Spreading Flames**: The burning ground is 50% wider. 25% less damage. <br> **Blast Arrow**: The explosion is 50% wider. The burning ground is half as wide. <br> **Scorcher**: +35% damage. Explosion and burning ground are 30% smaller. |
|  | Fend | Damage +20%. | **Sweeping Fend**: Strikes up to 6 more targets. Damage -25%. <br> **Precise Fend**: Strikes at most half as many targets. Damage +40%. |
| Sorceress | Nova | +30% damage. | **Static Bolts**: Each nova also sprays 3 charged bolts toward the target (+1 per 6 levels, at most 6). Nova and bolts deal 25% less damage. <br> **Conductive Field**: Enemies near the target lose 10% lightning resistance (+1% per level, at most 40%) for 4 s. The nova deals 20% less damage. <br> **Overload**: Each nova gives you +20% faster cast rate (+1% per level, at most 40%) for 3 s. The nova deals 30% less damage. |
|  | Blizzard | +30% damage. | **Frozen Ground**: Enemies near the target are slowed by 20% (+1% per level, at most 50%) for 4 s. The shards deal 20% less damage. <br> **Hailstorm**: The storm covers a 30% smaller area. Its shards deal +35% damage. <br> **Deep Chill**: The chill lasts 2.5 times as long. The shards deal 25% less damage. |
|  | Chain Lightning | +30% damage. | **Forked Sparks**: Each cast also releases a ring of charged bolts around you. Lightning and sparks deal 25% less damage. <br> **Arc Lash**: Jumps to half as many targets. +40% damage. <br> **Far Arcs**: Jumps to 50% more targets, and 50% farther between them. Deals 25% less damage. |
|  | Charged Bolt | +30% damage. | **Bolt Swarm**: Releases 6 more bolts. Each deals 25% less damage. <br> **Heavy Bolts**: Releases half as many bolts. Each deals +50% damage. <br> **Static Ring**: Each cast also releases a ring of bolts around you. Half as many bolts fly toward the target. |
|  | Inferno | +30% damage. | **Long Flame**: The flame reaches 40% farther. 20% less damage. <br> **Blowtorch**: +40% damage. The flame reaches 40% less far. |
|  | Static Field | Radius +2 yards. | **Wide Field**: The radius is 50% larger. It takes 30% less of their life. <br> **Dense Field**: It takes 40% more of their life. The radius is 40% smaller. |
|  | Meteor | +30% damage. | **Giant Meteor**: The explosion is 40% wider. 25% less damage. <br> **Dense Meteor**: +35% damage. The explosion is 30% smaller. <br> **Meteor Shards**: Each cast also sprays 3 fire bolts toward the target (+1 per 6 levels, at most 6). Meteor and bolts deal 25% less damage. |
|  | Thunder Storm | +30% damage. | **Lasting Storm**: Lasts twice as long. 25% less damage. <br> **Violent Storm**: +35% damage. Lasts half as long. |
|  | Hydra | +30% damage. | **Lasting Hydra**: Each hydra lasts 60% longer. 20% less damage. <br> **Fierce Hydra**: +35% damage. Each hydra lasts 40% shorter. |
|  | Glacial Spike | +30% damage. | **Shatterburst**: The burst radius is 50% larger. 25% less damage. <br> **Ice Tomb**: Freezes 60% longer. 25% less damage. <br> **Ice Lance**: +35% damage. The burst radius is 40% smaller. |
|  | Fire Ball | +30% damage. | **Great Fireball**: The explosion is 50% wider. 20% less damage. <br> **Searing Ball**: +30% damage. The explosion is half as wide. |
|  | Frozen Armor | Lasts 50% longer. | **Deep Frost**: Freezes attackers twice as long. The defense bonus is 40% lower. <br> **Ice Plate**: The defense bonus is 50% higher. Freezes attackers half as long. <br> **Frost Runner**: While the armor lasts: +15% run/walk speed. The defense bonus is 30% lower. |
|  | Enchant | Lasts 50% longer. | **Searing Enchant**: +30% fire damage. No attack rating bonus. <br> **Guiding Flame**: Twice the attack rating bonus. 25% less fire damage. |
| Necromancer | Teeth | +30% damage. | **Bone Ring**: Each cast also sends a ring of teeth out around you. Half as many teeth fly toward the target. <br> **Fangs**: Fires half as many teeth. Each deals +50% damage. <br> **Swarm**: Fires 6 more teeth. Each deals 25% less damage. |
|  | Poison Nova | +30% damage. | **Toxic Volley**: Each cast also throws 3 poison balls toward the target (+1 per 6 levels, at most 6). Nova and balls deal 25% less damage. <br> **Withering**: Enemies near the target lose 10% poison resistance (+1% per level, at most 40%) for 4 s. The nova deals 20% less damage. <br> **Slow Venom**: The poison lasts twice as long. It deals 30% less damage per second. |
|  | Amplify Damage | Radius +2 yards. | **Lingering Curse**: The curse lasts twice as long. Its radius is 30% smaller. <br> **Bleeding Curse**: Cursed enemies lose 4 (+2 per level) life per second. The extra damage they take is 30% lower. <br> **Crippling Curse**: Cursed enemies move 25% slower and attack 20% slower. The curse lasts half as long. |
|  | Corpse Explosion | The radius is 15% larger. | **Grave Burst**: The radius is 40% larger. 25% less damage. <br> **Marrow Burst**: +35% damage. The radius is 30% smaller. <br> **Burning Corpse**: All of the damage is fire (in place of half). 15% less damage. |
|  | Raise Skeleton | Skeletons have +20% life. | **Horde**: +2 skeletons. Their attack rating and defense bonuses are halved. <br> **Elite Guard**: 40% fewer skeletons (at least 1). They have +60% life and +40% damage. |
|  | Iron Maiden | Radius +2 yards. | **Spiked Curse**: Returns 40% more damage. Lasts half as long. <br> **Wide Maiden**: The radius is 50% larger. Returns 30% less damage. <br> **Lasting Maiden**: Lasts twice as long. The radius is 30% smaller. |
|  | Decrepify | Lasts 50% longer. | **Wasting**: Lasts twice as long. All its effects are 30% weaker. <br> **Crushing Age**: All its effects are 30% stronger. Lasts 40% shorter. <br> **Wide Decay**: The radius is 50% larger. Lasts 30% shorter. |
|  | Lower Resist | Lasts 50% longer. | **Deep Hex**: Lowers resistances 30% more. The radius is 40% smaller. <br> **Wide Hex**: The radius is 40% larger. Lowers resistances 25% less. <br> **Burning Hex**: Lowers fire resistance 50% more. Lowers the other resistances half as much. <br> **Venom Hex**: Lowers poison resistance 50% more. Lowers the other resistances half as much. |
|  | Bone Spirit | +30% damage. | **Bone Halo**: Each cast also sends a ring of teeth out around you. Spirit and teeth deal 25% less damage. <br> **Soul Brand**: Enemies near the target take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. The spirit deals 20% less damage. |
|  | Bone Armor | Absorbs 30% more damage. | **Marrow Guard**: While the armor holds: 8% less damage taken. It absorbs 40% less damage. <br> **Bone Plate**: The armor absorbs 50% more damage. While it holds you move 10% slower. <br> **Spirit Bones**: While the armor holds: +20% faster cast rate. It absorbs 40% less damage. |
|  | Weaken | Radius +2 yards. | **Feeble**: Weakened enemies deal 40% less still. Lasts half as long. <br> **Lasting Weakness**: Lasts twice as long. The radius is 30% smaller. <br> **Brittle**: Weakened enemies also have 25% less defense. Lasts 40% shorter. |
|  | Life Tap | Radius +2 yards. | **Deep Tap**: Heals 60% more per hit. The radius is 40% smaller. <br> **Wide Tap**: The radius is 50% larger. Heals 30% less per hit. <br> **Lasting Tap**: Lasts twice as long. Heals 30% less per hit. |
|  | Clay Golem | Life +20%. | **Mire Golem**: It slows enemies 25% more. Its life bonus is 40% smaller. <br> **Stone Golem**: Life +60%. It slows enemies 40% less. |
|  | Poison Explosion | +30% damage. | **Slow Rot**: The poison lasts twice as long. It deals 30% less damage per second. <br> **Quick Rot**: +40% damage per second. The poison lasts 40% shorter. |
|  | Revive | Revived monsters last 30% longer. | **Deathless Guard**: Revived monsters last twice as long. You can keep half as many. <br> **Risen Horde**: You can keep 50% more revived monsters. They last half as long. <br> **Dread Champions**: Revived monsters have 50% more life. You can keep half as many. |
| Paladin | Blessed Hammer | +30% damage. | **Concentrated Hammers**: The hammers take the full damage bonus of Concentration instead of half. Their own damage is 20% lower. <br> **Judgement**: Enemies near the target take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. The hammers deal 20% less damage. <br> **Holy Sparks**: Each hammer also releases a ring of sparks around you. Hammer and sparks deal 25% less damage. |
|  | Holy Shield | The shield lasts 50% longer. | **Bulwark**: While shielded: 10% less damage taken. The block bonus is 40% lower. <br> **Sacred Stride**: While shielded: +20% run/walk speed and +30% faster block rate. The defense bonus is halved. <br> **Tower Shield**: The block and defense bonuses are 40% higher. While shielded you move 15% slower. |
|  | Fist of the Heavens | +30% damage. | **Holy Nova**: Each cast also releases a ring of charged bolts around you. Fist and bolts deal 25% less lightning damage. <br> **Stunning Verdict**: Enemies near the target move 25% slower and attack 20% slower for 3 s. The fist deals 20% less damage. <br> **Mending Bolts**: The holy bolts heal twice as much. The fist deals 30% less damage. |
|  | Smite | Damage +20%. | **Stunning Blow**: The stun lasts 50% longer. Damage -30%. <br> **Shield Slam**: Damage +50%. The stun lasts half as long. |
|  | Zeal | Damage +15%. | **Flurry**: Strikes 2 more times. Damage -25%. <br> **Heavy Hand**: Strikes half as many times. Damage +50%. |
|  | Charge | Damage +25%. | **Thundering Charge**: Damage +60%. You charge 30% slower. <br> **Swift Charge**: You charge 40% faster. Damage -40%. |
|  | Conversion | Lasts 50% longer. | **Zealous Conversion**: Converts 30% more often. Lasts half as long. <br> **Lasting Faith**: Lasts twice as long. Converts 30% less often. |
|  | Holy Bolt | +30% damage. | **Mending Bolt**: Heals twice as much. 30% less damage. <br> **Smiting Bolt**: +40% damage. No longer heals. |
|  | Sacrifice | Damage +20%. | **Martyr**: Damage +60%. Each hit costs 6% more of your life. <br> **Penitent**: No life cost. Damage -50%. |
|  | Vengeance | +15% fire, cold and lightning damage. | **Wrath of Fire**: Fire damage +150%. No cold or lightning damage. <br> **Wrath of Ice**: Cold damage +150%. No fire or lightning damage. <br> **Wrath of Storms**: Lightning damage +150%. No fire or cold damage. |
|  | Might | The aura reaches 20% farther. | **Inner Might**: The damage bonus is 30% higher. The aura reaches 60% less far. <br> **Far Might**: The aura reaches 60% farther. The damage bonus is 25% lower. |
|  | Concentration | The aura reaches 20% farther. | **Unbroken**: The chance of an uninterruptible attack is 50% higher. The damage bonus is 25% lower. <br> **Fury of Light**: The damage bonus is 25% higher. No uninterruptible attacks. |
|  | Fanaticism | The aura reaches 20% farther. | **Frenzied**: The attack speed bonus is 30% higher. The damage bonus is 40% lower. <br> **Wrathful**: The damage bonus is 30% higher. The attack speed bonus is 40% lower. |
|  | Conviction | The aura reaches 20% farther. | **Elemental Conviction**: Lowers resistances 30% more. No longer lowers defense. <br> **Armor Breaker**: Lowers defense 30% more. Lowers resistances half as much. |
|  | Holy Freeze | The aura reaches 20% farther. | **Biting Cold**: +40% cold damage. It slows 40% less. <br> **Numbing Cold**: It slows 30% more. 40% less cold damage. |
| Barbarian | War Cry | +30% damage. | **Crushing Cry**: +40% damage. The stun lasts half as long. <br> **Stunning Cry**: The stun lasts 60% longer. The cry deals 30% less damage. <br> **Iron Hide**: Each cry reduces the damage you take by 10% (+1% per level, at most 30%) for 4 s. The cry deals 30% less damage. |
|  | Shout | The shout lasts 50% longer. | **Rallying Shout**: The shout also reduces damage taken by 5% (+1% per 2 levels, at most 20%). Its defense bonus is halved. <br> **Warpath**: Shouted allies get +20% run/walk speed and +15% attack speed. The defense bonus is 60% lower. <br> **Bastion**: The defense bonus is 50% higher. Shouted allies move 10% slower. |
|  | Grim Ward | The ward lasts 50% longer. | **Lingering Dread**: The ward lasts twice as long. Its radius is 30% smaller. <br> **Bleeding Terror**: Terrified enemies lose 4 (+2 per level) life per second. The ward slows them half as much. <br> **Broken Nerve**: Terrified enemies deal 15% less damage (+1% per level, at most 35%). The extra damage they take is halved. |
|  | Howl | The fear lasts 30% longer. | **Rout**: Enemies run 60% farther. The fear lasts 40% shorter. <br> **Cower**: The fear lasts 80% longer. Enemies run half as far. |
|  | Taunt | Both effects are 25% stronger. | **Mockery**: The taunted monster deals 60% less still. Its attack rating is not lowered. <br> **Blind Rage**: The taunted monster loses 60% more attack rating. Its damage is not lowered. |
|  | Battle Cry | Lasts 50% longer. | **Sundering Cry**: Lowers defense 40% more. Lowers damage 60% less. <br> **Cowing Cry**: Lowers damage 60% more. Lowers defense 60% less. <br> **Echoing Cry**: Lasts twice as long. Both effects are 30% weaker. |
|  | Battle Orders | Lasts 50% longer. | **Blood Orders**: The life bonus is 30% higher. No mana bonus. <br> **Mind Orders**: The mana bonus is 60% higher. The life bonus is 40% lower. <br> **Standing Orders**: Lasts twice as long. All three bonuses are 25% lower. |
|  | Berserk | Damage +20%. | **Blind Fury**: Damage +60%. The loss of defense lasts twice as long. <br> **Measured Rage**: The loss of defense lasts 60% shorter. Damage -40%. |
|  | Frenzy | Damage +15%. | **Bloodrush**: The speed bonuses are 30% higher. The frenzy lasts half as long. <br> **Long Frenzy**: The frenzy lasts twice as long. The speed bonuses are 30% lower. <br> **Heavy Blows**: Damage +50%. The attack speed bonus is halved. |
|  | Leap Attack | Damage +25%. | **Meteor Leap**: Damage +60%. You leap 30% slower. <br> **Pounce**: You leap 40% faster. Damage -40%. |
|  | Leap | Knockback radius +2. | **Crashing Landing**: Knocks enemies back in a 60% wider area. You leap 40% less far. <br> **Long Jump**: You leap 40% farther. The knockback area is half as wide. |
|  | Double Swing | Damage +15%. | **Heavy Swings**: Damage +50%. Its attack speed bonus is 60% lower. <br> **Quick Swings**: Its attack speed bonus is 40% higher. Damage -30%. |
| Druid | Firestorm | +30% damage. | **Ember Volley**: Each cast also sprays 3 fire bolts toward the target (+1 per 6 levels, at most 6). Flames and bolts deal 25% less damage. <br> **Scorch Mark**: Enemies near the target lose 10% fire resistance (+1% per level, at most 40%) for 4 s. The flames deal 20% less damage. <br> **Wildfire**: Sends out 2 more trails of fire. Each deals 30% less damage. |
|  | Twister | +2 twisters. | **Gale Ring**: Each cast also sends a ring of twisters out around you. All twisters deal 25% less damage. <br> **Concussive Winds**: The stun lasts twice as long. The twisters deal 25% less damage. <br> **Great Twister**: Sends out 60% fewer twisters (at least 1). Each deals +60% damage. |
|  | Cyclone Armor | Absorbs 30% more damage. | **Gale Guard**: While the armor holds: +20% run/walk speed. It absorbs 30% less damage. <br> **Storm Shell**: The armor absorbs 50% more damage. While it holds you move 10% slower. <br> **Eye of Calm**: While the armor holds: +20% faster cast rate. It absorbs 40% less damage. |
|  | Raven | +30% damage. | **Murder of Crows**: +3 ravens. Each deals 30% less damage. <br> **Great Ravens**: Half as many ravens. Each deals +60% damage and strikes 50% more times before it leaves. |
|  | Molten Boulder | +30% damage. | **Magma Ball**: +60% fire damage. 60% less physical damage. <br> **Stone Ball**: +60% physical damage. 60% less fire damage. <br> **Great Boulder**: The explosion is 50% wider. 20% less damage. |
|  | Fissure | +30% damage. | **Rift**: The vents open over a 50% wider area. 25% less damage. <br> **Vent**: +35% damage. The vents open over a 40% smaller area. <br> **Rapid Vents**: Vents open 35% faster. Each deals 30% less damage. |
|  | Volcano | +30% damage. | **Lava Fount**: +60% fire damage. 60% less physical damage. <br> **Rock Fount**: +60% physical damage. 60% less fire damage. <br> **Wide Crater**: The rocks fly 50% farther. 20% less damage. |
|  | Tornado | +30% damage. | **Twin Tornado**: Sends out a second tornado. Each deals 35% less damage. <br> **Great Tornado**: The tornado is 60% wider. 20% less damage. |
|  | Shock Wave | +30% damage. | **Broad Wave**: The wave is 3 missiles wider. The stun lasts 40% shorter. <br> **Stunning Wave**: The stun lasts 60% longer. 30% less damage. <br> **Crushing Wave**: +50% damage. The stun lasts half as long. |
|  | Armageddon | +30% damage. | **Wide Ruin**: The rocks fall in a 40% wider area. 25% less damage. <br> **Long Night**: Lasts 60% longer. 20% less damage. <br> **End Times**: +35% damage. Lasts 40% shorter. |
|  | Hurricane | +30% damage. | **Eye of the Storm**: +35% damage. The radius is 35% smaller. <br> **Wide Storm**: The radius is 40% larger. 25% less damage. <br> **Biting Wind**: The chill lasts twice as long. 20% less damage. |
|  | Feral Rage | Damage +20%. | **Bloodthirst**: Steals 50% more life per charge. The speed bonus is 60% lower. <br> **Wild Run**: The speed bonus is 40% higher. Steals half as much life. <br> **Lasting Rage**: The rage lasts twice as long. Damage -25%. |
|  | Maul | Lasts 50% longer. | **Crushing Maul**: Each charge gives 40% more damage. No longer stuns. <br> **Dazing Maul**: Stuns 60% longer. Each charge gives 40% less damage. <br> **Deep Reserves**: Builds 2 more charges. Each charge gives 25% less damage. |
|  | Hunger | Damage +15%. | **Blood Feast**: Steals 50% more life. No mana steal. <br> **Mind Feast**: Steals 50% more mana. No life steal. <br> **Savage Bite**: Damage +40%. Steals half as much life and mana. |
|  | Fury | Damage +15%. | **Rampage**: Strikes 2 more times. Damage -30%. <br> **Rend**: Strikes half as many times. Damage +60%. |
|  | Arctic Blast | +30% damage. | **Long Frost**: The blast reaches 40% farther. 20% less damage. <br> **Frost Jet**: +40% damage. The blast reaches 40% less far. <br> **Bitter Cold**: The chill lasts twice as long. 20% less damage. |
|  | Summon Spirit Wolf | Wolves have +20% life. | **Wolf Pack**: +2 wolves. Their resistances are halved. <br> **Alpha Wolves**: 60% fewer wolves (at least 1). They have +80% life. |
| Assassin | Blade Sentinel | +30% damage. | **Hemorrhage**: Enemies near the target bleed for 4 (+2 per level) life per second for 4 s. The sentinel deals 20% less damage. <br> **Long Patrol**: The sentinel lasts twice as long. It deals 25% less damage. <br> **Razor Sentinel**: +40% damage. The sentinel lasts half as long. |
|  | Psychic Hammer | +30% damage. | **Mind Crush**: Enemies near the target deal 15% less damage (+1% per level, at most 35%) for 4 s. The hammer deals 20% less damage. <br> **Heavy Hammer**: +50% damage. The hammer no longer knocks enemies back. <br> **Concussion**: Enemies near the target move 25% slower and attack 20% slower for 3 s. The hammer deals 20% less damage. |
|  | Mind Blast | +30% damage. | **Shattered Will**: Converts enemies 50% more often and for 50% longer. The blast deals 40% less damage. <br> **Wide Blast**: The blast radius is 50% larger. It deals 25% less damage. <br> **Crushing Blast**: +50% damage. The blast no longer converts enemies. |
|  | Fire Blast | +30% damage. | **Big Blast**: The explosion is 50% wider. 20% less damage. <br> **Shaped Charge**: +35% damage. The explosion is 40% smaller. |
|  | Charged Bolt Sentry | +30% damage. | **Lasting Sentry**: Each sentry shoots 60% more times. 25% less damage. <br> **Burst Sentry**: +40% damage. Each sentry shoots 40% fewer times. |
|  | Cloak of Shadows | Lasts 50% longer. | **Deep Shadow**: Lasts twice as long. The radius is 40% smaller. <br> **Wide Shadow**: The radius is 40% larger. Lasts 40% shorter. |
|  | Fade | Lasts 50% longer. | **Stone Skin**: Twice the physical damage reduction. The resistance bonus is 40% lower. <br> **Spell Ward**: The resistance bonus is 25% higher. No physical damage reduction. |
|  | Burst of Speed | Lasts 50% longer. | **Sprinter**: The run/walk bonus is 40% higher. The attack speed bonus is halved. <br> **Blur of Blades**: The attack speed bonus is 30% higher. The run/walk bonus is 60% lower. |
|  | Blade Shield | +30% damage. | **Wide Blades**: The blades reach 50% farther. 25% less damage. <br> **Razor Guard**: +40% damage. Lasts half as long. |
|  | Dragon Tail | Damage +20%. | **Wide Burst**: The explosion is 50% wider. Damage -30%. <br> **Focused Kick**: Damage +50%. The explosion is 40% smaller. |
|  | Dragon Flight | Damage +20%. | **Long Flight**: Reaches targets 40% farther away. Damage -40%. <br> **Death From Above**: Damage +60%. Reaches 40% less far. |
|  | Blade Fury | +30% damage. | **Honed Blades**: +35% damage. No attack rating bonus. <br> **Seeking Blades**: Twice the attack rating bonus. 25% less damage. |
| Warlock | Blood Boil | +30% damage. | **Blood Price**: +35% damage. It costs your demons 50% more of their life. <br> **Frugal Rite**: It costs your demons half as much of their life. Deals 25% less damage. <br> **Searing Blood**: +60% fire damage. 60% less physical damage. |
|  | Eldritch Blast | +30% damage. | **Leeching Blast**: Steals twice as much life and mana. Deals 25% less damage. <br> **Brutal Blast**: +35% damage. No longer steals life or mana. <br> **Hexing Blast**: Enemies near the target take 10% more damage (+1% per 2 levels, at most 25%) for 4 s. The blast deals 20% less damage. |
|  | Apocalypse | +30% damage. | **Cataclysm**: The radius is 30% larger. Deals 25% less damage. <br> **Focused Ruin**: +35% damage. The radius is 30% smaller. <br> **Searing Brand**: Lowers fire resistance by 50% more. Deals 20% less damage. |
|  | Death Mark | Lasts 50% longer. | **Deep Mark**: Marked enemies take 40% more of the extra damage. The mark lasts 40% shorter. <br> **Lasting Mark**: The mark lasts twice as long. All its effects are 30% weaker. <br> **Exposed**: Lowers defense 60% more. The extra damage taken is 40% lower. |
|  | Engorge | Lasts 50% longer. | **Feeding Frenzy**: The attack speed bonus is 40% higher. No damage reduction. <br> **Gorged**: Heals your demon 50% more. Lasts 40% shorter. <br> **Blood Hunger**: Steals 60% more life. The attack speed bonus is halved. |
|  | Consume | Lasts 50% longer. | **Devour**: The life bonus is 50% higher. No run/walk bonus. <br> **Fleet Feast**: The run/walk bonus is 40% higher. The life bonus is halved. <br> **Slow Digestion**: Lasts twice as long. Both bonuses are 30% lower. |
|  | Hex Bane | +30% damage. | **Withering Hex**: The debuff is 40% stronger. It lasts 40% shorter. <br> **Clinging Hex**: The debuff lasts 80% longer. It is 30% weaker. <br> **Baneful Edge**: +35% damage. The debuff is half as strong. |
|  | Hex Siphon | The debuff lasts 30% longer. | **Draining Hex**: Hexed enemies deal 40% less still. The debuff lasts 40% shorter. <br> **Lasting Siphon**: The debuff lasts 80% longer. It is 30% weaker. |
|  | Psychic Ward | Absorbs 30% more damage. | **Mind Wall**: Absorbs 50% more damage. No longer stuns. <br> **Psychic Lash**: Stuns twice as long. Absorbs 40% less damage. |
|  | Echoing Strike | Damage +20%. | **Resonance**: One more echo. Damage -30%. <br> **Heavy Echo**: Damage +50%. The echoes deal half as much. |
|  | Cleave | Damage +20%. | **Wide Cleave**: Sweeps a wider arc (8 more of 30 slices). Damage -30%. <br> **Narrow Cut**: Damage +50%. Sweeps half the arc. <br> **Quick Cuts**: Its attack speed bonus is 60% higher. Damage -30%. |
|  | Mirrored Blades | The mirrored attacks deal 15% more. | **Hall of Mirrors**: 2 more mirrored attacks. Each deals 30% less. <br> **True Blade**: Half as many mirrored attacks. Each deals 50% more. |
|  | Sigil: Lethargy | The radius is 20% larger. | **Wide Sigil**: The radius is 40% larger. All its effects are 30% weaker. <br> **Deep Sigil**: All its effects are 30% stronger. The radius is 35% smaller. |
|  | Sigil: Rancor | The radius is 20% larger. | **Spreading Rancor**: The radius is 40% larger. It confuses 40% less often. <br> **Seething Rancor**: Its damage and attack speed effects are 40% stronger. The radius is 35% smaller. |
|  | Ring of Fire | +30% damage. | **Dense Ring**: The ring has 50% more flames. Each deals 25% less damage. <br> **Thin Ring**: The ring has half as many flames. Each deals +40% damage. <br> **Cinder Volley**: Each cast also sprays 3 fire bolts toward the target (+1 per 6 levels, at most 6). Ring and bolts deal 25% less damage. |
|  | Flame Wave | +30% damage. | **Tidal Flame**: The wave is 50% wider. 20% less damage. <br> **Fire Lance**: The wave is half as wide. +40% damage. |
|  | Miasma Chains | +30% damage. | **Many Chains**: Spawns 50% more miasma bolts. Each deals 25% less damage. <br> **Heavy Chains**: Spawns half as many miasma bolts. Each deals +45% damage. |
|  | Abyss | +30% damage. | **Yawning Abyss**: The explosion is 40% wider. 25% less damage. <br> **Collapsing Abyss**: +35% damage. The explosion is 30% smaller. <br> **Miasma Burst**: Each cast also sprays 3 miasma bolts toward the target (+1 per 6 levels, at most 6). Abyss and bolts deal 20% less damage. |

Extra actions are mode 2 rows (a hidden routine row `smx <key> <a|b|c|d> do` runs after the skill:
routine 18 / 30 / 17 / 22 / 8). Their missiles are copies (`smx...`) with `ClientSend` that deal
the skill's own damage. Everything else is mode 0.

## Skills per class a save can hold (0.5.0, 0.5.1; no effect since 0.6.1: modifiers are classless)

Every modifier is a hidden skill of its class, and a save counts a class's skills in one byte: a
class with more than 255 skills is saved in full but cannot be loaded again by the game itself.
Alone this mod brings the classes to 69-94 skills, but page mods add many (the seven D4 page mods:
Amazon 222, Paladin 216 before this mod).

The **Skill Limits** D2RLoader plugin (`<game>\mods\SkillLimits\README.md`) reads such saves without
changing the save format: up to 2047 skills per class in 0.2.0, up to 32767 in 0.2.1. The game
writes them all, one byte each; what runs out is the whole character save, which D2RLoader caps at
65535 bytes (1048576 in its extended save format), so 2047 skills are far inside it. This mod's own
guard stays at 2047 either way. A mod cannot see
which plugins are enabled, so the option says what to count on.

Option **Skills per class a save can hold**:
- **255** (default): the mod stops adding to a class when the next skill's modifiers would pass
  255. The skills left without modifiers are named in the install log
  (`<class> has N class skills and a save holds 255: no modifiers for ...`). The sets are added in
  the order of the table above, so the first skills of a class keep theirs. Turn off the class
  options you do not play to make room.
- **2047** (0.5.1): for use with the Skill Limits plugin 0.2.0 or later (Plugins tab; its setting
  `class_skills_in_saves` is on by default). Every skill gets its modifiers; the install log names
  each class that passes 255. The plugin has to stay enabled for characters of such a class, or
  they do not load (the save is intact: enable it again). It has not been seen working in the game
  yet: try it on a throwaway character first.
- **Automatic**: 255, or 2047 when Classless Pages is above this mod (its `settings.txt` is
  there). The `classlesspages` plugin reads the longer saves too and has to be enabled; the
  install log says so when a class passes 255. That plugin has not been seen working in the game
  either.
- **No check**.

## Skills other mods rename, move, replace or rework (0.3.0, 0.4.0)

A stock skill is looked for in the tables as the mods above leave them, in this order:

1. under the name the option **Renamed skills** gives it (`Old Name=New Name; Old Name=New Name`,
   names from skills.txt);
2. under its own name (any letter case);
3. in its stock row, if that row is still a skill of the class that does the same (same routine,
   same states, same damage element) **and** still has the stock skilldesc or the stock name
   string (`skillname<row>`; the Warlock's have names of their own): renamed in place;
4. as the one other skill of the class that passes the same test: renamed and moved;
5. in its stock row on what it does alone, if no other skill of the class does the same (Twister
   and Tornado do, so a Tornado moved into Twister's row is not taken for Twister).

A skill found that way gets **its own modifiers**. The tooltips and `Enhanced <name>` use the name
the game shows for it, and the missile copies name it in `Skill`.

**Alternative modifiers** (option **Skills another mod changed, reworked or replaced**, on). Each
of a skill's own choices is checked against the skill as it is now. One that does not fit is
replaced by an alternative, and a stock row that now holds a different skill (Reimagined: Grim
Ward's row is Korlic's Fury) gets alternatives only. They are made from what the skill has now and
are trades like the rest:

| Pair | Gives / takes | Needs |
|---|---|---|
| Intense / Drawn Out | strength of its effects against their duration | a state with stats and a duration |
| Deep / Wide | strength of its effects against range or radius | a state with stats and a range |
| Concentrated / Spread | duration against range or radius | a state with a duration and a range |
| Focused / Sweeping | damage against range or radius | own damage and a range |
| Volatile / Lingering | damage against the duration of its state | own damage and a state duration |
| Harsh / Clinging | damage against the length of its chill, poison, burn or stun | own elemental damage with a length |
| Attuned / Brutal | elemental against physical damage | both kinds of damage |

A skill that sets a state is offered the trades of its effects first. A skill with only damage to
trade gets **Reckless** (+35% damage, you take 15% more damage for 3 s after each use), **Guarded**
and **Quickened** (a short effect on you, paid for with 25% / 20% of the skill's damage). A cast
skill with none of these (a teleport, a summon) gets **Surge**, **Brace** and **Frenzied**: a short
effect on you after each use with a drawback of its own (faster but more damage taken, tougher but
slower, quicker but less defense). The "each use" ones are extra actions, so only for a skill that
is cast (not passive, not an aura) on one of the game's own routines (srvdofunc 1-171) with no
routine-changing modifier from another mod. Damage in the table of a skill that summons or keeps
pets may be the pet's, so such a skill gets no damage trades. A skill with nothing to trade gets
none. Option off: choices that do not fit are left out and replaced skills get nothing.

A choice **does not fit** (each case is a line in the install log) when:
- a column it changes is missing, empty, or 0 (nothing to scale; Reimagined's Howl kept its name,
  but its calc2 and calc3 are 0);
- the skill runs another routine than the stock one, so its `calc<n>` columns mean something else
  (0.5.0; Rebirth's Feral Rage runs routine 164, the stock one 120);
- the stat it scales is not given by the skill's state any more;
- the stat column is tied to another stat of the skill (`ast<n>`: Reimagined's Holy Freeze,
  Conviction and Cyclone Armor), so a change would count twice (0.5.0);
- its extra action was made for another routine, or another mod already changes the routine;
- there is no empty stat column left for a new stat (a stat the state already carries is added to
  that column instead).

Each table folder is handled by what is in it (Rebirth changes only the main folder; the base
folder has no skill tree for the Warlock, so nothing is added to Warlock skills there). A row one
set found as its own skill is never also taken by another set, and no row gets two sets.

## Does not override other skill / tree mods

Put it **below** mods that change skills or trees (the ModOrder masterlist puts it in the late
group, after page mods, conversions, Revamped Synergies, PageBalance and Classless Pages). It reads
the tables as those mods leave them and only adds:
- the skill is found wherever a tree mod moved it and whatever a mod calls it (above); a removed skill is left out;
- calcs are wrapped, never replaced: their calc stays inside the new one (above);
- new stats go into empty aurastat columns, or are added to the column that already has the stat;
- extra actions are added only while the skill still runs the routine they were made for, and no
  other mod already gave it a routine-changing modifier;
- choices take the skill's **next free choice group** (another mod's choices keep theirs; Alt+Shift
  reaches the second group); Enhanced is left out if the skill already has an automatic modifier;
- its missiles, states, strings and hidden rows have their own names; stock rows are not edited.

## Checked (ModHarness, 2026-11-16; nothing has been run in the game)

- **Alone**: no problems. 407 table rows (343 in the base folder: no Warlock tree there). The
  warnings are expected: nodes past 3 x 6 need page scrolling, hidden rows past 511 need
  SkillLimits for +skill items, the missile copies take the skill's damage on purpose.
- **Every changed calc, by value** (`verify.js`, kept in `<game>\mods\SkillModifiers\test`): 661
  columns; with every modifier off each gives the value of the calc it wraps, and each modifier
  changes its column. Same below Reimagined (654), Rebirth (637), the Revamped Synergies stack (661)
  and the seven page mods (611): 0 problems.
- **The sets against the game's table** (`check_sets.js`, same folder): every column exists, has a
  description in the table, is not empty where it is scaled; every scaled stat is given by the
  skill's state; routines match; names fit 47 and descriptions 159 characters. It also reports
  that the damage percent column of Psychic Hammer and Mind Blast is empty in the game's own
  table: whether the game applies that column to these two skills is not known, so their damage
  changes (and Enhanced, since 0.2.0) are the least certain ones.
- **Below Reimagined**: the same 1849 problems as without this mod. 41 options replaced by an
  alternative, 5 stock rows that hold a different skill get alternatives only, 5 options left out
  (Enhanced of Cyclone Armor and Revive, Vengeance's Wrath of Storms, both Conviction choices), so
  Conviction gets nothing.
- **Below Rebirth**: the same 107 problems as 0.3.0 below Rebirth (Rebirth alone has 108: this mod
  pads the base missile table to the main one's length, as before, which rewords 29 missile lines
  and removes the one about the lengths). 31 options replaced by an alternative, 1 row holds a
  different skill, 11 options left out; Howl and Hunger get nothing.
- **Below the 7 Revamped Synergies + PageBalance + SorceressElementalist**: the same 2 problems; 2
  options replaced by an alternative.
- **Below the seven D4 page mods + PageBalance**: no problems, 1062 table rows (678 without this
  mod). Amazon (222 skills before this mod) and Paladin (216) reach the save limit at the default
  255: Freezing Arrow, Immolation Arrow and Fend, and Concentration, Fanaticism, Conviction and
  Holy Freeze get no modifiers (Amazon ends at 254, Paladin at 253). With Classless Pages above as
  well, the same 165 problems as without this mod; with the option on Automatic both classes go to
  265 and the log says the plugin is needed. 0.5.1, option on 2047 without Classless Pages: both
  classes go to 265, all seven skills get their modifiers, no problems, `verify.js` 0 problems
  (1085 table rows on 340 skills); the harness warns that both classes need the plugin to load.
- **The longest formula written** is 272 characters alone and 351 below the page mods. The table
  D2RMM installed last already has one of 992.
- **Rename test** (`test\SMRenameTest`, run it above this mod): renamed in place, moved, moved with
  nothing kept (found only with `renamedSkills=Blizzard=Snowstorm`), another letter case; renamed
  and changed (a count calc removed, another stat, a stat it already has, no empty stat column); a
  renamed Warlock skill. No problems.
- **Limit test** (`test\SMLimitTest`: 190 hidden Amazon skills above this mod): stops at 255 by
  default and names the skills left out; goes to 263 with the option on 2047 (0.5.1), with
  Classless Pages' settings file and the option on Automatic, or with No check.
- **0.5.1 against 0.5.0**: with the option at its default the written files are byte-identical,
  alone and below the limit test mod.

Needs: SkillModifiers plugin **0.3.0** (choices of more than two, tables past 1024 rows), SkillTab4
0.11.0; with the option on 2047 also Skill Limits **0.2.0**. Use new characters (hidden class rows).
