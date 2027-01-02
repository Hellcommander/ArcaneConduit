# Arcane Conduit — Spellcraft, Aetherguard & Robo-Kitten

> Local Nexus draft. The description previews the project in development. Reconcile the sections with the release archive before publishing.

## Short description

Build spells on a rune grid, pull enemies into walls with Anchorchain, or take the fight up close with Aetherguard. Craft magitech weapons, brew poisons and build a repairable Robo-Kitten at your outpost.

## About this mod

What happens if you put the fire *after* the impact?

In Arcane Conduit, you can try it. Put a Fire rune beside your starting form and it belongs to the opening cast. Put an OnImpact trigger between them and the fire belongs to the follow-up. Now try changing the delivery while keeping the follow-up. A few squares on a grid can change how you approach a whole room.

The Conduit is a weapon you build at a workbench. It draws on its own regenerating **Arcane Essence**, so you can start experimenting without unlocking Starborn powers.

## Your first spell

1. Bring **2 Caelumite, 2 Aldumite, 3 Zero Wire, 2 Isocentered Magnets and 1 Positron Battery** to a Weapons Workbench. Craft the Arcane Conduit.
2. Equip it and carry the fuse ammo listed on the weapon card. The weapon still needs ammunition even with a full Essence bar.
3. Press **F7** to open the 5 × 5 Spell Grid. Start with a form, then place an element directly above, below or beside it. Only touching edges carry the spell. Diagonals leave a gap.
4. Close the grid and fire. Try the same cast again with a modifier on one branch. Once you have a trigger available, put it before the part you want to delay.
5. Press **End** for templates. With the Conduit drawn, **1–8** select spell setups. Holster it to use your usual favorites again.

**Watch your oxygen.** With the default overcasting setting, a shot that costs more Essence than you have left draws the difference from O₂. Leave yourself enough to sprint for cover.

### Try Anchorchain in a crowded corridor

Fire to hook a group, then aim to reel them in. Stand to one side of a doorway and see who makes it through. The damage comes from collisions with scenery and other bodies. Holding the pull drains Essence, and an empty reservoir breaks the chain.

## Aetherguard — close combat

Build a right or left fist weapon or an overshoe core at the Weapons Workbench. Your choice of gear changes which moves you can use.

- **Gun and foot gear** — Keep your usual fire and aim controls. Use the auxiliary attack for a kick when someone gets inside your sights.
- **Knife and foot gear** — Open with a knee, then try to link a landed strike into an Outer Reap. A timed block can cut a kick short.
- **One-handed blade and an off-hand fist weapon** — Aim at a visible enemy and use Chain Lunge to close the gap. Boots alone cannot start the pull.

Default mouse controls use **Mouse 5** for the auxiliary attack and **middle mouse** for Chain Lunge. Tap **V** while idle to cycle styles. Choose **native** to return attack handling to the game.

### In development — the Segmented Whip

The long whip gives you room to work at a distance. Switch to the bladed form for closer fights. At the whip workbench, choose an elemental prism, blade hinges and a braid. Try a Storm Prism to arc shock to another enemy, Crescent Hinges for a wider return cut or Snare Braid to tug a target closer. The intended disarm takes a precise hit with the tip, so catching someone with the middle of the lash should leave their weapon in hand. Hooking and disarming are still being tested.

## Robo-Kitten — a companion you build

Look under **Crafting** in the outpost build menu for the **Kitten Dock**. Assemble your companion there and use the **Kitten Remote** to give orders in the field.

Robo-Kitten is a small, plated machine with claws and a segmented blade tail. It darts into the fight to draw attention and can break away to repair itself. Its tail stores a reserve that speeds up repairs. When that runs out, recovery takes longer.

Back at the dock, check the kitten’s condition and choose its gear. Look for upgraded plating, claw sheaths, silent pads and repair upgrades. If it powers down, interact with the wreck. Choose **Repair here** to get it moving again, or **Salvage the core** and take the Robo-Kitten Core back to a Kitten Dock to rebuild your companion.

## Field guide to the equipment

| If you like… | Look for… |
| --- | --- |
| Casting with different gear | Magitech Spell Device, Magi-Tech Orb, Staff and Wand |
| Flexible melee weapons | Segmented Chain, Rope, Nunchaku, Flail and Whip |
| Loading your own ordnance | Alchemical Launcher, Mk II and Mk III, plus Alchemical, Hardened and Arcane Shells |
| Elemental explosives | Flamelord’s Grenade Gun and Incendiary, Frost, Corrosive, Storm and Shadow Grenades |
| Fighting behind a shield | CS-770A Resonance Shield |
| Field supplies | Siligel Infusion, Cryo-Nutrient Pack and Atmosphere Shielding Module |

The Aetherguard workbench adds fittings for the Segmented Whip listed above.

## More modules in development

- **Arcane Brewing** — Combine two to four reagents. The traits they share determine what goes into your draught or venom. Try swapping one ingredient at a time to isolate a trait.
- **Alchemist Bombs and Fluid Bombs** — Carry smoke, force and toxin bombs, or experiment with water, oil and acid flasks. The Hydromeycel set adds options such as carrier fog and adhesive lacquer.
- **Summons and Magitech Shifter** — Look for creatures such as the Stone Golem, Frost Ent and Animated Construct, alongside Bastion, Strider, Arcanist and Wright shifter cores.
- **Chaos Anchorage and planetary exploration** — Start with the Anchorage Receiver. Watch for unusual wildlife such as the Ceramic Sentinel and Cryoleviathan, and materials such as Sentinel Ceramic Shards and Leviathan Silicate Plates.
- **Infinite Rift** — Push on through the next floor gate, use a Song Beacon to reshape a floor, or take a Rift Anchor back to the cave mouth. Look for Bloom Caches along the way.
- **Living Ships** — Look for a Living Ship Egg and creatures such as the Space Shark, Biometal Dragon and Space Whale. Explore organic ship systems including the Regenerative Heart, Flux Lung and Scale Foundry.

## Installation and compatibility

This is a **PC mod** with a native SFSE plugin. Use a version of Starfield Script Extender that matches your game.

1. Install the core archive through your mod manager. Check that ArcaneConduit.esm sits directly under Data and MadScience.dll under Data/SFSE/Plugins.
2. Enable ArcaneConduit.esm and the plugins for the modules you installed. Keep the matching scripts, interface files, configuration and assets together.
3. Launch through SFSE. Equip the Conduit and press F7 to check the grid.

**CS-770A patches** depend on their matching mods. Use Blacksite only with avontechblacksiteblueprints.esm, Crucible with kgcdoom.esm, and Voltaic with voltaic_legendary_armor_effect.esm. All three also require ArcaneConduit.esm.

## Troubleshooting and reports

- **Weapon won’t fire with full Essence?** Check the weapon’s ammo counter and reload.
- **Part of the spell does nothing?** Trace a path back to the starting form. Check for a diagonal gap or a trigger whose condition has yet to happen.
- **Number keys changed?** Holster the Conduit to restore the normal favorites.
- **Reporting a bug?** Include your game, SFSE and mod versions, enabled modules and the steps to reproduce it. A grid screenshot helps with spells. For Aetherguard, include both hands, footwear, style and camera view. For Robo-Kitten, mention whether it was deployed, packed or at the dock.

## Credits and asset disclosure

The spell grid is a homage to **Mages of Mystralia** by Borealys Games. Thanks to Bethesda Game Studios, the SFSE team and the Starfield modding tool authors.

Parts of the artwork and models use AI-assisted workflows. Robo-Kitten and its gear include TRELLIS.2 geometry made from generated concepts, with mesh cleanup, fitting and animation work in Blender. These companion assets must not be sold. See CREDITS.md for individual contributors, tools and asset terms.

---

## Author checklist — remove before posting

- [ ] Match the feature list to the actual archives. Mark each module as bundled, optional or preview. Check Planets, Spell Visuals, Dual Wield, Biometal, Flux and the separate Whip Workbench. Do not infer standalone support from a plugin’s master list.
- [ ] Supply tested game and SFSE versions, required UI framework and Address Library details, module dependencies, animation conflict guidance, file links, update and save instructions.
- [ ] Test a fresh character with the packaged defaults. Confirm recipe, ammo display name, F7, End, favorites, starting runes, OnImpact example and Anchorchain. Reconcile README instructions about F8 and craftable Essence.
- [ ] Verify Aetherguard styles, whip switching, workbench, reach, hook and tip disarm. Verify shield controls and whip fitting compatibility. Check the kitten’s assembly, movement, gear, packing and wreck recovery.
- [ ] Add gallery images in play order. Show the grid beside its impact, the two whip forms at the same scale, a kick with a gun drawn, Robo-Kitten at the dock and in combat, the item lineup and a Rift floor.
- [ ] Add the release-specific known issues, full credits link, permissions and source download. Include LICENSE, EXCEPTIONS and applicable asset notices. Review audio redistribution and AI disclosures before upload.
