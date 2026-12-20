# Arcane Conduit as its own weapon type (design, 2026-12-06)

Status: **proposal, nothing in the ESM changed yet.** Asks the user to approve the stages at the end.

User, 2026-12-06: "why does it even need a donor now, we should maybe have it as its own weapon type like
powerfist mod does" and "we could also have its own behaviors to support it being a spell casting engine".

## 1. What `Arc_Weap_Conduit` (FE000993) still takes from the Big Bang

Dumped with `patch_record._subs`-style parsing next to vanilla `BigBang` (0026D963). Already ours: models
(MODL/MOD4 `weap_conduit_base.nif`), name, DESC, APPR slots `ap_Arc_Conduit_*`, default template parts
`Arc_OMOD_*`, projectile `Arc_Proj_Fireburst`, ammo `AmmoParticleFuseLight`, projectile count 1.

| Field | Value now | Where it comes from | What it does |
|---|---|---|---|
| KWDA `AnimBigBang` 0016ADB9 | Big Bang | animation archetype | adds folder `...\gripextendedvertical\bigbang\` (Big Bang equip, fire, reload, sprint) |
| KWDA `AnimGripExtendedVertical` 0001EC33 | shared grip | grip | base two-hand pose; also used by AR99, MagShear, MagSniper, DrumBeat, rocket launcher |
| KWDA `ma_BigBang` 001F70E5 | Big Bang | mod association (TNAM 5) | lets Big Bang mods attach |
| KWDA `UI_Icon_BigBang`, `WeaponTypeDisplay_ParticleShotgun`, `ReticleTypeShotgun`, `WeaponTypeShotgun`, `WeaponTypeParticleBeam`, `s_40_Hand_Shotgun_Bigbang`, `ManufacturerCombaTech` | Big Bang | UI icon, type text, reticle, perk/type checks, sound switch | it shows and counts as a CombaTech particle shotgun |
| KWDA `ma_Arc_Conduit` FE000271 | ours | | already there |
| BFCB AnimationGraph: ANAM `FXAmmoCounterIndex.agx`, BNAM `skeleton.rig` | Big Bang | the gun's own graph (not the player's) | drives the Big Bang's ammo-counter display |
| REFL effect sequence `WeapFX_AmmoCount_BigBang_Seq01` 000CC4D4, PTCL particle component | Big Bang | | the ammo-counter FX |
| QUPA `mod_BigBang_Quality_01..06` | Big Bang | quality upgrades | Big Bang tiers |
| OBTS template keeps `mod_BigBang_ParticleWeapons`, `mod_AVM_Weapon_Skin_Null`, `mod_wep_ranged_statUpgrade_None`, `mod_Legendary_Wep_4_None` | mixed | | skin / stat upgrade / legendary slots are generic (keep); `ParticleWeapons` is Big Bang only (not yet checked what it sets) |
| WAIM `ZM_BigBang_IronSights`, aim model `BigBang_SA_AM`, `Rifle_AAM`, `LaserSight_Green_OSM` | Big Bang | zoom, recoil/spread, aim assist | sights and sway feel like the shotgun |
| WVIS impact set `FXParticleShotguntImpactSet` | Big Bang | | shotgun hit decals |
| WAUD (288 bytes, Wwise GUIDs) | Big Bang | | fire/reload/dry-fire sounds |
| WFIR, WDMG, DAMA, WGEN (`HeavyGun_BD`), WMEL, QNAM, WRLO, WTRM, WTUR | Big Bang numbers | | fire rate, damage, range, melee bash, equip times |
| WCHG | `0..0 1.0 0 0` (charge off) | Big Bang | no charge mechanic |
| WAM2 ammo / capacity 8 | fuse cell, mag 8 | Big Bang | the engine reloads every 8 shots; the spell trigger IS the cell drop (`Triggers.cpp PollFire`) |
| APPR `ap_Legendary_rank_1..4`, `ap_AVM_Weapon_Skin`, `ap_weapon_gun_StatUpgrade` | generic | kept on purpose | legendary, skins, stat upgrades |
| INRD `dn_CommonGun`, ETYP `BothHandsLeftOptional`, BIDS/BAMT | generic | | fine to keep |

## 2. How Starfield ties a weapon to animations (findings)

* **Player animation sets come from the race, not the weapon.** `HumanRace` has 158 subgraph blocks
  (SAKD actor keywords, STKD target keywords, SGNM graph `.agx`, SAPT folder list, SRAF). The gun blocks
  name a root folder in CamelCase (`Actors\Human\_1stPerson\Animations\Gun`, `Actors\Human\Animations\Gun`)
  and the engine **appends one folder per Anim keyword on the equipped weapon**, keyword name minus `Anim`,
  lower case: `AnimGripExtendedVertical` + `AnimBigBang` -> `gun\gripextendedvertical\bigbang\`. A clip
  missing there falls back to the parent folder. Mods can add a level too (`magsniper\largemag\`).
  No race block names `AnimBigBang` at all; the keyword name is the folder.
* **The `.agx` graphs are XML text** (`Human_Root.agx`, `1stPerson_Gun.agx`, `Player_Gun.agx`,
  `NPC_Gun.agx` in `Starfield - Animations.ba2`). Animation nodes name an Event, not a file; the files
  come from `Meshes\AnimTextData\AnimationFileData\<key>.txt`, one per (graph, folder stack).
  The key's low half is BSCRC32 of the graph path (matches `1stPerson_Gun.agx` and
  `NPC_Gun_ZeroG_Wrapping.agx`); the high half is **not** the CRC of any single folder of the stack
  (tried every combination of grip/bigbang/player/pirate): it hashes the whole keyword stack somehow. Unsolved.
* **So a brand-new archetype folder (`AnimArcConduit` -> `...\arcconduit\`) needs a data file the game can
  find.** Two routes: (a) SAM (`SfAnimIndexLoader.dll`, installed, idle: "aucun fragment actif") merges mod
  lists `<Mod>\animations.txt` / `animations_<n>.txt` and `anim_events.xtbl` / `anim_syncs.xtbl` fragments
  into the index at preload; its exact line format is unknown (Nexus page refuses automated reads,
  needs the user or the readme); (b) reverse the high hash (decompile next to `FUN_1422ab9a0`,
  `SFCoreFixes/tools/re/out/animtext-decomp.txt`).
* **New one-off clips need none of that.** Player Aid Animations (installed) ships 51 new `.af/.afx`
  clips (3rd and 1st person) in its `- Main.ba2` with **no AnimTextData files and no SFSE**: each clip is an
  IDLE record, `ENAM DynamicIdle`, `DNAM AnimTextData\Tables\Graphs\Human_Root.agx` (or
  `Human_1stPersonRoot.agx`), `GNAM actors\human\animations\<file>.af`. Played on demand. Our rule still
  holds: clips must sit in `ArcaneConduit - Main.ba2`.
* **CASSILIA's Power Fist ships no animation.** "Its own weapon type" there means: an unarmed WEAP
  (`AnimUnarmed`, `WeaponTypeUnarmed`, `WeaponTypeMelee1H`, ETYP RightHand, no ANAM/BNAM graph, no
  ammo) with its own models, plus separate `_1st.nif` models in MOD4. It picked a different vanilla
  archetype; it did not make a new one.
* **The engine already has charge and cast clips on our grip.** 1st person
  `gun\gripextendedvertical\`: `ChargeUp`, `ChargeHold`, `ChargeDown`, `BoltCharge`, `CastSelf`,
  `CastTarget` (+ `sighted_*`); 3rd person `gun\griprifle\player\` has 6 charge clips. They play for
  weapons with WCHG charge on: vanilla `MagSniper` (same grip, WCHG `0.85 s, 0.3, 2.0, flags 01 01`),
  `Novablast`, `AutoRivet`. `CastSelf`/`CastTarget` are most likely the Starborn-power casts with a gun
  drawn (event name not yet found).
* **The DLL can read the trigger itself.** `Input.cpp` already sees raw mouse-left press, hold time and
  release, and can swallow events. So hold / release casting does not depend on the engine shot.

## 3. Casting behaviours

The Conduit stops being "a gun that also casts". The trigger casts the docked grid spell; the gun's own
shot is only the spell's carrier bolt (already so in `LiveProjectile.cpp`).

| Behaviour | Feel | Spells / schools that fit | Animation |
|---|---|---|---|
| **Tap cast** | click = one cast | bolts: Pyrolysis, Cryonics, Voltaics, Kinetics projectiles | vanilla `FireSingle` of the grip (exists) |
| **Charge and release** | hold to gather, release fires; power and essence scale with charge, overcharge backfires | Gravitics, Celestial, Photonics, heavy Pyrolysis, Hydromancy waves | vanilla `ChargeUp/Hold/Down` via WCHG (exists, 1p + 3p) |
| **Channel** | hold = continuous stream, essence drains per second, release stops | FlameLance, ConductorStream, SteamCone, Atmospherics, Voltaics beams, Tether spells | loop: vanilla `ChargeHold` first; own loop clip later (new) |
| **Self cast** | short press on a self spell: ward, mend, cloak, haste | Vitalics, Bindings wards, Illumination, Osmotics, Shadowphase | vanilla `CastSelf` (exists, 1p; event unknown) or own IDLE (new) |
| **Place / glyph** | aim at ground, release plants a rune/construct | Runics (Glyph, WatchRune), Clockwork, Synthetics, Groundburst | vanilla `CastTarget` (exists, 1p) or own "trace a sigil" IDLE (new) |
| **No reload** | no magazine; a cell is spent only on cast cost (as now, via rebate) or never | all | `reload` never plays; when out of essence: own "vent / recharge" IDLE (new), else a dry-fire click |
| **Stance** | spells ready: Conduit held lower, off-hand free and glowing | all | needs own idle/sprint set = new archetype folder (SAM or RE route), last |

Per-school data (charge time, channel drain, behaviour kind) belongs in `schools.json`, read by the DLL,
so new schools need no ESM change.

### Reference model: Skyrim SE (user's idea, 2026-12-06)

Skyrim's spell model is the closest proven design for this; used as a **reference for rules and
numbers only**. Its files are not ported: Bethesda's rules forbid moving assets between their games,
and its `.hkx` behaviours/animations do not load in Starfield anyway. Counts from `Skyrim.esm` SPEL
`SPIT` (casting type x delivery, spells only):

| Skyrim casting type + delivery | spells | charge time | Conduit behaviour |
|---|---|---|---|
| fire-and-forget, aimed | 124 | 0-3 s, median 0.5 | tap (charge 0) or charge-and-release (charge > 0) |
| fire-and-forget, self | 88 | median 0.5 | self cast |
| fire-and-forget, touch | 70 | median 0 | short-range tap (bash range) |
| concentration, aimed | 64 | 0 | channel: starts at once, drains per second |
| fire-and-forget, target location | 24 | median 0.5, up to 5 | place / glyph (Skyrim runes, conjurations) |
| fire-and-forget, target actor | 18 | median 0.5 | lock-on cast at the targeted actor |
| concentration, self | 16 | 0 | held self cast: wards (`Ward.cpp`), heal over time |

Rules worth copying: charge must complete before release fires (an early release fizzles); concentration
spells have no charge and pay cost per second; casting slows walking; a held, charged spell can be kept
ready and released later; dual casting (Skyrim: both hands, 2.2x power, more cost) maps to an
**overcharge** that feeds both grid halves or a second cell into one cast. Defaults per behaviour: tap 0 s,
charge 0.5 s (big spells up to 3 s), place 0.5 s, channel 0 s.

### Reference: how Skyrim mods reworked casting (ideas only, nothing ported)

User pointed at *Magic Casting Behavior Overhaul* (Nexus SSE 168499, read 2026-12-06). What it does, and
what we take from it:

| Their mechanic | Our version |
|---|---|
| Fire-and-forget casts become **attack-style animations** with root motion (a step into the cast) instead of "hold hand up, wait, release" | a cast is a short committed motion of the Conduit (thrust, sweep, plant); concentration/channel keeps the hold pose, as theirs does |
| **Charge time -> animation speed**: no waiting pose; slow spells play a slower cast clip (curve: base time, shortest/longest, min/max speed, exponential factor; ini + in-game menu) | per-spell charge time from `schools.json` drives the playback speed of the cast clip (graph variable or IDLE speed); same curve parameters in `ArcaneConduit.ini` |
| **Release on an animation event** (`MRh/MLh_SpellFire_Event`), with a payload saying which hand it leaves | the spell fires on an event inside the clip (our `.afx` annotation), the DLL listens to the player's animation-graph events and calls `Spells::Cast` then; payload names the emitter (barrel, focus, off hand) |
| **Combo windows** (`WinOpen`/`WinClose`, "next" variables, 10 variants per side, MCO-style): a cast pressed inside the window chains into the next variant | cast chains: consecutive grid casts inside the window play the next variant and can add a combo bonus (fits `DualCast.cpp` / grid sequences) |
| **Recovery** event (cancel the tail into movement) | same: after the release frame, moving cancels the clip |
| Separate player/NPC switches, NPC speed factor | same switches for NPC casters (`Casters.cpp`) |
| Dual casting has its own clip set | overcharge (both grid halves) gets its own clip |

Other Skyrim mod patterns from a search (same day): hotkey / quick cast without equipping (our grid
hotkeys and spell pages already do this), ward hotkeys that block and reflect with a well-timed ward
("perfect ward" -> `Ward.cpp`), charged spells with knockback or several charge levels, and global
charge-time scalers (instant cast as an option). This affects **stages 3-4**: every new cast clip needs
a release event and a combo window, and charge time becomes clip speed rather than a waiting pose.

*Inquisitor Remake: Warlock* (Nexus SSE 140394, read 2026-12-06): all fire-and-forget casts become one
consistent MCO-like animation set; a **casting mode** ("Warlock Mode") entered by hotkey or a gesture
(step back + double sneak while a spell is held) lasts 60 s, gives small buffs and turns on **special
actions** (jump while casting = a per-spell-type special move); NPCs can be given the mode. Ours:
a **Conduit stance** toggled by a key or gesture (stage 5's stance set), timed or heat-bound
(`Overheat.cpp`), with a special action on jump/dodge while casting per behaviour (blink after a
charge, ground slam for place, sweep for channel); NPC casters through `Casters.cpp`.

*Pandora Behaviour Engine+* (GitHub Monitor221hz, read 2026-12-06): instead of every mod shipping
whole replaced behaviour files (which collide), mods ship small XML patches
(`<patch>` with `<replace>/<insert>/<append>` of `<edit path="#node/...">`), animation-list fragments
and, experimentally, whole graphs injected into a named state machine; Pandora merges all of them in
priority order and writes the game files. Starfield parallel: the `.agx` graphs are XML too, and SAM
already merges animation-list fragments. Rule for us: **never ship a whole replaced vanilla `.agx`**
(Player Aid Animations does, and is incompatible with any other mod that touches
`Biped_IdleTurning.agx`); patch or inject, or stay on DynamicIdle IDLEs.

## 4. Staged plan

Every ESM change is an in-place patch of `Arc_Weap_Conduit` (and new KYWD/IDLE records, if approved) via a
`conduit_weapon.py record` step, staged to `Build\Data`, installed with
`Tools/install_build.py --only ArcaneConduit.esm --allow-factory-esm --apply`. Bot tests through MO2 with
the GPU lease; the bot never moves the player or the camera; drawn-in-hand looks are checked by the user.

1. **Own identity, same hands (ESM only, small).** Drop `AnimBigBang`, `ma_BigBang`, `UI_Icon_BigBang`,
   `WeaponTypeShotgun`, `WeaponTypeDisplay_ParticleShotgun`, `ReticleTypeShotgun`,
   `ManufacturerCombaTech`, Big Bang QUPA and `mod_BigBang_ParticleWeapons`; drop the ammo-counter graph
   (ANAM/BNAM) and REFL/PTCL components. Keep `AnimGripExtendedVertical` (the generic two-hand set).
   Add own KYWDs `WeaponTypeArcConduit` and `ManufacturerArcane` (display only). Reticle -> a single-dot
   one. Risk: `s_40_Hand_Shotgun_Bigbang` may select the firing sound; check WAUD before dropping it.
   Test: equip, fire, sprint, bash in game; the generic grip clips play.
   **Done 2026-12-06 23:02** (`conduit_weapon.py identity`), bot run `conduit_identity_20261206-230505`
   PASS 17/17 (equip, held, draw). Sound keyword kept; no new KYWDs (in-place rule), so the type
   label and manufacturer are empty for now.
2. **No reload done 2026-12-06 23:10** (`conduit_weapon.py noreload`, magazine 8 -> 999). Cast path
   still works (run `conduit_cast_check_20261206-231246`: the cast went out; its essence check is
   timing-flaky because regen refills 12 essence in 3 s). Fixed on the way: `patch_record.rewrite`
   threw away same-size edits (it compared group lengths, not bytes). **Charge is on hold:** engine
   charge fires on release, but Conductor Stream and Electric Charge cast on press and run while the
   trigger is held (`Input::Held(kMouseLeft)`), so a weapon-wide WCHG would break them. Charge has to
   come per behaviour from the DLL (stage 3), or WCHG switched per docked spell at runtime.
   **Charge done 2026-12-07 02:03 (DLL, user's choice: engine charge per docked spell).**
   `ChargeMode.cpp` (MadScience): every 0.25 s while the Conduit is equipped and the trigger is up,
   compiles the grid; root branch without a hold spell -> writes charge values into the equipped
   instance's charge block (+0x30: +0x10 full-power s, +0x14 min power, +0x18 crit bonus, +0x1C/+0x1D
   flags; found by dumping MagSniper/Novablast/AutoRivet/Microgun/BigBang, equal to WCHG), else puts
   the weapon's own values back. Spell shot damage x (min..1 by hold time); INI `[ChargeMode]`.
   Bot run `conduit_chargemode_20261207-020223`: Emberlance -> charge, Flame Lance -> press, back
   again, trigger cast still goes out. **Not verified (needs hands):** that the engine really holds
   and fires on release after a live switch, the charge clips, and the power scaling.
   Limits: plain Papyrus spells (VmBridge::CastSpell) are not scaled, only shots with a damage value.
   Original stage 2 text: **No reload + charge (ESM + DLL).** WCHG on (MagSniper pattern, per-spell time set at runtime);
   capacity so high reload never comes, or ammo none with the DLL taking the trigger from `Input`
   instead of the cell drop. `Spells::Cast` on release, with charge fraction -> power/cost.
3. **Behaviours in the DLL — installed 2026-12-07 03:10, bot run `conduit_behaviours_20261207-031028` PASS 56/56** (Emberlance charge 0.5 s, Flame Lance channel, Arcbolt tap, Gravlance channel because it is a Wave ray, Oathglyph place, Mendfield self). Hold/release feel and power scaling still need a hand test. `Behaviour.cpp` resolves the
   root branch's primary spell to tap / charge / channel / self / place: hold module (incl. Flux
   *beam* profiles via new `FluxRuntime::ModeName`) -> channel; `behaviours.json` "spells" entry;
   self from ward/cloak/self keywords (and Flux ward/cloak); place from glyph/watch rune/well/field/
   frost wall/portal/lattice/device keywords (and Flux field/bloom/summon); then "schools"; then
   "default" (charge 0.5 s). Charge and place make the engine charge with that spell's full-power time
   and min power (ChargeMode); tap, self and channel fire on press. Data:
   `SFCoreFixes/plugins/ArcaneConduit/behaviours.json`, staged to
   `Data/SFSE/Plugins/ArcaneConduit/behaviours.json`. School defaults follow Skyrim's numbers (reference
   only): Pyrolysis/Cryonics 0.5 s, Kinetics/Atmospherics 0.6, Entropy/Abyssal 0.7,
   Hydromancy/Photonics 0.8, Gravitics 1.2, Celestial 1.5; Voltaics/Phasics/Tactics/Bindings tap;
   Vitalics/Illumination/Osmotics self; Runics/Synthetics place 0.5, Clockwork 0.7. Check scenario:
   `conduit_behaviours.json`. Finished 2026-12-07 03:23: self casts send the graph event `CastSelfStart`
   (gunactions.agx; the Starborn-power cast with a gun drawn) after a successful trigger cast; bot run
   `conduit_selfcast_20261207-032254`: "handled by the graph" (the clip itself not seen: the bot's view
   does not show the gun). Flora beams now pay `[ChargeMode] fChannelEssencePerSecond` (4/s) while held;
   every other channel module already had its own cost (ElectricCharge pays in heat/O2).
   **World ray FIXED 2026-12-07 04:15.** The game's CastRay wrapper casts in a global world that is
   empty indoors. `WorldRay` now casts directly in the caster's cell world, chosen like the engine
   does (callers of ExtraHavok GetWorld rva 0x5105C0): cell = ref+0xB0; cell+0x48 bit 1 = interior ->
   ExtraHavok (type 1) in the list at cell+0x50 -> bhkWorld (+0x18) -> hknpWorld (+0x50); exterior ->
   `*(base+0x61DF6E8)`; then the world interface (world+0x20) slot 41. Positions are metres. Bot run
   `conduit_worldray_20261207-041519`: route "cell direct", hits ceiling/walls; exteriors untested.
   `Havok::NPWorld` skipped the interior check and crashed on QASmoke (crash log 2026-12-07-03-53-46).
   **Fixed 04:45:** it now calls `WorldRay::CellWorld` (the same guarded engine-style lookup, also
   used by the ray; run `conduit_worldray_20261207-044827` found the cell world, no crash). Its only
   user inside Havok.cpp is `ApplyLinearVelocity` (Drive / Impulse on loose physics objects), which the
   QASmoke bot test does not reach (no loose objects): `conduit_havokworld` ran clean but did not call it.
   **Two-pull aim marker (user's idea) done 04:25:** `PlaceAim.cpp`, INI `[PlaceAim]`: place spells fire
   on press; 1st pull = marker on the floor where you aim (aim hit or full range, then down to the
   floor; fuse cell refunded; small VisualFx burst every 0.2 s), 2nd pull casts there (Glyph / Watch
   Rune / Lattice use it). Cancel: holster, other spell, 15 s. Bot run `conduit_placeaim_20261207-042436`
   PASS 42/42 (marker at 25 m on the floor, cast at it). Marker look not judged.
   **05:00: every place kind reads the marker.** Field/Well (`Field::Placement`), Portal (`Placement`,
   +launch height in air), Device (`Placement`, not drones), Frost Wall (root cast in `Spells.cpp` passes
   the marker as its origin, so the wall is fabricated there), Flux field (`FireField`), Flux summon
   (gathers above the marker), Flux bloom (`Bloom::AimFrom` flies at it). `PlaceAim::TakePoint` logs
   `[PlaceAim] marker point taken for placement`. Bot scenario `conduit_placekinds` (Gravity Well,
   Nanite Gate, Hardpoint). Frost Wall has no catalog rune, so it is not bot-tested.
   **First run `conduit_placekinds_20261207-050204`: CRASH 2 s after the Gravity Well cast.** Marker up
   at (-3.30, 24.31, 0), cast at it, `Field` took the point (log ok), hazard refused (anchor = player),
   field sounds + Construct body at the marker; then AV at `Starfield.exe+0588FE5` inside
   `TES::FilterRefsByRadius<FilterReferencesForAllKeywordsOfSet<CollectReferences>>` (radius 150.0)
   called from the Papyrus VM: a script's FindAllReferencesWithKeyword-style scan read a garbage ref
   (RAX 0x3F52E2EABF112178). None of our .pex call such a scan (third-party ones do: SWAP_PlayerScript,
   Strut_Config, OUT, FTL). New signature (no earlier crash log has it). Not yet known whether the
   marker is the cause or Gravity Well crashes anyway; suspects: `Construct::SpawnAt` at a far point
   (pooled dummy ref gets `data.location` written directly, or a prop adopted there), `Vortex::ApplyForces`
   with `projectiles = true`. Re-runs could not start: OSF Settings aborts in SFSEPlugin_Preload after
   the crash (same as 03:54), needs an MO2 restart.
   **05:40 follow-up.** The units session's run (`2026-12-07-05-29-04.log`) hit the same crash after
   Gravity Well, so units are not the cause. Control `conduit_gravitywell_control` (temporary Data INI
   `[PlaceAim] bEnabled=0`, since removed): Gravity Well cast at the caster's feet, game froze about 3 s
   later (bot wait stalled), logs ran on for 50 s, then the game closed with no crash log.
   CORRECTION: the user closed that game by hand (the field's loop sound was annoying), so the
   control did NOT crash; only casts at the marker have crashed (3 of 3). The marker placement is
   therefore still a suspect. Construct spawn logs were raised to INFO (adopted prop / pooled dummy /
   PlaceConstruct) for the next run; that run was stopped (the launch hung at startup).
   **06:10 FIXED (cause + fix).** Short run `conduit_gravitywell_marker_20261207-060308` crashed the same
   way; log: `[Construct] SpawnAt: no prop, no pooled dummy; PlaceConstruct on 00000014`, i.e. the
   field's DEST construct body was PlaceAtMe'd ON THE PLAYER (inside the capsule), and Field's hazard
   was anchored on the caster too (refused, so nothing visible: the user saw no gravity field). Crash
   regs: the ref's +0x68 held two floats (freed and reused memory). Fix: new Papyrus
   `arc_conduitcast.PlaceConstructAt` / `PlaceHazardAt` (PlaceAtMe disabled on the anchor,
   SetPosition, Enable), `VmBridge::PlaceConstructAt/PlaceHazardAt`; `Construct::SpawnAt` and
   `Field::PlaceZone` use the zone point. Run `conduit_gravitywell_marker_20261207-060946`: PASS 39/39,
   no crash through the field's whole life (~8 s), construct body + hazard visible at the marker
   (screenshot). Other modules still anchor hazards on the caster (refused): Angel, BreachMark,
   Cograil, CryoCrust, Glyph, GravTether, Horology, Flail, ElectricOrb, FlameLance, DimRift, ...
   **06:25 update.** The 06:10 pass was luck (the bot killed the game just as the field ended);
   `conduit_placekinds_20261207-061601` crashed again 8.4 s after the cast = field end. At the end,
   `Construct::Burst` runs `MaterialFx::HitWorld` (radius >= 40, the whole room) and places an
   explosion. FluidProbe then removed game-created refs behind the engine's back:
   `Magic.cpp DisablePlacer` (FLP_BlastRef_* explosion markers) and `MorphDrive.cpp DisableRef`
   (BreakRef from DamageRadiusAs) set kDisabled + `SetDelete(true)` from C++, so the cell kept a ref
   the engine freed. Fix: `FLP::Morph::DeleteCreatedRef` dispatches Papyrus
   `arc_conduitcast.DeleteConstruct` (Disable + Delete) instead. Run
   `conduit_gravitywell_marker_20261207-062453` (waits 15 s past the field end): PASS, game alive.
   All hazards now go to the spell's own point: `PlaceHazardAt` / `PlaceTrackedHazardAt` (new Papyrus),
   refused within 2 m of the player; 18 template modules + Angel, Horror, Portal, Repair, Burgeoning,
   HostOfChains, Frostwall, LobbingGrenade, ChargedRunes, Hydra, Wildmagic, Device, DimRift,
   SpiralCold, ElectricOrb, Flail, FlameLance, LightningOrb, MagmaOrb, Meteorite, RatSwarm.
   Left: Angel sanctify (self ward) and Telekinesis (no target) stay on the caster (refused).
   Open: Burst radius literal 40/80 is legacy units (now 40/80 m), explosion is placed on the caster.
   **07:20 REAL ROOT CAUSE, FIXED.** With Construct off it still crashed, so a Vortex log was added:
   the field "steered projectiles" COCMarkerHeading, defaultLight01/04 and xxxMineWallSmooth6x6A.
   CommonLibSF's `RE::Projectile` had no FORMTYPE of its own (inherits kREFR), so
   `As<RE::Projectile>()` accepted every plain REFR; `SteerProjectile` then wrote `velocity` (+0x164)
   into 0xE0-byte refs, i.e. into the next ref's +0x68 keyword-form vtable (the two floats seen in
   every crash). Fix in `lib/commonlibsf`: `Projectile::FORMTYPE_FIRST/LAST` (kPMIS..kPEMI) and
   `TESForm::Is<T>` checks the range (subclasses keep their exact type). Affects all 28
   `As<RE::Projectile>` / `LookupByID<RE::Projectile>` users. Runs: `conduit_gravitywell_marker_
   20261207-071150` PASS 40/40 (15 s past the field end), `conduit_placekinds_20261207-072014` PASS
   72/72. The FluidProbe Papyrus-delete change and hazards-at-a-point stay (correct on their own).
   SFMAG.dll was not rebuilt with the header fix.
   Decompile (`SFCoreFixes/tools/re/out/filterrefs-crash.txt`, FUN_140588fa0): the bad pointer is the
   ref itself (`*(ref+0x68)` keyword-form vtable), i.e. a freed ref still listed in the cell, met by a
   third-party Papyrus keyword scan. Gravity Well's SPEL has only `Arc_MGEF_Slow` (no script).
   Suspects: Field's `Vortex::ApplyForces` (PullProjectiles / PullActors), `Construct::SpawnAt`.
   `conduit_placekinds_nogw_20261207-053808` (Nanite Gate + Hardpoint): **PASS 56/56**, both took the
   marker point.
   **Units: metres (unit pass 2026-12-07 05:24).** Ref positions, NiNode transforms and Havok bodies are
   metres, velocities m/s (QASmoke: actor (-3.40,-1.10,0.00), ragdoll bodies at the same x/y, 0.41/0.79 m up).
   Done: every metre×70 is gone (`kUnitsPerMeter` in 33 modules, `kUPerMeter` in LobbingGrenade/MagiTechRuntime/
   Spirally/Twining, `metres*70` helpers in Piercing/EnergyLeach/Groundburst/Storm), and the hardcoded unit
   literals in those modules plus Portal, FluxRuntime, ChargedRunes and Motion are now metres. Keys documented
   in legacy units stay as they are in the INI; `Config::ConvertLegacyUnits()` (end of Load) divides them by 70
   (`FromLegacyUnits`, Config.h), so the installed INI keeps its tuning: Motion (gravity 800 -> 11.4 m/s^2,
   min/max speed, step, tolerance, shove speed), Chain/Tether speed caps, Impact teleport distance, ArcingBolt,
   Frostwall, ElectricCharge, Mortar, NeedleShower, LobbingGrenade/Magma, Portal, Spirally, ChargedRunes burst
   radius, CatchProjectile/ReflectEnergy momentum. KE coefficients (EnergyLeach fKineticToPE, Flux
   fEnergyToDamage/Shove) scale by 70^2. ImportedSpellProfiles.json lengths/speeds are divided in `ParseProfile`.
   Built and installed (Backup/install-20261207-052411); in game `[Motion] gravity 11.4 m/s^2` confirms the
   load-time conversion. Bot: `conduit_placeaim_20261207-052652` PASS 42/42. `conduit_placekinds_20261207-052820`:
   Gravity Well cast + placement at the marker now pass (it used to crash 2 s after the cast); the game then
   crashed 9 s later at the Nanite Gate first pull with the SAME Papyrus `FilterRefsByRadius` AV
   (`Starfield.exe+0588FE5`, crash log 2026-12-07-05-29-04). Still unexplained; no unit module logs near it.
   **Not done (mod-wide):** ~250 other modules still use legacy-unit literals and their own unit INI keys
   (worst by scan: Device, Amalgam, DimRift, Hydro, Horror, Myconidra, VineOrb, Host, MaterialFx, SurfaceFlow,
   ElectricOrb, Liquid, Orbit, Hydra, PhantomStrike, Seeking). Shared helpers still in units: `MaterialFx::HitWorld`
   (radius floor 8, AfterBreak radii/pushes), Audio impact height thresholds, several VisualFx/FLP particle speeds.
   Open balance questions: tether energy via Kinetics::Solve, Groundburst projectile KE, EnergyLeach fMinSpeed=8
   (u/s or m/s?), Motion::Yank impulses (PortalPull), Voltspike fallbacks, MagiTechModifiers.json ranges.
   Full list: side-session note `unit_scale_pass_20261207.md`.
   Earlier: **Place at the aim point: ray ported, but it never hits (2026-12-07 03:44).** `WorldRay.{h,cpp}`
   (port of Climb's `Probe`; `Havok::ClosestHit` now uses it; Glyph/Watch Rune/Lattice try the aim
   hit first, then the old target/range placement). In game it binds and casts without fault, but
   gets NO HIT even for a ray straight down from above the player in QASmoke (bot run
   `conduit_worldray_20261207-034307`, `[WorldRay] self-test`). So Climb's ray has the same defect.
   Suspects: the wrapper reads a global world (`rva 0x5F601F8 -> +0x50`) that is not the interior
   cell's physics world (ArcaneConduit has `Havok::NPWorldOf(ref)`), or the query's filter/layer
   bytes. Needs RE before placement can use it. Earlier note: **Blocked: place at the aim point.** Glyph/Watch Rune/Lattice still put the rune at the caster's
   feet; landing it where the player aims needs a world raycast. `Havok::ClosestHit` is a stub, and the
   only mapped ray (`hknpBSWorld::CastRay`, rva 0x232F460, `plugins/Climb/src/Probe.cpp`) is unverified
   in game. Options: port Climb's ray once Climb is proven, or place on the Conduit round's impact
   (`Triggers::LastHit`), which needs the place modules to wait for impact.
   Original stage 3 text: **Behaviours in the DLL.** `behaviour` field per school/spell in `schools.json`; tap, charge,
   channel (drain per second, stops on release or empty), self, place. First with vanilla clips only.
4. **Own clips as IDLEs (new animation, Player Aid route).** Channel loop, self-cast, sigil trace,
   vent/recharge; 1p + 3p each; packed in `ArcaneConduit - Main.ba2`; played by the DLL. Authoring path
   for human clips is open (our pipeline so far only did creature rigs).
5. **Own archetype folder (`AnimArcConduit`), stance set.** Only after SAM's fragment format is known
   (user can paste the Nexus description) or the data-file high hash is reversed.

## Open questions for the user

* Approve stage 1 (the ESM-only identity patch) to start with?
* Keep fuse cells as the cost (current rebate model) or make the Conduit run on essence alone (no ammo
  item at all, trigger from the DLL)?
* Hold-to-charge for heavy schools, and hold-to-channel for streams, OK as the default feel?
