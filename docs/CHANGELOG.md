# Fork changelog

What `jookoi-fallout2-ce-forked` changes compared with upstream CE `2577e1cc`. Commit history is in git.

This fork is maintained for automated testing. It is not aimed at an upstream merge.

- [Behaviour changes](#behaviour-changes): check these first
- [Test agent](#test-agent-and-telemetry)
- [New sfall support](#new-sfall-support)
- [Fixes](#fixes)
- [Build and tests](#build-and-tests)
- [Not done yet](#not-done-yet)

## Behaviour changes

Reasons and history: [`BEHAVIOUR_DECISIONS.md`](BEHAVIOUR_DECISIONS.md).

Existing behaviour that now works differently. All but two `local_var` cases (global scripts, negative index) copy sfall or the original game, so mods written for sfall should be unaffected. Scripts written or tuned against upstream CE can break.

Upstream CE chose its hook order and its missing `init_hook` on purpose. This fork overrides both.

**Proof** names files in [sfall](https://github.com/sfall-team/sfall) (`sfall/Modules/` unless noted). "Seen in upstream CE" and "seen in fork" mean run in game, 2026-12-17.

### Most likely to matter

| What | Upstream CE | This fork | Proof | Search your `.ssl` for |
|---|---|---|---|---|
| Order of scripts on one hook | First registered runs first | **Last registered runs first** | `artifacts/scripting/hookscripts.md`. Seen in upstream CE (old order) and in fork (new) | `register_hook` |
| `register_hook_proc_spec` | Same as `register_hook_proc` | Runs after all normal hooks, in registration order | `hookscripts.md`, `HookScripts.cpp` `RegisterHook` | `register_hook_proc_spec` |
| `gl*.int` also listed in `scripts.lst` | Never loaded as global | **Loaded as global if the name is over 8 characters** | `ScriptExtender.cpp` `IsGameScript` | check `scripts.lst` |
| `game_loaded` in a non-global script | Always 1 | 1 only on the first call after new game or load | `ScriptExtender.cpp` `ScriptHasLoaded` | `game_loaded` |

### Edge cases

| What | Upstream CE | This fork | Proof | Search for |
|---|---|---|---|---|
| `map_var` out of range | -1 | 0 | The original `map_get_global_var` gives 0, sfall leaves it | `map_var` |
| `local_var` past the map's array, negative, or in a global script | -1 | 0 | Past the array: original game. The other two: **no proof**. [Why](BEHAVIOUR_DECISIONS.md#local_var-and-map_var-that-cannot-be-read) | `local_var` |
| `local_var` in a map script, or with no `local_vars` | -1 | -1, unchanged | **Was 0 in fork builds from `d125e973` until this fix.** Original game. [Affected scripts](BEHAVIOUR_DECISIONS.md#scripts-affected-by-no-local_vars-reads--1) | `local_var` |
| Register a hook the script already has (either function) | Fails with an error | Does nothing, no error | `RegisterHook`: one entry per script | `register_hook` |
| Unregister a hook that is not registered | Error | Ignored | `RegisterHook` | `register_hook` |
| `HOOK_KEYPRESS` return outside 1 to 263 (0 included) | Used as a key, so 0 blocks it | Ignored | `HookScripts/Common.cpp` `KeyPressHook` | `HOOK_KEYPRESS` |
| `HOOK_KEYPRESS` `arg2` | Always 0 | Windows virtual key code | `KeyPressHook` | `HOOK_KEYPRESS` |
| `HOOK_BARTERPRICE` `arg7`, party trade | Offer value | 0 | `HookScripts/MiscHs.cpp` | `HOOK_BARTERPRICE` |
| `HOOK_REMOVEINVENOBJ` when wielding from a stack | Extra call with reason -2 | No extra call | `HookScripts/InventoryHs.cpp` `RemoveObjHook` skips -2 | `HOOK_REMOVEINVENOBJ` |
| `set_global_script_repeat(-1)` | Stores -1, runs every tick | Keeps the rate, flips the script type between 0 and 1 | `ScriptExtender.cpp` `SetGlobalScriptRepeat` | `set_global_script_repeat` |
| `adjust_poison`, `set_critter_stat` current poison on a critter that is not the player | Nothing happens (script error for `adjust_poison`) | Changes the poison level, with no timer or damage | `CritterPoison.cpp` | `poison(` |
| `HOOK_ADJUSTPOISON` | Not present | Also runs for other critters and for poison damage (`arg2`, `ret1`) | `HookScripts/ObjectHs.cpp` | `HOOK_ADJUSTPOISON` |
| `HOOK_SETLIGHTING` | Not present | Also runs for map light, `arg0` = -1 | `ObjectHs.cpp` `SetMapLightHook` | `HOOK_SETLIGHTING` |
| `has_fake_perk` with a number | Always 0 | Real value | `Perks.cpp` `HasFakePerk` | `has_fake_perk` |
| INI string reads | Up to 255 characters | Up to 1023 characters | `Scripting/Handlers/IniFiles.cpp` | `get_ini_string` |
| INI file or section name at the length limit | Overflowed by one byte | Rejected | Memory safety fix, not an sfall copy | `get_ini_` |

**Why `local_var` gives -1 and not 0** in a script with no `local_vars`: there is no storage, so neither value is what the script author meant. -1 blocks a one-time event, 0 repeats it forever. The original game gives -1, and the community patches fix the scripts, not the engine. So the engine keeps the original. More: [`KNOWN_FACTS.md`](KNOWN_FACTS.md).

### Only if `ddraw.ini` sets them

Upstream CE ignores these `[Misc]` keys. This fork applies them.

| Key | Effect | Why it matters | Proof |
|---|---|---|---|
| `DisableArroyoEvents` | Skips the game-over check for `GVAR_ENEMY_ARROYO` (7) and the timed Arroyo movies. The 13 year limit still applies | A mod script that writes GVAR 7 for its own use ends the game at the next midnight or world map visit. sfall users never see it | `MiscPatches.cpp`, patch at `0x4A36BF`. `tests/arroyo_events_test.cc` |
| `DisableSpecialAreas` | World map areas 45 and 46 become normal places (no fake Vault 13 swap) | A mod that reuses areas 45 and 46 loses one place and sees the other as visited | `MiscPatches.cpp`, patch at `0x4C0576`. `tests/special_areas_test.cc` |

### Finding affected scripts

No helper script. Most changes only matter to a script that depended on upstream CE, and one search finds the candidates:

```sh
grep -rnE "register_hook|game_loaded|map_var|local_var|set_global_script_repeat|has_fake_perk|get_ini_|HOOK_(KEYPRESS|BARTERPRICE|REMOVEINVENOBJ)" path/to/scripts --include=*.ssl --include=*.h
```

It needs source. Compiled `.int` files have to be decompiled first.

## Test agent and telemetry

Lets a script or an AI drive the game and read back what happened as structured data. It also helps when debugging a mod.

- Start with `--test-agent=<port>`. **Windows only.** Without the flag, the game behaves as usual.
- **Control:** input, teleport, speed, save slots, live SSL `eval`, seeded random numbers.
- **Read:** game, map and world map state, variables, stats, skills, perks, traits, screenshots.
- **Telemetry:** dialog, combat, hook calls, script errors with their exact location, crash dumps.
- **While active:** real mouse and keyboard are ignored, system message boxes are skipped, several copies can run at once.

Protocol: [`PROTOCOL.md`](PROTOCOL.md). Features: [`FORK_FEATURES.md`](FORK_FEATURES.md).

## New sfall support

Missing or stubbed upstream. Status per function: [`SFALL_COMPATIBILITY.md`](SFALL_COMPATIBILITY.md).

| Area | Added |
|---|---|
| Hooks | `ADJUSTPOISON`, `BESTWEAPON`, `BUILDSFXWEAPON`, `CARTRAVEL`, `DEATHANIM1`, `FINDTARGET`, `ONEXPLOSION`, `ROLLCHECK`, `SETGLOBALVAR`, `SETLIGHTING`, `SNEAK`, `SUBCOMBATDAMAGE`, `TARGETOBJECT` |
| Combat | hit chance modifiers, `set_pyromaniac_mod`, `apply_heaveho_fix`, `block_combat`, `get_last_attacker`, `get_last_target` |
| Character | `add_trait`, `remove_trait`, fake traits and perks, perk box, XP, Swift Learner and HP per level modifiers, `set_dude_obj` (partial) |
| World | kill counters, lock jamming, map enter position, world map heal time, quest failure value |
| Files | virtual file system (`fs_*`) |
| Interface | show, hide and redraw, viewport, palette, Poisoned and Radiated tags |
| Other | `init_hook`, `hs_*.int` hook script files, `exec_map_update_scripts`, `get_current_inven_size` |

## Fixes

- `DisableSpecialAreas` blocked special random encounters instead of switching off the area 45 and 46 handling.
- Several functions listed as added did not behave as in sfall (`apply_heaveho_fix` did nothing). List: [`SFALL_AUDIT.md`](SFALL_AUDIT.md).
- Script error log named the wrong procedure for every procedure but the first. Also in the original game.

## Build and tests

- CI: added a `Unit tests` job. New tests cover hooks, variables, the virtual file system and perks.
- `tools/ci-local/run.sh` runs the CI checks on your machine.
- Fixed build failures on Windows, Linux and Android, and compiler warnings. No behaviour change.
- Code formatted with clang-format 18.

In-game results: [`SFALL_PARITY_TEST_RESULTS.md`](SFALL_PARITY_TEST_RESULTS.md).

## Not done yet

Checked against the source, 2026-12-17.

**Works only in part**

| What | Missing |
|---|---|
| `get_last_attacker`, `get_last_target`, `block_combat` | Differ from sfall, see [`SFALL_AUDIT.md`](SFALL_AUDIT.md) |
| `HOOK_REMOVEINVENOBJ` | Four sfall reason values are never sent |
| `set_dude_obj` | Inventory, sneak and combat state do not move |
| `perk_add_mode` | Only mode 2 |
| Temporary array cleanup | Timing differs from sfall |

**Not implemented**

| Area | What |
|---|---|
| Hooks | `HEXMOVEBLOCKING`, `HEXAIBLOCKING`, `HEXSHOOTBLOCKING`, `HEXSIGHTBLOCKING` |
| Combat | knockback (`set_` and `remove_` for weapon, target, attacker), `set_spray_settings` |
| Perks and skills | `set_perk_level_mod`, `set_base_skill_mod`, NPC fake perks and traits, `Perks.ini` IDs 119 to 255 |
| Hero appearance | `set_dm_model`, `set_df_model`, `hero_select_win`, `set_hero_race`, `set_hero_style` |
| Interface | `interface_print`, `interface_overlay` |
| Items and drugs | `item_make_explosive`, `set_drugs_data` |
| Other | `get_metarule_table`, `sfall-mods.ini` load order |

**Left out on purpose:** raw memory access, shaders, functions sfall itself dropped.

Status per item: [`SFALL_SYNC.md`](SFALL_SYNC.md).
