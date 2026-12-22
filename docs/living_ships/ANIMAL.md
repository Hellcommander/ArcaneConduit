# Piloting a living ship

The native home ship owns the pilot seat, builder modules, cargo, crew and ship status. Its linked creature actor owns the animated body and landed cabin. The standard Space Shark (MadScience_Biometal.esm 0x141), Biometal Dragon (0x146), Space Whale (0x147), Leviathan (0x148), Ceratotitan (0x149), Horn Ram (0x14A), Horn Scythe (0x14B) and the Space Manta family (0x14C through 0x14F) have automatic pairing. Growth art and pilot vitals also work independently of a body link. Other presets need their own exported and tested actor, cabin, socket layout and collision before pairing.

## Boarding

1. Land the Space Shark, Dragon, Space Whale, Leviathan, Ceratotitan, Horn Ram, Horn Scythe or any Space Manta as the home ship. Leave the interior and walk at least 18 m away for the shark, Ceratotitan or either Horn, 24 m for the standard Manta and Scout, 30 m for the Guardian and Rift, 60 m for the Dragon, 48 m for the Whale or 36 m for the Leviathan during the first minute so the body can appear clear of the player. The growth manager checks again on ship load and cabin exit.
2. Approach the low port ramp. On the Dragon and Whale, use the ground end of the curved tendril on the left, 3 m forward. It extends 17 m to port on the Dragon and 12 m on the Whale. It marks the boarding trigger. The interaction moves you directly to the deck. Enter sneak twice within three seconds to board. Except on the Scythe, standard Manta and Scout, the landed cabin has research, industrial and pharmaceutical stations.
3. At the forward helm, enter sneak twice to transfer into the home ship and activate its native pilot seat. Away from the helm or a transfer hatch the same gesture exits the cabin.
4. In ride mode Robo-Kitten uses the existing perch system. The Papyrus call arc_shipfield.KittenMode(5) selects the cockpit. Modes 6 and 7 select cabin perches.

## Crew facilities

All 30 Biometal prefabs use the walkable ship interior for sleeping and sanitation.
From the native pilot seat, stand up and look for the two recessed bunks on opposite
walls of the berthing module. The toilet is on the starboard side of the rear storage
module, against the aft shelf. The shark versions use Gill or Nexus storage.
These fixtures stay off the landed creature's boarding and workshop decks.

Run python -B tools/check_biometal_quarters.py from ArcaneConduit after rebuilding
MadScience_Biometal.esm. On a fresh ship, check sleep and wake on both sides,
seat entry and exit at the aft shelf, and access past the storage hatch.
Repeat on the Scout and both shark storage variants.

## Physical Dragon cabin

The linked Dragon also has two ShipBedA01 beds alongside the neck aisle and an
industrial toilet at the rear port corner. These are placed by arc_livingshell
on the creature itself and are removed with the workstations before flight.
The dragon_quarters scenario uses the NPC bond and each furniture reference's
link back to the animal. The separate ship_quarters scenario covers the native
ship interior. Both use fresh worlds.

## Surface exploration prototype

After boarding, look down 30 to 85 degrees at the creature helm and enter
sneak twice. Looking level retains the native pilot-seat transfer. The camera
targets the animal during exploration. Use WASD or the left stick to move,
release to hover and enter sneak to land. The deck refits after touchdown.

The home ship remains the launch anchor. Commands resolve the bonded creature
on the same world within 180 metres. Use these console calls for testing.

| Command | Effect |
| --- | --- |
| `cgf "arc_livingshell.SurfaceOrder" 1` | Start at the inside helm |
| `cgf "arc_livingshell.SurfaceOrder" 2` | Follow the player on foot, stopping 22 m from the player |
| `cgf "arc_livingshell.SurfaceOrder" 3` | Hold a hover |
| `cgf "arc_livingshell.SurfaceOrder" 4` | Return to the ship |
| `cgf "arc_livingshell.SurfaceOrder" 5` | Land remotely |

Use open terrain. The ground probe measures under the body and does not
check the full wingspan or route around buildings. Ground speed is capped
at 8 m/s and the hover target is 4 m. Verify camera clearance, landing on a
slope, recall and the return to ordinary flight in game.

## Cabin gravity and drive prototype

Inside a linked vessel, look 30 to 45 degrees down and crouch twice within three
seconds to cycle 1.0, 0.4 and 1.3 g. The controller remembers the choice for
that vessel. Steeper looks retain the tissue controls.

For a flight test in clear space, pilot an undocked living ship and use
`cgf "arc_shipgrowth.GravityDrive"`. This requests full forward velocity once
and temporarily cuts cabin gravity for three seconds. The pilot retains throttle
control. This prototype uses the game's forward velocity command. It has no
dedicated key binding or replacement flight physics.

## Feedback and ownership

The seated pilot receives a transparent OSF UI view at four samples per second. It releases on exit and hides after 1.8 seconds without data. Hunger and stamina belong to the vessel and persist alongside experience. Boosting and swallowing cost stamina. Feeding restores it and reduces hunger. The HUD shows installed armor coverage, current joint count, motion, focus, perch occupancy and the waste discharge countdown. Armor figures are directional plate health. There is no separate hit point pool per bone.

The forward core stays fixed for the deck and module sockets. Aft cores and tail segments follow a phased wave. Side damage reduces fin and wing travel. The head follows prey or the current combat target. Hit response decays separately from lasting damage. A ship load, completed takeoff or landing wakes the linked actor across cells. Arrival checks require the reciprocal species link and yield to occupants and active stations.

While piloting in flight, sweeping a fully grown link through a hostile ship can damage its shields and hull. The test uses the relative path of each link against a sphere based on the target's shortest hull dimension. A grazing hit on a wing can miss. All links share one hit per contact with a one-second cooldown per target. Friendly and neutral ships receive no scripted damage. Relative speed must reach 12 m/s. Shield damage starts at 2.5% and caps at 32%. Each point of remaining force costs 0.45 percentage points of hull. Cell changes, long sample gaps and discontinuous jumps reset tracking.

Run python -B leviathan_collider.py after staging the Leviathan and before rebuilding the plugin. Add --verify to compare the staged convex model. In game, check blocking near an unlocked joint, spin past a hostile ship, and repeat while stationary, beside a friendly ship and after a system jump. Confirm there are no leftover solids at the previous position.

## Space Manta

Land the standard Space Manta and move 24 m clear. The boarding tendril ends 7.4 m to port and 6.4 m forward. Enter sneak twice at its tip to board. Walk 1.15 m forward and enter sneak twice at the helm to use the ship's pilot seat. Repeat the gesture at the aft hatch to leave.

The cockpit has kitten perches. Use the native interior for crew and workstations. A smooth depression in the underside gives the cockpit standing room. The wing chains have five joints per side, the tail has six, and the feeding lobes curl inward on a bite. The standard actor uses NPC 0x855 and shell 0x856. The variants pair independently. Use the same two-sneak gesture at the tendril, helm and exit.

| Variant | Ship | Actor | Shell | Port ramp offset | Helm forward of center |
| --- | --- | --- | --- | --- | --- |
| Scout | 0x14D | 0x85B | 0x85C | 12 m left, 2.15 m forward | 3.30 m |
| Guardian | 0x14E | 0x860 | 0x861 | 15 m left, 0.15 m forward | 8.15 m |
| Rift | 0x14F | 0x868 | 0x869 | 15 m left, 0.15 m forward | 5.95 m |

The Scout keeps the pilot and kitten in a narrow forward cockpit. The Guardian and Rift each have room for a follower and three working stations using the Manta furniture set. Board on the left and follow the center aisle to the helm. The Rift exporter fits its feeding lobes to the leading edges and blends their motion into the head.

## Horn Ram and Horn Scythe

Move 18 m clear on the ground for pairing. Enter sneak twice at the port tendril, then twice at the forward helm to transfer to the native pilot seat. Return to the aft boarding spot and enter sneak twice to disembark.

- Ram (NPC 0x848, shell 0x849) boards 7 m to port and 1.65 m aft. Follow the center aisle past the three workstations to the helm. A follower can board.
- Scythe (NPC 0x850, shell 0x851) boards 9.6 m to port and 2.55 m aft. Its narrow cockpit sits 1.3 m left of center. Step forward 0.8 m from the hatch to pilot. The cockpit has kitten anchors and no passenger or workshop space.

## Full-resolution actor meshes

All eleven actors retain the source hull triangles, including each linked segment, tail and fluke. The exporter partitions each large skinned shape into at most 21,845 triangles per part so even a separate vertex per corner fits the 16-bit index format. Keep the View_Front and View_Front_Inner prefixes for cockpit visibility. Staging checks each index against its shape, compares both sets of front parts, and tests all exterior triangles against the occupied cabin volume.

The Shark scaffold still uses a reduced mesh for rig setup. Run Blender in background with the scaffold creature/LivingShark.blend and shark_skin.py to replace that mesh with geometry_0 from scSpaceShark.blend. Run python -B stage_shark_skin.py to stage the full skin, refit growth anchors, rebuild collision and save creature/LivingShark_Full.blend. Add --verify for a read-only comparison. Run check_cabin.py and rebuild the shared animation archive after changing any actor.

## Ceratotitan

Make the Ceratotitan your home ship and land. Move 18 m clear during pairing. Look for the ground end of the boarding tendril on the left, between the front and middle legs, 8.6 m to port and 2.25 m aft of the ship center. Enter sneak twice within three seconds to reach the workshop. Walk forward along the middle aisle to the helm between the pincers. Enter sneak twice there to take the native pilot seat. The same gesture away from the helm disembarks.

The Ceratotitan has one hull section. Its rigid third core carries the deck, cockpit and cabin perches. The rig uses independent outer pincers, inner mandibles and wing covers. Six legs each have three weighted joints. They fold in flight and brace when landed. The cockpit overlay and native ship systems use the same ship reference as the other living ships.

The task 4 Ceratotitan GLB and skeleton feed ceratotitan_rig.py during export. The source blend is under art/living_ships/scCeratotitan/creature. The creature occupies records 0x83D through 0x844, including NPC 0x840 and cabin shell 0x841. Use arc_shipfield.SpawnLivingCeratotitan() only for a separate field-test vessel.

## Leviathan

The linked Leviathan has one permanent workshop section at ship level 1. Each subsequent living ship level unfolds another 2.8 m vertebra over 0.8 seconds. At the default level cap of 20 the straight tail extends 53.2 m beyond the workshop. The rig supports up to 24 sections including the workshop. Reloading uses the vessel's saved level. Pilot and character levels have no effect.

The seated pilot display reports the workshop plus fully grown vertebrae and the added length in metres, including a partially grown tip. Tail bracing indicates a recent obstacle reading. Up to four forward probes per pass sample the visible chain at up to 30 passes per second. A valid opposing surface normal bends the chain away. The bend fades after contact and resets on a large position jump. With no usable raycast the regular swimming motion continues. The probes alternate sides outside the solid links. They guide bending independently of impact damage.

The extra links are skinned to the workshop's aft joint. They follow speed, turns and impacts without scaling the cockpit or moving the workshop deck. Each fully grown vertebra owns one invisible convex STAT (0x857). The shells follow the animated midpoints on a separate timer and are retired on unloading, cell transfer, shrinkage or death. They add no cargo space or builder modules. The Spine enable switch controls growth. The spacing, count and interval settings for loose STAT pieces apply only to the old unlinked fallback.

Board from the ground end of the tendril on the port side of the rear segment. This starts in the workshop. To reach the pilot seat, enter sneak twice at each of the following stops.

1. At the center of the workshop's forward rail, transfer to the upper bridge.
2. Walk forward along the narrow bridge to the helm and enter the native pilot seat.

To return, use the aft end of the bridge. A blocked destination cancels the transfer. The lower deck holds all three workstations and stays fixed while landed. The upper deck follows the main body. The rear joint flexes in flight. The two cabin perches are on separate decks.

The body uses the task 4 Leviathan base and task 5 segment. The plugin reserves 0x835 through 0x83C, including NPC 0x838 and shell 0x839. The field-test entry point is arc_shipfield.SpawnLivingLeviathan().

## Space Whale

This is a pilotable adaptation of the rare Nova Drift whale. Feeding gives ship XP directly. The Whale produces no collectible experience orbs. Successful grazing banks one wake charge per mineral unit up to ten per pass, and consuming a ship banks twelve. Each Whale saves up to twenty charges. The seated display shows the remaining reserve next to the vessel level.

With damaged shields, fly at least 5 m/s for 12 m to spend one charge restoring up to 1% of maximum shields. Pulses are at least half a second apart. Full shields, idle time and discontinuous movement preserve the reserve. Each pulse drives a fluke stroke and two brief gel trails on the linked body. Waste discharge uses its own meter.

Use Shift+V in space to graze nearby free minerals. A confirmed collection opens the jaw and sends a wave down both throat joints. The pilot HUD shows feeding for 1.6 seconds, subject to the injury warning. The existing reward path handles cargo, experience, aether, hunger and waste. An empty or rejected pass does not trigger feeding.

The Whale uses a vertical tail stroke and separate flipper and fluke movement. Its three sections use the forward body from task 4 and the segment and fluke from task 5. The shell supports a deck 8 m above the actor origin. The helm is 14.1 m forward. The cockpit and cabin perches support Robo-Kitten. The shark's tether pod is specific to that rig.

The Whale occupies records 0x82D through 0x834. Its actor is 0x830 and its shell is 0x831. For field testing, arc_shipfield.SpawnLivingWhale() creates a new test vessel.

## Linked actor builds

The Dragon and Whale each have three sections. The Leviathan has two. The Ceratotitan has one. Each species shares a single actor and skeleton across its sections. Section_01 and Section_02 sit on matched rear and front links. The deck and cockpit use Core_04. The Dragon carries a cockpit perch and two cabin perches. The external tether pod is specific to the shark.

The standard Dragon ship uses 0x146. LivingShips records 0x825 through 0x829 supply its armor addon, skin, race, NPC and shell. The workstation forms are 0x82A through 0x82C. For a field test, arc_shipfield.SpawnLivingDragon() creates a new test vessel. Use the home ship for pilot seat testing.

Run these from tools/living_ships with the appropriate GLBs and skeleton JSON from tasks 3 through 5 and the staged shark animation bank available. The exporter calculates offsets from each pair of link sockets. The exporter reads the shark rig metadata and graph event names. Its geometry, weights and motion curves come from the selected species.

1. Run Blender in background with --disable-autoexec --python-exit-code 1 --python build_dragon.py. For the Whale append -- --whale. For the Leviathan append -- --leviathan. For the Ceratotitan append -- --ceratotitan. For the Horn variants use -- --ram or -- --scythe. For the Manta family use -- --manta, -- --scout, -- --guardian or -- --rift.
2. Run python -B stage_dragon.py for the Dragon and append --whale, --leviathan, --ceratotitan, --ram, --scythe, --manta, --scout, --guardian or --rift to select the other species instead. Add --verify to check the existing stage without writing. This validates mesh links and deck clearances, stages geometry, and saves the editable actor in the corresponding creature folder under art/living_ships.
3. Run python -B build_livingships_plugin.py --stage followed by python -B ../anim_textdata.py --stage --asset-data ../../../Build/Data --source ../../../Build/Data/ArcaneConduit_LivingShips.esm --archive "ArcaneConduit_LivingShips - Main.ba2" --no-models.
4. Compile arc_livingshell, arc_shellguard, arc_shipfield and arc_shipgrowth with the release compiler and build MadScience. Include the living HUD view, script and OSF UI dependency.

## Remaining in-game checks

- Save and reload on the ground, board twice, and inspect station occupancy and follower clearance.
- Check that there is one body after a jump and return landing. Look for visible native hull overlap, deck drift, collision shoves and camera clipping.
- Verify HUD layering, seat exit, a non-pilot chair, target changes, damage, feeding, kitten perch and dismissal.
- Rebuild a module and compare cargo, crew, ship status, growth sockets and pilot seat ownership before and after.

Static cabin and growth checks cover generated geometry and records. They cannot establish moving collision or flight behavior.
