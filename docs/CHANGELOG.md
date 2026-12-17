# Fork Changelog (`jookoi-fallout2-ce-forked`)

Chronological log of all fork-specific changes on `test-agent` above upstream CE `2577e1cc`.

## 2026-12-17

### Baseline & Automation (`test-agent`)
- `44b143f6` — Committed `test-agent` automation harness (`src/test_agent.{h,cc}`) and Phase 0 fork docs (`docs/FORK_FEATURES.md`, `docs/PROTOCOL.md`, `docs/SFALL_SYNC.md`).
- `7b217f7b` — Added `test-agent` protocol v2 handshake (`hello`), direct `get_gvar`/`set_gvar`, `get_mvar`/`set_mvar`, `get_stat`/`set_stat`, `get_skill`, `get_perk`, `get_traits`/`set_traits`, and `seed_rng`.

### Tier 1 sfall Parity (Behavioral & Semantic Divergences)
- `3384d67e` — Implemented `S1-01` (`init_hook` `0x81ea` returns `0`), `S1-02` (LIFO normal hooks + FIFO `register_hook_proc_spec`), `S1-03` (`gl*.int` `<= 8`-char `scripts.lst` skip), `S1-04` (out-of-range local vars return `0`), `S1-05` (`HOOK_KEYPRESS` return range `1..263` + VK codes in `arg2`), `S1-07` (`HOOK_BARTERPRICE` party `arg7 = 0`), `S1-08` (`intface_redraw(arg)`), `S1-09` (`parse_ini_triplet` bounds + 1024-byte `get_ini_string`), `S1-10` (`set_global_script_repeat(-1)` toggle), `S1-11` (per-program `game_loaded()` tracking).
- `e4357228` — Dropped spurious `WieldStack` (`-2`) `HOOK_REMOVEINVENOBJ` call (`S1-06` partial) and added `[Misc] DisableArroyoEvents` (`S1-14` partial).

### Tier 2 sfall Parity (Real-Mod Blockers)
- `f63aa9e5` — Implemented `S2-03` (`get_kill_counter` `0x818c`, `mod_kill_counter` `0x818d`), `S2-04` (`clear_selectable_perks` `0x81c4`), and `S2-06` (built-in iface tags `1` Poisoned and `2` Radiated in `show_iface_tag` / `hide_iface_tag`).
- `d7ac54a4` — Implemented `S2-01` in-memory Virtual File System (`fs_create`, `fs_read_*`, `fs_write_*`, `fs_size`, `fs_pos`, `fs_seek`, `fs_resize`) with save/load helpers.
- `84cb7364` — Implemented `S2-07` (`set_fake_trait` `0x81bc`, `has_fake_trait` `0x81c2`, `set_perkbox_title` `0x81be`, `hide_real_perks` `0x81bf`, `show_real_perks` `0x81c0`, `get_perk_available` `0x8190`, `remove_trait` `0x8225`, integer ID lookup in `has_fake_perk`).
- `ac81d311` — Made `scriptHooksRegister` idempotent for re-registration and unregistered `proc == 0` unregisters (`S2-05`).
- `d125e973` — Review fixes: wired perkbox title and `hide_real_perks` into `character_editor.cc`, wired VFS save/load into `sfall_ext.cc`, refreshed derived stats in `op_remove_trait`, moved hooks between normal/spec lists on re-register, aligned `scriptGetLocalVar` error paths to `0`, added numpad/punctuation VK mappings.
- `decb286d` — Backed in-memory `fs_create` virtual files in `db.cc` via lazy temp-file spill in `sfallFileSystemResolveAlias` with `[SFALL-VFS-ERROR]` logging on failure.

### Tier 3 sfall Parity (Gameplay APIs & Missing Hooks)
- `9333aba2` — Implemented `HOOK_SETGLOBALVAR` (`29`) and `HOOK_ADJUSTPOISON` (`44`).
- `49c49e66` — Implemented `HOOK_ROLLCHECK` (`46`) and `intface_hide` / `intface_show` / `intface_is_hidden`.
- `68168dca` — Implemented `exec_map_update_scripts`, `get_current_inven_size`, `available_global_script_types` (`0x819c`), and `graphics_funcs_available` (`0x8165`).
- `094d8123` — Implemented `force_graphics_refresh` (`0x81b0`), `get_viewport_x/y` (`0x81a6`/`0x81a7`), `set_viewport_x/y` (`0x81a8`/`0x81a9`), and `get_last_attacker` (`0x8249`).
- `9aac409f` — Implemented `set_xp_mod` (`0x81aa`), `set_swiftlearner_mod` (`0x81cd`), and `block_combat` (`0x824a`).
- `bf4cf54d` — Fixed `get/set_viewport_x/y` to use world-pixel offsets relative to tile `0` and reset XP / Swift Learner mods in `statsReset()`.
- `4c3b2e7d` — Reset `block_combat` flag in `combatInit()` and `combatReset()`.
- `9036d7b1` — Implemented `lock_is_jammed` and `unjam_lock`.
- `e445eeb6` — Tier 3 batch 7: implemented `set_hit_chance_max` (`0x81a1`, reset to `95` in `combatInit`/`combatReset`) and `set_pyromaniac_mod` (`0x81cb`).
- `bae2c41c` — Tier 3 batch 8: implemented `get_last_target` (`0x8248`), `set_base_hit_chance_mod` (`0x81c6`), and `set_critter_hit_chance_mod` (`0x81c5`).
- `2a286bed` — Tier 3 batch 9: implemented `get_map_enter_position`, `set_map_enter_position`, `set_palette` (`0x81f2`), and registered `apply_heaveho_fix` (`0x81cc`) and `set_hp_per_level_mod` (`0x81ce`).
- `fbbe5084` — Tier 3 batch 10: implemented `HOOK_ONEXPLOSION` (`36`), `HOOK_SETLIGHTING` (`38`), and `HOOK_SNEAK` (`39`).
- `b48d9379` — Tier 3 batch 11: implemented `HOOK_CARTRAVEL` (`28`), `HOOK_SUBCOMBATDAMAGE` (`37`), and `HOOK_BESTWEAPON` (`47`), completing all high-priority missing hooks.
- `3c897bcf` — Tier 3 batch 12: implemented `HOOK_DEATHANIM1` (`3`), `HOOK_BUILDSFXWEAPON` (`61`), and enabled/added dispatchers for `HOOK_FINDTARGET` (`7`) and `HOOK_TARGETOBJECT` (`42`).
- `9c5daadf` — Tier 2/3 batch 13: implemented `add_trait`, `set_dude_obj`, `DisableSpecialAreas` config key, and registered `set_quest_failure_value`, `set_worldmap_heal_time`, and `set_unjam_locks_time`.
- `0694c161` — Wired `set_unjam_locks_time` into the map-load lock check.
- `09176eff` — Wired `set_quest_failure_value` (`pipboy.cc`) and `set_dude_obj` interface-bar refresh; added `sfallMetarulesReset()` and restored the pyromaniac bonus in `sfallOnGameReset()`.
- `2fd36d0b` — Wired `set_hp_per_level_mod` (`stat.cc`, reset to `2` in `statsReset`), `set_worldmap_heal_time` (`worldmap.cc`), and `DisableSpecialAreas` (`worldmap.cc`).
- `f8a55de7` — Wired `HOOK_FINDTARGET` (`7`) into `aiFindAttackers` and `HOOK_TARGETOBJECT` (`42`) into hover and click target validation; completes end-to-end call-site wiring for the Tier 3 hooks.

## Review fixes (`3ea4362c`)

The focused probe run passed 17/17 checks with these fixes included; see [`SFALL_PARITY_TEST_RESULTS.md`](SFALL_PARITY_TEST_RESULTS.md) for what it covered and what remains unproven.

- `HOOK_CARTRAVEL`: arg0 is now the vanilla car speed (3 to 8 steps), arg1 the final fuel use per tick after upgrades. ret0 `-1` keeps the speed, ret1 sets final consumption. Added `wmCarFuelConsumption()`.
- `HOOK_ROLLCHECK`: event ids 1 to 7 per call site (`RollCheckEvent` in `random.h`), arg4 is `difficulty - d%`. Rolls without an event id no longer run the hook, same as sfall.
- `HOOK_BESTWEAPON`: args are now attacker, chosen best, first choice, second choice, target.
- `HOOK_FINDTARGET`: all four returns are used, `-1` keeps the engine's pick for that slot.
- `set_worldmap_heal_time`: interval is game minutes. `0` is vanilla, `-1` disables, default is vanilla. Before: it scaled a real-time 1 s timer and `0` disabled healing.
- `set_dude_obj`: `0` restores the real dude, non-critters are rejected, `real_dude_obj` returns the saved player. Still a partial port (no inventory, sneak or combat state moves).
- `add_trait`: rejects ids outside the trait range.
- VFS temp files: names carry a per-process random tag, and `sfallOnGameExit` removes them.
- `HOOK_ONEXPLOSION`: now runs per checked tile inside `_compute_explosion_on_extras` with sfall's 7 args, ret0 replaces the found object (0 skips). Removed the old whole-explosion cancel in `actionExplode`. AI weapon assessment calls skip the hook (`hookEvent = -1`).
- `HOOK_SUBCOMBATDAMAGE`: moved into the default damage formula (skipped for formulas 1, 2, 5, as in sfall), sends sfall's 12 args (DR, DT, ranged bonus, multiplier, difficulty, accumulated damage, attack data). A returned value replaces the vanilla loop result.
- `HOOK_TARGETOBJECT`: ret0 is an object override, `-1` blocks the attack, `0` keeps the default. A bad shot no longer returns before its message is shown.
- `HOOK_ADJUSTPOISON` gets arg2 (always 0, poison-damage path not wired). `HOOK_DEATHANIM1` gets arg4 `-1`.
- `set_dude_obj`: metarule table used `ARG_INT`, so an object argument was rejected and the function never worked. Now `ARG_ANY` with an explicit object-or-0 check. Found by `npm run test:fork` in the test runner.

Known gaps from the probe review: `HOOK_ADJUSTPOISON` still needs the poison-damage call site and `ret1` application; `HOOK_SETLIGHTING` lacks its map-light call site; `set_dude_obj` does not transfer inventory, sneak, or combat state. Skill-roll `HOOK_ROLLCHECK` events, VFS spill files across two processes, and successful `add_trait` with a valid ID were not proven.

## Script error telemetry (`8201df68`)

- New test-agent events `script_error` and `script_error_summary`: script, procedure, bytecode offset, offset inside the procedure, opcode, calling script, message, count, first and last time. Identical errors are counted, and the event is sent for occurrence 1, 2, 4, 8 and so on. Only active with `--test-agent`. Covers `programPrintError` (also used by sfall metarule errors), `scriptError` and `scriptPredefinedError`.
- Bug fix in `programGetCurrentProcedureName` (also in the original engine): it compared the instruction with the first procedure only, so the "Current script: X, procedure Y" line named the wrong procedure for all but the first. Now the procedure with the closest body start at or before the instruction wins. The compiler adds a hidden procedure named `..............` at index 0 that shares its body offset with the first real procedure, so on a tie the later index wins.
- Probe: `specs/fork-features/gl_f2nullprobe.ssl` in the test runner checks procedure name, offset, opcode and the 1, 2, 4 counts.

## CI readiness (not yet committed)

- `src/test_agent.cc` broke the Windows build (`dbghelp.h` before `windows.h`) and the Linux build (X11 `None` macro, unguarded `HWND`). Fixed. The agent is Windows only; elsewhere `--test-agent` is ignored.
- Applied clang-format 18 to 13 files that failed the CI format check.
- `tests/`: updated two stubs for the fork's `randomRoll` signature and the ambiguous `File` name.
- Added `tools/ci-local/`, a local mirror of the GitHub workflows.
- Moved `SFALL_COMPATIBILITY.md` and the two issue reviews into `docs/`.
