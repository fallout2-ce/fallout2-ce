# sfall parity test results

Last run: 2026-12-17 (vanilla), engine built from branch `test-agent` (RelWithDebInfo), with the fixes later committed as `3ea4362c`.

Tests live in the test runner repo, not here. Command, from `jookoi-fallout2-testrunner`: `npm run test:fork`.
It builds this fork, then runs `tools/probe-fork-hooks.ts` and `tools/probe-fork-events.ts` against the fork's exe.

Game data is vanilla Fallout 2 (a copy of the Steam install), run by this fork's engine. Profile `vanilla` in the test runner. The checks compare engine behaviour with sfall's documented hook args and returns.

## Passed (17 of 17 checks)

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
