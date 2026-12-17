# sfall Synchronization Ledger

Fork-owned parity tracker for `jookoi-fallout2-ce-forked`. Kept separate from upstream `SFALL_COMPATIBILITY.md` so pulls from `fallout2-ce/fallout2-ce` stay conflict-free. Parity fixes are kept modular and free of `test_agent` dependencies so any upstream-eligible fix can be cherry-picked onto `main` for a PR.

## Reference Checkpoints

- **Upstream CE baseline (`main`):** `2577e1cc` (includes upstream PRs through `#972`: `stop_game`/`resume_game`, `set_skill_max`, pickpocket modifiers, map rest overrides, `set_pipboy_available`, owned and selectable fake perks, custom elevators, HRP `.edg` scroll blockers)
- **sfall reference commit:** `8d163933`
- **Compatibility model:** one-way superset (`sfall` is a subset of this CE fork). Standard Fallout 2 and sfall mods run identically here. Reverse portability of fork-exclusive features back to sfall is out of scope.
- **License rule:** `sfall` is GPL-3.0 and `fallout2-ce` is Sustainable Use License. Read sfall only to confirm behavior, then write clean-room code in CE.

## Status Values

- `gap`: confirmed difference or missing feature on `main`
- `planned`: accepted for implementation in this fork, not yet implemented
- `tested-on-sfall`: self-checking test written in `sfall_testing/` and confirmed passing on `sfall`, failing on stock `ce`
- `implemented`: clean-room fix committed on `sfall-alignment`
- `verified-both`: passes on both `sfall` and `ce-aligned`, with no regressions across existing `sfall_testing/` scripts
- `upstreamed`: merged into `fallout2-ce/fallout2-ce`

---

## Tier 1: Behavioral & Semantic Divergences (Phase 1)

Silent or fatal differences where scripts compile on both engines or abort immediately on CE.

| ID | Feature / Behavior | Current CE (`2577e1cc`) | Target sfall Behavior | Status | Upstream PR? | Test | Commit |
|---|---|---|---|---|---|---|---|
| S1-01 | `init_hook` (`0x81ea`) | Fatal `Undefined opcode 81ea` (aborts legacy hook scripts) | Return `0` (no-op) | `implemented` | Fork / check upstream | pending | `3384d67e` |
| S1-02 | Hook execution order & `register_hook_proc_spec` | `scriptHooksRegister` inserts at `begin()` + reverse loop = FIFO, `spec` identical to normal | Normal hooks LIFO, `hs_*.int`, then `register_hook_proc_spec` FIFO | `implemented` | Yes | pending | `3384d67e` |
| S1-03 | `gl*.int` loading from `scripts.lst` | Skips any `gl*.int` listed in `scripts.lst` | Only skip listed names `<= 8` chars | `implemented` | Yes | pending | `3384d67e` |
| S1-04 | Out-of-range local vars (`mapGetLocalVar`, `scriptGetLocalVar`) | Returns `-1` | Returns `0` | `implemented` | Yes | pending | `3384d67e`, `d125e973` |
| S1-05 | `HOOK_KEYPRESS` return & `arg2` | Returning `0` swallows key, `arg2` always `0` | Ignore returns outside `1..263`, populate VK code where mappable | `implemented` | Yes | pending | `3384d67e`, `d125e973` |
| S1-06 | `HOOK_REMOVEINVENOBJ` `arg3` (`RMOBJ_*`) | 10 call-site constant mismatches, extra `-2` call on stack wield | Spurious `-2` (`WieldStack`) call removed; audit/fix 10 named `RMOBJ_*` call-site constants | `planned` | Yes | pending | `e4357228` |
| S1-07 | `HOOK_BARTERPRICE` party `arg7` | Passes offer value in `arg7` for party trades | Pass `0` in `arg7` for party-member trades | `implemented` | Yes | pending | `3384d67e` |
| S1-08 | `intface_redraw(arg)` | Fatal script error when called with 1 arg (`interface_redraw_all`/`_win`) | Accept optional argument cleanly | `implemented` | Yes | pending | `3384d67e` |
| S1-09 | INI parsing & string length | Off-by-one write at 63/32 char bounds (`parse_ini_triplet`), 255-char `get_ini_string` | Fix buffer bounds, raise `get_ini_string` to 1023 chars | `implemented` | Yes | pending | `3384d67e` |
| S1-10 | `set_global_script_repeat(-1)` | Stores `-1` (runs every eligible tick) | Treat `-1` as toggle | `implemented` | Yes | pending | `3384d67e` |
| S1-11 | `game_loaded()` in non-global scripts | Always returns `1` on every call | Match sfall per-script load tracking | `implemented` | Yes | pending | `3384d67e` |
| S1-12 | Temporary array cleanup timing | Cleared during main script-processing turn | Align cleanup boundary with global-script pass | `planned` | Check | pending | - |
| S1-13 | `op_set_obj_visibility` during load/save | Logs error and skips visibility change (`FINDINGS.md` F009) | Verify exact sfall/vanilla behavior and align | `planned` | Check | pending | - |
| S1-14 | `DisableArroyoEvents` / `DisableSpecialAreas` | Missing config switches | Both config switches implemented in `[Misc]` | `implemented` | Yes | pending | `e4357228`, `9c5daadf` |

---

## Tier 2: Real-Mod Blockers (Phase 3)

Used by Mutants Rising, Mega-Mod, Restoration Project, Unofficial Patch, or Sonora.

| ID | Area | Scope | Status | Test | Commit |
|---|---|---|---|---|---|
| S2-01 | Virtual File System (`fs_*`) | `fs_create`, `fs_read_*`, `fs_write_*`, `fs_size`, `fs_pos`, `fs_seek`, `fs_resize` + `db.cc` temp-file backing + `sfall_ext.cc` save/load | `implemented` | pending | `d7ac54a4`, `d125e973`, `decb286d` |
| S2-02 | sfall config migration and mod load order | ddraw.ini migration already exists in `game_config_migration.cc`; `sfall-mods.ini` loading/order is missing | Preserve existing ddraw.ini migration; implement `sfall-mods.ini` parsing and load order | `planned` | pending | - |
| S2-03 | Kill counters (Mega-Mod blocker) | `get_kill_counter` (`0x818c`), `mod_kill_counter` | `implemented` | pending | `f63aa9e5` |
| S2-04 | Selectable perk reset (Mega-Mod blocker) | `clear_selectable_perks` (`0x81c4`) | `implemented` | pending | `f63aa9e5` |
| S2-05 | Mega-Mod hook registration errors | Made `scriptHooksRegister` idempotent for re-registration and unregistered `proc == 0` unregisters (fixes spurious `HOOK_USEOBJ`/`HOOK_INVENTORYMOVE` errors) | `implemented` | pending | `ac81d311`, `d125e973` |
| S2-06 | Built-in interface tags 1 & 2 | Support `show_iface_tag` / `hide_iface_tag` for Poisoned (`1`) and Radiated (`2`) | `implemented` | pending | `f63aa9e5` |
| S2-07 | Perks & traits completeness | Fake-trait/perk APIs, perkbox UI, `remove_trait`, and `add_trait` implemented. Remaining: `perk_add_mode` mode 2, NPC fake perk/trait metarules, `Perks.ini` IDs 119..255 | Continue implementing the remaining sfall behavior | `planned` | pending | `84cb7364`, `d125e973`, `9c5daadf` |


## Tier 3: Gameplay APIs and hooks (Phase 5)

Implemented in priority order as mods or tests exercise them.

| Group | Missing / Empty Items | Status |
|---|---|---|
| Combat & balance | `get_last_attacker`, `get_last_target`, XP/Swift Learner modifiers, `block_combat`, hit-chance modifiers, `set_pyromaniac_mod`, `apply_heaveho_fix`, `set_hp_per_level_mod` implemented/registered. Remaining: `set/remove_{weapon,target,attacker}_knockback`, `set_spray_settings`, `roll_dice`, `skill_contest` | `planned` |
| World, locks & objects | `exec_map_update_scripts`, `get_current_inven_size`, `available_global_script_types`, lock APIs, map-enter position APIs, `set_dude_obj`, `set_worldmap_heal_time`, `set_unjam_locks_time`, `set_quest_failure_value` implemented/registered. Remaining: `item_make_explosive`, `set_drugs_data` | `planned` |
| UI & overlays | Interface visibility APIs, graphics availability/refresh, viewport, and palette APIs implemented. Remaining: `interface_print`, `interface_overlay` (`overlay_*`) | `planned` |
| Hero Appearance | `set_dm_model`, `set_df_model`, `hero_select_win`, `set_hero_race`, `set_hero_style` | `planned` |
| Hooks (all priority levels) | `HOOK_SETGLOBALVAR`, `HOOK_ADJUSTPOISON`, `HOOK_ROLLCHECK`, `HOOK_SNEAK`, `HOOK_ONEXPLOSION`, `HOOK_SUBCOMBATDAMAGE`, `HOOK_CARTRAVEL`, `HOOK_SETLIGHTING`, `HOOK_BESTWEAPON`, `HOOK_FINDTARGET`, `HOOK_TARGETOBJECT`, `HOOK_BUILDSFXWEAPON`, and legacy `HOOK_DEATHANIM1` implemented; the latter is superseded by CE's `HOOK_DEATHANIM2` | `implemented` |

---

## Tier 4: Non-Portable Boundaries (Policy)

- **Raw exe memory access** (`read_short`, `read_int`, `read_string`, `write_*`, `call_offset_*`): impossible natively because CE does not share `fallout2.exe`'s memory layout. Policy: log a clear diagnostic event rather than silently failing, and only emulate specific well-known vanilla addresses when a major mod has no alternative.
- **DirectX 9 shaders** (`load_shader`, `free_shader`, `activate_shader`, `deactivate_shader`, `get/set_shader_*`): out of scope for gameplay parity. Stub cleanly with diagnostics if probed.
- **Deprecated sfall functions** (`input_funcs_available`, `nb_create_char`, `modified_ini`, `eax_available`, `set_eax_environment`, `get_string_pointer`): intentionally omitted or stubbed (`eax_available` returns `0`).

## Dropped work

- **Phase 4, sfall-side differential test agent:** dropped. The proposed third-party sfall fork existed only to add a `--test-agent` socket for differential automation against `fallout2.exe` + sfall. This project is not modifying sfall and is not pursuing reverse compatibility. The CE `test-agent` harness remains in scope; this does not create a fork of sfall.

## Validation plan

- Run `sfall_testing/` against `out/build/windows-x64/Debug/fallout2-ce.exe` for the landed parity work from `3384d67e` through the latest commit `9c5daadf` (including `b48d9379` and the later hook/metarule commits).
- Run target mod smoke tests for Mutants Rising and Mega-Mod against the same executable.
- Use actual test/mod failures to prioritize the planned Tier 3 niche APIs. The remaining Tier 1/2 items and Tier 3 APIs above remain planned until implemented and verified.
