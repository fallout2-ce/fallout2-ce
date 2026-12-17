# sfall Synchronization Ledger

Parity work tracker for `jookoi-fallout2-ce-forked`. Modder-facing feature status (upstream vs this fork) is in [SFALL_COMPATIBILITY.md](SFALL_COMPATIBILITY.md). Parity fixes are kept modular and free of `test_agent` dependencies so any upstream-eligible fix can be cherry-picked onto `main` for a PR.

## Reference Checkpoints

- **Upstream CE baseline (`main`):** `2577e1cc` (includes upstream PRs through `#972`: `stop_game`/`resume_game`, `set_skill_max`, pickpocket modifiers, map rest overrides, `set_pipboy_available`, owned and selectable fake perks, custom elevators, HRP `.edg` scroll blockers)
- **sfall reference commit:** `8d163933`
- **Compatibility model:** one-way superset (`sfall` is a subset of this CE fork). Standard Fallout 2 and sfall mods run identically here. Reverse portability of fork-exclusive features back to sfall is out of scope.
- **License rule:** `sfall` is GPL-3.0 and `fallout2-ce` is Sustainable Use License. Read sfall only to confirm behavior, then write clean-room code in CE.

## Status Values

- `gap`: confirmed difference or missing feature in this fork
- `planned`: accepted for implementation in this fork, not yet implemented
- `tested-on-sfall`: self-checking test written in `sfall_testing/` and confirmed passing on `sfall`, failing on stock `ce`
- `implemented`: clean-room fix committed in this fork (testing status is tracked separately)
- `verified-both`: passes on both `sfall` and `ce-aligned`, with no regressions across existing `sfall_testing/` scripts
- `upstreamed`: merged into `fallout2-ce/fallout2-ce`

---

## Tier 1: Behavioral & Semantic Divergences (Phase 1)

Silent or fatal differences where scripts compile on both engines or abort immediately on CE.

| ID | Feature / Behavior | Current CE (`2577e1cc`) | Target sfall Behavior | Status | Upstream PR? | Test | Commit |
|---|---|---|---|---|---|---|---|
| S1-01 | `init_hook` (`0x81ea`) | Fatal `Undefined opcode 81ea` (aborts legacy hook scripts) | 1 during the first run of an `hs_*.int` file, else 0. The fork loads those files, as sfall does | `implemented` | Fork / check upstream | pending | `3384d67e` |
| S1-02 | Hook execution order & `register_hook_proc_spec` | `scriptHooksRegister` inserts at `begin()` + reverse loop = FIFO, `spec` identical to normal | Normal hooks LIFO, `hs_*.int`, then `register_hook_proc_spec` FIFO | `implemented` | Yes | pending | `3384d67e` |
| S1-03 | `gl*.int` loading from `scripts.lst` | Skips any `gl*.int` listed in `scripts.lst` | Only skip listed names `<= 8` chars | `implemented` | Yes | pending | `3384d67e` |
| S1-04 | Out-of-range map and local vars (`map_var`, `local_var`) | Returns `-1` | Returns `0`. `local_var` in a map script or a script with no local variables stays `-1`, as in the original game. See [BEHAVIOUR_DECISIONS.md](BEHAVIOUR_DECISIONS.md) | `implemented` | Yes | pending | `3384d67e`, `d125e973` |
| S1-05 | `HOOK_KEYPRESS` return & `arg2` | Returning `0` swallows key, `arg2` always `0` | Ignore returns outside `1..263`, populate VK code where mappable | `implemented` | Yes | pending | `3384d67e`, `d125e973` |
| S1-06 | `HOOK_REMOVEINVENOBJ` `arg3` (`RMOBJ_*`) | 10 call-site constant mismatches, extra `-2` call on stack wield | Spurious `-2` (`WieldStack`) call removed. The named values match sfall's `define_extra.h`, but CE never sends `RMOBJ_ITEM_DESTROY_HIDDEN`, `RMOBJ_USE_OBJ_INTERFACE`, `RMOBJ_INVEN_DROP_ALL_CAPS` or `RMOBJ_INVEN_DROP_ALL_ITEM`. Whether each call site picks the right value is not audited | `planned` | Yes | pending | `e4357228` |
| S1-07 | `HOOK_BARTERPRICE` party `arg7` | Passes offer value in `arg7` for party trades | Pass `0` in `arg7` for party-member trades | `implemented` | Yes | pending | `3384d67e` |
| S1-08 | `intface_redraw(arg)` | Fatal script error when called with 1 arg (`interface_redraw_all`/`_win`) | Accept optional argument cleanly | `implemented` | Yes | pending | `3384d67e` |
| S1-09 | INI parsing & string length | Off-by-one write at 63/32 char bounds (`parse_ini_triplet`), 255-char `get_ini_string` | Fix buffer bounds, raise `get_ini_string` to 1023 chars | `implemented` | Yes | pending | `3384d67e` |
| S1-10 | `set_global_script_repeat(-1)` | Stores `-1` (runs every eligible tick) | `-1` flips the script type between 0 and 1, repeat rate stays | `implemented` | Yes | pending | `3384d67e` |
| S1-11 | `game_loaded()` in non-global scripts | Always returns `1` on every call | Match sfall per-script load tracking | `implemented` | Yes | pending | `3384d67e` |
| S1-12 | Temporary array cleanup timing | Cleared during main script-processing turn | Align cleanup boundary with global-script pass | `planned` | Check | pending | - |
| S1-13 | `op_set_obj_visibility` during load/save | Logs error and skips visibility change (`FINDINGS.md` F009) | Verify exact sfall/vanilla behavior and align | `planned` | Check | pending | - |
| S1-14 | `DisableArroyoEvents` / `DisableSpecialAreas` | Missing config switches | Both config switches implemented in `[Misc]`. `DisableSpecialAreas` switches off the area 45 and 46 handling | `implemented` | Yes | pending | `e4357228`, `9c5daadf`, `2fd36d0b` |

---

## Tier 2: Real-Mod Blockers (Phase 3)

Used by Mutants Rising, Mega-Mod, Restoration Project, Unofficial Patch, or Sonora.

| ID | Area | Scope | Status | Test | Commit |
|---|---|---|---|---|---|
| S2-01 | Virtual File System (`fs_*`) | `fs_create`, `fs_read_*`, `fs_write_*`, `fs_size`, `fs_pos`, `fs_seek`, `fs_resize` + `db.cc` temp-file backing + `sfall_ext.cc` save/load | `implemented` | pending | `d7ac54a4`, `d125e973`, `decb286d` |
| S2-02 | sfall config migration and mod load order | ddraw.ini migration already exists in `game_config_migration.cc`; `sfall-mods.ini` loading/order is missing | Preserve existing ddraw.ini migration; implement `sfall-mods.ini` parsing and load order | `planned` | pending | - |
| S2-03 | Kill counters (Mega-Mod blocker) | `get_kill_counter` (`0x818c`), `mod_kill_counter` | `implemented` | pending | `f63aa9e5` |
| S2-04 | Selectable perk reset (Mega-Mod blocker) | `clear_selectable_perks` (`0x81c4`) | `implemented` | pending | `f63aa9e5` |
| S2-05 | Mega-Mod hook registration errors | Made `scriptHooksRegister` idempotent for re-registration (one entry per script, nothing changes, as sfall) and unregistered `proc == 0` unregisters (fixes spurious `HOOK_USEOBJ`/`HOOK_INVENTORYMOVE` errors) | `implemented` | pending | `ac81d311`, `d125e973` |
| S2-06 | Built-in interface tags 1 & 2 | Support `show_iface_tag` / `hide_iface_tag` for Poisoned (`1`) and Radiated (`2`) | `implemented` | pending | `f63aa9e5` |
| S2-07 | Perks & traits completeness | Fake-trait/perk APIs, perkbox UI, `remove_trait`, and `add_trait` implemented. Remaining: `perk_add_mode` modes other than 2, NPC fake perk/trait metarules, `Perks.ini` IDs 119..255. Invalid `add_trait` IDs were tested; valid-ID behavior remains unproven. | Continue implementing and verify the remaining sfall behavior | `planned` | partial | `84cb7364`, `d125e973`, `9c5daadf` |


## Tier 3: Gameplay APIs and hooks (Phase 5)

Implemented in priority order as mods or tests exercise them.

| Group | Missing / Empty Items | Status |
|---|---|---|
| Combat & balance | `get_last_attacker`, `get_last_target`, XP/Swift Learner modifiers, `block_combat`, hit-chance modifiers, `set_pyromaniac_mod`, `apply_heaveho_fix`, `set_hp_per_level_mod` implemented/registered. Remaining: `set/remove_{weapon,target,attacker}_knockback`, `set_spray_settings`, `roll_dice`, `skill_contest` | `planned` |
| World, locks & objects | `exec_map_update_scripts`, `get_current_inven_size`, `available_global_script_types`, lock APIs, map-enter position APIs, `set_worldmap_heal_time`, `set_unjam_locks_time`, `set_quest_failure_value`, and `set_hp_per_level_mod` implemented and wired (`0694c161`, `09176eff`, `2fd36d0b`); temporary modifier state resets at game/stat reset. `set_dude_obj` switches control and preserves `real_dude_obj`, but inventory, sneak, and combat state do not follow yet. Remaining: complete `set_dude_obj`, `item_make_explosive`, `set_drugs_data` | `in-progress` |
| UI & overlays | Interface visibility APIs, graphics availability/refresh, viewport, and palette APIs implemented. Remaining: `interface_print`, `interface_overlay` (`overlay_*`) | `planned` |
| Hero Appearance | `set_dm_model`, `set_df_model`, `hero_select_win`, `set_hero_race`, `set_hero_style` | `planned` |
| Hooks (all priority levels) | Tier 3 hook entry points are implemented, but call-site coverage is incomplete. `HOOK_FINDTARGET` is called by `aiFindAttackers`, and `HOOK_TARGETOBJECT` participates in hover/click target validation (`3c897bcf`, `f8a55de7`). Review probes passed for 11 hook checks, but `HOOK_ADJUSTPOISON` still lacks its poison-damage call site and `ret1` application, and `HOOK_SETLIGHTING` lacks a map-light call site. `HOOK_ROLLCHECK` skill events 3–7 are not proven. `HOOK_DEATHANIM1` is legacy and superseded by CE's `HOOK_DEATHANIM2`. | `in-progress` |

---

## Tier 4: Non-Portable Boundaries (Policy)

- **Raw exe memory access** (`read_short`, `read_int`, `read_string`, `write_*`, `call_offset_*`): impossible natively because CE does not share `fallout2.exe`'s memory layout. Policy: log a clear diagnostic event rather than silently failing, and only emulate specific well-known vanilla addresses when a major mod has no alternative.
- **DirectX 9 shaders** (`load_shader`, `free_shader`, `activate_shader`, `deactivate_shader`, `get/set_shader_*`): out of scope for gameplay parity. Stub cleanly with diagnostics if probed.
- **Deprecated sfall functions** (`input_funcs_available`, `nb_create_char`, `modified_ini`, `eax_available`, `set_eax_environment`, `get_string_pointer`): intentionally omitted or stubbed (`eax_available` returns `0`).

## Dropped work

- **Phase 4, sfall-side differential test agent:** dropped. The proposed third-party sfall fork existed only to add a `--test-agent` socket for differential automation against `fallout2.exe` + sfall. This project is not modifying sfall and is not pursuing reverse compatibility. The CE `test-agent` harness remains in scope; this does not create a fork of sfall.

## Validation plan

- [`SFALL_PARITY_TEST_RESULTS.md`](SFALL_PARITY_TEST_RESULTS.md) records 17/17 probe checks passing on vanilla Fallout 2 on 2026-12-17, including the review fixes of `3ea4362c`. This is a focused probe run, not full mod validation or proof against the sfall executable.
- A clean `fallout2-ce` build through `f8a55de7` was reported on 2026-12-17. The probe report also identifies the engine build used and limits of its coverage.
- Tests live in `jookoi-fallout2-testrunner`. Re-run `npm run test:fork` there with `F2_ENGINE_EXE` explicitly set to this fork's `out/build/windows-x64/Debug/fallout2-ce.exe`; without it, the runner can silently use its pinned old `engines/ce-baseline.exe`.
- Still unproven: `HOOK_ROLLCHECK` skill events 3–7, VFS temp-file spill under two game processes, and `add_trait` with a valid ID.
- Run target mod smoke tests for Mutants Rising and Mega-Mod against the same executable.
- `HOOK_ADJUSTPOISON` poison damage and `HOOK_SETLIGHTING` map-light call sites, plus complete `set_dude_obj` state transfer, remain implementation gaps. Use test/mod failures to prioritize the other planned Tier 1/2 and Tier 3 work.
