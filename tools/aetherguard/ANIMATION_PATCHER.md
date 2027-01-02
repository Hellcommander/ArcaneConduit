# Starfield Animation Patcher

This MO2 plugin builds virtual animation overrides for the active Starfield profile before launch. The standalone path uses Python's standard library, the installed game and enabled mods. It needs no Aetherguard or DualWield installation, ESM slots, build checkout or Python packages.

## Setup

1. Close MO2. Copy the included `plugins/StarfieldAnimationPatcher` folder into the MO2 application's `plugins` folder, keeping `__init__.py` and `animation_patch.py` together. Use only one mapper. Disable or move aside the previous `mo2_aetherguard.py` if it was installed.
2. Restart MO2. In Settings → Plugins → Starfield Animation Patcher, point `python` to an external Python 3.10 or newer interpreter. The initial setting is `D:/Python/Python314/python.exe` on this workstation.
3. Start `sfse_loader.exe` or `Starfield.exe` through MO2. Review `Build/StarfieldAnimationPatcher/last-run.json` under the game root. It lists the current mappings, source paths from low to high priority, and any conflicts left to load order.
4. Disable the mapper to revert. Never enable the cache itself as a mod. The mapper clears its virtual file list after each run. Game archives, source mods and profile files stay untouched.

The mapper uses the live MO2 plugin and mod lists. It recognizes plugin-named Main and Animations general BA2 files, including numbered parts, followed by loose Data folders and overwrite. Custom INI archive rules, hidden individual archive entries, MO2 file redirections from other mappers, alternate launchers and SAM fragments are outside this resolver. Give an existing compatibility patch the highest priority when mods intentionally replace the same behavior.

## What gets combined

- AGX graphs with a shared vanilla baseline use node GUIDs. Separate node edits and additions can coexist. One-based links are renumbered and checked after serialization. Embedded graphs stay local to their owning node. The merger checks for disconnected active branches and cycles. When a graph loses original nodes, changes global metadata or assigns competing behavior to the same node, the entire graph follows profile priority. Check the reported GUID before choosing a compatibility patch.
- Animation event, action and state tables accept additive rows. Offset registrations and the global animation file list combine compatible entries. Offset registrations retain source names even when a particular bank is absent.
- Complete, append-only V2 event and V4 generator pairs, and V5 offset and file-list pairs, are rebuilt together. Replacements, unexpected bank layouts, inconsistent pairs and conflicting additions fall back to the original providers.
- The patcher leaves individual AF/AFX clips, skeletons, plugin records and scripts alone. It cannot make conflicting replacements of the same motion play simultaneously. Two distinct behaviors can still disagree in game even if both graph branches validate.

The graph cache includes the winning and lower-priority inputs in order, the original game graph and the merger code. Cache integrity failures stop that launch. After closing MO2, the generated cache directory can be renamed to force regeneration. The next launch only maps outputs required by that profile.

## Optional Aetherguard integration

With `ArcaneConduit-Aetherguard.esm` enabled, the mapper switches to the local Aetherguard build adapter under `ArcaneConduit/tools/aetherguard/dynamic_patch.py`. That mode requires the matching staged archive, local checkout, build data, DualWield and normal build dependencies. Disable old Aetherguard overlays. The adapter merges external animation changes first, then applies the staged Aetherguard layers. Ordinary profiles bypass the adapter entirely.

## Preview a profile without launching

From the Starfield root, run the packaged script with a profile folder. Use `--mods` and `--overwrite` if those directories are outside the MO2 instance. Repeat `--source` for extra loose Data roots or BA2 paths in low-to-high priority. The standalone preview omits the optional Aetherguard adapter.

```powershell
$tool = "Build/StarfieldAnimationPatcher/MO2/plugins/StarfieldAnimationPatcher/animation_patch.py"
python -I -S -B -X utf8 "$tool" --profile "D:/ModOrganizer/Starfield/profiles/Default" --json
```

Only the Python files and documentation belong in the package. Keep generated overrides local because they contain game and mod data.
