# Living ship feeding

## Planetary salvage

While outside the living ship, use Living Ship Bond → Hunt near dead animals, robots or humans. Hunt searches within 20 m of the creature with line of sight, checking robots first. Hunt and Defend also check the target of a recent bite on the next three-second pulse to allow death loot to appear. The ship does not start hunting living humans for food.

The ship ignores the player, teammates, children, unique, protected, essential, owned or quest-marked bodies. The ship transfers actual corpse inventory, including rolled harvest materials, into the bonded ship cargo hold. It checks remaining mass for each stack, keeps whole units that fit, and spits overflow onto the ground at the corpse. Weightless items can fit in a full hold. No additional loot is generated. If items remain after a failed transfer or drop, the body stays available and conversion is withheld. Recover the remaining items and issue Hunt again.

The empty corpse is disabled before crediting the existing feeding reward. Robot remains restore up to 40 ship power and 10 boost. Organic remains restore up to 15 ship power, 25 boost and 10 biomass. Boost is the living creature's movement fuel. Vanilla grav-jump fuel is unchanged.

For a game check, compare cargo and ground items for an animal, robot and generic hostile human with empty, partly filled and full holds. Test quest and unique exclusions, a bite kill, a pre-existing corpse and a failed drop. Check the same body cannot pay again after saving and reloading.

## Space feeding

While piloting a biometal vessel with vent input enabled, hold Shift and tap N to consume the current combat target. Shift+B requests the same action with automatic survivor recovery after 1.5 seconds. Ordinary B and N retain their ability controls. The engine combat target may differ from the reticle.

The target must be hostile, alive, undocked, unprotected, outside the player fleet, in range and at or below 5% hull. The default pull lasts eight seconds, costs 18 aether and can be interrupted by damage to the hunter. Stop shooting during the pull. The old whale-only damaging tick is retired. The swallow damage-per-second setting has no effect during feeding.

The bridge scans the linked interior and assigned crew. It moves exposed live actors into space before calling Kill. Protected passengers abort feeding. Sleeping or ungenerated interiors may expose fewer actors. Ghost protection is temporary. Recovery uses an unoccupied ShipMarker_Prisoner per captive, then restrains them. Excess survivors remain in space. No bounty turn-in or prisoner management quest is added.

After a confirmed kill the hunter receives transferable ship inventory, iron for weapons, engines and reactors, aluminum for shields, drives and engines, and one Ship Parts plus one per four powered parts. Loose room contents and individual containers are excluded. A wreck with remaining inventory stays available. The normal destruction award and an extra 85% of base destruction XP use the ship growth system. The extra award does not count as another kill.

## Staging and playtest

Build MadScience through SFCoreFixes. Compile swp_shipweaponbridge.psc from the SFCoreFixes ShipWeaponPowers Papyrus Source folder with the Starfield release compiler. Stage the PEX in Build/Data/Scripts alongside the DLL in Build/Data/SFSE/Plugins. Install the paired DLL, PDB, PEX and script source with Tools/install_build.py using the four respective --only paths.

## Living weapon compatibility

The bridge exposes GetChamber, SetChamber, GetShieldModule, SetShieldModule, InstallDriftMod, RemoveDriftMod, DescribeDrift, GetSecondary, SetSecondary and GetSecondaryCooldown. Pass the ship reference or None for the player's current ship. Install and remove select a desired state, so repeating a successful command leaves the load unchanged. Use an empty string to clear a shield or secondary.

SetSecondary accepts Companion, Hardpoint, Mines or Brood. A secondary occupies one mutation point. A successful mapped arcane weapon shot attempts one extra device deployment when ready. Successful deployments cost six aether with a six-second cooldown for Mines and twelve seconds for the others. Switching does not reset the cooldown. Selection and cooldown use the ship's existing serialized state.

## Runtime checks

Check repeated mod installation/removal, slot capacity, each device, aether starvation, cooldown after swapping, and save/reload.

Use a disposable save. Check 5.1%, 5%, 1%, destroyed, protected and friendly targets. Break the pull with range, repairs and incoming damage. Compare inventory and XP before and after, including a second activation. Test a loaded and unvisited enemy interior. Confirm survivors remain alive after the kill and reload. Test no brig, occupied markers, two brigs and excess survivors. Verify combat target selection, restraint, released ghost state and cleanup on ship rebuild. Native cell enumeration and space movement need runtime verification.

## Space whale grazing

While piloting a space whale in open space with vent input and swallowing enabled, hold Shift and tap V. Plain V still vents. A pass damages the nearest eligible asteroid within 300 m of the ship reference. It sweeps up unowned asteroid drops and loose inorganic resources in the same range, including existing debris. This uses the vanilla destruction and loot system. If fragments arrive late, graze again. Regular ship cargo containers, quest objects and decorative rocks are excluded.

The vanilla allowlist covers the 50 movable statics with asteroid SODA drops, 10 rocky and icy drop containers and 47 inorganic miscellaneous forms in the local master. Up to 96 nearby candidates are checked per scan. A successful pass shares a three-second cooldown with feeding. Each unit collected up to ten grants one aether and a quarter of configured cast XP. Empty passes give no reward. No ship kill or egg is credited.

For a runtime check, compare cargo and XP before and after a rocky asteroid, an icy asteroid, loose iron, an empty drop and a NoLoot rock. Check a non-whale still vents. Confirm one reward after a multi-stage break, no duplication on repeated sweeps, and normal combat feeding after recovery.

Grazing compares a snapshot of squared distances and checks range again immediately before the bite. Scans run 0.45 and 1.30 seconds after damage, with an additional sweep around 2.5 seconds if both are empty. Transfer credit is limited to the smaller of the increase in cargo and the decrease in the asteroid container. A pass expires after 15 seconds and can pay once. The native test MadScience/test/WhaleGrazingTest.cpp covers selection, boundaries, token handling, expiration and reward limits. The engine still controls loot timing and actual inventory movement.

## Waste discharge

A successful ship meal adds 25 percentage points. Whale grazing adds two per confirmed resource unit up to 20 per pass. Charge and remaining aim time belong to the individual ship in the same biometal sidecar as ship XP. The waste meter appears as a HUD notification after meals, on Shift+C, and during the countdown. Plain C keeps its rift function. These controls use vent input.

At 100% aim for up to ten seconds. Shift+C fires early. At expiry the ship attempts to discharge along the camera centre line even if aimed at empty space. No lock is needed. A blocked shot keeps its charge. If a shot at a hostile is blocked, the ship tracks that vessel and checks the lane again every 0.75 seconds. Shift+C replaces the selection. If the target disappears, ceases to be hostile, leaves range or moves more than 30 degrees off aim, select again with Shift+C. Without a selected ship the automatic retries use the current aim after the deadline. An ordinary countdown resumes with its remaining time. Reloading during a pending or blocked shot, or leaving the pilot seat during one, cancels the old targeting request and retains full charge. A held shot requires a fresh Shift+C selection. Older saves at 100% with no time left also wait for Shift+C. At full charge the chord remains available even with vent input turned off. Flight checks use a short-lived request so late responses cannot release an old shot.

Range is 2,500 m. Only verified hostile ship combatants can take direct damage. The ship checks other detected piloted vessels within 90 m of the flight path or 200 m of impact and holds fire when blocked. The 120 m pulse strips up to one shield bar, then applies up to 45% hull damage with distance falloff. Range is measured from the firing ship, including in third-person view. The physics ray starts 55 m from the ship and holds fire for an obstruction more than 65 m ahead of the intended impact. When no physics hit is returned the ship proximity checks still apply.

Run MadScience/test/WasteBlastTest.cpp to exercise meter transitions, save restoration, aim and protected lanes. In a disposable space encounter verify the camera reticle in both views, HUD timing, friendly and neutral crossings, open-space discharge, shield spill, dock and load transitions, and persistence when switching ships.
