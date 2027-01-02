# Aetherguard wearable and motion build

The local review folder is `Build/Aetherguard-Wear` at the game root. Open `Taekwondo.mp4` and `Counters-and-Reaps.mp4` for the latest additions. The previous reels cover earlier catalogs. Open `Manual-Techniques.mp4` for the 39 additions or `Manual-Techniques.png` for selected contact poses. Open `Martial-Arts.mp4` for the decoded right-lead player tracks with the four guards on a training mannequin. The movie plays 30 Hz samples at 15 fps with extra holds at extension. `Details.png` and `Contact.png` show the guard meshes and selected poses. The review shader gives the cyan strips a bright finish. Native emissive effects remain open.

`Stage/Data` is the clean local test overlay for the existing ArcaneConduit/MadScience setup. It includes the rebuilt shared DLL, expanded ESM, animation BA2, material, textures, 32 fitted NIFs and geometry, eleven styles and the equipment mappings. The neighboring `Data` is intermediate output and can retain stale geometry hashes. The smaller master under `Build/Data` has only the four weapons and recipes. Use one master. Do not distribute the local animation archive, which incorporates records from the installed game. The stage uses the existing DualWield graph as its starting point. Any other mod replacing the same melee or gun graphs for the player, first person or NPCs, clip banks or anim_events.xtbl needs a merge. Verify actual graph selection for unarmed WEAP records in game.

## Animation behaviors

`graphs.py` builds ten referenced AGX blend trees in `Meshes/AnimTextData/Tables/Graphs`. Each switch defaults to the game's empty `None` pose. A layer over the existing weapon action passes through the base pose while idle.

| Child graph | Human weapon graphs using it | Purpose |
|---|---|---|
| `Aetherguard_Melee.agx` | Player, first person and NPC melee | 200 left and right moves, guards and chain actions |
| `Aetherguard_Boots.agx` | All six melee and gun graphs | 66 kicks that leave weapon tracks alone |
| `Aetherguard_Free.agx` | Player, first person and NPC melee | 130 isolated arm clips and two Muay Thai shin checks per rig for a fist paired with a primary weapon |
| `Aetherguard_Chain.agx` | Melee graphs, player-controlled pull | Two gauntlet casts and 154 arrival strikes per rig. The opposite arm and spine keep their existing tracks. |
| `Aetherguard_Links.agx` | Player, first person and NPC melee | 154 swing-to-strike clips per view, with a 75 ms maximum switch blend |
| `Aetherguard_LinksKnife.agx`, `Aetherguard_LinksSword.agx`, `Aetherguard_LinksImpact.agx` | Player, first person and NPC melee | 154 clips per view per family, with distinct hip rotation, weight transfer and recovery |
| `Aetherguard_LinksLong.agx` | Player, first person and NPC melee | 66 kick clips per view for weapons that need both hands |
| `Aetherguard_Reactions.agx` | NPC melee and gun | Four partner reactions with separate release events |

The same third-person AF tracks serve the player and NPCs. First person has no leg tracks, so linked kicks use a small COM shift. Linked punches omit the opposite arm and fingers. Linked kicks use a modified hip turn, weight transfer before impact and faster retraction after impact. The normal weapon swings stay in the installed weapon graphs. Stances are authored per [weapon family](../../docs/Aetherguard-Concepts/Combat/EQUIPMENT.md#weapon-animation-profiles). Different weapon reach, animation replacers and extreme poses still need live blending checks.

`stage.py` calls `check_graphs.py` to read back the archive. It checks node reachability, input IDs, event ownership, exits, database routes, the animation event table, paired AnimEventInfo and ClipGeneratorData entries, offsets, animation file lists and the AF/AFX files for each view. It follows wrapper references including movement, zero gravity and right-hand IK. This checks file consistency only. The NPC decision code still excludes automatic attacks in zero gravity.

## Animation mod compatibility

### Automatic MO2 patching for the local workspace

Follow the [standalone patcher setup](ANIMATION_PATCHER.md). The package is under `Build/StarfieldAnimationPatcher/MO2`. With Aetherguard disabled the mapper uses the bundled standard-library merger. It can combine compatible changes from multiple providers without any Aetherguard assets.

For Aetherguard, enable the matching `Stage/Data` files and ESM. Disable old loose Aetherguard overlays. The local build adapter checks the active archive against the stage, combines compatible external graph and bank changes, then applies the Aetherguard and DualWield layers. Unresolved conflicts follow profile priority and appear in the report.

In Aetherguard mode, validated overrides come from `Build/Aetherguard-Wear/Dynamic`. Graphs and the event table cache independently. The offset, file list, event and generator banks rebuild together when a bank changes. Standalone overrides use `Build/StarfieldAnimationPatcher/Cache`.

From the game root, these checks leave the profile unchanged. The profile command previews an Aetherguard install even when the ESM is inactive. Add `--json` for paths or repeated `--source` arguments to simulate extra providers in order.

```powershell
$tools = "ArcaneConduit/tools/aetherguard"
$instance = "D:/ModOrganizer/Starfield"
python -I -S -B "$tools/animation_patch.py" --profile "$instance/profiles/Default"
python -S -B "$tools/test_animation_patch.py" "$instance"
python -B "$tools/dynamic_patch.py" --profile "$instance/profiles/Default"
python -B "$tools/test_dynamic.py" "$instance"
python -B "$tools/audit_drones.py" "$instance/profiles/Default"
```

The fixture test uses local SHiFT 1.1.3 and 1.2.0 downloads, Stride and StarPhone. It exercises MO2 callbacks with a stand-in organizer. The Drones audit compares shared assets, available registry names and overrides of Starfield records. It excludes DogsNCatsMeshProbe as a test and reports its leftover names separately. Navigation comparisons use raw entry keys and require manual review for any differences. Use `--compare` to check an inactive plugin's records without enabling it.

### Manual loose overlays

Use the ordinary stage for weapon plugins or replacement clips that leave shared behavior files intact. Build loose overrides only for mods that replace the human melee or gun graphs, animation event table or related banks. Load the generated folder after Aetherguard and its original mod. Leave the original mod enabled for its animations, scripts and other files. Regenerate after updating either input.

From the game root, supply one or more Data-style directories or general BA2 files in ascending priority. Supply a BA2 explicitly if it is inside a mod directory. The last provider of each path wins. If two mods replace the same graph, supply their existing compatibility patch last to keep both sets of edits. The builder applies Aetherguard and DualWield to the winning graph. It cannot combine arbitrary conflicting state machines. A missing or ambiguous anchor stops the build. Use a fresh output label for each build.

```powershell
$tools = "ArcaneConduit/tools/aetherguard"
$mods = "D:/ModOrganizer/Starfield/mods"
python -B "$tools/compat.py" SHiFT-local "$mods/SHiFT - Combat Reimagined"
python -B "$tools/test_compat.py" --mods "$mods" --banks --layers --tracks
```

Output is under `Build/Aetherguard-Wear/Compatibility/<label>`. The local SHiFT and Stride patches both contain `player_gun.agx`. Choose the one matching the winning graph. The StarPhone patch keeps its phone events in the combined event table. These patches are separate from the base stage. Keep patches containing source game or mod records local. The optional weapon scan expects the five locally tested mod folders. Run `test_compat.py --banks` alone to test a synthetic BA2 with an extra melee event, clip generator and offset alias.

`--layers` checks both SHiFT and Stride priority orders together with StarPhone. `--tracks` decodes the weapon-compatible clips and checks the bone masks against the staged archive. Run `links.py --offhand` to rebuild only the free-arm and shin-check variants before the graph and staging steps. Regenerate any loose patches with new graph or event data.

## Equipment

See [equipment and controls](../../docs/Aetherguard-Concepts/Combat/EQUIPMENT.md) for hand and leg slots. The overshoe-only variants use the listed full-set IDs plus two. Select overshoe fits manually. At the weapon bench, each separate fit recipe uses one Caelumite and one Zero Wire for a wearable set. All four pieces share one ARMO with four ARMA records, using bit 23 of BO64. The local base master scan found no ARMO using this bit. Other mods may use it. Check simultaneous rendering of all four addons, first-person sleeves and any conflicts in game.

| Layer | Local ARMO | Male and female mesh inputs |
|---|---|---|
| Body | 0x814 | Naked hands and body |
| Miner | 0x81C | Miner sleeves and lower body |
| Marine | 0x824 | UC Marine gloves, padded sleeves and lower body |
| Technician | 0x82C | Installed X-001 Technician suit by Smylz |

Wear one set and draw either mapped lead. The adapter checks at idle for a recognized equipped suit and an owned matching set. It only requests an equip if a guard set is already worn. It never grants a set. Unknown or conflicting mappings and missing inventory leave the existing set alone. Select the body fit manually after removing a suit. Automatic switching follows equipped records, so hiding a suit with a display preference may require manual selection. Set `bSwitchOwnedFits=0` under `[Aetherguard]` in ArcaneConduit.ini to disable switching. A custom `[AetherguardFits]` entry uses a suit editor ID as key and `Arc_ARMO_Aetherguard_<profile>` as value. The DLL may contain other changes from the shared checkout.

## Rebuild from the Starfield root

Use the local game archives, animation converter, Blender with Void SFG Bridge, SFCoreFixes, SFMAG authoring helpers, the current RoboKitten material template and the local Python environment with NumPy, SciPy and Pillow. The optional review renderer uses ModernGL and FFmpeg. Build the current MadScience DLL and the weapon mapping as described in the [combat guide](../../docs/Aetherguard-Concepts/Combat/README.md).

```powershell
$tools = "ArcaneConduit/tools/aetherguard"
python -B "$tools/rig.py"
python -B "$tools/layers.py"
python -B "$tools/armor.py"
& "D:/tools/Blender Foundation/Blender 5.0/blender.exe" -b -t 6 --python-exit-code 1 -P "$tools/export.py"
python -B "$tools/wear.py"
python -B "$tools/motion.py"
python -B "$tools/partners.py"
python -B "$tools/boots.py"
python -B "$tools/links.py"
python -B "$tools/chain.py"
python -B "$tools/graphs.py"
python -B "$tools/preview_chain.py"
python -B "$tools/preview.py" --movie --new
python -B "$tools/preview_pairs.py"
python -B "$tools/preview.py" --taekwondo
python -B "$tools/stage.py"
```

The `layers.py` options `--archive` and `--loose` add BA2 files and folders containing Meshes and Geometries. Pass `--layers custom.json` with paired keys such as `mybody_m` and `mybody_f`. Each value is a list of Data-relative skinned NIF paths covering the hands, arms, feet and calves. Supply the visible outer layer. Human bone names and standard skin transforms are required. Additional paired profiles are sorted alphabetically into the remaining record ranges, so keep the profile list stable when reusing test saves. Missing individual finger samples can fall back to a minimum envelope. Inspect the measurement counts in `fits.json`.

Each fit rebuilds the surfaces from bone-local samples. The output keeps the panel boundaries, material assignments, topology and bevel depths. The `Aetherguard.blend` shape keys allow offline interpolation between complete fits, with a separate LauncherClosed key and ChainOrigin empty. Use one fit key at a time starting from the male body basis. The NIFs use fixed baked fits. No live slider morph data or runtime chain deployment is attached. The earlier [slider bake](../../docs/Aetherguard-Concepts/Refined/bake_aetherguard_sliders.py) remains an independent authoring experiment.

## Checks and limits

The native export check decodes each skin, reconstructs vertices through the original human bind transforms, compares both point sets per bone, and checks weight sums. The motion build reads each AF back and verifies its timing and transform samples. Guards use a fixed hold. First person uses the available upper body and COM. The original full-body lunge casts from the right. Paired casts use the gauntlet side. The combat host controls travel and hit timing. The animation cues and credits are in the [style guide](../../docs/Aetherguard-Concepts/Combat/STYLES.md).

`chain.py` compares the braced wrist against each entry and the decoded strike channels at contact against the corresponding free-arm or boot clip. Review `Chain-Lunge.mp4` and `Chain-Lunge.png` for a quarter-speed demonstration of both arms. The viewer layers the tracks over a stationary stance with an approximate blend and simple blade and tether guides. It does not simulate native movement, weapon attacks or the in-game chain effect.

`check.py` compares the motion manifests with the source catalog and checks mirrored wrist, knee and ankle paths within 5 mm, excluding the fixed launcher. It checks selected contact poses for Cloud Hands, Single Whip, Golden Rooster, Side Thrust, Level Elbow, Head Round and Knee Wheel. It also exercises both leads, contact rounding, planted-ankle drift, abrupt joint changes, guard holds, return poses and synthetic narrow/wide fits on reduced vertex sets. These checks do not measure dynamic penetration, prove live graph selection, or validate real body slider changes. The remaining work is tracked in the [project TODO](../../docs/Aetherguard-Concepts/TODO.md).
