# Atmospheric flight

Board the creature on a planet. Stand at its helm and look down 30–85 degrees. Enter sneak twice within three seconds, standing up between presses. Confirm the surface exploration prompt. Looking level selects the conventional pilot seat instead.

| Action | Keyboard | XInput controller |
|---|---|---|
| Steer relative to pilot heading | WASD | Left stick |
| Climb or descend | R or F | D-pad up or down |
| Precision speed, 8 m/s | Hold X | Hold left bumper |
| Cruise, 24 m/s | Move | Move |
| Boost at the helm, 48 m/s | Hold Shift while moving | Hold left stick click while moving |
| Land | Enter sneak | Enter sneak |

Release movement to hover. Descend to skim at four metres. The creature holds altitude over falling terrain and lifts over rising ground. Flight requires loaded exterior terrain within the downward probe (512 m). Allow room for the wings and deck. The path check is a ray through the body origin and cannot guarantee clearance across the full hull. Steep slopes reject landing. Move to flatter ground and retry.

The parked home ship supplies identity and resources. Its distance does not limit flight. Worldspace transitions, unloaded actors and Starfield's landing region boundaries still apply. Remote possession needs the creature loaded. A return order still targets the original home ship.

## Resources

### Horn Ram and Horn Scythe

Land first. At the internal helm look **up** 30–85 degrees and enter sneak twice to drive. Use the same steering as flight. Normal ground speed is 11 m/s, precision is 3 m/s and entering sneak parks. The leg cycle follows distance travelled. Short terrain samples reject walls, sudden drops and steep slopes. The mount does not fly over obstacles automatically. Park and use the look-down helm command for atmospheric flight.

### Weapon groups

Planetary low-power mode also applies to the creature. Patrol and hunting bites deal 30% of the combined bite, trust and lens damage (3.6–8.4 per hit). Each bite needs normal stamina and 2 ship power before relay discounts. A failed payment consumes neither. Tail strikes and waste blasts against ships outside space deliver 30% force before shield absorption. They keep their existing physical and waste mechanics.

For registered living ship mounts the planetary helm handles firing. The native hook suppresses duplicate space projectiles and the fallback cast path skips orbital organ effects. Check both flight and driving, exhausted reserves, hunting and return to space after takeoff.

While driving or flying from the helm, hold numpad 1, 2 or 3 (Num Lock on) for the corresponding installed weapon group. Controller equivalents are D-pad left, D-pad right and right bumper. These are direct input checks and can overlap custom or vanilla mappings. Fire requires an active hostile in line of sight within 90 m and 25 degrees of the nose. There is a shared 0.8 s interval. The current target takes priority.

Surface combat resolves the installed weapon through its system health actor value on each shot. A targeted hit uses 30% of base attack damage capped at 35, with 12 for weapons lacking positive base damage. Conventional surface guns fire a visible kinetic bolt from the graft outlet or, for an unmodified group, the animated mouth. Starfield launches a native kinetic missile at 90 m/s with 90 m maximum travel and a 0.8 s cooldown. Moving targets can dodge. World geometry and friendly bodies can block a round. Biological damage requires a hostile engine contact. There is no instant damage fallback. Power and ammunition are spent at launch even on misses. The efficiency multiplier applies after the surface damage cap. Space weapon records are unchanged. Empty groups and groups reporting depleted positive-base health cannot fire.

`Arc_DAV_ShipPower` is stored on the ship reference. It holds 200 units and regenerates 16/s after 0.75 seconds. Registered space mounts pay 8 per fire request by default. Surface shots pay 2. A positive WeaponPowerMap shipPowerCost overrides the default for the resolved form, with a 75% reduction on the surface. Space hooks can report a GBFM module while the surface API returns a WEAP. Map both forms for matching custom costs. Star Power and Essence requirements for magical casts remain separate.

Growth refresh registers actual exterior module references and linked weapons, including ordinary equipment on living ships. Weapon mounts identified by category, link, WEAP type, mapping or editor name receive scaled growth pads when exterior growth is active. Refit replaces the pads. The space fire hook requires the instance module to match a registered reference, protecting ships that share base forms. Unmatched native fire passes through. Verify this match in game with two ships using the same weapon. Check charge before and after a shot, empty groups, exhaustion, recharge, replacement weapons, save/load, pad cleanup and muzzle clearance.

### Flight boost

The vessel reference owns the stored DynamicAV `Arc_DAV_LivingShipBoost`. Each two-second burst costs 20 of 100 charge minus 3 per boost trait (up to two), plus one bond stamina payment and any catalogue costs. Charge regenerates at five per second after three seconds without spending. Precision takes priority. The creature checks stamina before spending resources. Cruise, lift, hover and landing remain available when depleted.

For additional reserves use the [module catalogue operating costs](DESIGNER.md#operating-costs). DynamicAV save persistence depends on its sidecar settings.

## Verification

Run MadScience/test/AtmosphereTest.cpp with a C++20 compiler. Compile arc_shipgrowth with the OSF UI Scripts/Source directory on the import path. Deploy matching MadScience, LivingShips records, pilot, shell, shipfield, growth and bond scripts together.

In game, verify a real linked creature and loaded deck. Fly beyond 180 m and then 1 km, turn, descend, deplete boost, land, disembark and board again. Check the camera and deck after save/load, relaunch far from home and return. Test a steep landing rejection and verify normal space takeoff separately.
