# Independent weapon rune layouts

Open the Spell Grid, build a layout, then switch to Dual Wield. The equipped right
weapon and the equipped or selected left weapon each have a rune row. Save
current grid copies all eight banks, current bank, fusion partner, recipes,
relay nodes and linkage settings. Load for editing restores the snapshot to the
editor; changes only become that weapon's assignment after saving again. Use
shared grid removes the assignment. Ordinary weapons that cannot cast Conduit
spells do not get rune editing actions.

Assignments are stored in the shared exact-save DynamicForms sidecar. Plugin
records use plugin-relative IDs, crafted dynamic weapons use their restored
runtime IDs, and identical base-form copies can have a separate left-hand
assignment. Identical inventory s
tacks are not serialized as separate physical
items; a left-hand override follows the same base form in that hand. Created
form ID reuse after disposal has not been tested.

The off-hand shot currently requires an observed fuse-cell debit in the
DualWield engine fire hook; the regular trigger loop dispatches the paid cast
using the left-hand profile. Left-hand charge spells use minimum tap power;
channel and placement controls remain right-hand only. The guns have separate
cast interval timers; the player's essence and heat remain shared. No changes
are made to the engine's ordinary ammunition or melee damage behavior.

## Character-owned arcane resource

The existing `Arc_AV_Essence` actor value is the single saved balance. Both
hands and all other casts debit this value on the player/caster; buying,
equipping or swapping weapons changes no balance, maximum, or regeneration.
Weapon capacity still limits which rune pattern can be emitted.

Mana maximum = `fMaxEssence + fMaxPerRank * (character rank - 1)` plus
character modifiers. Only the actor's rank AV counts; hardware rank and the
hardware rank override do not. The reactor model keeps its unscaled base.
Grid count no longer increases maximum or regeneration. Legacy
`fGridRecharge` and `fGridRechargePerRank` define one character recharge
contribution; `fMaxPerGrid`, grid synergy, stability and cost-load are ignored.
Legacy saves with excess essence are capped, never refilled on weapon swap.
NPC casters also spend their own AV and regenerate normally rather than
refilling on attack. Robo-Kitten's separate robot-tail reserve is unchanged.

DynamicAV declarations (registered by the module, per reference):
- `Arc_DAV_Essence`: writable functional alias of the existing actor value.
  Use DynamicAV Get / Set / Mod; decreasing it triggers normal drain delay.
- `Arc_DAV_EssenceMax`: read-only computed character ceiling.
- `Arc_DAV_EssenceCapacityBonus`: stored per-character additive maximum bonus.
- `Arc_DAV_EssenceRegenMultiplier`: stored per-character multiplier, default 1.
  These modifiers persist through the existing DynamicAV save sidecar.
  A capacity increase does not grant free current essence.

## Essence Weave equipment enchantments

In F7 → Enchanting, create an assembly and select an Essence Weave effect.
A new assembly automatically selects the dedicated armor-only Essence Weave
slot; the slot is also selectable manually. Apply it to a spacesuit, helmet,
boost pack, regular clothing, or apparel headgear. The existing ModAssembly
rank/power rules govern assembly combinations. This is an additional non-mesh
object-mod slot; it does not replace existing suit upgrades. Clothing with no
vanilla mod slots receives only this opt-in slot if its wearable keywords match.

| Effect | Worn bonus | Power |
|---|---:|---:|
| Reservoir Lining | +25 maximum essence | 3 |
| Essence Flow Weave | +20% regeneration | 3 |
| Recovery Filament | −10% regeneration delay | 2 |
| Balanced Circuit | +15 maximum, +15% regeneration | 4 |
| Expanded Reservoir | +50 maximum | 6 |
| Harmonic Recharger | +40% regeneration | 6 |
| Rapid Recovery Mesh | −20% regeneration delay | 5 |
| Efficient Weave | -15% spell essence cost | 3 |
| Arcane Economy | -30% spell essence cost | 6 |
| Focused Circuit | -10% spell essence cost, +10% regeneration | 4 |

The read-only DynamicAV `Arc_DAV_EssenceGearCostReduction` is a fraction
(0 to 0.5) summed across worn equipment. Both hands and NPC casts use it
when paying for a spell; it also reduces direct channel/charge payments for
Dragon Breath, Flame Lance, Flux channels, Needle Shower, Flora and Wave.
The discount multiplies the existing cast price and is independent of cell
use, heat, spell strength, and raw essence spends. Construct upkeep and
other non-casting resource drains retain their existing costs. The GetCastCost
preview discounts the nominal rune bill (before fusion, parts and page modifiers).
Refunds use the actual amount spent.

Regression: `python SFCoreFixes/tools/modbot/modbot.py run essence_efficiency --launch --quit --timeout 600`
checks carried vs worn gear, stacked discount caps, two-hand casting,
quote restoration and generic spends in fresh QASmoke.
Offline arithmetic tests passed and the rebuilt DLL/config were installed with
matching SHA-256 hashes. Live regression remains blocked by permission to write
the ModBot GPU lease log; no game or save was started.

The recipes use one adaptive frame, one zero wire, and ten particle fuse cells
per effect. Advanced effects cost more power, so the default progression unlocks
them at rank 2. All are known recipes, not random drops.

Gear values (`Arc_DAV_EssenceGearCapacity`, `Arc_DAV_EssenceGearRegenBonus`,
`Arc_DAV_EssenceGearDelayReduction`) are read-only, derived from equipped armor
and clothing, with character-wide caps of +100 essence, +100% regeneration,
and −50% delay respectively. Capacity and regeneration can apply to other
wearers; the recovery-delay effect modifies the player's existing mana delay.
They do not modify the stored personal capacity/regen values. Empty inventory
stacks, unequipped spare gear, and weapons contribute nothing. Repeated mods on
the same equipped entry are deduplicated; if its stacks disagree, only common
mods are counted to avoid crediting a spare item. Removing gear clamps any
surplus rather than banking it. Re-equipping never grants free essence.

Authored configuration: `SFCoreFixes/plugins/ModAssembly/config/ArcaneEssence.json`;
staged/installed as `SFSE/Plugins/MadScience/ModAssembly/ArcaneEssence.json`.
The new `essence_gear` ModBot scenario tests armor, clothes, suit pieces,
spare copies, slot restriction and capacity clamping in a fresh QA game.
From the Starfield root with the game closed:

    python SFCoreFixes/tools/modbot/modbot.py run essence_gear --launch --quit --timeout 600

The offline capacity and regen cap tests are in `EssencePoolTest`.
2026-12-17: MadScience and the catalog compiled/staged/installed successfully;
hashes match, the 92-step scenario's script calls parse, and the installed
masters confirm all slot keywords, recipe materials, outfit and spacesuit
records. Native attaching to previously unmoddable apparel and worn-item
selection after a reload still need live engine verification. ModBot's launch
was blocked before the game started by denied write access to its GPU lease
log in Documents; no gameplay save was modified.

Offline reserve regression from SFCoreFixes:
`xmake build EssencePoolTest` then `xmake run EssencePoolTest`.
Live tests: set the player to 40 essence, swap among Mk I/Mk V and two different
rune layouts (maximum unchanged); spend on both hands in alternating order;
check a depleted reserve rejects another cast unless overcast is enabled;
holster and re-equip; save/reload with low essence; set each DynamicAV modifier
on the player and another caster and verify it affects only that actor.

### Automated in-game regression

From the Starfield root, with the game **closed**, run:

    python SFCoreFixes/tools/modbot/modbot.py run arcane_shared_essence --launch --quit --timeout 600

The 104-step scenario starts a fresh QASmoke game and creates the isolated
`ArcaneSharedEssenceQA_20261217` save (use `--set save=<unique-name>` for a new
test save). It must not be run against a character's existing play session.
It freezes regeneration, checks DynamicAV and native AV agreement (including
Set, Mod, and failed Spend), tests a second actor, swaps to a mundane backup
weapon, equips two copies of the Conduit, and gives them separate tap runes
(Razor Disk and Mini Twister). It uses a simulated right-hand fuse-cell debit
and a real native left-hand weapon attack, checks the weapon-hand routing and
both essence debits, and reloads the dedicated test save to check both layouts
and DynamicAV persistence. The test save intentionally leaves regeneration
disabled; do not use it for normal play.

Offline validation (2026-12-17): all steps parse, native declarations and
argument counts match, result variables are defined before use, both rune
indices match the installed INI and SpellDB, and the reserve and UI tests pass.
Live launch was blocked before Starfield started by denied write access to
`Documents/My Games/Starfield/SFSE/ModBot/gpu_lease.log`; no test save was
created. Actual casting and save/reload results remain unverified.

## Regression checks

From the ArcaneConduit source root:

    node tools/test_weapon_rune_ui.js UI/SFSE/Plugins/OSFUI/views/arendeth.arcane-conduit/grid/dualwield.js

This test checks distinct per-hand button keys, disabled actions for an
unassigned weapon, editor reload refresh, and clearing an assignment.

Live test (pending):
1. Equip two different compatible one-handed magitech weapons.
2. Make a tap-based fire layout, save to right; make a tap-based frost layout,
   save to left. Load each in turn and check all saved cells.
3. Fire each hand independently; verify school, source muzzle, essence and fuse
   cell costs. Alternate rapidly and verify neither layout changes.
4. Save the game, reload it, and verify both assignments persist; load a save
   prior to assignment and check that it uses the shared grid.
5. Switch to other crafted weapons and back, confirm layouts follow the forms.
6. Equip two copies of the same form and test the left-hand override.
7. Check left dry fire, deferred engine ammo accounting, reload/cancel, and
   simultaneous fire do not send the wrong spell or grant a free cast.
8. Confirm right-hand charge/fusion and unassigned shared-grid behavior are
   unchanged; left-hand charged spells should use minimum power.
