# CS-770A live verification • 2026-12-29

## All 17 clip pairs • animation-8602

- [x] ~/Documents/Codex/cs770a-graph-8200/animation-8602/CS770A-17-Merged.zip replaces only the staged BA2 from animation-8583. Same older DLL. 34 arm clips, 113 archive entries, 19 melee sets, male and female wrist checks and 15 ZIP files passed offline. Build and test with the commands below.
- [ ] Firearm has an authored left-arm pose in the melee banks only. DualWield.ini allows AnimGripPistol and WeaponTypeMelee1H. UpdateField requires melee block ownership and ShieldStates has no firearm selection. Add an aim-aware gun graph path for compatible grips, preserve sights and reload, and check muzzle, reticle, plate coverage and prone before enabling. Confirm repeated cycles and procedural overrides for all new clips.
- [ ] Retest special input conflicts, camera restoration, hitscan and grenade returns, heat and reserve. Gate.h logs estimated lines to the chest. Confirm actual trajectory and prevented damage separately.
- [ ] Review the installed crystal material and opacity texture together, then outer armor curvature, shoulders, lower taper, seals, bevels, rear grip, cuff, strut and emitter. The current staged mesh retains the earlier cuff and palm edits.

## Dedicated melee clips • animation-8583

- [x] Staged ~/Documents/Codex/cs770a-graph-8200/animation-8583/CS770A-Melee-Merged.zip. All 15 entries checked. Only the DualWield archive changed from rebound-8403. The included DLL is the older 797ffa04 staging snapshot. Preserve newer installed work.
- [x] Build with python -B SFCoreFixes/plugins/DualWield/tools/cs770a_melee.py NEW_FOLDER and check with test_cs770a_melee.py against that folder. The original cs770a_graphs.py alone builds the shared-clip version. Six new AF files cover bash, sweep and rising strike in both views. All 19 ground melee sets and both sexes passed offline. No gun or zero-G graph changes.
- [ ] On the next approved run check bCS770ACombatStates=1, accepted events, actual clip playback, left wrist and glass standing and prone, right-hand and locomotion preservation, strike contact timing and recovery. Watch for third-person procedural arm placement overriding the clip, first-person wrist binding, and conflicts with other animation tables. No installation or game test in this pass.

## Earlier staged feature build

- [x] ~/Documents/Codex/cs770a-graph-8200/rebound-8403/CS770A-Merged.zip has 15 verified files. Normal DLL 797ffa04, preserved earlier mesh, animation and graph assets. Live DLL now starts 88C9C336 from other work. Do not use old restore manifests.
- [x] Custom states independent of BlockStart, one 50 ms retry per rejected transition. Physical guard permissions unchanged. Kick tries lower arc only after confirmed obstruction and requires a clear path. Logs guard loss, gap, cone and arc failures. Eight native suites passed offline.
- [ ] New named approval required for another run. Rebuild test instrumentation against current source. The previous next/fixture.py injects obsolete contact and ClearPounce diagnostics. Use the original fixture.py with the new production diagnostics instead. Test real incoming Spacer hits, graph events and rebound in both stances, then NPC carriers. No runtime verification of this revision.

## Historical 2026-12-28 setup

Current run supersedes paths below. One approved cs770a_shield_moves_merged_rebound through MO2. Do not repeat. Test root ~/Documents/Codex/cs770a-graph-8200/rebound-8261, Merged/Data and CS770A-Merged.zip are playable build 4297102D, any/MadScience.dll B1CB3A90 is QA ONLY. Project script modbot_rebound.psc and fixture.py are paired. Before restoring confirm game stopped and claim game. Run python -B "$q/swap.py" restore from Starfield root with q set to test root. manifest.json covers 18 paths. Keep logs.

- [x] Added any-carrier CS770_Body checks in either hand, nearest eligible plate and same-owner recheck. MSVC wall pounce test passed. New plant and kick tail fold validated offline.
- [ ] NPC shield rebound needs separate live evidence. The current run uses the player.
- [x] Temporary install verified 18 files, approval consumed by job bfdee92732324567, client session 26837, ModBot game claim 8285. Read SFCoreFixes/tools/modbot/runs/mcp-bfdee92732324567.log. No second launch.

- [x] Recovered rear.blend cuff and grip, verified packed meshes offline. Wall-jump clips and DLL built offline.
- [x] Preflight found no running game or heartbeat. Check again before installing.
- [x] Review fresh-cell scenario, obtain named approval, acquire claims, back up all changed files and record missing paths. No F8, saves, parallel GPU work or permanent install.
- [ ] Record standing and prone guard in first and third person. Inspect actual glass, hand, cuff, shield posture and clipping.
- [ ] Verify friendly Robo Kitten approaches, plants on raised plate, pushes off and strikes hostile in each stance. Ordinary Pounce does not count.
- [ ] Verify engine hitscan under extended held perfect parry in each stance. Require hitscan classification, return dispatch and target damage evidence separately.
- [x] Archive run ID, result.json, images and matching MadScience.log before another launch. Restore original bytes, remove only unchanged temporary additions, verify hashes and release leases.

Stage root is ~/Documents/Codex/cs770a-graph-8200. Use kitten-clips-8251/WallJump/Data (DLL CBE02770), states-8221/MadScience_DualWield - Main.ba2 and SkydiveRear02/Data. Live preflight DLL C8036787 and NIF 7261AA76. Set RoboKitten bShieldWallJumpClips in ArcaneConduit.ini and DualWield bCS770AGraphBranch, bCS770ACombatStates, bTestPerfectParry, bTraceShieldMount in MadScience.ini temporarily.

Earlier security_pose and shield_moves_merged approvals consumed. Their runs predate these changes. Security shield missing, first-person center ray through glass 5/204, third-person standing visibility unresolved. No prior proof of hitscan or rebound. Follow project ModBot instructions for new runs.

## Completed run and next steps • 15:43
- [x] Job bfdee92732324567 finished. No abort. 112 passed, 8 failed, 0 skipped in SFCoreFixes/tools/modbot/runs/cs770a_shield_moves_merged_rebound_20261228-154055. Matching run.log and prone.log in rebound-8261. Game stopped and all 18 paths restored and verified. No further GPU authorization. Do not repeat old swap or old job.
- [x] Test confirmed physical guard 6/6 and held perfect test mode. BlockStart first request rejected 6/6, retry accepted 2/6. Standing first person lens remains left, standing third person obscures shield, both low views actually third person. Prone upright. Need independent camera for grip, glass, tail and contact.
- [x] Approach and graph 15 read back twice, owner 14. No push, graph 16 or landing. Target health 5020 unchanged. No ShieldGate or ShieldRedirect. 0xA78 is ThornquillRat, an invalid rifle fixture. Flag 0x481F active for four trials and reset before jumps.
- [x] Corrected source scenario uses LvlSpacer, rifle equip gate and third-person reset. New QA-only next/MadScience.dll AE2EE202 and next/modbot_rebound.pex compiled, untested. next/fixture.py instruments plate, pad distance, direction and world ray failure. Production source restored, normal build successful. Use fresh backup and manifest with next files for any newly approved run.
- [ ] Confirm incoming shots independently before assessing reflection. Verify rebound and torso alignment, review side view, test other carriers. Keep NPC selection independent of faction and require hostile attack target. Review custom graph rejection and first person centering.
