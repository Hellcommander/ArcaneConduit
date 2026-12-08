# Design inspiration — biometal hulls & living ships

This mod is **MadScience / Arcane Conduit** biometal content. It is **not**
affiliated with, endorsed by, or named after any third-party game.

Internal art pipeline folder `Assets/Transcendence/` is a **legacy codename**
(from an earlier AAMT import). Plugin load-order names use `MadScience_Biometal*`
instead.

## How to read the ship list

Three buckets — most lines are **not** 1:1 copies of anything:

1. **Nova Drift idea refs** — silhouette or role *vibes* from
   [Nova Drift](https://store.steampowered.com/app/858210/Nova_Drift/) (Chute
   Games / GHT Entertainment). Meshes and textures are **original generated art**.
2. **For-fun prompt drafts** — TRELLIS / SD moodboards and “what if we…” sketches.
   No direct game source; often iterated from an earlier prompt in the same family
   (e.g. Void Shark ← Space Shark prompt).
3. **Armor mechanics only** — Kronosaur *Transcendence* segment/spill model (see
   below). **Not** ship naming or silhouettes.

## Ship families

| Family | Bucket | Notes |
|--------|--------|--------|
| **Horn** (`scHorn*`) | Nova Drift ref | [Ceratotitan](https://nova-drift.fandom.com/wiki/Ceratotitan) mood — playable ND hull. Our mandible / elytra / drone escort is an extension. |
| **Leviathan** (`scLeviathan*`) | Nova Drift ref | Serpent / spike-leviathan *aesthetic* (boss/enemy tone in ND). White/cyan spiked serpent moodboard. |
| **Space Whale** (`scSpaceWhale*`) | Nova Drift ref | Maps to ND’s **Space Whale** — a **rare encounter**, not a normal playable hull. Capital/support role here. |
| **Space Manta** (`scSpaceManta*`) | Mixed | Support / area-control *tone* loosely ND-adjacent; layout mostly original. |
| **Space Shark** (`scSpaceShark*`) | Prompt draft | Steel-cyan predator line — **original “space shark” prompt**, not a specific ND hull. Scout → Hunter → Apex ranks. |
| **Void Shark** (`scVoidShark*`) | Prompt draft | **Void variant of the Space Shark prompt** (night-sea / phase predator). Same family structure, different art pass — not from Nova Drift. |
| **Biometal Dragon** (`scBiometalDragon*`) | Prompt draft | Copper-ember apex capital — original sketch. |
| **Void Squid** | Prompt draft | Creature / mount — original, not a player capital hull. |

Weapon module art in `weapon_registry.json` may cite Nova Drift **Blaster, Sword,
Firestorm** item *shapes* as icon/mood references — still not copied assets.

**Family combat roles** split unique GBFM kits (VoidShark, SpaceShark, SpaceManta,
Horn, Dragon, Leviathan, SpaceWhale) from ND BODY fauna (`scFauna*` Spectre,
Hullbreaker, Viper, Sentinel, Carrier, Battery). Leviathan BODY (115) stamps
the existing TX serpent family. Habits reimplement on Starfield
organs. See `SFCoreFixes/docs/SPEC-BiometalDrift.md`. Wild-tissue habits, evolved-ship
tier habits, and lifetime weapon-XP slots are the same translation — runtime
bits, not a TX shop.

## Combat mechanics — separate from ship art

**Transcendence** — [Kronosaur Productions](https://www.kronosaur.com/) (the
space-RPG *Transcendence*, not this mod).

Only the **armor segment model** informed MadScience: angular plates, hull spill,
family plate layouts, veil pre-absorb. See `SFCoreFixes/docs/SPEC-BiometalArmor.md`.
We do **not** use the *Transcendence* name in plugin filenames or marketing.

**Mutagens** — lore for editing a living hull (ship-builder swaps, family morphs,
organ material/corruption). Not mechanical module installs. See
`SFCoreFixes/docs/SPEC-BiometalMutagen.md`.

**Pilot bond** — biometal ships are incomplete organisms; a bonded mind supplies
intent and instability governance. See `SFCoreFixes/docs/SPEC-BiometalBond.md`.

## Other homages (non-ship)

| Source | Used for |
|--------|----------|
| **Mages of Mystralia** — Borealys | Arcane Conduit spell grid |
| **Warframe** — Digital Extremes | Host of Chains ability *shape* |
| **The Elder Scrolls V: Skyrim** — Bethesda | Conduit school framing |

Trademarks belong to their owners. Fan work only.
