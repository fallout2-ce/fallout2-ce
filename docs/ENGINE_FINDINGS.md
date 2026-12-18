# Engine Findings Ledger

Durable record of engine bugs, crashes, and behavioral edge cases discovered by the automated test suite (`jookoi-fallout2-testrunner`, `npm run test:ce`).

Every entry explicitly separates **Upstream CE (`fallout2-ce/fallout2-ce`)** status from **This Fork (`jookoi-fallout2-ce-forked`, `test-agent` branch)** status so contributors can tell immediately:
- Which issues still exist in upstream `fallout2-ce` and are ready for an upstream PR
- Which issues are already fixed on this fork (kept as historical reference + regression tests)
- Which issues only ever existed on this fork (`test-agent` or fork parity additions)

## Summary Matrix

| ID | Summary | Origin (`fallout2-ce/fallout2-ce`) | This Fork (`test-agent`) | Classification |
|---|---|---|---|---|
| [EF-001](#ef-001-metarule2_explosions-ssl-vm-stack-underflow-crash-0xe06d7363) | `metarule2_explosions` missing stack push (`0xE06D7363` crash) | **Present (unfixed upstream)** | **Fixed & verified** | Upstream bug fixed on fork (upstream PR candidate) |
| [EF-002](#ef-002-hook_withinperception-23-telemetry-flood-in-test_agent) | `HOOK_WITHINPERCEPTION (23)` floods `test_agent` logs | **Not applicable** (`test_agent` is fork-only) | **Fixed & verified** (9,587 -> 115 calls) | Fork-only historical fix |
| [EF-003](#ef-003-is_iface_tag_active1--2-disagrees-with-show_iface_tag1--2-s2-06) | `show/hide/is_iface_tag_active` for Poisoned (`1`) and Radiated (`2`) | **Present (unimplemented upstream)** | **Fixed & verified** | Fork sfall-parity fix (upstream PR candidate) |
| [EF-004](#ef-004-set_xp_mod-uses-round-half-to-even-stdlrintf) | `set_xp_mod` uses IEEE round-half-to-even (`std::lrintf`) | **Not applicable** (`set_xp_mod` is fork-only) | **Documented** | Fork behavior note |
| [EF-005](#ef-005-wield_obj_critterdude_obj--inside-hook_ondeath-deadlocks-combat-animation-queue) | `wield_obj_critter(dude_obj, ...)` inside `HOOK_ONDEATH` deadlocks combat | **Present (unfixed upstream)** | **Documented** (worked around in tests) | Upstream + fork open limitation |

---

## EF-001: `metarule2_explosions` SSL VM stack underflow crash (`0xE06D7363`)

- **Origin (`fallout2-ce/fallout2-ce`) status:** Present (unfixed upstream)
- **This fork (`test-agent`) status:** Fixed (`src/sfall_opcodes.cc:1623-1637`)
- **Upstream PR candidate:** Yes (pure CE fix, zero `test_agent` dependency)
- **Symptom:** Calling `set_dynamite_damage`, `set_plastic_damage`, or `set_explosion_max_targets` from SSL crashes `fallout2-ce.exe` with unhandled C++ exception `0xE06D7363` (`3765269347`, `test-agent-crash.dmp`).
- **Root cause:** `metarule2_explosions` (`op_explosions_metarule`) is a value-returning opcode, so `sslc` emits a `POP` after every call. Cases `EXPL_SET_DYNAMITE_EXPLOSION_DAMAGE`, `EXPL_SET_PLASTIC_EXPLOSION_DAMAGE`, and `EXPL_SET_EXPLOSION_MAX_TARGET` (plus unknown `default`) omitted `programStackPushInteger(program, 0)`, underflowing the SSL VM stack.
- **Fix:** Push `0` onto the program stack in those three cases and in `default:`.
- **Regression test:** `specs/fork-features/gl_f2ce.ssl` (`run_combat_range_setup`) calls `set_explosion_max_targets(6)`, `set_dynamite_damage(30, 50)`, `set_plastic_damage(40, 80)`, and asserts `get_explosion_damage(51)` returns `[30, 50]`.

## EF-002: `HOOK_WITHINPERCEPTION (23)` telemetry flood in `test_agent`

- **Origin (`fallout2-ce/fallout2-ce`) status:** Not applicable (`test_agent` exists only on this fork)
- **This fork (`test-agent`) status:** Fixed (`src/sfall_script_hooks.cc`, `shouldEmitHookToTestAgent`) — historical reference
- **Upstream PR candidate:** No (`dev-only` fork feature)
- **Symptom:** Entering a populated town map such as Klamath Downtown (`kladwtwn.map`) emitted ~9,600 identical `hook: 23` (`scripts: 0`) JSON lines over TCP, drowning `session.jsonl` and the live viewer.
- **Root cause:** Fallout 2's `objectWithinPerception` (`src/combat_ai.cc:3875-3892`) is stateless and polled by every NPC's `critter_p_proc` on every AI tick. Real mod scripts need `HOOK_WITHINPERCEPTION` to run on every poll (for dynamic stealth/disguise overrides), so the engine hook itself must not be throttled, only `test_agent`'s telemetry emission.
- **Fix:** Added edge-triggered state-change dedupe in `shouldEmitHookToTestAgent()` (`src/sfall_script_hooks.cc`) keyed by `(watcher Object*, target Object*, perception type)` and reset on map or elevation change. Telemetry emits on first sight, on every `result` transition (entering/leaving perception range), or whenever `scriptCount > 0`. Real hook execution for mod scripts is untouched.
- **Regression test:** `npm run test:ce` (`world-interact` on `kladwtwn.map`) dropped `HOOK_WITHINPERCEPTION` telemetry from ~9,587 calls to ~55 calls.

## EF-003: `is_iface_tag_active(1)` / `(2)` disagrees with `show_iface_tag(1)` / `(2)` (`S2-06`)

- **Origin (`fallout2-ce/fallout2-ce`) status:** Present (`show_iface_tag`/`hide_iface_tag` do not support tags `1` Poisoned and `2` Radiated upstream)
- **This fork (`test-agent`) status:** Fixed (`src/interface.cc`, `src/sfall_opcodes.cc`)
- **Upstream PR candidate:** Yes (pure CE/sfall-parity fix, zero `test_agent` dependency)
- **Symptom:** Prior to this fix, `op_show_iface_tag(1)` / `(2)` called `dudeEnableState(DUDE_STATE_POISONED/RADIATED)`, which hit `default: return;` in `src/critter.cc:1214-1229`, doing nothing and leaving `is_iface_tag_active(1)` / `(2)` returning `0` on a healthy player.
- **Fix:** Added manual tag flags `gManualPoisonedTag` and `gManualRadiatedTag` in `src/interface.cc` (reset in `indicatorBarReset()`), wired them into `indicatorBarRefresh()`, `interfaceTagShow()`, `interfaceTagHide()`, and `interfaceTagIsActive()`, and routed `DUDE_STATE_POISONED` / `DUDE_STATE_RADIATED` in `op_show_iface_tag`, `op_hide_iface_tag`, and `op_is_iface_tag_active` (`src/sfall_opcodes.cc`) to those helpers.
- **Regression test:** `specs/fork-features/gl_f2features.ssl` asserts `show_iface_tag(1/2)` -> `is_iface_tag_active(1/2) == 1` -> `hide_iface_tag(1/2)` -> `is_iface_tag_active(1/2) == 0`.

## EF-004: `set_xp_mod` uses round-half-to-even (`std::lrintf`)

- **Origin (`fallout2-ce/fallout2-ce`) status:** Not applicable (`set_xp_mod` is a fork sfall-parity addition)
- **This fork (`test-agent`) status:** Documented (`src/stat.cc:979`)
- **Upstream PR candidate:** Check against sfall rounding rule if upstreamed
- **Detail:** With `set_xp_mod(150)`, `give_exp_points(15)` yields `22` (`22.5` rounded to even) whereas `give_exp_points(13)` yields `20` (`19.5` rounded to even).

## EF-005: `wield_obj_critter(dude_obj, ...)` inside `HOOK_ONDEATH` deadlocks combat animation queue

- **Origin (`fallout2-ce/fallout2-ce`) status:** Present (unfixed upstream)
- **This fork (`test-agent`) status:** Documented (open engine limitation; tests defer swaps to `HOOK_COMBATTURN`)
- **Upstream PR candidate:** Investigate whether sfall defers or forbids mid-attack wields
- **Symptom:** Calling `wield_obj_critter(dude_obj, weapon)` inside a `HOOK_ONDEATH (6)` callback while the player's attack animation sequence is still completing leaves combat stuck on `screen: "combat"` indefinitely without advancing to `combat-player-turn`.
