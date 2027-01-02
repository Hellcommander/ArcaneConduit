# Aetherguard equipment, oxygen and guard cancels

## Playing with a second weapon

Each fist weapon reserves its own hand. The right and left fists are local WEAP records `0x800` and `0x801` in ArcaneConduit-Aetherguard.esm. Foot weapons `0x804` and `0x805` use separate right and left leg slots. Armor can supply basic kicks without an equipped foot weapon. See [equipment.aeg](Movesets/equipment.aeg) for the full sets and overshoes.

* With a fist alone, use the [usual controls](README.md#defaults-while-a-mapped-kit-is-drawn). The right fist leads when both are equipped.
* With a melee primary and left fist, keep the primary attack and use the auxiliary button for the fist. Hold the kick modifier for a kick. Native guard input passes through.
* With a melee weapon and only an Aetherguard boot core or worn overshoes, use auxiliary for a kick. The weapon keeps its attack and block controls. For example, the mapped Combat Knife starts in Iron Gate, with Knee and Foot Sweep on the kick inputs. A landed Knee can link to Outer Reap. Switch styles as usual. Kicks preserve the weapon grip tracks and a melee block can cancel a kick in an authored window. No fist or chain input is granted by footwear.
* With a drawn gun and foot gear, use auxiliary for a kick and hold the low modifier for a low kick. Fire and aim stay with the gun. The kick variants preserve upper-body weapon tracks. This mode has no fist attack, martial guard or Chain Lunge.
* Auxiliary defaults to mouse button 5 (`iAuxiliary=260`) or pad code 266 (`iPadAuxiliary`). Remap in the Aetherguard section of ArcaneConduit.ini. V cycles styles at idle, including `native` to release attack handling and `aetherguard:default` for the original kit. Cycle again to leave native mode.

## Chain Lunge with a melee weapon

Equip a one-handed melee weapon in one hand and a fist weapon in the other. The equipped gauntlet casts. A left-hand weapon must already be equipped in a left slot by the game or another mod. Aetherguard does not move it or remap that mod's swing controls. A two-handed weapon, gun or boots alone cannot start this pull.

1. Use middle mouse or right stick click while aiming at a visible hostile. The paired cast reaches its brace after four animation frames (134 ms). This time counts toward the 850 ms timeout and oxygen expenditure.
2. During travel, tap auxiliary for a punch or hold the kick modifier and tap auxiliary for a kick. The low modifier selects the low lane. The latest strike remains queued until arrival. A fresh guard press clears an earlier queued strike. Hold guard through arrival to defend.
3. For the default style, queue a high jab. On arrival, tap low punch 105–245 ms into the jab. After the body punch connects, tap high kick 145–300 ms into the punch. On a successful roundhouse, press the normal weapon attack 295–495 ms into the kick to return to the weapon.

The first paired landing strike checks the grappled actor again at impact. If that target is out of reach, out of the forward cone, no longer hostile or behind cover, it misses. Subsequent attacks use ordinary targeting.

Arrival follows the selected style and route preferences. A ten-field route inherits its weapon return window from a `melee_link` matching the style, input and exact destination strike. For an arrival strike that needs a different window, append two fields to the route. They give the inclusive opening and closing times in milliseconds from the start of the landing strike. Opening must be at or after contact and closing must precede the end of the strike. For example, the Taekwondo low kick accepts a return from 280 through 480 ms.

```text
route|ag_tkd:arrival-low_kick|ag_tkd:taekwondo|aetherguard:chain|low_kick|ag_tkd:ap-chagi|0|0|arrival|0|280|480
```

The extra fields apply only to an `arrival` into a strike. They leave the native attack opener unchanged. All 44 built-in landing strikes have a return window, 33 inherited and 11 explicit. The 22 guard routes stay defensive. A blocked landing or a missed strike cannot grant a weapon return. A failed pull discards its queued strike. Starfield retains control of native attacks throughout the pull, so pressing the weapon attack early does not queue a second swing.

## Sword slash → kick → sword slash

Equip a melee primary and an Aetherguard boot core or overshoes. Use the regular weapon attack, tap auxiliary as the slash lands, then press the regular attack again after the kick hits. With an opposite-hand fist equipped, hold the kick modifier with auxiliary for a kick, or leave it off for a fist attack. The low modifier selects the low lane.

| Style | After a landed weapon hit | Return to the weapon |
|---|---|---|
| Default | High kick for Roundhouse | 295–495 ms after the kick starts |
| Iron Gate | High kick for Knee | 220–420 ms after the knee starts |
| Iron Gate | Low kick for Outer Reap | 230–430 ms after the reap starts |
| Taekwondo | High kick for Side Kick | 380–580 ms after the kick starts |
| Taekwondo | Low kick for Push Kick | 320–520 ms after the kick starts |

Use a kick within 420 ms or a punch within 350 ms after the weapon hit. By default, player limb input can buffer up to 190 ms before contact while waiting for a swing. Whiffs and blocked slashes cannot open the link. An expired entry gives the normal neutral move. After a successful limb hit, a timed primary press ends the limb layer and its cost early. Ordinary weapon input still reaches Starfield outside the window. Guard cancellation, changing equipment or changing styles clears the link.

For the default style, try sword → high jab → low body punch → high roundhouse → sword. Each landed limb strike can carry the link into the next move if the style has a melee link matching both the next input and its exact destination. Each move uses its own return window. A blocked jab can still route to the body punch, but it loses the sword return. Unlinked punches and guards with a melee primary use the free arm, except for the Muay Thai shin check, which uses the leg.

The game owns both swings, including the weapon animation, enchantments or modifications, damage and oxygen use. The player’s primary input is never replayed. NPCs can request a swing through the melee graph when the target is in reach and the expected cost is safe. A rejected return leaves the kick playing. Only a real weapon hit can open another link. Guns and unequipped gear cannot enter these routes.

## How much oxygen a move uses

The adapter reads the attacking weapon instance's melee oxygen cost, attack damage and reach. Compatible modifications that change those fields feed the next action. The four weapons use Combat Knife attachment data. Foot attacks use the matching foot weapon or the basic kick values (40 oxygen, 18 damage, reach factor 1) when an overlay or lead fist allows it. A gun's stats never price a kick.

The full cost is the weapon cost times the move multiplier times the actor's fist or foot oxygen multiplier. An actor can start at any oxygen level, including zero. Starting spends zero. On each gameplay update the adapter spends the fraction of the price corresponding to newly elapsed milliseconds, capped at the authored duration. Duplicate timestamps spend zero. A delayed tick catches up once. The clock follows combat time, so engine animation speed changes still need live comparison.

| Taekwondo move | Duration | Multiplier | Full cost at base 40 |
|---|---:|---:|---:|
| Front kick | 555 ms | 0.65 | 26 |
| Roundhouse | 730 ms | 1.20 | 48 |
| Side kick | 750 ms | 1.30 | 52 |

Press high or low guard during a listed cancel window. The roundhouse can cancel at 70–180 ms or 380–565 ms. At 105 ms it costs about 6.90 and never hits. At 430 ms it costs about 28.27 and keeps the contact already resolved at 300 ms. A fresh guard press clears a buffered follow-up. A guard held outside the window can resume at normal recovery. The module adds no guard drain. Native block costs can still apply.

Combo transitions and early Chain Lunge arrival stop the old charge. A queued move begins spending only when it starts. Running out of oxygen continues the action and turns the remaining effort into CO₂. Guard cancels and interruptions stop future charges on either meter. An empty oxygen bar alone never cancels a hit.

For the player, the adapter passes each positive slice once to Starfield’s oxygen-use routine (Address Library ID 102900, checked against 1.16.244). The game handles oxygen-use perks, CO₂ buildup, a full CO₂ bar and its normal health floor. The values above are requested costs before native modifiers. There is no additional manual player meter adjustment.

For NPCs driven by Aetherguard, the adapter follows the player’s spending order on each tick. It spends the actor’s oxygen, fills CO₂ up to that actor’s permanent oxygen capacity, then applies any remaining effort to health. Filling the bar exactly causes no health loss. Guard cancellation stops future health costs just as it stops oxygen costs. This affects Aetherguard actions only.

The NPC path reads three game settings each tick. `fOxygenToCarbonDioxideMult` converts the oxygen shortfall into CO₂. `fOxygenToHealthMult` converts excess effort in oxygen units into health loss. `fMinimumHealthPercentageForOxygenUse` sets the floor as a fraction of permanent health. On 1.16.244 the engine initializes the last two to 1 and 0.10. Use the active values for comparisons. The NPC’s ModOxygenUse perk entry point adjusts the individual meter amounts. The adapter enforces the health floor after adjustment and never heals an actor already below it. This avoids triggering the player’s exhaustion feedback from NPC activity.

For example, with 5 oxygen, 90 of 100 CO₂, 100 health, a CO₂ multiplier of 2 and a health multiplier of 1, a 16-unit charge spends 5 oxygen, consumes 5 more units filling CO₂ and costs 6 health before perks. With a 10% floor and 12 of 100 health left, the same charge costs at most 2 health.

The standalone combat clock caps a delayed tick at the move end and suppresses late hits. The live MadScience tick resets combat on a hitch over 250 ms. It skips the hitch interval, so a long freeze cannot debit a full attack. Pausing releases player input and stops the NPC combat clock.

## Weapon animation profiles

The equipped instance's WGEN type selects the transition. A mod that adds a conventional melee weapon can use the existing swing clips, modified attack speed and hit timing. By default the controller waits 600 ms for the swing. While the graph reports `IsAttacking`, it can wait up to 1,800 ms total. The buffer still expires 190 ms after the auxiliary press. A later real hit can open a fresh link. A mod that never reports a matching native weapon hit cannot open the link through this path.

| Profile | Automatic types | Movement |
|---|---|---|
| `knife` | 2 | Compact turn and short recovery |
| `sword` | 1 | Wider turn across the body and preparation for a return slash |
| `impact` | 3, 4 | Lower center of mass after an axe or blunt strike |
| `long` | 5, 6, 8 | Centered kick transition with both hands reserved |
| `generic` | Other supported melee types | Original general-purpose transition |

Guns and bows reserve the hands and skip weapon-hit links. The Aetherguard equipment requirement applies to every profile. An optional primary mapping can correct a donor type without overriding the actor's fighting style. For instance, [weapon-grips.aeg](Movesets/weapon-grips.aeg) covers the installed Melee Madness, Scrap Metal Weapons AIO and Melee Weapons Pack RELOADED exceptions. Omitted mods add no items. Use a single mapping per weapon.

The last two columns below are optional NPC opener and follow-up graph events. Use both columns together. A dash disables the corresponding NPC request so another controller can own that swing. Player attack input still passes through. The named events must be provided by the weapon mod.

```text
pack|1|example_grips
loadout|example_grips:staff|primary|plugin|Example.esm|0x810|right|inherit|long
loadout|example_grips:blade|primary|dynamic|OtherMod|Blade|right|inherit|sword|BladeOpen|BladeReturn
loadout|example_grips:club|primary|plugin|Example.esm|0x811|right|inherit|impact|-|-
```

For a replacement swing with unusual timing, append two values after the NPC events. The first fixes the wait from primary press to impact in milliseconds (1–4,000 or 0 for automatic). The second sets the maximum age of the buffered input (0–500 ms, at most the fixed wait). Both boundaries are inclusive. This example gives a slow staff 1,325 ms to connect and keeps the most recent auxiliary input for 225 ms.

```text
pack|1|staff_animation
loadout|staff_animation:slow|primary|dynamic|OtherMod|SlowStaff|right|inherit|long|-|-|1325|225
```

Existing eight-field rows use automatic grip selection and the standard NPC events. Use `native` as the style to hand all actions back to another mod. For shared AGX files see the [compatibility builder](../../../tools/aetherguard/README.md#animation-mod-compatibility).

## Third-party packs

Place a separate UTF-8 `.aeg` file under `Data/SFSE/Plugins/ArcaneConduit/Aetherguard/Movesets` before data load. This example associates an existing dynamically registered fist with a style and gives an ordinary melee weapon a starting preference when used with a kit.

```text
pack|1|example
loadout|example:glove|fist|dynamic|MyProvider|Left Glove|left|aetherguard:default
loadout|example:sword|primary|plugin|MyWeapons.esm|0x810|left|ag_gate:iron_gate
```

Use a unique mapping ID, role (`fist`, `foot`, `overlay` or `primary`), source, provider, key, side and starting style. Use the owning plugin and local FormID for static forms. For dynamic forms supply the owner and key already registered with SFCoreFixes DynamicForms. The mapping does not create a weapon. A primary alone never activates Aetherguard. Styles, costs, routes and mappings consume no new ESM records. New physical items still need valid game records or a runtime provider, and new cues need graph and clip support.

The following rows come from [taekwondo.aeg](Movesets/taekwondo.aeg). Use your own pack namespace and move ID when adding moves.

```text
cost|ag_tkd:dollyeo-chagi|1.20
guard_cancel|ag_tkd:dollyeo-chagi|70|180
guard_cancel|ag_tkd:dollyeo-chagi|380|565
```

The multiplier defaults to 1 and accepts 0.05–5 for strikes and lunges. Guard windows are inclusive, must end before the strike ends and must exclude contact. Omit them for a committed strike. Actor-specific DynamicAV values are `AetherguardFistOxygenMult`, `AetherguardFootOxygenMult`, `AetherguardFistDamageMult` and `AetherguardFootDamageMult`. All default to 1.

### Mixed combo rows

Each style pack supplies independent `melee_link` rows. This example from the Iron Gate pack makes a low kick select Outer Reap after the weapon connects.

```text
melee_link|ag_gate:weapon-low_kick|ag_gate:iron_gate|low_kick|ag_gate:outer-reap|420|230|430|0
```

Fields in order are the row kind, namespaced link ID, style ID, limb input, strike ID, entry deadline after weapon contact, return opening and closing times from strike start, and priority. Times use inclusive milliseconds. The return window must start at or after contact and end before the strike finishes. Higher priority wins, then the first ID in sorted order. Use a kick with weapon-preserving boot tracks for a kick lane. Packs without mixed links keep their normal inputs.

## NPC combat decisions

A nearby human NPC must have **equipped** Aetherguard gear and already be fighting a hostile target. Carrying gear in inventory or equipping a weapon with only a `primary` mapping does not qualify. This includes custom Aetherguard components registered in the database. The actor uses their own saved weapon style or its starting style. Selecting `native` opts that loadout out. Removing gear or changing targets interrupts the old action. The system never equips gear or selects a victim for the NPC.

The adapter looks for fighters within 30 m of the player every 400 ms. It starts tracking close combat within 4 m of an existing target. It checks visibility, facing, equipped limbs and effective reach before initiating strikes. The AI uses the same style, contact results, combo windows and weapon pricing as manual combat. It estimates cost using the equipped limb, move and DynamicAV multipliers. Native perks apply at spend time. Each subsequent decision uses the actual remaining meters.

| Fighter state | Initial behavior |
|---|---|
| Fresh | Favor impact and try up to three strikes in a legal combo. |
| Below 35% O₂ or at least 40% CO₂ | Favor faster, cheaper attacks and finish the current strike without extending the combo. Zero oxygen alone still permits a cheap attack. |
| A candidate would take CO₂ to 80% or cost health | Prefer another reachable strike. If continuing a move becomes risky, try to guard in its next legal window. |
| At least 80% CO₂, or at most 12% O₂ with at least 60% CO₂ | Stop launching attacks. Guard when the equipment allows, then resume after reaching at least 25% O₂ and at most 35% CO₂. |

Guarding respects the current strike's cancel windows. Otherwise the fighter has to finish it and can still take exhaustion damage. A pending Aetherguard strike in range can prompt a high or low guard. Frontal Aetherguard hits check the defender’s guard height. Boots with a melee primary use weapon block events. Boots with a gun leave aim alone and pause kicks when tired. The AI cannot cancel a gun user's kick with a martial guard. Starfield continues to handle its own attacks, movement and reactions.

Set `bNpcTactics=0` in the Aetherguard section of ArcaneConduit.ini for external control only. The default is 1. Explicit actor input takes over an automatic fighter. Discovery waits until the manually driven action ends and at least 1.5 seconds have passed since the last input.

## Integration events

Send SFCoreFixes bus events on the gameplay thread. For `Aetherguard.Style.Select`, set `form` to the actor, `other` to the expected primary or lead FormID (zero to skip the check), and `text` to a style ID, `next`, `native`, `reset` or empty for a query. A valid request returns `Aetherguard.Style.Selected` with actor, weapon and effective style. Reset clears the preference for that actor and weapon. Persistence needs the shared save sidecar and stable identities. This provides a handoff for cooperating mods. Conflicting graph replacements still need a merge.

For `Aetherguard.Actor.Input`, supply a human NPC, a hostile target in the same loaded cell and one of `high_punch`, `low_punch`, `high_kick`, `low_kick`, `high_guard`, `low_guard` or `release_guard`. A guard request holds the animation up to 400 ms and can be renewed. It can cancel a strike. Manual commands bypass automatic move choice and still require the matching equipment. Chain movement and confirmed guard counters are player-only.

## Live checks

Test a sword hit → auxiliary kick → sword return in each view, then repeat with a blocked opener and a missed kick. Check the actual weapon hit events, one damage and cost per swing, the kick layer ending on return, and NPC graph acceptance. Compare a Combat Knife alone, a knife with only overshoes, a single boot core on either side, a fist kit, and a gun with boots. Check the selected style, weapon grip, native attack timing, weapon block release and high and low guard transitions. Force a drop in oxygen during an active combo and check the next legal cancel. Verify recovery resumes, changing targets drops the previous attack and manual input can take over.

Compare oxygen and CO₂ before, halfway through and after a kick with recovery and other drains controlled. Try 5 oxygen, zero oxygen, a mostly full CO₂ meter and an active oxygen-use perk. Compare the player result against a vanilla melee attack. Repeat with a hostile NPC using the same stats. Check exact fill, excess effort, health near and below the floor, perk scaling and an early guard cancel. Verify no player meter or exhaustion feedback changes from NPC exertion. Repeat at different frame caps, on a guard cancel, after an equipment swap and with a modified foot weapon. Check native regeneration, perk and CO₂ interactions and watch for a second engine charge. Verify human leg slots, left-hand occupancy, first-person weapon grip, and restoration of input for another moveset mod. Offline tests cover the combat clock and simulated charges. They cannot establish these engine behaviors.
