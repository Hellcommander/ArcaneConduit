# Creature references

Reference images supplied by the user on 2026-12-04 for new Arcane Conduit creatures.
Folder names are working labels, not final creature names.

Built so far: `thornquill_rat` (from image `b`); in game it draws, textured and on four legs
(2026-12-04, `thornquill_rat/ingame_20261204.jpg`), after its skeleton got a `Root` bone. Job `SFMAG/dist/jobs/thornquill_rat`,
tools `SFMAG/tools/blender/_thornquill_rat.py`, `ArcaneConduit/tools/thornquill_rat_assets.py`
and `inject_thornquill_rat.py`.

Robo-Kitten companion (2026-12-07): `robo_kitten/a.webp` (made by the user with Microsoft Designer; reference for the meshes only), a chrome robot kitten with red eyes and seams and a
scorpion blade tail. Design draft: `docs/ROBO_KITTEN.md`. Not built yet.

## Ready-made meshes from the Diablo II: Resurrected mod work

The user said these TRELLIS meshes may be reused here. They are under
`%LOCALAPPDATA%\Packages\Claude_pzs8sxrjxfjjc\LocalCache\Local\D2RModAssets\bodies\`
(about 140 GLBs; `<name>_body.glb` is the finished one, `*_anim.glb` has a UniRig skeleton).
Closest matches to the concepts below:

| Mesh | Looks like | Fits |
|---|---|---|
| `QuillRatDruid\concepts\qr_thornbear_body.glb` (103k tris) | Grey quilled rat-bear, green quill tips, long tail | `thornquill_rat` (heavier variant) |
| `QuillRatDruid\pack\qr_spikecoat_body.glb` | Toothy reptile, brown quill fan, vines | `thornquill_reptile` |
| `QuillRatDruid\bear\qr_quill_bear_body.glb` | Gaunt spiked biped with a beak and whip tail | `venomquill_hound` (loosely) |
| `QuillRatDruid\bear\c8093_try\fixed.glb` | Black porcupine bear | none yet |
| `DruidBaromancy\brm_stormelemental`, `brm_airelemental` | Storm / air elementals | `storm_elemental` |
| `DruidCindertusk\ctk_*_boar_body.glb` | Boars | none yet |

## Concepts

| Folder | Images | What it shows | Body plan |
|---|---|---|---|
| `thornquill_rat` | 4 | Grey giant rat, black/cream banded quills with green tips, vines and white/yellow flowers through the quills, yellow incisors, green eyes, bare pink tail. `c` has stitched scars. | Quadruped, low crouch |
| `thornquill_reptile` | 4 | Same quill/vine/flower dressing on a mossy scaled reptile with a toothy snout and spiked tail. `a` has long thin quills, `b`–`d` short thick horn-like ones. | Quadruped; `b` and `c` rear up on the hind legs |
| `venomquill_hound` | 4 | Black hairless hound, tan underside, long dark quills with glowing green tips, quill tufts on the forelegs, hooked tail tip, open snarling jaw. | Quadruped, long legs |
| `mossbark_treant` | 2 | Bark-and-moss beast with a huge curled thorned tail, leaf mane, flowers and mushrooms on the shoulders. | Hunched biped, heavy forearms |
| `chitin_bear` | 1 | Cream-furred bear with spiked bronze chitin plates on the limbs, antennae, insect wings, ringed tail. | Upright biped |
| `tendril_wraith` | 1 | Pale root/hair figure with glowing eyes, long drifting tendrils, clawed hands. | Tall humanoid |
| `storm_elemental` | 2 | Humanoid made of blue-white lightning filaments, branching hair, trailing root-like legs. | Floating humanoid |
| `flame_dancer` | 1 | Humanoid made of flame, mid-dance. | Humanoid |
| `barkhide_raptor` | 1 | Brown bark-textured theropod, grey-green back, long dorsal spines, whip tail, large hand claws. | Biped, long arms |

Second batch (2026-12-04, "other art that could be used as references for creatures and npcs"):

| Folder | Images | What it shows | Body plan |
|---|---|---|---|
| `forest_troll` | 1 | Green-skinned troll with wild moss hair and beard, pointed ears, earrings, bark wraps, holding a glowing twig staff. NPC candidate. | Squat humanoid, big hands and feet |
| `fungal_brute` | 1 | Ochre lumpy giant with green growths, magenta slime, hooked spines, two bead eyes and a mouth of hanging purple tendrils. | Heavy biped |
| `spiked_maw_brute` | 3 | Round-bodied brute covered in long horn spikes with a huge fanged mouth and drooling pale belly. `a` teal/orange, `b` grey/orange with many eyes, `c` purple with large claws. | Heavy biped, short legs |
| `ember_tendril_giant` | 1 | Tall red sinew figure with glowing orange nodules in the chest and head, tentacles from the head and back. | Tall humanoid |
| `tendril_wraith` | +1 (`b`) | Pale root-skinned humanoid with antler-like tendrils and a tail, standing in a cave. Clean neutral pose. | Tall humanoid |
| `storm_stalker` | 1 | Lean armoured quadruped with a beaked head, glowing cyan cores and lightning for mane and tail. | Quadruped, long legs |
| `fuzzy_spider_cat` | 1 | Round grey-and-red furry spider with a kitten face, large eyes and long white bristles. | Eight-legged, low |
| `mimic_tome` | 1 | Leather spellbook with an eye and fanged mouth in the cover and ribbon bookmarks as limbs. | Floating prop creature |
| `winged_chimera` | 1 | Muscular horned biped with a red mane, tusks, iridescent insect wings, scaled limb plates and a segmented tail. (The labels on the sheet are nonsense text.) | Winged biped |
| `kelp_mare` | 1 | Dark horse with a mane and tail of green and yellow kelp strands, glowing eyes, wading in water. | Quadruped, horse |

The three quilled families share one visual language (banded quills, green tips) and could be
one creature line in three tiers. The quills are dense, thin geometry: expect them to need
alpha cards or a simplified spine mesh rather than a straight image-to-mesh pass.

Images with backgrounds (`tendril_wraith`, `storm_elemental`, `flame_dancer`) need the
background removed and a neutral pose before they are usable as mesh-generation input.
