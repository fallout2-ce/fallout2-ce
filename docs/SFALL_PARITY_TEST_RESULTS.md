# sfall parity test results

Last run: 2026-12-17 (vanilla), engine built from `d7855236` plus the `map_var` fix (RelWithDebInfo). See "Latest run" for what differs from the list below, which is from the run on `3ea4362c`.

Tests live in the test runner repo, not here. Command, from `jookoi-fallout2-testrunner`: `npm run test:fork`.
It builds this fork, then runs `tools/probe-fork-hooks.ts`, `tools/probe-fork-events.ts` and `tools/probe-fork-features.ts` against the fork's exe.

Game data is vanilla Fallout 2 (a copy of the Steam install), run by this fork's engine. Profile `vanilla` in the test runner. The checks compare engine behaviour with sfall's documented hook args and returns.

## Latest run

Rerun after the hook registration, `set_global_script_repeat` and `DisableSpecialAreas` fixes: `set_worldmap_heal_time(1)` failed (hp 8 to 8), `set_worldmap_heal_time(-1)` and `HOOK_FINDTARGET` unseen, all other checks passed. Heal time cause not checked. None of the three fixes touches healing. The notes below are from the run before those fixes.

- All hook and `set_dude_obj`/`add_trait` checks passed, except `HOOK_FINDTARGET`: the hook did not run in this fight, so it is unproven on this build. It passed on `3ea4362c`.
- `set_worldmap_heal_time` failed once when a random encounter interrupted travel, and passed on a rerun.
- The feature script (`specs/fork-features/gl_f2features.ssl` in the runner) passed all checks: virtual file system, kill counters, traits, fake traits, XP modifier, viewport, map enter position, inventory size, interface bar, hook register and unregister. The `script_error` telemetry checks passed.
- The feature script only calls, without checking an effect: `set_swiftlearner_mod`, `set_hp_per_level_mod`, `set_pyromaniac_mod`, `set_hit_chance_max`, `set_base_hit_chance_mod`, `apply_heaveho_fix`, `set_quest_failure_value`, `set_unjam_locks_time`, `block_combat`, `force_graphics_refresh`, `exec_map_update_scripts`.

## Not checked in game

`register_hook_proc_spec`, `HOOK_SNEAK`, `HOOK_BUILDSFXWEAPON`, `get_last_attacker`, `get_last_target`, `set_critter_hit_chance_mod`, `set_palette`, `lock_is_jammed`, `fs_write_string`, `fs_write_bstring`. `tests/` covers the hook functions, `get_last_attacker`, `get_last_target` and the two string writes without the game. `set_critter_hit_chance_mod`, `set_palette` and `lock_is_jammed` have no test.

## Earlier script batch (from the runner)

`parity/RESULTS.md` in the runner has a batch run of the `sfall_testing/` scripts on fork builds up to `f8a55de7`, older than `3ea4362c`. Not rerun since. Open results:

- `map_var` out of range returned -1. Fixed now, covered by `tests/map_var_range_test.cc`.
- `gl_test_inventory` went from 9/9 to 7/9, both counts one too high. `inventory.cc` and `item.cc` did not change between those builds, so the test character probably already carried the item. Not confirmed.
- `gl_test_stats`: 4 Luck base-stat assertions failed. Cause unknown.
- `gl_test_script_manipulation` (8/10) needs a corrected fixture that has not been run. `gl_test_npc_level` needs a vanilla save the run did not have.
- `gl_test_create_spatial` and `gl_object_data_attack` started and never finished. Cause unknown.

## Passed (17 of 17 checks on `3ea4362c`)

- `HOOK_SETGLOBALVAR`: last registered script runs first, returned value replaces the value.
- `HOOK_ADJUSTPOISON`: three args, damage 0.
- `HOOK_SETLIGHTING`: intensity and radius reach the hook.
- `HOOK_ONEXPLOSION`: per checked tile, with the found critter.
- `HOOK_ROLLCHECK`: attack rolls, event 1, `chance - random` is a d100 value.
- `HOOK_SUBCOMBATDAMAGE`: 12 args.
- `HOOK_BESTWEAPON`: attacker, best, first, second, target. Enemies carried a combat knife and a spear.
- `HOOK_FINDTARGET`: attacker and four targets.
- `HOOK_TARGETOBJECT`: event, validity, target.
- `HOOK_DEATHANIM1`: five args, arg4 is -1.
- `HOOK_CARTRAVEL`: vanilla speed 3 and fuel 100 without upgrades.
- `set_worldmap_heal_time`: 1 heals during travel, -1 does not.
- `set_dude_obj`: control moves to a critter and back, `real_dude_obj` returns the player.
- `add_trait`: invalid id returns -1.

## Not proven

- `HOOK_ROLLCHECK` events 3 to 7 (skill rolls): `roll_vs_skill` does not roll from a global or setup script.
- VFS temp-file names: needs two game processes and a way to force a spill file.
- `add_trait` with a valid id: the premade character may already have two traits.

## Known gaps in the code

- `HOOK_ADJUSTPOISON`: the poison-damage call site and ret1 are not wired.
- `HOOK_SETLIGHTING`: no map-light call site.
- `set_dude_obj`: partial. Inventory, sneak and combat state do not move with control.

## Bugs the tests found

- `set_dude_obj` was registered with `ARG_INT`, so an object argument was rejected. It never worked.
- The test run folder pins an old engine (`engines/ce-baseline.exe`). Without `F2_ENGINE_EXE` the tests silently ran the old build.
