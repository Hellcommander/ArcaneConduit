# Gyre | Gravity Poleaxe

Local test overlay for Starfield with SFCoreFixes, ArcaneConduit, MadScience and the full Aetherguard combat pack enabled. The staged Aetherguard-Whip pack includes the required fist and foot mappings. ArcaneConduit-GravityPoleaxe.esm is a small master with only Starfield.esm as a master. The DLL is the shared workspace build and includes other ongoing work. Keep it paired with matching dependencies and back up the active DLL before testing.

Craft at the weapon bench with two Caelumite, three Zero Wire and two Isocentered Magnets. Equip Gyre on the right and the Aetherguard fist on the left. Chain needs only the fist. Both overshoe cores unlock the full magic set. The armor overlay is optional. Choose a combat style other than native.

## Poleaxe spell grid

Open Spell Grid and choose Poleaxe. Select a slot, pick an option and press Apply moves. Save the game to persist the layout. The six slots are primary tap, alternate tap, ground release, aerial release, Whirlwind and helicopter. The last two change damage, drain or maximum lift. The editor requires OSF UI. The existing CreatureMount surface camera callback provides the spin camera while that module is enabled.

| Move | Essence | Range | Effect |
|---|---:|---:|---|
| Gravity hook | 15 | 22 m | Pull toward the tip |
| Repulsion lance | 13 | 18 m | Push along the aim line |
| Updraft | 18 | 16 m | Lift |
| Gravity hammer | 22 | 20 m | Downward impact |
| Spear thrust | 0 | Physical | Spearhead contact only |
| Lance thrust | 13 | Physical + 18 m | Thrust and fire Repulsion lance at extension |
| Gravlance | 15 | Catalog | Original spell and engine targeting |

The four new ranged attacks originate at the furthest axial vertex of GyrePoint in the current weapon pose. The physical spearhead and crescent are registered from the same native mesh files that render in game. Aetherguard checks weapon triangles against posed shields and body geometry. Missing contact geometry prevents a hit. A protected target can block a sweep, stagger through one turn in 0.46 seconds and lose guard for 0.85 seconds. This reaction has a two-second cooldown. A shield can still physically intercept the next hit. Aetherguard AI looks for room to evade.

## Controls

* Normal attack uses the native axe. Hold Left Alt and tap Auxiliary (Mouse 5) for Gravity hook. Add Kick (left Shift) before tapping Auxiliary to use the alternate move, initially Spear thrust.
* Hold Auxiliary for 0.24 seconds with Left Alt on entry to start Whirlwind. Release Left Alt while keeping Auxiliary down. Walk and turn freely. Release Auxiliary to stop.
* Use Chain (middle mouse) normally or hold Left Alt and Auxiliary during the pull to queue Whirlwind. Chain can also interrupt a spin and relaunch it on a successful pull. After the chain retracts, the added velocity follows the release direction. Steer freely while spinning. Ground contact and air resistance dissipate the added speed. In vacuum off the ground, horizontal momentum persists without a distance limit, even when you release Auxiliary or run out of Essence. Passive drift costs nothing and holds its direction. Collision, a new action, holstering, changing gear or leaving gameplay can interrupt the carry. Zero gravity alone does not remove atmospheric drag. Normal movement speed stays unchanged, with no slow effect. The chain is no longer tracking a target. A failed launch cancels the combo.
* Hold Kick (left Shift) during Whirlwind for helicopter lift. A Kick tapped during a queued pull buffers the lift. Standard lift is limited to three metres per spin and needs overhead clearance. Releasing Kick or Auxiliary, reaching the lift limit or exhausting Essence triggers automatic autorotation. The spin slows until you touch down. Keep Auxiliary held to resume Whirlwind on landing if you have Essence. The passive descent has no attack or additional Essence charge. Zero gravity does not force descent.
* The poleaxe forms the first rotor arm. Three swept energy wings deploy from the overhead grip at quarter turns. All four rise 13 degrees from the hub at full power and up to 21 degrees during landing. The wings add propulsion and vertical braking only. Aetherguard still tests the spear, blade and pick for damage. Use the matching nine-geometry NIF and MadScience build together. The six-geometry model has no projected wings.
* Whirlwind enters third person with an elevated, centered camera that widens for lift and follows the direction of travel. It stays through autorotation. First person is restored when the spin ends if that was your starting view.
* Tap Left Alt again during the spin to spend 40 heat on five forward flame streams or 65 heat on a twelve-stream outward blast during rotor lift. Wind cooldown is 1.15 seconds. Fire packets stop at cover. A caster can run into the flames.
* Controls follow the Aetherguard bindings in ArcaneConduit.ini. Set iGyreModifier under [Aetherguard] to change Left Alt (scan code 56). Controller players use the existing Low binding. Native sprint may also respond.

## Balance and integration

By default Whirlwind costs 10 Arcane Essence per second and full rotor costs 19. Exhaustion stops the move. The native Aetherguard lunge retains its own oxygen cost. The moving collar marks the 0–200% heat rail, with the safe limit at its midpoint. HUD notifications report 25% steps. Travel adds four heat per metre and rotation adds 1.1 per radian. Idle cooling removes 18 per second.

Above 100%, only contact with the grip or the sweeping axe causes friction burns. At 150% the grip deals 3 per 0.32 seconds and blade contact adds 11. At 200% those values double. Winds deal 12–36 on contact depending on overfill before venting. Thermal protection plus GravityPoleaxeFireWard reduces heat damage by one percent per point, capped at full protection. Normal impact damage remains separate. Flames and gravity rays use AstralFire mesh sweeps. No passive heat aura or automatic caster penalty applies.

Dynamic AVs include GravityPoleaxeHeat, GravityPoleaxeFireWard, GravityPoleaxePowerMult, GravityPoleaxeEssenceMult and GravityPoleaxeLiftMult. The weapon and gear IDs resolve by plugin at runtime. Gravlance uses the SpellForms dynamic SPEL pool. No fixed load-order IDs are needed.

## Verification

Run MadScience/build.ps1 from ArcaneConduit and then python tools/aetherguard/poleaxe/build.py. Compile check.cpp as C++20 with assertions enabled. Offline tests cover timing, costs, carry, steering, protection, pairing, the six slots, guard timing, orbit framing, landing and swept contacts with exported triangle meshes. Live verification still needs animation and grip fit in both views, thermal gear readings, the moving collar, particles, input conflicts, workbench crafting, movement collision, chain timing and save/load.
